/**
 * @file scores.h
 * @brief Eredménytábla (scores.txt) beolvasása, mentése és rendezése.
 *
 * A fájl szöveges, soronként egy eredmény:
 *
 *     # megjegyzés
 *     <pont> <hossz> <játékidő mp-ben> <ÉÉÉÉ-HH-NN> <ÓÓ:PP>
 *
 * A tábla mindig rendezett (a legjobb elöl): pont szerint csökkenő,
 * egyenlő pontnál a rövidebb játékidő, majd a korábbi dátum az előrébb.
 */

#ifndef SCORES_H
#define SCORES_H

#include <stddef.h>

/** Legfeljebb ennyi eredményt tárolunk (a leggyengébb kiesik). */
#define SCORES_MAX 100

/** A ranglistán megjelenő eredmények száma. */
#define SCORES_TOP 10

/** A dátum szövegként: "ÉÉÉÉ-HH-NN ÓÓ:PP" + lezáró nulla. */
#define SCORES_DATE_SIZE 17

/** Egy lejátszott játék eredménye. */
typedef struct {
    int score;                    /**< pontszám */
    int length;                   /**< a kígyó hossza a játék végén */
    int seconds;                  /**< játékidő másodpercben */
    char date[SCORES_DATE_SIZE];  /**< mikor ért véget, pl. "2026-12-02 14:05" */
} ScoreEntry;

/** Az eredménytábla: rendezett tömb. */
typedef struct {
    ScoreEntry entries[SCORES_MAX]; /**< az eredmények, a legjobb elöl */
    size_t count;                   /**< az érvényes elemek száma */
} ScoreTable;

/**
 * @brief Üres táblát készít.
 * @param table A tábla.
 */
void scores_init(ScoreTable *table);

/**
 * @brief Beolvassa a táblát a fájlból.
 *
 * Ha a fájl nem létezik, az nem hiba (első indítás): a tábla üres marad.
 * A hibás sorokat kihagyja, és megszámolja.
 *
 * @param table   A tábla (felülíródik).
 * @param path    A fájl elérési útja.
 * @param skipped Ide kerül a kihagyott hibás sorok száma.
 * @return 0 siker esetén, -1 ha a fájl létezik, de nem olvasható (errno beállítva).
 */
int scores_load(ScoreTable *table, const char *path, size_t *skipped);

/**
 * @brief Elmenti a táblát a fájlba.
 *
 * Előbb egy ideiglenes fájlba ír, és csak sikeres írás után nevezi át a
 * végleges névre. Így ha írás közben hiba történik (pl. betelik a lemez),
 * a régi eredménytábla épen marad.
 *
 * @param table A tábla.
 * @param path  A fájl elérési útja.
 * @return 0 siker esetén, -1 hiba esetén (errno beállítva).
 */
int scores_save(const ScoreTable *table, const char *path);

/**
 * @brief Hozzáad egy eredményt a táblához, és újrarendezi.
 * @param table A tábla.
 * @param entry Az új eredmény.
 * @return Az eredmény helyezése (0 = első), vagy -1, ha nem fért be a táblába.
 */
int scores_add(ScoreTable *table, const ScoreEntry *entry);

/**
 * @brief Kitölt egy eredményt a megadott adatokkal és a jelenlegi dátummal.
 * @param entry   A kitöltendő eredmény.
 * @param score   Pontszám.
 * @param length  Hossz.
 * @param seconds Játékidő másodpercben.
 */
void scores_make_entry(ScoreEntry *entry, int score, int length, int seconds);

/**
 * @brief A legjobb pontszám a táblában.
 * @param table A tábla.
 * @return A legjobb pontszám, vagy 0, ha a tábla üres.
 */
int scores_best(const ScoreTable *table);

/**
 * @brief Az átlagos pontszám a táblában.
 * @param table A tábla.
 * @return Az átlag, vagy 0, ha a tábla üres.
 */
double scores_average(const ScoreTable *table);

#endif /* SCORES_H */
