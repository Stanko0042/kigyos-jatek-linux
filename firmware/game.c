/**
 * @file game.c
 * @brief A kígyós játék logikája: pálya, kígyó, étel, állapotgép.
 *
 * A kígyó testét egy körpuffer tárolja: a farok a puffer eleje (tail), a fej
 * a vége (head). Lépéskor a fej elé új pont kerül, és – ha nem evett – a
 * farok utolsó pontja kikerül.
 */

#include "game.h"

#include <stddef.h>
#include <stdlib.h>

#include "input.h"
#include "random.h"
#include "timing.h"

circ_bbuf_t snakeBody;
segment_t foodSegment;
int snakeLength = 1;

/* A játék belső állapota; csak ez a modul írja. */
static game_state_t state = GAME_READY;
static int score = 0;
static int speedLevel = GAME_SPEED_DEFAULT;
static int startLength = GAME_LENGTH_DEFAULT;
static direction_t direction = DIR_RIGHT;
static uint32_t lastStepMs = 0;

/* A legutóbbi DIR parancs (abszolút irány), amíg a következő lépés fel nem használja. */
static bool hasRequestedDirection = false;
static direction_t requestedDirection = DIR_RIGHT;
static uint32_t requestedDirectionMs = 0;

/* ---------- Körpuffer ---------- */

// Initialize circular buffer
static void circ_bbuf_init(circ_bbuf_t *buf)
{
  buf->head = -1;
  buf->tail = 0;
  buf->length = 0;
}

// Circular buffer push
static void circ_bbuf_push(circ_bbuf_t *buf, coordinate_t item)
{
  buf->head = (buf->head + 1) % BUFFER_CAPACITY;
  buf->node[buf->head] = item;
  buf->length++;
}

// Pop tail element of circular buffer
static coordinate_t circ_bbuf_pop_tail(circ_bbuf_t *buf)
{
  coordinate_t item = buf->node[buf->tail];
  buf->tail = (buf->tail + 1) % BUFFER_CAPACITY;
  buf->length--;
  return item;
}

// Peek head of circular buffer
static coordinate_t circ_bbuf_peek_head(const circ_bbuf_t *buf)
{
  return buf->node[buf->head];
}

// Get an element of a circular buffer
coordinate_t circ_bbuf_get(const circ_bbuf_t *buf, int index)
{
  return buf->node[(buf->tail + index) % BUFFER_CAPACITY];
}

/* ---------- Irányok ---------- */

/**
 * @brief Elforgatja az irányt balra (+90°).
 * @param dir Az eredeti irány.
 * @return Az új irány.
 */
static direction_t rotate_left(direction_t dir)
{
  switch (dir) {
    case DIR_UP:    return DIR_LEFT;
    case DIR_DOWN:  return DIR_RIGHT;
    case DIR_LEFT:  return DIR_DOWN;
    case DIR_RIGHT: return DIR_UP;
  }
  return dir;
}

/**
 * @brief Elforgatja az irányt jobbra (−90°).
 * @param dir Az eredeti irány.
 * @return Az új irány.
 */
static direction_t rotate_right(direction_t dir)
{
  switch (dir) {
    case DIR_UP:    return DIR_RIGHT;
    case DIR_DOWN:  return DIR_LEFT;
    case DIR_LEFT:  return DIR_UP;
    case DIR_RIGHT: return DIR_DOWN;
  }
  return dir;
}

/**
 * @brief Az irány ellentettje (visszafordulás).
 * @param dir Az irány.
 * @return Az ellentett irány.
 */
static direction_t opposite(direction_t dir)
{
  switch (dir) {
    case DIR_UP:    return DIR_DOWN;
    case DIR_DOWN:  return DIR_UP;
    case DIR_LEFT:  return DIR_RIGHT;
    case DIR_RIGHT: return DIR_LEFT;
  }
  return dir;
}

