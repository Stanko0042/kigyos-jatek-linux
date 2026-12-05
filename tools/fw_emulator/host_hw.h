/**
 * @file host_hw.h
 * @brief A PC-s hardverpótlás vezérlése a firmware-emulátor főprogramjából.
 */

#ifndef HOST_HW_H_
#define HOST_HW_H_

#include <stdint.h>

/** A PB0..PB15 lábak szintje (1 = felengedve, 0 = lenyomva); az em_gpio.h pótlása olvassa. */
extern int host_button_level[16];

/** A virtuális soros port fájlleírója; az uart.h pótlása ezt használja. */
extern int host_serial_fd;

/**
 * @brief Egy érintés a csúszkán (lenyomás és elengedés), mintha a CAPLESENSE jelezne.
 * @param pos A pozíció (0..48; bal oldal < 17, jobb oldal > 32).
 */
void host_touch_slider(int32_t pos);

#endif /* HOST_HW_H_ */
