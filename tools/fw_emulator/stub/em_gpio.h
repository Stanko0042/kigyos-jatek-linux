/**
 * @file em_gpio.h
 * @brief PC-s pótlás a firmware-emulátorhoz (a valódi SDK-fejléc helyett).
 */
#pragma once
#include <stdint.h>
typedef enum { gpioPortA, gpioPortB, gpioPortC, gpioPortD, gpioPortE, gpioPortF } GPIO_Port_TypeDef;
typedef enum { gpioModeInput, gpioModeInputPull, gpioModePushPull } GPIO_Mode_TypeDef;
extern int host_button_level[16];   /* a PB lábak szintje; 1 = felengedve */
static inline void GPIO_PinModeSet(GPIO_Port_TypeDef p, unsigned int pin, GPIO_Mode_TypeDef m, unsigned int out) { (void)p; (void)pin; (void)m; (void)out; }
static inline unsigned int GPIO_PinInGet(GPIO_Port_TypeDef p, unsigned int pin) { (void)p; return (unsigned int)host_button_level[pin & 15]; }
