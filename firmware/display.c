/**
 * @file display.c
 * @brief A játék megjelenítése a szegmens-LCD-n.
 */

#include <stdbool.h>
#include <stdlib.h>
#include "display.h"
#include "segmentlcd.h"
#include "segmentlcd_individual.h"
#include "game.h"
#include "timing.h"

/** A játék végi villogás fél periódusa (ms). */
#define BLINK_HALF_PERIOD_MS 500U

// Array of characters to be printed
static SegmentLCD_LowerCharSegments_TypeDef printChars[MAX_LCD_CHARS] = {0};

static const uint16_t verticalSegVals[] = {
    1 << 5,   // f
    1 << 4    // e
};

static const uint16_t verticalSegValsLast[] = {
    1 << 1,   // b
    1 << 2    // c
};

static const uint16_t horizontalSegVals[] = {
    1,                        // a
    (1 << 6) | (1 << 10),     // g+m
    1 << 3                    // d
};

// Sets a vertical segment in printChars
static void set_vertical_segment(uint8_t segmentIdx, uint8_t charIdx) {
  // If on the right edge
  if (charIdx == NUMBER_OF_BOARD_COLS - 1) {
      printChars[charIdx - 1].raw |= verticalSegValsLast[segmentIdx];
  // Otherwise if valid segment
  } else if (charIdx < NUMBER_OF_BOARD_COLS - 1) {
      printChars[charIdx].raw |= verticalSegVals[segmentIdx];
  }
}

// Sets a horizontal segment in printChars
static void set_horizontal_segment(uint8_t segmentIdx, uint8_t charIdx) {
  // Set if valid segment
  if (charIdx < NUMBER_OF_BOARD_COLS - 1) {
      printChars[charIdx].raw |= horizontalSegVals[segmentIdx];
  }
}

// Check if a pair of nodes are neighbors
static bool check_pair_validity(const coordinate_t *start, const coordinate_t *end) {
  // Distance on both axes
  uint32_t diffx = abs((int)start->col - (int)end->col);
  uint32_t diffy = abs((int)start->row - (int)end->row);

  // True if one of them is 0 and the other is 1
  return ((diffx == 1 && diffy == 0) || (diffx == 0 && diffy == 1));
}

// Set the segment between two nodes
static void set_segment(const coordinate_t *start, const coordinate_t *end) {
  uint32_t segmentIdx;
  uint32_t charIdx;

  // Set charIdx to the smaller column index
  charIdx = start->col;
  if (end->col < start->col) {
      charIdx = end->col;
  }

  // Set segmentIdx to the smaller row index
  segmentIdx = start->row;
  if (end->row < start->row) {
      segmentIdx = end->row;
  }

  // Set either a vertical or a horizontal segment
  if (start->col == end->col) {
      set_vertical_segment(segmentIdx, charIdx);
  } else if (start->row == end->row) {
      set_horizontal_segment(segmentIdx, charIdx);
  }
}

// Clear the current frame
static void clear_frame() {
  for (int i = 0; i < MAX_LCD_CHARS; i++) {
      printChars[i].raw = 0;
  }
}

// Display a frame on the LCD screen
void display_frame(void) {
  clear_frame();

  // Set the segments of the snake body
  for (int i = 0; i < (snakeBody.length - 1); i++) {
      coordinate_t start = circ_bbuf_get(&snakeBody, i);
      coordinate_t end = circ_bbuf_get(&snakeBody, i+1);

      if (check_pair_validity(&start, &end)) {
          set_segment(&start, &end);
      }
  }

  // Set the segment of the food
  set_segment(&(foodSegment.coord1), &(foodSegment.coord2));

  // Display frame and score (a megevett ételek száma, mint a protokollban)
  LCD_FreezeEnable(true);
  SegmentLCD_LowerSegments(printChars);
  SegmentLCD_Number(game_get_score());
  LCD_FreezeEnable(false);
}

/**
 * @brief Be- vagy kikapcsolja a tizedespontokat.
 * @param on true = bekapcsolva.
 */
static void set_decimal_points(bool on)
{
  LCD_FreezeEnable(true);
  SegmentLCD_Symbol(LCD_SYMBOL_DP2, on);
  SegmentLCD_Symbol(LCD_SYMBOL_DP3, on);
  SegmentLCD_Symbol(LCD_SYMBOL_DP4, on);
  SegmentLCD_Symbol(LCD_SYMBOL_DP5, on);
  SegmentLCD_Symbol(LCD_SYMBOL_DP6, on);
  LCD_FreezeEnable(false);
}

void display_tick(uint32_t now_ms)
{
  static bool dpState = false;
  static uint32_t lastToggleMs = 0;

  if (game_get_state() != GAME_OVER) {
    /* Új játéknál a villogás maradványát is eltüntetjük. */
    if (dpState) {
      dpState = false;
      set_decimal_points(false);
    }
    return;
  }
  /* A korábbi game_over_blink() végtelen ciklus volt; most minden hívás
     csak megnézi, ideje-e váltani, így közben a kártya fogad parancsot. */
  if (now_ms - lastToggleMs >= BLINK_HALF_PERIOD_MS) {
    lastToggleMs = now_ms;
    dpState = !dpState;
    set_decimal_points(dpState);
  }
}
