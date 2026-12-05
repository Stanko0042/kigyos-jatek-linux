/**
 * @file config.c
 * @brief Parancssori kapcsolók feldolgozása (getopt), Config struktúra, help kiírása.
 *
 * A nyilvános függvények leírása a config.h-ban van; itt a belső
 * (static) segédfüggvények vannak dokumentálva.
 */

/* A getopt() POSIX függvény, nem része a szabványos C11-nek. -std=c11 mellett
   csak akkor látható, ha jelezzük, hogy POSIX függvényeket is használunk.
   Ennek minden #include előtt kell lennie. */
#define _POSIX_C_SOURCE 200809L

#include "config.h"

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DEFAULT_PORT        "/dev/ttyACM0"
#define DEFAULT_SPEED       5
#define DEFAULT_LENGTH      1
#define DEFAULT_SCORES_FILE "scores.txt"

void config_set_defaults(Config *cfg)
{
    /* Az snprintf sosem ír a tömb végén túl, és mindig lezárja a sztringet. */
    snprintf(cfg->port, sizeof cfg->port, "%s", DEFAULT_PORT);
    cfg->speed = DEFAULT_SPEED;
    cfg->length = DEFAULT_LENGTH;
    snprintf(cfg->scores_file, sizeof cfg->scores_file, "%s", DEFAULT_SCORES_FILE);
}

/**
 * @brief Szövegből egész számot olvas, tartományellenőrzéssel.
 *
 * Az atoi() helyett strtol()-t használunk, mert az atoi() a hibás bemenetre
 * (pl. "abc" vagy "5x") is csendben 0-t vagy részeredményt ad.
 *
 * @param text A beolvasandó szöveg.
 * @param min  A legkisebb elfogadott érték.
 * @param max  A legnagyobb elfogadott érték.
 * @param out  Ide kerül az eredmény, ha sikeres.
 * @return 0 siker esetén, -1 ha a szöveg nem szám, vagy kívül esik a tartományon.
 */
static int parse_int_in_range(const char *text, int min, int max, int *out)
{
    char *end;

    errno = 0;
    long value = strtol(text, &end, 10);

    /* end == text: egyetlen számjegyet sem talált; *end != '\0': maradt utána szemét. */
    if (errno != 0 || end == text || *end != '\0') {
        return -1;
    }
    if (value < min || value > max) {
        return -1;
    }
    *out = (int)value;
    return 0;
}

/**
 * @brief Sztringet másol egy fix méretű mezőbe, hosszellenőrzéssel.
 * @param dest      A cél tömb.
 * @param dest_size A cél tömb mérete.
 * @param src       A forrás sztring.
 * @return 0 siker esetén, -1 ha a sztring nem fér el (ekkor dest nem változik).
 */
static int copy_path(char *dest, size_t dest_size, const char *src)
{
    if (strlen(src) >= dest_size) {
        return -1;
    }
    memcpy(dest, src, strlen(src) + 1);
    return 0;
}

ConfigResult config_parse_args(Config *cfg, int argc, char *argv[])
{
    const char *prog = argv[0];
    int opt;

    /* A getopt alapból angol hibaüzenetet ír ki; ezt kikapcsoljuk, és magyarul
       írjuk ki magunk. A ':' az optstring elején azt kéri, hogy a hiányzó
       értéket ':'-tal jelezze, így megkülönböztethető az ismeretlen kapcsolótól ('?'). */
    opterr = 0;

    /* "p:" = a -p kapcsoló értéket vár; "h" = a -h nem vár értéket. */
    while ((opt = getopt(argc, argv, ":p:s:l:f:h")) != -1) {
        switch (opt) {
        case 'p':
            if (copy_path(cfg->port, sizeof cfg->port, optarg) != 0) {
                fprintf(stderr, "%s: túl hosszú portnév: %s\n", prog, optarg);
                return CONFIG_ERROR;
            }
            break;
        case 's':
            if (parse_int_in_range(optarg, CONFIG_SPEED_MIN, CONFIG_SPEED_MAX,
                                   &cfg->speed) != 0) {
                fprintf(stderr, "%s: érvénytelen sebesség: '%s' (%d..%d legyen)\n",
                        prog, optarg, CONFIG_SPEED_MIN, CONFIG_SPEED_MAX);
                return CONFIG_ERROR;
            }
            break;
        case 'l':
            if (parse_int_in_range(optarg, CONFIG_LENGTH_MIN, CONFIG_LENGTH_MAX,
                                   &cfg->length) != 0) {
                fprintf(stderr, "%s: érvénytelen kezdőhossz: '%s' (%d..%d legyen)\n",
                        prog, optarg, CONFIG_LENGTH_MIN, CONFIG_LENGTH_MAX);
                return CONFIG_ERROR;
            }
            break;
        case 'f':
            if (copy_path(cfg->scores_file, sizeof cfg->scores_file, optarg) != 0) {
                fprintf(stderr, "%s: túl hosszú fájlnév: %s\n", prog, optarg);
                return CONFIG_ERROR;
            }
            break;
        case 'h':
            config_print_help(prog, stdout);
            return CONFIG_HELP;
        case ':':
            fprintf(stderr, "%s: a -%c kapcsolóhoz érték kell\n", prog, optopt);
            fprintf(stderr, "Segítség: %s -h\n", prog);
            return CONFIG_ERROR;
        default: /* '?' – ismeretlen kapcsoló */
            fprintf(stderr, "%s: ismeretlen kapcsoló: -%c\n", prog, optopt);
            fprintf(stderr, "Segítség: %s -h\n", prog);
            return CONFIG_ERROR;
        }
    }

    /* Kapcsoló nélküli argumentumot nem várunk; ha van, valószínűleg elírás
       (pl. "snake /dev/ttyACM0" a "-p" kimaradt), ezért szólunk. */
    if (optind < argc) {
        fprintf(stderr, "%s: váratlan argumentum: %s\n", prog, argv[optind]);
        fprintf(stderr, "Segítség: %s -h\n", prog);
        return CONFIG_ERROR;
    }

    return CONFIG_OK;
}

void config_print_help(const char *prog_name, FILE *out)
{
    fprintf(out,
            "Kígyós játék – Linux felület\n"
            "\n"
            "Használat: %s [kapcsolók]\n"
            "\n"
            "Kapcsolók:\n"
            "  -p <port>       soros port (alapérték: %s)\n"
            "  -s <sebesség>   a kígyó sebessége, %d..%d (alapérték: %d)\n"
            "  -l <hossz>      a kígyó kezdőhossza szakaszokban, %d..%d (alapérték: %d)\n"
            "  -f <fájl>       eredménytábla fájl (alapérték: %s)\n"
            "  -h              ez a súgó\n"
            "\n"
            "Példa:\n"
            "  %s -p /tmp/ttyLINUX -s 7 -l 3\n",
            prog_name, DEFAULT_PORT,
            CONFIG_SPEED_MIN, CONFIG_SPEED_MAX, DEFAULT_SPEED,
            CONFIG_LENGTH_MIN, CONFIG_LENGTH_MAX, DEFAULT_LENGTH,
            DEFAULT_SCORES_FILE, prog_name);
}

void config_print(const Config *cfg, FILE *out)
{
    fprintf(out, "Beállítások:\n");
    fprintf(out, "  port:       %s\n", cfg->port);
    fprintf(out, "  sebesség:   %d\n", cfg->speed);
    fprintf(out, "  kezdőhossz: %d\n", cfg->length);
    fprintf(out, "  ranglista:  %s\n", cfg->scores_file);
}
