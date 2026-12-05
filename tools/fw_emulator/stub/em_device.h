/**
 * @file em_device.h
 * @brief PC-s pótlás a firmware-emulátorhoz (a valódi SDK-fejléc helyett).
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
static inline uint32_t SysTick_Config(uint32_t ticks) { (void)ticks; return 0; }
