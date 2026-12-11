/**
 * @file display.h
 * @brief A játék megjelenítése a szegmens-LCD-n.
 *
 * Alsó sor: a pálya (a kígyó és az étel szakaszai).
 * Felső számkijelző: a pontszám (a megevett ételek száma).
 * Tizedespontok villogása: vége a játéknak.
 */

#ifndef DISPLAY_H_
#define DISPLAY_H_

#include <stdint.h>

#include "segmentlcd.h"
#include "segmentlcd_individual.h"

#define MAX_LCD_CHARS 8

/**
 * @brief Kirajzolja a pályát és a pontszámot az LCD-re.
 */
void display_frame(void);

/**
 * @brief A főciklusból minden körben hívandó: játék végén villogtatja a
 *        tizedespontokat, egyébként kikapcsolja őket. Nem blokkol.
 * @param now_ms A jelenlegi idő.
 */
void display_tick(uint32_t now_ms);

#endif /* DISPLAY_H_ */
