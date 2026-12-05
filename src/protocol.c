/**
 * @file protocol.c
 * @brief A kártya szöveges üzeneteinek feldolgozása GameState-té, illetve parancsok összeállítása.
 *
 * A pálya formátumát a docs/protokoll.md írja le: pontok, köztük szakaszok.
 *
 * A feldolgozás egy „kurzorral” halad végig a soron: minden read_... függvény
 * a sor aktuális pontjáról olvas, és sikeres olvasás után továbblépteti
 * a kurzort. Ha bármi nem stimmel, a függvény false-t ad, és a hívó eldobja
 * az egész üzenetet. A strtok()-ot azért kerüljük, mert módosítja a sort,
 * és globális állapotot használ.
 *
 * A nyilvános függvények leírása a protocol.h-ban van; itt a belső
 * (static) segédfüggvények vannak dokumentálva.
 */

#include "protocol.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** Az üzenet nevének (első szó) maximális hossza a lezáró nullával. */
#define WORD_MAX 16

/* ---------- Kis olvasó segédfüggvények ---------- */

/**
 * @brief Átlépi a szóközöket.
 * @param cursor A kurzor (továbblépteti).
 */
static void skip_spaces(const char **cursor)
{
    while (**cursor == ' ') {
        (*cursor)++;
    }
}

/**
 * @brief Beolvas egy szót (a következő szóközig vagy a sor végéig).
 * @param cursor A kurzor (továbblépteti).
 * @param word   Ide kerül a szó.
 * @param size   A word tömb mérete.
 * @return true, ha volt szó, és elfért.
 */
static bool read_word(const char **cursor, char *word, size_t size)
{
    skip_spaces(cursor);
    size_t length = strcspn(*cursor, " ");
    if (length == 0 || length >= size) {
        return false;
    }
    memcpy(word, *cursor, length);
    word[length] = '\0';
    *cursor += length;
    return true;
}

/**
 * @brief Beolvas egy nemnegatív egész számot a kurzor helyéről.
 *
 * Csak számjeggyel kezdődő számot fogadunk el, mert a strtol() magától
 * átlépné a szóközt és elfogadná az előjelet is (pl. „3, 4” vagy „-1”).
 *
 * @param cursor A kurzor (továbblépteti).
 * @param max    A legnagyobb elfogadott érték.
 * @param out    Ide kerül a szám.
 * @return true siker esetén.
 */
static bool read_number(const char **cursor, int max, int *out)
{
    if (!isdigit((unsigned char)**cursor)) {
        return false;
    }
    char *end;
    errno = 0;
    long value = strtol(*cursor, &end, 10);
    if (errno != 0 || value > max) {
        return false;
    }
    *out = (int)value;
    *cursor = end;
    return true;
}

/**
 * @brief Beolvas egy „x,y” alakú koordinátát.
 * @param cursor A kurzor (továbblépteti).
 * @param out    Ide kerül a pont.
 * @return true siker esetén.
 */
static bool read_point(const char **cursor, Point *out)
{
    skip_spaces(cursor);
    if (!read_number(cursor, GAME_MAP_MAX_WIDTH - 1, &out->x)) {
        return false;
    }
    if (**cursor != ',') {
        return false;
    }
    (*cursor)++;
    return read_number(cursor, GAME_MAP_MAX_HEIGHT - 1, &out->y);
}

/**
 * @brief Ellenőrzi, hogy a sorból már csak szóköz maradt.
 * @param cursor A kurzor.
 * @return true, ha a sor véget ért.
 */
static bool at_end(const char **cursor)
{
    skip_spaces(cursor);
    return **cursor == '\0';
}

/**
 * @brief Ismert-e már a pályaméret (jött-e MAP üzenet).
 * @param gs A játékállapot.
 * @return true, ha ismert.
 */
static bool map_known(const GameState *gs)
{
    return gs->width > 0 && gs->height > 0;
}

/**
 * @brief A pont a pályán belül van-e. Ha a pályaméret még ismeretlen, elfogadjuk.
 *
 * A kártya minden keretet MAP-pel kezd, de induláskor (vagy újracsatlakozáskor)
 * a keret közepébe is becsatlakozhatunk; ilyenkor nem dobjuk el feleslegesen
 * a sorokat – a következő MAP után úgyis minden ellenőrizhető.
 *
 * @param gs A játékállapot (a pályaméret miatt).
 * @param p  A vizsgált pont.
 * @return true, ha a pont elfogadható.
 */
