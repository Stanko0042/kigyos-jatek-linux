/**
 * @file game.h
 * @brief A kígyós játék logikája: pálya, kígyó, étel, állapotgép.
 *
 * A pálya 3×8 pont; a kígyó a pontok közötti szakaszokon halad (ezek a
 * szegmens-LCD alsó sorának szegmensei). A pálya szélén a kígyó a
 * túloldalon jön vissza. A szabályokat és az állapotgépet a Linux
 * programmal közös docs/protokoll.md írja le.
 *
 * Állapotgép: READY → RUNNING ⇄ PAUSED → OVER → (új játék).
 * A játék nem blokkol: a főciklus minden körben meghívja a game_tick()-et,
 * és az lép, ha eltelt a lépésidő.
 */

#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>

#define NUMBER_OF_BOARD_ROWS 3
#define NUMBER_OF_BOARD_COLS 8
/** A fizikai szakaszok száma (3·7 vízszintes + 2·8 függőleges); ennél hosszabb kígyó nem lehet. */
#define MAX_SNAKE_LENGTH     37
#define BUFFER_CAPACITY      (MAX_SNAKE_LENGTH + 2)

/** Beállítások tartománya és alapértéke (docs/protokoll.md, 8. pont). */
#define GAME_SPEED_MIN        1
#define GAME_SPEED_MAX        10
#define GAME_SPEED_DEFAULT    5
#define GAME_LENGTH_MIN       1
#define GAME_LENGTH_MAX       5
#define GAME_LENGTH_DEFAULT   1

typedef enum {
  TURN_STRAIGHT,
  TURN_LEFT,
  TURN_RIGHT
} turn_t;

typedef enum {
  DIR_UP,
  DIR_DOWN,
  DIR_LEFT,
  DIR_RIGHT
} direction_t;

/** A játék állapota (a protokoll STATE üzenete). */
typedef enum {
  GAME_READY,   /**< indításra vár */
  GAME_RUNNING, /**< fut */
  GAME_PAUSED,  /**< szünetel */
  GAME_OVER     /**< vége */
} game_state_t;

typedef struct {
  int row;
  int col;
} coordinate_t;

typedef struct {
  coordinate_t coord1;
  coordinate_t coord2;
} segment_t;

typedef struct circ_bbuf_t {
  coordinate_t node[BUFFER_CAPACITY];
  int head;
  int tail;
  int length;
} circ_bbuf_t;

/* A kirajzolás (display.c) és az ételkeresés (random.c) közvetlenül olvassa. */
extern int snakeLength;
extern circ_bbuf_t snakeBody;
extern segment_t foodSegment;

/* ---------- Életciklus és vezérlés ---------- */

/**
 * @brief Bekapcsoláskori inicializálás: alapbeállítások, új játék READY állapotban.
 */
void game_init(void);

/**
 * @brief A főciklusból minden körben hívandó: ha fut a játék és eltelt a
 *        lépésidő, lép egyet.
 * @param now_ms A jelenlegi idő (timing_get_ms()).
 * @return true, ha lépett (vagyis változott a kép, keretet kell küldeni).
 */
bool game_tick(uint32_t now_ms);

/** @brief START: READY/PAUSED → RUNNING; OVER → új játék, RUNNING. */
void game_start(void);

/** @brief PAUSE: RUNNING ⇄ PAUSED. */
void game_pause(void);

/** @brief RESTART (és BTN1): új játék, READY állapotban. */
void game_restart(void);

/** @brief BTN0: indítás / szünet / folytatás. */
void game_button0(void);

/**
 * @brief Abszolút irányváltás (DIR parancs). Csak futó játékban hat; a
 *        visszafordulást (a jelenlegi irány ellentettjét) figyelmen kívül hagyja.
 * @param dir    Az új irány.
 * @param now_ms Mikor érkezett (a csúszkával összevetve a később érkezett nyer).
 */
void game_set_direction(direction_t dir, uint32_t now_ms);

/**
 * @brief CFG SPEED: a sebesség beállítása; azonnal érvényes.
 * @param speed GAME_SPEED_MIN..GAME_SPEED_MAX.
 * @return false, ha az érték a tartományon kívül esik (ekkor nem változik semmi).
 */
bool game_set_speed(int speed);

/**
 * @brief CFG LENGTH: a kezdőhossz beállítása; a következő új játéktól érvényes,
 *        READY állapotban azonnal (a kígyó újraindul az új hosszal).
 * @param length GAME_LENGTH_MIN..GAME_LENGTH_MAX.
 * @return false, ha az érték a tartományon kívül esik.
 */
bool game_set_start_length(int length);

/* ---------- Lekérdezések ---------- */

/** @return A játék állapota. */
game_state_t game_get_state(void);

/** @return A pontszám: a megevett ételek száma. */
int game_get_score(void);

/* ---------- Segédfüggvények (display.c, random.c, protocol.c használja) ---------- */

coordinate_t circ_bbuf_get(const circ_bbuf_t *buf, int index);
bool is_node_in_snake(const coordinate_t *node);
bool coordEquals(const coordinate_t *c1, const coordinate_t *c2);
bool segmentEquals(const segment_t *s1, const segment_t *s2);
bool isPhisicalSegment(const segment_t *seg);

#endif /* GAME_H */
