/**
 * @file em_cmu.h
 * @brief PC-s pótlás a firmware-emulátorhoz (a valódi SDK-fejléc helyett).
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef enum { cmuClock_CORE, cmuClock_ADC0, cmuClock_GPIO, cmuClock_HFPER, cmuClock_UART0 } CMU_Clock_TypeDef;
static inline void CMU_ClockEnable(CMU_Clock_TypeDef c, bool e) { (void)c; (void)e; }
static inline uint32_t CMU_ClockFreqGet(CMU_Clock_TypeDef c) { (void)c; return 48000000; }
