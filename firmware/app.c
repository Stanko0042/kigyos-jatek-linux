/**
 * @file app.c
 * @brief Az alkalmazás indítása és főciklusa.
 *
 * A főciklus (app_process_action) nem blokkol: minden körben
 *   1. feldolgozza a soros porton beérkezett parancsokat,
 *   2. lekérdezi a gombokat,
 *   3. léptet, ha eltelt a lépésidő,
 *   4. ha változott valami, frissíti az LCD-t, és keretet küld a Linuxnak.
 * Így a kártya egyszerre játszik, fogad parancsot és kezeli a gombokat.
 */

/***************************************************************************//**
 * Includes
 ******************************************************************************/
/*
 * Header for the SegmentLCD driver extension
 */
#include "segmentlcd_individual.h"

/*
 * "segmentlcd.h" is also required, as the SegmentLCD driver extension does not
 * provide any initialization functions. We use the base SegmentLCD driver to
 * to initialize the display.
 */
#include "segmentlcd.h"

/*
 * Header for the capacitive sensor
 */
#include "caplesense.h"

/*
 * Header for device peripheral description
 */
#include "em_device.h"
#include "em_cmu.h"

// ADC header and frequency
#include "em_adc.h"
#define ADC_FREQ 13000000

// Needed by srand()
#include <stdlib.h>

// Header for game logics,
#include "game.h"
#include "random.h"
#include "timing.h"
#include "input.h"
#include "display.h"
#include "uart.h"
#include "protocol.h"

/** Ha nem fut a játék, ilyen gyakran küldjük újra a keretet (docs/protokoll.md, 4. pont). */
#define IDLE_RESEND_MS 1000U

/** Mikor küldtünk utoljára keretet. */
static uint32_t lastFrameMs = 0;

// ADC init for random seed generation
void initADC (void)
{
  // Enable ADC0 clock
  CMU_ClockEnable(cmuClock_ADC0, true);

  // Declare init structs
  ADC_Init_TypeDef init = ADC_INIT_DEFAULT;
  ADC_InitSingle_TypeDef initSingle = ADC_INITSINGLE_DEFAULT;

  // Modify init structs and initialize
  init.prescale = ADC_PrescaleCalc(ADC_FREQ, 0); // Init to max ADC clock for Series 0

  initSingle.diff       = false;        // single ended
  initSingle.reference  = adcRef2V5;    // internal 2.5V reference
  initSingle.resolution = adcRes12Bit;  // 12-bit resolution

  // Select ADC input.
  // Ch7: floating input channel
  initSingle.input = adcSingleInputCh7;
  init.timebase = ADC_TimebaseCalc(0);

  ADC_Init(ADC0, &init);
  ADC_InitSingle(ADC0, &initSingle);
}


/***************************************************************************//**
 * Initialize application.
 ******************************************************************************/
void app_init(void)
{
  // Initialize LCD and Touch sensor bar
  SegmentLCD_Init(false);
  CAPLESENSE_Init(false);

  // Setup callback function for Touch sensor bar
  CAPLESENSE_setupCallbacks(slider_callback, NULL);

  // Setup SysTick Timer for 1 msec interrupts
  if (SysTick_Config(CMU_ClockFreqGet(cmuClock_CORE)/1000)) {
    while (1) ;
  }

  // Initialize ADC
  initADC();

  // Get and set seed for pseudo random number generation
  srand(get_seed_adc());

  // Soros port, gombok, és az első játék (READY állapotban)
  uart_init();
  input_init();
  game_init();
  display_frame();
  protocol_send_frame();
  lastFrameMs = timing_get_ms();
}


/***************************************************************************//**
 * App ticking function.
 ******************************************************************************/
void app_process_action(void)
{
  uint32_t now = timing_get_ms();
  bool changed = false;
  char line[UART_LINE_MAX];

  // 1. A Linux program parancsai
  while (uart_read_line(line, sizeof line)) {
    if (protocol_handle_line(line, now)) {
      changed = true;
    }
  }

  // 2. A kártya gombjai
  uint32_t buttons = input_poll_buttons(now);
  if (buttons & INPUT_BUTTON0_PRESSED) {
    game_button0();
    changed = true;
  }
  if (buttons & INPUT_BUTTON1_PRESSED) {
    game_restart();
    changed = true;
  }

  // 3. Lépés, ha eltelt a lépésidő
  if (game_tick(now)) {
    changed = true;
  }

  // 4. Kijelzés és keret küldése: változáskor azonnal, egyébként (ha nem
  //    fut a játék) másodpercenként, hogy egy később induló Linux program
  //    is megkapja az állapotot.
  if (changed) {
    display_frame();
    protocol_send_frame();
    lastFrameMs = now;
  } else if (game_get_state() != GAME_RUNNING && now - lastFrameMs >= IDLE_RESEND_MS) {
    protocol_send_frame();
    lastFrameMs = now;
  }

  display_tick(now);
}




