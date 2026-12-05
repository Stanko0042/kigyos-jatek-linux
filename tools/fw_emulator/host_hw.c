/**
 * @file host_hw.c
 * @brief A kártya hardverének PC-s pótlása a firmware-emulátorhoz.
 *
 * A firmware valódi forrásai (app.c, game.c, protocol.c, ...) ezeket a
 * függvényeket hívják. A kártyán az SDK és a saját meghajtóink adják őket,
 * itt viszont:
 *  - az LCD a terminálra ír (csak ha változott valami);
 *  - a csúszka és a gombok szintjét a host_main.c állítja a billentyűk alapján;
 *  - az idő a CLOCK_MONOTONIC óra;
 *  - a soros port egy virtuális port (pty, socat-tal), az uart.h felületén.
 *
 * A pótolt függvények leírása az eredeti fejlécekben van (uart.h, timing.h,
 * illetve az SDK-ban); a host_touch_slider() leírása a host_hw.h-ban.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "caplesense.h"
#include "segmentlcd.h"
#include "segmentlcd_individual.h"
#include "timing.h"
#include "uart.h"

#include "host_hw.h"

/* A „hardver” állapota. A PB lábak szintje: 1 = felengedve (felhúzás), 0 = lenyomva. */
int host_button_level[16] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
int host_serial_fd = -1;

static int32_t slider_pos = -1;
static void (*slider_cb)(void);
static int lcd_number = -1;
static int lcd_dp = 0;

/* ---- LCD: csak a változásokat írjuk ki, különben elárasztaná a terminált ---- */

void SegmentLCD_Init(bool useBoost) { (void)useBoost; }
void LCD_FreezeEnable(bool enable) { (void)enable; }

void SegmentLCD_Number(int value)
{
  if (value != lcd_number) {
    printf("[LCD] szam: %d\r\n", value);
    fflush(stdout);
    lcd_number = value;
  }
}

void SegmentLCD_Symbol(lcdSymbol s, int on)
{
  /* A firmware a DP2-vel jelzi a játék végét (villogás). */
  if (s == LCD_SYMBOL_DP2 && on != lcd_dp) {
    printf("[LCD] tizedespontok: %s\r\n", on ? "BE" : "KI");
    fflush(stdout);
    lcd_dp = on;
  }
}

void SegmentLCD_LowerSegments(SegmentLCD_LowerCharSegments_TypeDef c[SEGMENT_LCD_NUM_OF_LOWER_CHARS])
{
  (void)c; /* a pályát a Linux program úgyis kirajzolja */
}

/* ---- Érintőcsúszka ---- */

void CAPLESENSE_Init(bool sleep) { (void)sleep; }

void CAPLESENSE_setupCallbacks(void (*scan)(void), void (*button)(void))
{
  slider_cb = scan;
  (void)button;
}

int32_t CAPLESENSE_getSliderPosition(void)
{
  return slider_pos;
}

void host_touch_slider(int32_t pos)
{
  /* Egy érintés = lenyomás + elengedés, ahogy a valódi csúszkán is. */
  slider_pos = pos;
  slider_cb();
  slider_pos = -1;
  slider_cb();
}

/* ---- Idő (timing.h) ---- */

uint32_t timing_get_ms(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

void SysTick_Handler(void) {}

void Delay(uint32_t ms)
{
  usleep(ms * 1000);
}

/* ---- Soros port (uart.h) a virtuális porton ---- */

static char rx_buf[UART_LINE_MAX];
static size_t rx_len = 0;
static bool rx_discarding = false;

void uart_init(void) {}

bool uart_read_line(char *line, size_t size)
{
  char c;

  /* Ugyanaz a viselkedés, mint a kártyán: a \r-t levágjuk, a túl hosszú sort eldobjuk. */
  while (read(host_serial_fd, &c, 1) == 1) {
    if (c == '\n') {
      size_t n = rx_len;
      bool ok = !rx_discarding;
      rx_len = 0;
      rx_discarding = false;
      if (n > 0 && rx_buf[n - 1] == '\r') {
        n--;
      }
      if (ok && n < size) {
        memcpy(line, rx_buf, n);
        line[n] = '\0';
        return true;
      }
      continue;
    }
    if (rx_len < sizeof rx_buf - 1) {
      rx_buf[rx_len++] = c;
    } else {
      rx_discarding = true;
    }
  }
  return false;
}

bool uart_send_line(const char *line)
{
  char buf[UART_LINE_MAX + 1];
  int n = snprintf(buf, sizeof buf, "%s\n", line);

  if (n < 0 || (size_t)n >= sizeof buf) {
    return false;
  }
  return write(host_serial_fd, buf, (size_t)n) == n;
}
