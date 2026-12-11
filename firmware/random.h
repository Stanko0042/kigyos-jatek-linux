/**
 * @file random.h
 * @brief Véletlenszám-mag (ADC zajból) és új étel helyének sorsolása.
 */

#ifndef RANDOM_H_
#define RANDOM_H_

#include <stdbool.h>
#include <stdint.h>

#include "game.h"

#define NUMBER_OF_SEGMENTS 37

uint32_t get_seed_adc(void);

/**
 * @brief Új ételt sorsol egy szabad szakaszra (mindkét végpontja a kígyón kívül van).
 * @param foodSegment Ide kerül az étel.
 * @return true, ha sikerült; false, ha nincs szabad szakasz.
 */
bool new_food(segment_t *foodSegment);

#endif /* RANDOM_H_ */
