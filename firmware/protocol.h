/**
 * @file protocol.h
 * @brief A Linux programmal közös szöveges protokoll (lásd docs/protokoll.md).
 *
 * Linux → kártya: DIR, START, PAUSE, RESTART, CFG SPEED, CFG LENGTH.
 * Kártya → Linux: MAP, SNAKE, FOOD, SCORE, STATE (egy „keret”).
 *
 * Koordináták a protokollban: x = oszlop (0–7), y = sor (0–2).
 */

#ifndef PROTOCOL_H_
#define PROTOCOL_H_

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Végrehajt egy beérkezett parancsot. A hibás vagy ismeretlen sort eldobja.
 * @param line   A sor (\n nélkül).
 * @param now_ms Az érkezés ideje (a DIR és a csúszka sorrendjéhez).
 * @return true, ha a parancs érvényes volt (ekkor új keretet kell küldeni).
 */
bool protocol_handle_line(const char *line, uint32_t now_ms);

/**
 * @brief Elküldi a teljes keretet: MAP, SNAKE, FOOD, SCORE, STATE.
 *
 * A STATE mindig az utolsó sor, így a Linux oldal tudja, hogy a keret teljes.
 */
void protocol_send_frame(void);

#endif /* PROTOCOL_H_ */