static bool point_on_map(const GameState *gs, Point p)
{
    if (!map_known(gs)) {
        return true;
    }
    return p.x < gs->width && p.y < gs->height;
}

/**
 * @brief Két pont között fizikai szakasz van-e (közvetlen szomszédok).
 * @param a Az egyik pont.
 * @param b A másik pont.
 * @return true, ha pontosan egy lépés távolságra vannak vízszintesen vagy függőlegesen.
 */
static bool physically_adjacent(Point a, Point b)
{
    return abs(a.x - b.x) + abs(a.y - b.y) == 1;
}

/**
 * @brief Követheti-e egymást a két pont a kígyóban.
 *
 * A kártyán nincs fal: a pálya szélén a kígyó a túloldalon jön vissza,
 * ezért pl. a (7,1) és a (0,1) is egymás után jöhet („átjáró” lépés).
 *
 * @param gs A játékállapot (a pályaméret miatt).
 * @param a  Az egyik pont.
 * @param b  A másik pont.
 * @return true, ha szomszédosak vagy a pálya szélén átjárók.
 */
static bool snake_step_valid(const GameState *gs, Point a, Point b)
{
    if (physically_adjacent(a, b) || !map_known(gs)) {
        return true;
    }
    int dx = abs(a.x - b.x);
    int dy = abs(a.y - b.y);
    return (dy == 0 && dx == gs->width - 1 && gs->width > 2) ||
           (dx == 0 && dy == gs->height - 1 && gs->height > 2);
}

/* ---------- Az egyes üzenetek feldolgozása ----------
 *
 * Mindegyik parse_... függvény paraméterei és visszatérési értéke azonos:
 *   @param gs     a frissítendő állapot
 *   @param cursor a sor az üzenet neve utáni résztől
 *   @return true, ha az üzenet érvényes volt (és a gs frissült)
 */

/** @brief MAP <szél> <mag> (a pálya pontjainak száma) */
static bool parse_map(GameState *gs, const char *cursor)
{
    int width, height;

    skip_spaces(&cursor);
    if (!read_number(&cursor, GAME_MAP_MAX_WIDTH, &width)) {
        return false;
    }
    skip_spaces(&cursor);
    if (!read_number(&cursor, GAME_MAP_MAX_HEIGHT, &height)) {
        return false;
    }
    /* Legalább 2×2 pont kell, különben nem lenne vízszintes és függőleges szakasz. */
    if (!at_end(&cursor) || width < 2 || height < 2) {
        return false;
    }
    /* Új pályaméretnél a régi kígyó és étel érvénytelenné válik
       (lehet, hogy lelógna a pályáról); a kártya úgyis küldi az újat. */
    if (width != gs->width || height != gs->height) {
        gs->point_count = 0;
        gs->has_food = false;
    }
    gs->width = width;
    gs->height = height;
    return true;
}

/** @brief SNAKE x,y x,y ... (a kígyó pontjai, az első a fej) */
static bool parse_snake(GameState *gs, const char *cursor)
{
    /* Előbb ideiglenes helyre olvasunk, és csak akkor írjuk át a GameState-be,
       ha az egész sor hibátlan – így egy félig hibás sor nem rontja el a képet. */
    Point points[GAME_MAX_POINTS];
    size_t count = 0;

    while (!at_end(&cursor)) {
        if (count == GAME_MAX_POINTS) {
            return false;
        }
        if (!read_point(&cursor, &points[count]) || !point_on_map(gs, points[count])) {
            return false;
        }
        /* A pontok után szóköznek vagy sorvégnek kell jönnie (pl. „1,2x” hibás). */
        if (*cursor != ' ' && *cursor != '\0') {
            return false;
        }
        /* Egy „szakadt” kígyó (két nem szomszédos pont egymás után) biztosan
           hibás üzenet – nem rajzoljuk ki. */
        if (count > 0 && !snake_step_valid(gs, points[count - 1], points[count])) {
            return false;
        }
        count++;
    }
    /* A legrövidebb kígyó is egy szakasz, vagyis két pont. */
    if (count < 2) {
        return false;
    }
    memcpy(gs->snake, points, count * sizeof points[0]);
    gs->point_count = count;
    return true;
}

