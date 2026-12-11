/**
 * @file timing.c
 * @brief Ezredmásodperces időalap a SysTick megszakításból.
 */

#include "em_device.h"
#include "timing.h"

/** A SysTick megszakítás növeli; volatile, mert megszakításból változik. */
static volatile uint32_t msTicks;

void SysTick_Handler(void)
{
  msTicks++;
}

uint32_t timing_get_ms(void)
{
  /* Egy 32 bites, igazított változó olvasása a Cortex-M3-on egyetlen
     utasítás, így a megszakítás nem tud „félbe” belenyúlni. */
  return msTicks;
}

void Delay(uint32_t dlyTicks)
{
  uint32_t curTicks = msTicks;
  while ((msTicks - curTicks) < dlyTicks) {
  }
}
