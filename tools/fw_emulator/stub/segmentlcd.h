/**
 * @file segmentlcd.h
 * @brief PC-s pótlás a firmware-emulátorhoz (a valódi SDK-fejléc helyett).
 */
#pragma once
/* Az LCD-szimbólumok közül csak a firmware által használtak. */
#include <stdbool.h>
#include <stdint.h>
typedef enum { LCD_SYMBOL_DP2, LCD_SYMBOL_DP3, LCD_SYMBOL_DP4, LCD_SYMBOL_DP5, LCD_SYMBOL_DP6 } lcdSymbol;
void SegmentLCD_Init(bool useBoost);
void SegmentLCD_Number(int value);
void SegmentLCD_Symbol(lcdSymbol s, int on);
void LCD_FreezeEnable(bool enable);