/** @brief FOOD x1,y1 x2,y2 (az étel szakasza) */
static bool parse_food(GameState *gs, const char *cursor)
{
    Segment food;

    if (!read_point(&cursor, &food.a) || !read_point(&cursor, &food.b) || !at_end(&cursor)) {
        return false;
    }
    /* Az étel mindig valódi (a kártyán világító) szakaszon van, átjárón soha. */
    if (!point_on_map(gs, food.a) || !point_on_map(gs, food.b) ||
        !physically_adjacent(food.a, food.b)) {
        return false;
    }
    gs->food = food;
    gs->has_food = true;
    return true;
}

/** @brief SCORE <pont> */
static bool parse_score(GameState *gs, const char *cursor)
{
    int score;
    skip_spaces(&cursor);
    if (!read_number(&cursor, INT_MAX, &score) || !at_end(&cursor)) {
        return false;
    }
    gs->score = score;
    return true;
}

/** @brief STATE READY|RUNNING|PAUSED|OVER */
static bool parse_state(GameState *gs, const char *cursor)
{
    static const struct {
        const char *name;
        BoardState state;
    } names[] = {
        { "READY", BOARD_READY },
        { "RUNNING", BOARD_RUNNING },
        { "PAUSED", BOARD_PAUSED },
        { "OVER", BOARD_OVER },
    };
    char word[WORD_MAX];

    if (!read_word(&cursor, word, sizeof word) || !at_end(&cursor)) {
        return false;
    }
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (strcmp(word, names[i].name) == 0) {
            gs->state = names[i].state;
            return true;
        }
    }
    return false;
}

ProtocolResult protocol_parse_line(GameState *gs, const char *line)
{
    /* Az üzenetnév → feldolgozó függvény táblázat: új üzenettípushoz
       elég egy sort hozzáadni. */
    static const struct {
        const char *name;
        bool (*parse)(GameState *gs, const char *rest);
    } handlers[] = {
        { "MAP", parse_map },
        { "SNAKE", parse_snake },
        { "FOOD", parse_food },
        { "SCORE", parse_score },
        { "STATE", parse_state },
    };
    const char *cursor = line;
    char name[WORD_MAX];

    if (!read_word(&cursor, name, sizeof name)) {
        return PROTOCOL_INVALID;
    }
    for (size_t i = 0; i < sizeof handlers / sizeof handlers[0]; i++) {
        if (strcmp(name, handlers[i].name) == 0) {
            return handlers[i].parse(gs, cursor) ? PROTOCOL_OK : PROTOCOL_INVALID;
        }
    }
    return PROTOCOL_INVALID;
}

/* ---------- Kimenő parancsok ---------- */

/**
 * @brief Az snprintf() visszatérési értékéből megmondja, elfért-e az eredmény.
 *
 * Az snprintf() azt adja vissza, hány karaktert írt volna ki; ha ez nem
 * kisebb a puffer méreténél, a szöveg le lett vágva.
 *
 * @param written Az snprintf() visszatérési értéke.
 * @param size    A puffer mérete.
 * @return 0, ha elfért; -1, ha nem.
 */
static int check_fits(int written, size_t size)
{
    return (written < 0 || (size_t)written >= size) ? -1 : 0;
}

int protocol_format_dir(Direction dir, char *buf, size_t size)
{
    /* [DIR_LEFT] = ...: a tömbindex az enum értéke, így a sorrend nem számít. */
    static const char *const letters[] = {
        [DIR_LEFT] = "L", [DIR_RIGHT] = "R", [DIR_UP] = "U", [DIR_DOWN] = "D",
    };
    return check_fits(snprintf(buf, size, "DIR %s", letters[dir]), size);
}

int protocol_format_command(Command cmd, char *buf, size_t size)
{
    static const char *const names[] = {
        [CMD_START] = "START", [CMD_PAUSE] = "PAUSE", [CMD_RESTART] = "RESTART",
    };
    return check_fits(snprintf(buf, size, "%s", names[cmd]), size);
}

int protocol_format_cfg_speed(int speed, char *buf, size_t size)
{
    return check_fits(snprintf(buf, size, "CFG SPEED %d", speed), size);
}

int protocol_format_cfg_length(int length, char *buf, size_t size)
{
    return check_fits(snprintf(buf, size, "CFG LENGTH %d", length), size);
}

const char *protocol_state_name(BoardState state)
{
    switch (state) {
    case BOARD_READY:   return "READY";
    case BOARD_RUNNING: return "RUNNING";
    case BOARD_PAUSED:  return "PAUSED";
    case BOARD_OVER:    return "OVER";
    case BOARD_UNKNOWN: break;
    }
    return "?";
}
