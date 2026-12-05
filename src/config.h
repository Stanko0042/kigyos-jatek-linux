/**
 * @file config.h
 * @brief Parancssori kapcsolók feldolgozása (getopt), Config struktúra, help kiírása.
 *
 * A Config tartalmazza a program összes beállítását. Az értékek három
 * forrásból jöhetnek, ebben a sorrendben írják felül egymást:
 * alapértékek → parancssori kapcsolók → a Beállítások menü (futás közben).
 */

#ifndef CONFIG_H
#define CONFIG_H

#include <stdio.h>

/** A soros port elérési útjának és a fájlnévnek a maximális hossza (lezáró nullával). */
#define CONFIG_PATH_MAX 256

/** A kígyó sebességének határai (1 = leglassabb, 800 ms/lépés; 10 = 150 ms/lépés; lásd docs/protokoll.md). */
#define CONFIG_SPEED_MIN 1
#define CONFIG_SPEED_MAX 10

/** A kígyó kezdőhosszának határai (szakaszokban; a 8×3-as pályán egy sorban legfeljebb 7 fér el). */
#define CONFIG_LENGTH_MIN 1
#define CONFIG_LENGTH_MAX 5

/** A program beállításai. A main.c-ben él, a többi modul pointerként kapja meg. */
typedef struct {
    char port[CONFIG_PATH_MAX];        /**< soros port, pl. /dev/ttyACM0 */
    int speed;                         /**< sebességfokozat (CONFIG_SPEED_MIN..MAX) */
    int length;                        /**< kezdőhossz (CONFIG_LENGTH_MIN..MAX) */
    char scores_file[CONFIG_PATH_MAX]; /**< eredménytábla fájl */
} Config;

/** A config_parse_args() eredménye: a main ez alapján dönti el, fut-e tovább. */
typedef enum {
    CONFIG_OK,    /**< minden rendben, indulhat a program */
    CONFIG_HELP,  /**< -h volt megadva: a help kiírva, sikeresen kiléphetünk */
    CONFIG_ERROR  /**< hibás kapcsoló vagy érték: a hibaüzenet kiírva */
} ConfigResult;

/**
 * @brief Feltölti a Config-ot az alapértékekkel.
 * @param cfg A kitöltendő beállítások.
 */
void config_set_defaults(Config *cfg);

/**
 * @brief Feldolgozza a parancssori kapcsolókat, és felülírja velük a Config mezőit.
 *
 * Hiba esetén a hibaüzenetet a stderr-re írja, -h esetén a helpet a stdout-ra.
 *
 * @param cfg  A módosítandó beállítások (előtte hívd meg a config_set_defaults()-ot).
 * @param argc A main() argc paramétere.
 * @param argv A main() argv paramétere.
 * @return CONFIG_OK, CONFIG_HELP vagy CONFIG_ERROR.
 */
ConfigResult config_parse_args(Config *cfg, int argc, char *argv[]);

/**
 * @brief Kiírja a használati útmutatót.
 * @param prog_name A program neve (általában argv[0]).
 * @param out       Hova írjuk (stdout vagy stderr).
 */
void config_print_help(const char *prog_name, FILE *out);

/**
 * @brief Kiírja az aktuális beállításokat (hibakereséshez, teszteléshez).
 * @param cfg A kiírandó beállítások.
 * @param out Hova írjuk.
 */
void config_print(const Config *cfg, FILE *out);

#endif /* CONFIG_H */
