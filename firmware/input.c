/**
 * @file input.c
 * @brief A kártya kezelőszervei: érintőcsúszka (fordulás) és a BTN0/BTN1 gomb.
 */

#include "input.h"

#include "caplesense.h"
#include "em_cmu.h"
#include "em_core.h"
#include "em_gpio.h"
#include "timing.h"

/** A gombok lábai az STK3700-on; lenyomva alacsony (0) a szintjük. */
#define BUTTON0_PORT gpioPortB
#define BUTTON0_PIN  9
#define BUTTON1_PORT gpioPortB
#define BUTTON1_PIN  10

/** Ilyen gyakran olvassuk a gombokat (ms); ennyi idő alatt a pattogás lecseng. */
#define BUTTON_SAMPLE_MS 20U

/** A csúszka bal és jobb oldalának határa (a CAPLESENSE 0..48 közötti értéket ad). */
#define SLIDER_LEFT_LIMIT  17
#define SLIDER_RIGHT_LIMIT 32

/* A CAPLESENSE megszakításából írt változók, ezért volatile-ok. */
static volatile int32_t slider_position = -1;
static volatile uint32_t slider_touch_ms = 0;
static volatile bool is_touched = false;

/* A gombok előző mintája (csak a főciklus használja). */
static bool button0_was_down = false;
static bool button1_was_down = false;
static uint32_t last_sample_ms = 0;

void input_init(void)
{
  CMU_ClockEnable(cmuClock_GPIO, true);
  /* A BTN0-t a Gecko SDK simple_button komponense már bemenetnek állította
     be; a BTN1-hez nincs komponens, ezért itt állítjuk be (felhúzással). */
  GPIO_PinModeSet(BUTTON1_PORT, BUTTON1_PIN, gpioModeInputPull, 1);
}

// Callback for touch slider input
void slider_callback(void)
{
  // Get current position
  int32_t pos = CAPLESENSE_getSliderPosition();

  // Rising edge detected
  if (pos >= 0 && !is_touched) {
    is_touched = true;
    slider_position = pos;
    slider_touch_ms = timing_get_ms();
  } else if (pos < 0) {
    // Touch bar released
    is_touched = false;
  }
}

bool input_take_turn(turn_t *turn, uint32_t *when_ms)
{
  int32_t pos;
  uint32_t when;

  /* A két változót egyszerre kell kiolvasni és törölni, különben közben
     a megszakítás beírhatna egy új érintést, ami így elveszne. */
  CORE_DECLARE_IRQ_STATE;
  CORE_ENTER_ATOMIC();
  pos = slider_position;
  when = slider_touch_ms;
  slider_position = -1;
  CORE_EXIT_ATOMIC();

  if (pos < 0) {
    return false;
  }
  if (pos < SLIDER_LEFT_LIMIT) {
    *turn = TURN_LEFT;
  } else if (pos > SLIDER_RIGHT_LIMIT) {
    *turn = TURN_RIGHT;
  } else {
    return false; /* a csúszka közepe nem fordít */
  }
  *when_ms = when;
  return true;
}

void input_clear_turn(void)
{
  slider_position = -1;
}

/**
 * @brief Lenyomás érzékelése egy gombon (felfutó él a „lenyomva” állapotra).
 * @param port     A gomb portja.
 * @param pin      A gomb lába.
 * @param was_down Az előző minta; a függvény frissíti.
 * @return true, ha most nyomták le.
 */
static bool button_pressed(GPIO_Port_TypeDef port, unsigned int pin, bool *was_down)
{
  bool down = (GPIO_PinInGet(port, pin) == 0);
  bool pressed = down && !*was_down;
  *was_down = down;
  return pressed;
}

uint32_t input_poll_buttons(uint32_t now_ms)
{
  uint32_t events = 0;

  if (now_ms - last_sample_ms < BUTTON_SAMPLE_MS) {
    return 0;
  }
  last_sample_ms = now_ms;

  if (button_pressed(BUTTON0_PORT, BUTTON0_PIN, &button0_was_down)) {
    events |= INPUT_BUTTON0_PRESSED;
  }
  if (button_pressed(BUTTON1_PORT, BUTTON1_PIN, &button1_was_down)) {
    events |= INPUT_BUTTON1_PRESSED;
  }
  return events;
}
