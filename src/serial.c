/**
 * @file serial.c
 * @brief Soros port megnyitása és beállítása (termios), olvasás/írás, sorpufferelés.
 *
 * A nyilvános függvények leírása a serial.h-ban van; itt a belső
 * (static) segédfüggvények vannak dokumentálva.
 */

/* Az open(), read(), poll(), termios POSIX függvények; -std=c11 mellett
   ezzel tesszük láthatóvá őket. */
#define _POSIX_C_SOURCE 200809L

#include "serial.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

/** Ennyi ideig várunk, ha a kimeneti puffer épp tele van (ms). */
#define WRITE_WAIT_MS 100

/**
 * @brief Beállítja a portot: 115200 baud, 8 adatbit, nincs paritás, 1 stopbit, raw mód.
 *
 * Raw mód: a terminál-meghajtó semmit nem alakít át és nem értelmez
 * (nincs soronkénti pufferelés, visszhang, Ctrl+C-kezelés, \r↔\n csere),
 * a bájtok változatlanul jutnak el hozzánk.
 *
 * @param fd A megnyitott port fájlleírója.
 * @return 0 siker esetén, -1 hiba esetén.
 */
static int configure_port(int fd)
{
    struct termios tio;

    if (tcgetattr(fd, &tio) != 0) {
        return -1;
    }

    /* Bemenet: ne alakítsa a \r-t \n-né, ne kezelje a szoftveres
       forgalomszabályozást (Ctrl+S/Ctrl+Q), ne vágja le a 8. bitet. */
    tio.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL |
                     IXON | IXOFF | IXANY);
    /* Kimenet: ne írja át a \n-t \r\n-re. */
    tio.c_oflag &= ~OPOST;
    /* Ne legyen visszhang, soronkénti szerkesztés és jelzés (Ctrl+C → SIGINT). */
    tio.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    /* 8N1; CLOCAL: ne várjon modem-vezérlőjelekre; CREAD: lehessen olvasni. */
    tio.c_cflag &= ~(CSIZE | PARENB | CSTOPB);
    tio.c_cflag |= CS8 | CLOCAL | CREAD;

    /* VMIN = 1, VTIME = 0: blokkoló módban legalább 1 bájtra várna, de mi
       O_NONBLOCK-kal nyitottuk meg, így üres pufferre EAGAIN hibát kapunk.
       (VMIN = 0 mellett a read() ilyenkor 0-t adna vissza, ami összetéveszthető
       a kapcsolat megszakadásával – a serial_read() pedig erre épít.) */
    tio.c_cc[VMIN] = 1;
    tio.c_cc[VTIME] = 0;

    if (cfsetispeed(&tio, B115200) != 0 || cfsetospeed(&tio, B115200) != 0) {
        return -1;
    }
    if (tcsetattr(fd, TCSANOW, &tio) != 0) {
        return -1;
    }
    /* A megnyitás előtt a pufferben ragadt régi adatot eldobjuk. */
    tcflush(fd, TCIOFLUSH);
    return 0;
}

int serial_open(SerialPort *port, const char *path)
{
    port->fd = -1;
    port->length = 0;
    port->discarding = false;

    /* O_NOCTTY: a port ne váljon a program vezérlő termináljává
       (különben pl. a kártya egy bájtja jelzést küldhetne nekünk).
       O_NONBLOCK: a read()/write() soha ne akassza meg a főciklust. */
    int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        return -1;
    }
    if (configure_port(fd) != 0) {
        int saved_errno = errno; /* a close() felülírhatná */
        close(fd);
        errno = saved_errno;
        return -1;
    }
    port->fd = fd;
    return 0;
}

void serial_close(SerialPort *port)
{
    if (port->fd >= 0) {
        close(port->fd);
        port->fd = -1;
    }
}

SerialReadResult serial_read(SerialPort *port)
{
    size_t free_space = sizeof port->buffer - port->length;

    /* Ha a puffer megtelt, és nincs benne \n, akkor egy túl hosszú (hibás) sor
       közepén vagyunk: az eddigieket eldobjuk, és a sor végéig mindent eldobunk.
       Így egy hibás üzenet nem dugítja el a puffert. */
    if (free_space == 0) {
        port->length = 0;
        port->discarding = true;
        free_space = sizeof port->buffer;
    }

    ssize_t n = read(port->fd, port->buffer + port->length, free_space);
    if (n > 0) {
        port->length += (size_t)n;
        return SERIAL_READ_OK;
    }
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
        return SERIAL_READ_OK; /* épp nincs adat – ez nem hiba */
    }
    /* n == 0 vagy más hiba (pl. EIO): a port megszűnt, pl. kihúzták a kártyát. */
    return SERIAL_READ_DISCONNECTED;
}

/**
 * @brief Eltávolítja a puffer elejéről az első count bájtot.
 * @param port  A port.
 * @param count Az eltávolítandó bájtok száma.
 */
static void buffer_consume(SerialPort *port, size_t count)
{
    port->length -= count;
    memmove(port->buffer, port->buffer + count, port->length);
}

bool serial_next_line(SerialPort *port, char *line, size_t line_size)
{
    for (;;) {
        char *newline = memchr(port->buffer, '\n', port->length);
        if (newline == NULL) {
            return false;
        }
        size_t line_length = (size_t)(newline - port->buffer);

        /* Egy túl hosszú sor maradékát (vagy a hívónak túl hosszú sort) eldobjuk. */
        if (port->discarding || line_length >= line_size) {
            port->discarding = false;
            buffer_consume(port, line_length + 1);
            continue;
        }

        /* Ha a túloldal \r\n-nel küld, a \r-t levágjuk. */
        size_t copy_length = line_length;
        if (copy_length > 0 && port->buffer[copy_length - 1] == '\r') {
            copy_length--;
        }
        memcpy(line, port->buffer, copy_length);
        line[copy_length] = '\0';
        buffer_consume(port, line_length + 1);
        return true;
    }
}

/**
 * @brief Megvárja, amíg a portra újra lehet írni.
 * @param fd A port fájlleírója.
 * @return 0, ha írható; -1, ha lejárt az idő vagy hiba történt.
 */
static int wait_writable(int fd)
{
    struct pollfd pfd = { .fd = fd, .events = POLLOUT };
    int ready = poll(&pfd, 1, WRITE_WAIT_MS);
    return (ready > 0 && (pfd.revents & POLLOUT)) ? 0 : -1;
}

int serial_write_line(SerialPort *port, const char *line)
{
    char message[256];
    int length = snprintf(message, sizeof message, "%s\n", line);
    if (length < 0 || (size_t)length >= sizeof message) {
        return -1; /* a parancsaink rövidek; ennél hosszabb csak hiba lehet */
    }

    /* A write() kevesebbet is kiírhat, mint amennyit kértünk, ezért ciklusban
       írjuk, amíg minden el nem ment. */
    size_t sent = 0;
    while (sent < (size_t)length) {
        ssize_t n = write(port->fd, message + sent, (size_t)length - sent);
        if (n > 0) {
            sent += (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (wait_writable(port->fd) != 0) {
                return -1;
            }
        } else {
            return -1;
        }
    }
    return 0;
}
