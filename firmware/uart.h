/**
 * @file uart.h
 * @brief Soros kommunikáció a kártya virtuális COM portján (UART0, 115200 baud, 8N1).
 *
 * Az STK3700 kártyavezérlője az USB-n keresztül virtuális COM portként
 * (Linuxon /dev/ttyACM0) továbbítja az EFM32 UART0 forgalmát.
 *
 * Fogadás és küldés is megszakításból, körpufferen keresztül történik,
 * így egyik sem várakoztatja a játékciklust. A beérkező bájtokból csak
 * a teljes (\n-re végződő) sorokat adjuk tovább, mert egy üzenet több
 * darabban is megérkezhet.
 */

#ifndef UART_H_
#define UART_H_

#include <stdbool.h>
#include <stddef.h>

/** Egy sor maximális hossza (docs/protokoll.md: legfeljebb 255 karakter + lezáró nulla). */
#define UART_LINE_MAX 256

/**
 * @brief Beállítja az UART0-t (115200 baud, 8N1) és a megszakításokat.
 *
 * A virtuális COM port engedélyezését (PF7 láb) a Gecko SDK végzi a
 * sl_board_configure_vcom() hívásban, ha a config/sl_board_control_config.h
 * fájlban SL_BOARD_ENABLE_VCOM = 1.
 */
void uart_init(void);

/**
 * @brief Kivesz egy teljes beérkezett sort (a \n és az esetleges \r nélkül). Nem blokkol.
 *
 * Ciklusban kell hívni, amíg false-t nem ad. A túl hosszú sort eldobja.
 *
 * @param line Ide kerül a sor (lezáró nullával).
 * @param size A line tömb mérete.
 * @return true, ha volt teljes sor; false, ha nincs (még).
 */
bool uart_read_line(char *line, size_t size);

/**
 * @brief Elküld egy sort; a \n-t a függvény teszi a végére. Nem blokkol.
 *
 * Ha a kimenő pufferben nincs elég hely, a sort egészében eldobja (inkább
 * maradjon ki egy sor, mint hogy félbevágott üzenet menjen ki, vagy a
 * játék várakozzon). A kártya úgyis küld hamarosan új keretet.
 *
 * @param line Az elküldendő szöveg (\n nélkül).
 * @return true, ha a sor bekerült a kimenő pufferbe.
 */
bool uart_send_line(const char *line);

#endif /* UART_H_ */
