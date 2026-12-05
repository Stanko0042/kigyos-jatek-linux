/**
 * @file game_state.h
 * @brief A GameState struktúra: pályaméret, kígyó, étel, pontszám, játékállapot.
 *
 * A GameState a kártyától kapott legutóbbi állapot másolata. A Linux program
 * nem számolja a játékot, csak ezt rajzolja ki; a protocol.c tölti fel.
 *
 * A pálya a kártya szegmens-LCD-jéhez igazodik (lásd docs/protokoll.md):
 * pontokból áll (a kártyán 8×3), és a kígyó a pontok közötti SZAKASZOKON
 * halad. Ezért a kígyót pontok sorozatával írjuk le, az ételt pedig egy
 * szakasszal (két ponttal).
 */

#ifndef GAME_STATE_H
#define GAME_STATE_H

#include <stdbool.h>
#include <stddef.h>

/** A legnagyobb elfogadott pályaméret (pontokban). Ennél nagyobb MAP üzenetet hibásnak tekintünk. */
#define GAME_MAP_MAX_WIDTH  32
#define GAME_MAP_MAX_HEIGHT 16

/** A kígyó legfeljebb a pálya összes pontján áthaladhat. */
#define GAME_MAX_POINTS (GAME_MAP_MAX_WIDTH * GAME_MAP_MAX_HEIGHT)

/** Egy pont a pályán; (0,0) a bal felső pont, x jobbra, y lefelé nő. */
typedef struct {
    int x;
    int y;
} Point;

/** Egy szakasz két szomszédos pont között. */
typedef struct {
    Point a;
    Point b;
} Segment;

/** A játék állapota a kártya szerint (STATE üzenet). */
typedef enum {
    BOARD_UNKNOWN, /**< még nem jött STATE üzenet */
    BOARD_READY,   /**< indításra vár */
    BOARD_RUNNING, /**< fut */
    BOARD_PAUSED,  /**< szünetel */
    BOARD_OVER     /**< vége a játéknak */
} BoardState;

/** A kártyától kapott teljes játékállapot. */
typedef struct {
    int width;                     /**< a pálya pontjainak száma vízszintesen; 0, ha még nem ismert */
    int height;                    /**< a pálya pontjainak száma függőlegesen; 0, ha még nem ismert */
    Point snake[GAME_MAX_POINTS];  /**< a kígyó pontjai, snake[0] a fej */
    size_t point_count;            /**< a pontok száma; 0, ha még nem ismert */
    Segment food;                  /**< az étel szakasza (ha has_food igaz) */
    bool has_food;                 /**< jött-e már FOOD üzenet */
    int score;                     /**< pontszám: a megevett ételek száma */
    BoardState state;              /**< játékállapot */
} GameState;

/**
 * A Linux oldalon számolt statisztika (ezt a kártya nem küldi).
 * A rekord az eredménytáblából indul.
 */
typedef struct {
    long long play_time_ms; /**< az aktuális játékban futással töltött idő */
    int best_score;         /**< az eddigi legjobb pontszám */
} GameStats;

/**
 * @brief Alaphelyzetbe állítja a GameState-et („még semmit nem tudunk”).
 *
 * Azért inline függvény a headerben, mert ennyiért nem érdemes külön
 * game_state.c modult nyitni.
 *
 * @param gs A kitöltendő állapot.
 */
static inline void game_state_init(GameState *gs)
{
    gs->width = 0;
    gs->height = 0;
    gs->point_count = 0;
    gs->has_food = false;
    gs->score = 0;
    gs->state = BOARD_UNKNOWN;
}

/**
 * @brief A kígyó hossza szakaszokban (a pontok száma mínusz egy).
 * @param gs A játékállapot.
 * @return A szakaszok száma; 0, ha még nincs kígyó.
 */
static inline int game_state_snake_length(const GameState *gs)
{
    return (gs->point_count > 0) ? (int)gs->point_count - 1 : 0;
}

#endif /* GAME_STATE_H */
