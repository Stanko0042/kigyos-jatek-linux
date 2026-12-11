/**
 * @file uart.c
 * @brief Soros kommunikáció a kártya virtuális COM portján (UART0, 115200 baud, 8N1).
 *
 * Körpufferek: egy-egy írója és olvasója van (megszakítás ↔ főciklus).
 * A fej- és farokindexet mindig csak az egyik oldal írja, és egy 32 bites
 * írás a Cortex-M3-on nem szakadhat félbe, ezért nincs szükség zárolásra.
 */

#include "uart.h"

#include <stdbool.h>
#include <string.h>

#include "em_device.h"
#include "em_cmu.h"
#include "em_gpio.h"
#include "em_usart.h"

/** Az STK3700-on a virtuális COM port az UART0 1. lábkiosztásán van: TX = PE0, RX = PE1. */
#define UART_TX_PORT   gpioPortE
#define UART_TX_PIN    0
#define UART_RX_PORT   gpioPortE
#define UART_RX_PIN    1
#define UART_VCOM_PORT gpioPortF
#define UART_VCOM_PIN  7

#define UART_BAUDRATE 115200U

/** A pufferek mérete (2 hatványa, hogy a körbefordulás egy maszkolás legyen). */
#define RX_BUFFER_SIZE 256U
#define TX_BUFFER_SIZE 1024U

/** Egy körpuffer: a megszakítás és a főciklus között adja át a bájtokat. */
typedef struct {
  volatile uint8_t *data;
  uint32_t size;
  volatile uint32_t head; /**< ide ír a termelő */
  volatile uint32_t tail; /**< innen olvas a fogyasztó */
} ring_buffer_t;

static uint8_t rx_storage[RX_BUFFER_SIZE];
static uint8_t tx_storage[TX_BUFFER_SIZE];
static ring_buffer_t rx_ring = { rx_storage, RX_BUFFER_SIZE, 0, 0 };
static ring_buffer_t tx_ring = { tx_storage, TX_BUFFER_SIZE, 0, 0 };

/** A félig összeállt beérkező sor (csak a főciklus használja). */
static char line_buffer[UART_LINE_MAX];
static size_t line_length = 0;
static bool line_discarding = false;

/* ---------- Körpuffer ---------- */

static uint32_t ring_count(const ring_buffer_t *rb)
{
  return (rb->head - rb->tail) & (rb->size - 1U);
}

static uint32_t ring_free(const ring_buffer_t *rb)
{
  return rb->size - 1U - ring_count(rb);
}

static void ring_put(ring_buffer_t *rb, uint8_t byte)
{
  rb->data[rb->head] = byte;
  rb->head = (rb->head + 1U) & (rb->size - 1U);
}

static uint8_t ring_get(ring_buffer_t *rb)
{
  uint8_t byte = rb->data[rb->tail];
  rb->tail = (rb->tail + 1U) & (rb->size - 1U);
  return byte;
}

/* ---------- Megszakítások ---------- */

void UART0_RX_IRQHandler(void)
{
  while (USART_StatusGet(UART0) & USART_STATUS_RXDATAV) {
    uint8_t byte = USART_RxDataGet(UART0);
    if (ring_free(&rx_ring) > 0U) {
      ring_put(&rx_ring, byte);
    }
  }
}

void UART0_TX_IRQHandler(void)
{
  while ((USART_StatusGet(UART0) & USART_STATUS_TXBL) && ring_count(&tx_ring) > 0U) {
    USART_Tx(UART0, ring_get(&tx_ring));
  }
  if (ring_count(&tx_ring) == 0U) {
    USART_IntDisable(UART0, USART_IF_TXBL);
  }
}

/* ---------- Nyilvános függvények ---------- */

void uart_init(void)
{
  CMU_ClockEnable(cmuClock_HFPER, true);
  CMU_ClockEnable(cmuClock_GPIO, true);
  CMU_ClockEnable(cmuClock_UART0, true);

  /* A kártya virtuális COM portjának (VCOM) engedélyezése (PF7 = 1). */
  GPIO_PinModeSet(UART_VCOM_PORT, UART_VCOM_PIN, gpioModePushPull, 1);

  /* TX: kimenet, alapból magas (nyugalmi szint); RX: bemenet. */
  GPIO_PinModeSet(UART_TX_PORT, UART_TX_PIN, gpioModePushPull, 1);
  GPIO_PinModeSet(UART_RX_PORT, UART_RX_PIN, gpioModeInput, 0);

  /* UART0 inicializálása emlib-bel (115200 baud, 8N1). */
  USART_InitAsync_TypeDef init = USART_INITASYNC_DEFAULT;
  init.baudrate = UART_BAUDRATE;
  USART_InitAsync(UART0, &init);

  /* Lábkiosztás: Location 1 (PE0 = TX, PE1 = RX). */
  UART0->ROUTE = UART_ROUTE_LOCATION_LOC1 | UART_ROUTE_TXPEN | UART_ROUTE_RXPEN;

  /* Megszakítások törlése és engedélyezése (a TXBL-t csak küldéskor kapcsoljuk be). */
  USART_IntClear(UART0, _USART_IF_MASK);
  USART_IntEnable(UART0, USART_IF_RXDATAV);

  NVIC_ClearPendingIRQ(UART0_RX_IRQn);
  NVIC_ClearPendingIRQ(UART0_TX_IRQn);
  NVIC_EnableIRQ(UART0_RX_IRQn);
  NVIC_EnableIRQ(UART0_TX_IRQn);
}

bool uart_read_line(char *line, size_t size)
{
  while (ring_count(&rx_ring) > 0U) {
    char c = (char)ring_get(&rx_ring);

    if (c == '\n') {
      bool complete = !line_discarding;
      size_t length = line_length;
      line_length = 0;
      line_discarding = false;

      if (length > 0 && line_buffer[length - 1] == '\r') {
        length--;
      }
      if (complete && length < size) {
        memcpy(line, line_buffer, length);
        line[length] = '\0';
        return true;
      }
      continue;
    }

    if (line_length < sizeof line_buffer - 1U) {
      line_buffer[line_length++] = c;
    } else {
      line_discarding = true;
    }
  }
  return false;
}

bool uart_send_line(const char *line)
{
  size_t length = strlen(line);

  if (length + 1U > ring_free(&tx_ring)) {
    return false;
  }
  for (size_t i = 0; i < length; i++) {
    ring_put(&tx_ring, (uint8_t)line[i]);
  }
  ring_put(&tx_ring, (uint8_t)'\n');

  USART_IntEnable(UART0, USART_IF_TXBL);
  return true;
}
