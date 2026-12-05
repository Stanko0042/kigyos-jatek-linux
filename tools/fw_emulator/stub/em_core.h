/**
 * @file em_core.h
 * @brief PC-s pótlás a firmware-emulátorhoz (a valódi SDK-fejléc helyett).
 */
#pragma once
/* A PC-s változatban a „megszakítás” ugyanazon a szálon fut, nincs mit zárolni. */
#define CORE_DECLARE_IRQ_STATE int core_irq_state_unused = 0; (void)core_irq_state_unused
#define CORE_ENTER_ATOMIC() do { } while (0)
#define CORE_EXIT_ATOMIC() do { } while (0)
