/**
 * @file host_main.c
 * @brief A firmware-emulátor főprogramja: a valódi firmware-t futtatja a PC-n.
 *
 * Ugyanazt csinálja, mint a kártyán a main.c: egyszer meghívja az app_init()-et,
 * majd folyamatosan az app_process_action()-t. Közben a billentyűzetről
 * utánozza a kezelőszerveket:
 *   a / d  – csúszka bal / jobb oldala (fordulás)
 *   0      – BTN0 (indítás/szünet/folytatás)
 *   1      – BTN1 (újrakezdés)
 *   q      – kilépés
 *
 * Használat: fw_emulator <port>   (pl. /tmp/ttyBOARD, lásd a README-t)
 */

#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <termios.h>
#include <unistd.h>

#include "app.h"
#include "timing.h"

#include "host_hw.h"

/** Ennyi ideig „tartjuk lenyomva” a gombot; több, mint a firmware 20 ms-os mintavétele. */
#define BUTTON_HOLD_MS 80U

/** A csúszka pozíciói a bal és a jobb oldali érintéshez. */
#define SLIDER_LEFT_POS  5
#define SLIDER_RIGHT_POS 40

/** A gombok lábai (PB9 = BTN0, PB10 = BTN1), ahogy az input.c-ben. */
#define BTN0_PIN 9
#define BTN1_PIN 10

/**
 * @brief Megnyitja a virtuális soros portot raw módban, nem blokkolóan.
 * @param path A port elérési útja.
 * @return A fájlleíró, vagy -1 hiba esetén.
 */
static int open_port(const char *path)
{
  int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);
  struct termios t;

  if (fd < 0) {
    perror(path);
    return -1;
  }
  if (tcgetattr(fd, &t) == 0) {
    cfmakeraw(&t);
    tcsetattr(fd, TCSANOW, &t);
  }
  return fd;
}

/**
 * @brief Feldolgozza a lenyomott billentyűket.
 * @param release_at Lábanként: mikor kell a gombot felengedni (0 = nincs lenyomva).
 * @return false, ha a felhasználó ki akar lépni.
 */
static bool handle_keys(uint32_t release_at[16])
{
  char k;

  while (read(STDIN_FILENO, &k, 1) == 1) {
    switch (k) {
      case 'q':
        return false;
      case 'a':
        host_touch_slider(SLIDER_LEFT_POS);
        printf("   csuszka: balra\r\n");
        break;
      case 'd':
        host_touch_slider(SLIDER_RIGHT_POS);
        printf("   csuszka: jobbra\r\n");
        break;
      case '0':
      case '1': {
        int pin = (k == '0') ? BTN0_PIN : BTN1_PIN;
        host_button_level[pin] = 0;
        release_at[pin] = timing_get_ms() + BUTTON_HOLD_MS;
        printf("   BTN%c\r\n", k);
        break;
      }
      default:
        break;
    }
    fflush(stdout);
  }
  return true;
}

/**
 * @brief Az emulátor belépési pontja.
 * @param argc A parancssori argumentumok száma.
 * @param argv argv[1]: a „kártya” felőli virtuális port.
 * @return 0 kilépéskor, 1 hibás indításnál.
 */
int main(int argc, char **argv)
{
  uint32_t release_at[16] = { 0 };
  struct termios saved;
  bool is_tty = isatty(STDIN_FILENO);

  if (argc < 2) {
    fprintf(stderr, "Használat: %s <port>\n", argv[0]);
    return 1;
  }
  host_serial_fd = open_port(argv[1]);
  if (host_serial_fd < 0) {
    return 1;
  }

  /* A billentyűket Enter nélkül, visszhang nélkül olvassuk. */
  if (is_tty) {
    struct termios raw;
    tcgetattr(STDIN_FILENO, &saved);
    raw = saved;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
  }
  fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK);

  printf("Firmware-emulator fut: %s  (a/d = csuszka, 0/1 = gombok, q = kilepes)\r\n", argv[1]);
  fflush(stdout);

  app_init();
  while (handle_keys(release_at)) {
    for (int pin = 0; pin < 16; pin++) {
      if (release_at[pin] != 0 && timing_get_ms() >= release_at[pin]) {
        host_button_level[pin] = 1;
        release_at[pin] = 0;
      }
    }
    app_process_action();
    usleep(1000); /* ne pörgesse 100%-on a processzort */
  }

  if (is_tty) {
    tcsetattr(STDIN_FILENO, TCSANOW, &saved);
  }
  close(host_serial_fd);
  return 0;
}