/**
 * @brief Eldönti a következő lépés irányát a DIR parancs és a csúszka alapján.
 *
 * Ha egy lépésen belül mindkettő jött, a később érkezett számít
 * (docs/protokoll.md, 7. pont). Az időket előjeles különbséggel vetjük
 * össze, hogy a számláló körbefordulása se zavarjon.
 */
static void apply_direction_change(void)
{
  turn_t turn;
  uint32_t turnMs;
  bool hasTurn = input_take_turn(&turn, &turnMs);

  if (hasRequestedDirection &&
      (!hasTurn || (int32_t)(requestedDirectionMs - turnMs) >= 0)) {
    direction = requestedDirection;
  } else if (hasTurn) {
    if (turn == TURN_LEFT) {
      direction = rotate_left(direction);
    } else if (turn == TURN_RIGHT) {
      direction = rotate_right(direction);
    }
  }
  hasRequestedDirection = false;
}

// Determine next coordinate from direction (a pálya szélén átjár a túloldalra)
static coordinate_t nextCoordinate(coordinate_t current)
{
  coordinate_t next = current;
  switch (direction) {
    case DIR_UP:
      next.row = (current.row == 0) ? NUMBER_OF_BOARD_ROWS - 1 : current.row - 1;
      break;
    case DIR_DOWN:
      next.row = (current.row == NUMBER_OF_BOARD_ROWS - 1) ? 0 : current.row + 1;
      break;
    case DIR_LEFT:
      next.col = (current.col == 0) ? NUMBER_OF_BOARD_COLS - 1 : current.col - 1;
      break;
    case DIR_RIGHT:
      next.col = (current.col == NUMBER_OF_BOARD_COLS - 1) ? 0 : current.col + 1;
      break;
  }
  return next;
}

/* ---------- Geometria ---------- */

// Check if two nodes are the same
bool coordEquals(const coordinate_t *c1, const coordinate_t *c2)
{
  return (c1->row == c2->row && c1->col == c2->col);
}

// Check if two segments are the same
bool segmentEquals(const segment_t *s1, const segment_t *s2)
{
  return (coordEquals(&(s1->coord1), &(s2->coord1)) && coordEquals(&(s1->coord2), &(s2->coord2))) ||
         (coordEquals(&(s1->coord1), &(s2->coord2)) && coordEquals(&(s1->coord2), &(s2->coord1)));
}

// Check if a pair of nodes correspond to a physical segment
bool isPhisicalSegment(const segment_t *seg)
{
  int dRow = abs(seg->coord1.row - seg->coord2.row);
  int dCol = abs(seg->coord1.col - seg->coord2.col);
  return ((dRow == 0 && dCol == 1) || (dRow == 1 && dCol == 0));
}

// Check is node is part of the snake's body
bool is_node_in_snake(const coordinate_t *node)
{
  for (int i = 0; i < snakeBody.length; i++) {
    coordinate_t nodeOfSnake = circ_bbuf_get(&snakeBody, i);
    if (coordEquals(node, &nodeOfSnake)) {
      return true;
    }
  }
  return false;
}

/* ---------- A játék menete ---------- */

/**
 * @brief Lépésidő a sebességből: 800 − (sebesség − 1) · 650 / 9 ms
 *        (1 = 800 ms … 10 = 150 ms; docs/protokoll.md, 8. pont).
 * @return A lépésidő ezredmásodpercben.
 */
static uint32_t step_time_ms(void)
{
  return (uint32_t)(800 - (speedLevel - 1) * 650 / 9);
}

/**
 * @brief Új játék: a kígyó a középső sorban, a bal szélről indul jobbra,
 *        startLength szakasz hosszan; az állapot READY.
 */
