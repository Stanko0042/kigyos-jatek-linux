/**
 * @file scores.c
 * @brief Eredménytábla (scores.txt) beolvasása, mentése és rendezése.
 *
 * A nyilvános függvények leírása a scores.h-ban van; itt a belső
 * (static) segédfüggvények vannak dokumentálva.
 */

/* A localtime_r() POSIX függvény; -std=c11 mellett ezzel lesz látható. */
#define _POSIX_C_SOURCE 200809L

#include "scores.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/** Egy sor maximális hossza a fájlban (a valódi sorok ~30 karakteresek). */
#define LINE_MAX_LENGTH 128

/** A fájl első sora; '#'-tel kezdődik, ezért beolvasáskor kimarad. */
#define FILE_HEADER "# Kigyos jatek eredmenytabla: pont hossz ido(mp) datum\n"

void scores_init(ScoreTable *table)
{
    table->count = 0;
}

/**
 * @brief Összehasonlít két eredményt a qsort() számára.
 *
 * A qsort() void pointereket ad át, mert bármilyen típusú tömböt tud
 * rendezni; nekünk kell visszaalakítani őket.
 *
 * @param a Az egyik eredmény.
 * @param b A másik eredmény.
 * @return Negatív, ha a előrébb van; pozitív, ha b; 0, ha egyenrangúak.
 */
static int compare_entries(const void *a, const void *b)
{
    const ScoreEntry *x = a;
    const ScoreEntry *y = b;

    if (x->score != y->score) {
        return (x->score > y->score) ? -1 : 1; /* nagyobb pont előrébb */
    }
    if (x->seconds != y->seconds) {
        return (x->seconds < y->seconds) ? -1 : 1; /* gyorsabb előrébb */
    }
    /* A "ÉÉÉÉ-HH-NN ÓÓ:PP" formátum ábécérendben is időrendben van. */
    return strcmp(x->date, y->date);
}

/**
 * @brief Ellenőrzi, hogy a szöveg "ÉÉÉÉ-HH-NN ÓÓ:PP" alakú-e.
 * @param text A vizsgált szöveg.
 * @return true, ha az alak megfelelő.
 */
static bool is_valid_date(const char *text)
{
    static const char pattern[] = "0000-00-00 00:00"; /* 0 = számjegy helye */

    if (strlen(text) != sizeof pattern - 1) {
        return false;
    }
    for (size_t i = 0; pattern[i] != '\0'; i++) {
        bool ok = (pattern[i] == '0') ? isdigit((unsigned char)text[i]) : text[i] == pattern[i];
        if (!ok) {
            return false;
        }
    }
    return true;
}

/**
 * @brief Egy sor feldolgozása eredménnyé.
 *
 * A %9d legfeljebb 9 számjegyet olvas, így nem fordulhat elő túlcsordulás.
 * A %n megadja, meddig jutott a beolvasás – ebből látjuk, ha a sor végén
 * felesleges szöveg van.
 *
 * @param line  A sor (\n nélkül).
 * @param entry Ide kerül az eredmény.
 * @return true, ha a sor érvényes volt.
 */
static bool parse_entry(const char *line, ScoreEntry *entry)
{
    char day[11];
    char clock[6];
    int consumed = 0;

    if (sscanf(line, "%9d %9d %9d %10s %5s%n", &entry->score, &entry->length,
               &entry->seconds, day, clock, &consumed) != 5) {
        return false;
    }
    /* Csak szóköz maradhat utána. */
    for (const char *rest = line + consumed; *rest != '\0'; rest++) {
        if (*rest != ' ') {
            return false;
        }
    }
    if (entry->score < 0 || entry->length < 0 || entry->seconds < 0) {
        return false;
    }
    snprintf(entry->date, sizeof entry->date, "%s %s", day, clock);
    return is_valid_date(entry->date);
}

/**
 * @brief Beolvas egy sort a fájlból; a túl hosszú sorokat jelzi és átlépi.
 * @param file      A fájl.
 * @param line      Ide kerül a sor (\n nélkül).
 * @param size      A line tömb mérete.
 * @param too_long  true lesz, ha a sor nem fért el (ekkor a maradékát eldobtuk).
 * @return false, ha a fájl végére értünk.
 */
static bool read_line(FILE *file, char *line, size_t size, bool *too_long)
{
    if (fgets(line, (int)size, file) == NULL) {
        return false;
    }
    char *newline = strchr(line, '\n');
    *too_long = false;
    if (newline != NULL) {
        *newline = '\0';
    } else if (!feof(file)) {
        /* Nem jött \n, és nincs vége a fájlnak: a sor hosszabb a puffernél.
           Eldobjuk a maradékát, hogy a következő olvasás új sorral kezdődjön. */
        int ch;
        while ((ch = fgetc(file)) != EOF && ch != '\n') {
        }
        *too_long = true;
    }
    return true;
}

