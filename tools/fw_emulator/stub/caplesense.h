/**
 * @file caplesense.h
 * @brief PC-s pótlás a firmware-emulátorhoz (a valódi SDK-fejléc helyett).
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
void CAPLESENSE_Init(bool sleep);
void CAPLESENSE_setupCallbacks(void (*scan)(void), void (*button)(void));
int32_t CAPLESENSE_getSliderPosition(void);