static void new_game(void)
{
  circ_bbuf_init(&snakeBody);

  /* A farok a (sor 1, oszlop 0) pontban, a fej a (sor 1, oszlop startLength) pontban. */
  for (int col = 0; col <= startLength; col++) {
    coordinate_t node = { 1, col };
    circ_bbuf_push(&snakeBody, node);
  }

  snakeLength = startLength;
  score = 0;
  direction = DIR_RIGHT;
  hasRequestedDirection = false;
  input_clear_turn();
  state = GAME_READY;

  new_food(&foodSegment);
}

/**
 * @brief Egy lépés: irányváltás, mozgás, evés, ütközésvizsgálat.
 */
static void game_step(void)
{
  apply_direction_change();

  // Get current and next position of the snake head
  coordinate_t currentHead = circ_bbuf_peek_head(&snakeBody);
  coordinate_t nextHead = nextCoordinate(currentHead);

  // The snake head's new segment position
  segment_t newSegment;
  newSegment.coord1 = currentHead;
  newSegment.coord2 = nextHead;

  // If the snake ate food, increase length and score
  bool ateFood = false;
  if (isPhisicalSegment(&newSegment) && segmentEquals(&newSegment, &foodSegment)) {
    ateFood = true;
    snakeLength++;
    score++;
  }

  // Move the snake's tail forward (így a fej beléphet a farok régi helyére)
  if (!ateFood) {
    circ_bbuf_pop_tail(&snakeBody);
  }

  // Game over if snake bites into itself
  if (is_node_in_snake(&nextHead)) {
    state = GAME_OVER;
  }

  // Move the snake's head forward
  circ_bbuf_push(&snakeBody, nextHead);

  // Place new food if snake ate it, game over if snake is too long or the board is full
  if (ateFood) {
    if (snakeLength >= MAX_SNAKE_LENGTH || !new_food(&foodSegment)) {
      state = GAME_OVER;
    }
  }
}

/* ---------- Nyilvános függvények ---------- */

void game_init(void)
{
  speedLevel = GAME_SPEED_DEFAULT;
  startLength = GAME_LENGTH_DEFAULT;
  new_game();
}

bool game_tick(uint32_t now_ms)
{
  if (state != GAME_RUNNING) {
    return false;
  }
  if (now_ms - lastStepMs < step_time_ms()) {
    return false;
  }
  lastStepMs = now_ms;
  game_step();
  return true;
}

void game_start(void)
{
  if (state == GAME_OVER) {
    new_game();
  }
  if (state == GAME_READY || state == GAME_PAUSED) {
    state = GAME_RUNNING;
    /* Az első lépés egy teljes lépésidő múlva jön, nem azonnal. */
    lastStepMs = timing_get_ms();
  }
}

void game_pause(void)
{
  if (state == GAME_RUNNING) {
    state = GAME_PAUSED;
  } else if (state == GAME_PAUSED) {
    state = GAME_RUNNING;
    lastStepMs = timing_get_ms();
  }
}

void game_restart(void)
{
  new_game();
}

void game_button0(void)
{
  if (state == GAME_RUNNING) {
    state = GAME_PAUSED;
  } else {
    game_start();
  }
}

void game_set_direction(direction_t dir, uint32_t now_ms)
{
  if (state != GAME_RUNNING || dir == opposite(direction)) {
    return;
  }
  requestedDirection = dir;
  requestedDirectionMs = now_ms;
  hasRequestedDirection = true;
}

bool game_set_speed(int speed)
{
  if (speed < GAME_SPEED_MIN || speed > GAME_SPEED_MAX) {
    return false;
  }
  speedLevel = speed;
  return true;
}

bool game_set_start_length(int length)
{
  if (length < GAME_LENGTH_MIN || length > GAME_LENGTH_MAX) {
    return false;
  }
  startLength = length;
  /* Futó játékot nem rontunk el; READY állapotban viszont azonnal látszódjon. */
  if (state == GAME_READY) {
    new_game();
  }
  return true;
}

game_state_t game_get_state(void)
{
  return state;
}

int game_get_score(void)
{
  return score;
}
