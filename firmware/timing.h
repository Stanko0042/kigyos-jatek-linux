/**
 * @file timing.h
 * @brief Ezredmásodperces időalap a SysTick megszakításból.
 *
 * A játékciklus nem blokkoló: a Delay() helyett a timing_get_ms() értékét
 * figyeli, így várakozás közben is tud parancsot fogadni a soros porton.
 */

#ifndef TIMING_H_
#define TIMING_H_

#include <stdint.h>

/**
 * @brief SysTick megszakításkezelő: ezredmásodpercenként növeli a számlálót.
 */
void SysTick_Handler(void);

/**
 * @brief Az indulás óta eltelt idő ezredmásodpercben.
 *
 * Kb. 49 nap után körbefordul; két időpont különbségét előjel nélküli
 * kivonással számolva (now - start) ez nem okoz hibát.
 *
 * @return Ezredmásodpercek az indulás óta.
 */
uint32_t timing_get_ms(void);

/**
 * @brief Blokkoló várakozás. A főciklusban NEM használjuk, mert közben a
 *        kártya semmi mást nem csinálna (pl. nem fogadna parancsot).
 * @param dlyTicks Várakozás ezredmásodpercben.
 */
void Delay(uint32_t dlyTicks);

#endif /* TIMING_H_ */
