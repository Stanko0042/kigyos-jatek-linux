/**
 * @file input.h
 * @brief A kártya kezelőszervei: érintőcsúszka (fordulás) és a BTN0/BTN1 gomb.
 */

#ifndef INPUT_H_
#define INPUT_H_

#include <stdbool.h>
#include <stdint.h>

#include "game.h"

/** Az input_poll_buttons() eseményei (bitmaszk). */
#define INPUT_BUTTON0_PRESSED 0x01U  /**< BTN0 lenyomva (indítás/szünet) */
#define INPUT_BUTTON1_PRESSED 0x02U  /**< BTN1 lenyomva (újrakezdés) */

/**
 * @brief Beállítja a gombok lábait.
 */
void input_init(void);

/**
 * @brief Az érintőcsúszka visszahívó függvénye (a CAPLESENSE megszakításából fut).
 */
void slider_callback(void);

/**
 * @brief Kiveszi a legutóbbi csúszka-érintésből adódó fordulást.
 *
 * A csúszka bal oldala balra, a jobb oldala jobbra fordít; a közepe nem
 * fordít. Egy érintés egyszer számít: kiolvasás után törlődik.
 *
 * @param turn    Ide kerül a fordulás.
 * @param when_ms Ide kerül az érintés időpontja.
 * @return true, ha volt fordulást kérő érintés.
 */
bool input_take_turn(turn_t *turn, uint32_t *when_ms);

/**
 * @brief Törli a még fel nem használt csúszka-érintést (új játék indításakor).
 */
void input_clear_turn(void);

/**
 * @brief Lekérdezi a gombokat; a főciklusból minden körben hívandó.
 *
 * Csak a lenyomás pillanatát jelzi (felfutó él), és pergésmentesít: a lábat
 * legfeljebb BUTTON_SAMPLE_MS-onként olvassa, így a mechanikus érintkező
 * pattogása nem okoz többszörös lenyomást.
 *
 * @param now_ms A jelenlegi idő.
 * @return INPUT_BUTTON0_PRESSED és/vagy INPUT_BUTTON1_PRESSED, vagy 0.
 */
uint32_t input_poll_buttons(uint32_t now_ms);

#endif /* INPUT_H_ */
