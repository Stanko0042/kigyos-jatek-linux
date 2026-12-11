/**
 * @file protocol.c
 * @brief A Linux programmal közös szöveges protokoll (lásd docs/protokoll.md).
 */

#include "protocol.h"

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "uart.h"

/** Egy parancs legfeljebb ennyi szóból áll (pl. "CFG SPEED 5" = 3). */
#define MAX_WORDS 4

/**
 * @brief Szavakra bontja a sort (a szóközök mentén). A sort helyben módosítja.
 * @param text  A sor másolata (a szóközök helyére '\0' kerül).
 * @param words Ide kerülnek a szavak kezdőcímei.
 * @return A szavak száma, vagy -1, ha több van MAX_WORDS-nél.
 */
static int split_words(char *text, char *words[MAX_WORDS])
{
  int count = 0;
  char *p = text;

  while (*p != '\0') {
    while (*p == ' ') {
      *p++ = '\0';
    }
    if (*p == '\0') {
      break;
    }
    if (count == MAX_WORDS) {
      return -1;
    }
    words[count++] = p;
    while (*p != ' ' && *p != '\0') {
      p++;
    }
  }
  return count;
}

/**
 * @brief Szigorú számolvasás: csak számjegyeket fogad el (előjelet, szóközt nem).
 * @param text  A szöveg.
 * @param value Ide kerül a szám.
 * @return true, ha a szöveg egy (legfeljebb 4 jegyű) nemnegatív egész.
 */
static bool parse_number(const char *text, int *value)
{
  int result = 0;
  size_t length = strlen(text);

  /* 4 jegy bőven elég (a tartomány 1..10), és így nem lehet túlcsordulás. */
  if (length == 0 || length > 4) {
    return false;
  }
  for (size_t i = 0; i < length; i++) {
    if (text[i] < '0' || text[i] > '9') {
      return false;
    }
    result = result * 10 + (text[i] - '0');
  }
  *value = result;
  return true;
}

/**
 * @brief A DIR parancs betűjét irányra fordítja.
 * @param text A betű ("L", "R", "U" vagy "D").
 * @param dir  Ide kerül az irány.
 * @return true, ha érvényes betű volt.
 */
static bool parse_direction(const char *text, direction_t *dir)
{
  if (strlen(text) != 1) {
    return false;
  }
  switch (text[0]) {
    case 'L': *dir = DIR_LEFT;  return true;
    case 'R': *dir = DIR_RIGHT; return true;
    case 'U': *dir = DIR_UP;    return true;
    case 'D': *dir = DIR_DOWN;  return true;
    default:  return false;
  }
}

bool protocol_handle_line(const char *line, uint32_t now_ms)
{
  char copy[UART_LINE_MAX];
  char *words[MAX_WORDS];
  int value;
  direction_t dir;

  if (strlen(line) >= sizeof copy) {
    return false;
  }
  strcpy(copy, line);

  int count = split_words(copy, words);
  if (count <= 0) {
    return false;
  }

  if (count == 1 && strcmp(words[0], "START") == 0) {
    game_start();
    return true;
  }
  if (count == 1 && strcmp(words[0], "PAUSE") == 0) {
    game_pause();
    return true;
  }
  if (count == 1 && strcmp(words[0], "RESTART") == 0) {
    game_restart();
    return true;
  }
  if (count == 2 && strcmp(words[0], "DIR") == 0 && parse_direction(words[1], &dir)) {
    game_set_direction(dir, now_ms);
    return true;
  }
  if (count == 3 && strcmp(words[0], "CFG") == 0 && parse_number(words[2], &value)) {
    if (strcmp(words[1], "SPEED") == 0) {
      return game_set_speed(value);
    }
    if (strcmp(words[1], "LENGTH") == 0) {
      return game_set_start_length(value);
    }
  }
  return false; /* ismeretlen vagy hibás parancs: eldobjuk */
}

/**
 * @brief A játékállapot neve a STATE üzenethez.
 * @param state Az állapot.
 * @return Statikus sztring.
 */
static const char *state_name(game_state_t state)
{
  switch (state) {
    case GAME_READY:   return "READY";
    case GAME_RUNNING: return "RUNNING";
    case GAME_PAUSED:  return "PAUSED";
    case GAME_OVER:    return "OVER";
  }
  return "READY";
}

/**
 * @brief Összeállítja a SNAKE sort: a kígyó pontjai, a fej elöl.
 *
 * A körpufferben a farok van elöl, ezért visszafelé járjuk be.
 *
 * @param buf  Ide kerül a sor.
 * @param size A buf mérete.
 */
static void format_snake(char *buf, size_t size)
{
  size_t used = (size_t)snprintf(buf, size, "SNAKE");

  for (int i = snakeBody.length - 1; i >= 0 && used < size; i--) {
    coordinate_t node = circ_bbuf_get(&snakeBody, i);
    used += (size_t)snprintf(buf + used, size - used, " %d,%d", node.col, node.row);
  }
}

void protocol_send_frame(void)
{
  char line[UART_LINE_MAX];

  /* A leghosszabb sor a SNAKE: legfeljebb 38 pont · 4 karakter + 5 = 157 < 256. */
  snprintf(line, sizeof line, "MAP %d %d", NUMBER_OF_BOARD_COLS, NUMBER_OF_BOARD_ROWS);
  uart_send_line(line);

  format_snake(line, sizeof line);
  uart_send_line(line);

  snprintf(line, sizeof line, "FOOD %d,%d %d,%d",
           foodSegment.coord1.col, foodSegment.coord1.row,
           foodSegment.coord2.col, foodSegment.coord2.row);
  uart_send_line(line);

  snprintf(line, sizeof line, "SCORE %d", game_get_score());
  uart_send_line(line);

  snprintf(line, sizeof line, "STATE %s", state_name(game_get_state()));
  uart_send_line(line);
}