int scores_load(ScoreTable *table, const char *path, size_t *skipped)
{
    char line[LINE_MAX_LENGTH];
    bool too_long;

    scores_init(table);
    *skipped = 0;

    FILE *file = fopen(path, "r");
    if (file == NULL) {
        /* ENOENT: nincs ilyen fájl – első indításkor ez a normális. */
        return (errno == ENOENT) ? 0 : -1;
    }

    while (read_line(file, line, sizeof line, &too_long)) {
        if (line[0] == '#' || line[0] == '\0') {
            continue; /* megjegyzés vagy üres sor */
        }
        ScoreEntry entry;
        if (too_long || !parse_entry(line, &entry)) {
            (*skipped)++;
            continue;
        }
        /* A scores_add() rendez, és ha betelt a tábla, a leggyengébb kiesik.
           Így akkor is helyes lesz a tábla, ha valaki kézzel szerkesztette
           a fájlt, és összekeverte a sorrendet. */
        scores_add(table, &entry);
    }

    bool read_error = ferror(file) != 0;
    fclose(file);
    if (read_error) {
        errno = EIO;
        return -1;
    }
    return 0;
}

int scores_save(const ScoreTable *table, const char *path)
{
    char temp_path[512];

    if (snprintf(temp_path, sizeof temp_path, "%s.tmp", path) >= (int)sizeof temp_path) {
        errno = ENAMETOOLONG;
        return -1;
    }

    FILE *file = fopen(temp_path, "w");
    if (file == NULL) {
        return -1;
    }

    fputs(FILE_HEADER, file);
    for (size_t i = 0; i < table->count; i++) {
        const ScoreEntry *e = &table->entries[i];
        fprintf(file, "%d %d %d %s\n", e->score, e->length, e->seconds, e->date);
    }

    /* Az fprintf() hibáit a ferror() gyűjti össze; a fclose() is hibázhat,
       mert ekkor íródik ki a puffer maradéka a lemezre. */
    bool write_error = ferror(file) != 0;
    if (fclose(file) != 0) {
        write_error = true;
    }
    if (write_error) {
        int saved_errno = errno;
        remove(temp_path);
        errno = saved_errno;
        return -1;
    }

    /* Az átnevezés egyetlen lépésben cseréli le a régi fájlt az újra. */
    if (rename(temp_path, path) != 0) {
        int saved_errno = errno;
        remove(temp_path);
        errno = saved_errno;
        return -1;
    }
    return 0;
}

int scores_add(ScoreTable *table, const ScoreEntry *entry)
{
    if (table->count < SCORES_MAX) {
        table->entries[table->count++] = *entry;
    } else if (compare_entries(entry, &table->entries[SCORES_MAX - 1]) < 0) {
        /* Tele a tábla, de az új jobb a leggyengébbnél: annak a helyére kerül. */
        table->entries[SCORES_MAX - 1] = *entry;
    } else {
        return -1;
    }

    qsort(table->entries, table->count, sizeof table->entries[0], compare_entries);

    /* Megkeressük, hová került. Ha több egyforma eredmény van, az elsőt
       adjuk vissza – ezek megkülönböztethetetlenek, így mindegy. */
    for (size_t i = 0; i < table->count; i++) {
        if (compare_entries(&table->entries[i], entry) == 0) {
            return (int)i;
        }
    }
    return -1; /* ide nem juthatunk el */
}

void scores_make_entry(ScoreEntry *entry, int score, int length, int seconds)
{
    time_t now = time(NULL);
    struct tm local;

    entry->score = score;
    entry->length = length;
    entry->seconds = seconds;

    /* localtime_r: a localtime() „újrahívható” változata, nem egy közös,
       statikus területre írja az eredményt. */
    if (localtime_r(&now, &local) == NULL ||
        strftime(entry->date, sizeof entry->date, "%Y-%m-%d %H:%M", &local) == 0) {
        snprintf(entry->date, sizeof entry->date, "1970-01-01 00:00");
    }
}

int scores_best(const ScoreTable *table)
{
    return (table->count > 0) ? table->entries[0].score : 0;
}

double scores_average(const ScoreTable *table)
{
    if (table->count == 0) {
        return 0.0;
    }
    long long sum = 0;
    for (size_t i = 0; i < table->count; i++) {
        sum += table->entries[i].score;
    }
    return (double)sum / (double)table->count;
}
