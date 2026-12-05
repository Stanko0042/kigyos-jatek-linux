/**
 * @file protocol.h
 * @brief A kártya szöveges üzeneteinek feldolgozása GameState-té, illetve parancsok összeállítása.
 *
 * A modul nem tud a soros portról: szöveges sorokat kap és ad vissza.
 * Így a protokoll a port nélkül is tesztelhető, és ha a csapattárssal
 * megváltozik a formátum, csak ezt a modult kell módosítani.
 */

#ifndef PROTOCOL_H
#define PROTOCOL_H

#include "game_state.h"

#include <stddef.h>

/** A kimenő parancsokhoz elég puffer mérete. */
#define PROTOCOL_COMMAND_MAX 32

/** A protocol_parse_line() eredménye. */
typedef enum {
    PROTOCOL_OK,     /**< érvényes üzenet, a GameState frissítve */
    PROTOCOL_INVALID /**< ismeretlen vagy hibás üzenet, a GameState változatlan */
} ProtocolResult;

/** Irány a DIR parancshoz. */
typedef enum {
    DIR_LEFT,
    DIR_RIGHT,
    DIR_UP,
    DIR_DOWN
} Direction;

/** Paraméter nélküli vezérlő parancsok. */
typedef enum {
    CMD_START,
    CMD_PAUSE,
    CMD_RESTART
} Command;

/**
 * @brief Feldolgoz egy, a kártyától érkezett sort, és frissíti vele a GameState-et.
 *
 * A frissítés „mindent vagy semmit”: hibás üzenetnél (pl. félig érvényes
 * SNAKE sor) a GameState egyáltalán nem változik.
 *
 * @param gs   A frissítendő állapot.
 * @param line A sor, \n nélkül.
 * @return PROTOCOL_OK vagy PROTOCOL_INVALID.
 */
ProtocolResult protocol_parse_line(GameState *gs, const char *line);

/**
 * @brief Összeállítja a DIR parancsot.
 * @param dir  Az irány.
 * @param buf  Ide kerül a parancs (\n nélkül).
 * @param size A buf mérete (legalább PROTOCOL_COMMAND_MAX).
 * @return 0 siker esetén, -1 ha nem fér el.
 */
int protocol_format_dir(Direction dir, char *buf, size_t size);

/**
 * @brief Összeállít egy vezérlő parancsot (START / PAUSE / RESTART).
 * @param cmd  A parancs.
 * @param buf  Ide kerül a parancs (\n nélkül).
 * @param size A buf mérete.
 * @return 0 siker esetén, -1 ha nem fér el.
 */
int protocol_format_command(Command cmd, char *buf, size_t size);

/**
 * @brief Összeállítja a CFG SPEED parancsot.
 * @param speed A sebesség.
 * @param buf   Ide kerül a parancs (\n nélkül).
 * @param size  A buf mérete.
 * @return 0 siker esetén, -1 ha nem fér el.
 */
int protocol_format_cfg_speed(int speed, char *buf, size_t size);

/**
 * @brief Összeállítja a CFG LENGTH parancsot.
 * @param length A kezdőhossz.
 * @param buf    Ide kerül a parancs (\n nélkül).
 * @param size   A buf mérete.
 * @return 0 siker esetén, -1 ha nem fér el.
 */
int protocol_format_cfg_length(int length, char *buf, size_t size);

/**
 * @brief A játékállapot neve kiíráshoz (pl. „RUNNING”).
 * @param state Az állapot.
 * @return Statikus sztring, nem kell felszabadítani.
 */
const char *protocol_state_name(BoardState state);

#endif /* PROTOCOL_H */
