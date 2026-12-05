/**
 * @file em_adc.h
 * @brief PC-s pótlás a firmware-emulátorhoz (a valódi SDK-fejléc helyett).
 */
#pragma once
/* Az ADC „mérése” véletlenszám: a firmware ebből veszi a véletlen magot. */
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
typedef struct { uint32_t prescale, timebase; } ADC_Init_TypeDef;
typedef struct { bool diff; int reference, resolution, input; } ADC_InitSingle_TypeDef;
#define ADC_INIT_DEFAULT {0, 0}
#define ADC_INITSINGLE_DEFAULT {false, 0, 0, 0}
enum { adcRef2V5, adcRes12Bit, adcSingleInputCh7, adcStartSingle };
typedef struct { volatile uint32_t STATUS; } ADC_TypeDef;
static ADC_TypeDef adc0_stub = { 1 };
#define ADC0 (&adc0_stub)
#define _ADC_STATUS_SINGLEDV_MASK 1
static inline uint32_t ADC_PrescaleCalc(uint32_t f, uint32_t r) { (void)f; (void)r; return 0; }
static inline uint32_t ADC_TimebaseCalc(uint32_t f) { (void)f; return 0; }
static inline void ADC_Init(ADC_TypeDef *a, const ADC_Init_TypeDef *i) { (void)a; (void)i; }
static inline void ADC_InitSingle(ADC_TypeDef *a, const ADC_InitSingle_TypeDef *i) { (void)a; (void)i; }
static inline void ADC_Start(ADC_TypeDef *a, int c) { (void)a; (void)c; }
static inline uint32_t ADC_DataSingleGet(ADC_TypeDef *a) { (void)a; return (uint32_t)rand(); }
