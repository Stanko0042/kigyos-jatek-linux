/**
 * @file serial.h
 * @brief Soros port megnyitása és beállítása (termios), olvasás/írás, sorpufferelés.
 *
 * A port nem blokkoló módban van megnyitva, hogy a főciklus poll()-ja
 * sose akadjon el rajta. A beérkező bájtokat egy pufferbe gyűjtjük, és csak
 * a teljes (\n-re végződő) sorokat adjuk tovább, mert a soros porton egy
 * üzenet több darabban is megérkezhet.
 */

#ifndef SERIAL_H
#define SERIAL_H

#include <stdbool.h>
#include <stddef.h>

/**
 * A sorpuffer mérete. A leghosszabb üzenet a SNAKE: egy nagy pályán
 * a teljes kígyó koordinátái (szegmensenként ~6 karakter) is beleférnek.
 */
#define SERIAL_BUFFER_SIZE 8192

/** Egy megnyitott soros port és a hozzá tartozó bemeneti puffer. */
typedef struct {
    int fd;                         /**< fájlleíró; -1, ha nincs megnyitva */
    char buffer[SERIAL_BUFFER_SIZE]; /**< a még fel nem dolgozott bájtok */
    size_t length;                  /**< hány bájt van a pufferben */
    bool discarding;                /**< túl hosszú sor eldobása folyik a következő \n-ig */
} SerialPort;

/** A serial_read() eredménye. */
typedef enum {
    SERIAL_READ_OK,          /**< jött adat (vagy épp nem volt mit olvasni) */
    SERIAL_READ_DISCONNECTED /**< a port megszűnt vagy hiba történt */
} SerialReadResult;

/**
 * @brief Megnyitja és beállítja a soros portot (115200 baud, 8N1, raw mód).
 * @param port A kitöltendő struktúra.
 * @param path A port elérési útja, pl. /dev/ttyACM0.
 * @return 0 siker esetén, -1 hiba esetén (az errno mutatja az okát).
 */
int serial_open(SerialPort *port, const char *path);

/**
 * @brief Lezárja a portot. Többször is hívható.
 * @param port A lezárandó port.
 */
void serial_close(SerialPort *port);

/**
 * @brief Beolvassa a porton éppen elérhető bájtokat a pufferbe. Nem blokkol.
 * @param port A port.
 * @return SERIAL_READ_OK vagy SERIAL_READ_DISCONNECTED.
 */
SerialReadResult serial_read(SerialPort *port);

/**
 * @brief Kivesz a pufferből egy teljes sort (a \n és az esetleges \r nélkül).
 *
 * Többször kell hívni, amíg false-t nem ad, mert egy olvasással több sor
 * is érkezhetett.
 *
 * @param port      A port.
 * @param line      Ide kerül a sor (lezáró nullával).
 * @param line_size A line tömb mérete.
 * @return true, ha volt teljes sor; false, ha nincs (még).
 */
bool serial_next_line(SerialPort *port, char *line, size_t line_size);

/**
 * @brief Elküld egy sort a portra; a \n-t a függvény teszi a végére.
 * @param port A port.
 * @param line Az elküldendő szöveg (\n nélkül).
 * @return 0 siker esetén, -1 hiba esetén.
 */
int serial_write_line(SerialPort *port, const char *line);

#endif /* SERIAL_H */
