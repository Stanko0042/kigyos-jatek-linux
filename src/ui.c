/**
 * @file ui.c
 * @brief ncurses felület: menü, beállítások, játéktér, statisztika panel, ranglista.
 *
 * Képernyőkép (játék közben, színek nélkül, 80×24-es terminálon): a pálya
 * a kártya LCD-jét utánozza – 8×3-as pontrács, és a pontok között
 * „világító” szakaszok (# = kígyó, @ = a feje, * = étel).
 *
 *   +-----------------------------------------------+ K I G Y O
 *   |                                               |
 *   |  .     .     .     *******     .     .     .  | Allapot:  Fut
 *   |                                               | Pont:     0
 *   |                                               | Hossz:    3
 *   |  ##################@     .     .     .     .  | Ido:      0:00
 *   |                                               | Rekord:   0
 *   |                                               |
 *   |  .     .     .     .     .     .     .     .  | Iranyitas
 *   |                                               | ...
 *   +-----------------------------------------------+
 *
 * Minden rajzolás a teljes képernyő törlésével (erase) kezdődik, és
 * refresh()-sel zárul. Ez nem villog: az ncurses összeveti az új képet
 * a régivel, és csak a különbséget küldi ki a terminálnak.
 *
 * A nyilvános függvények leírása a ui.h-ban van; itt a belső
 * (static) segédfüggvények vannak dokumentálva.
 */

#include "ui.h"

#include <ncurses.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/** A statisztika panel szélessége (karakter). */
#define PANEL_WIDTH 28

/** Esc után ennyit vár az ncurses (ms), hogy eldöntse: önálló Esc vagy nyílbillentyű eleje. */
#define ESC_DELAY_MS 25

/** Színpárok sorszámai (az init_pair() első paramétere). */
enum {
    PAIR_BODY = 1,
    PAIR_HEAD,
    PAIR_FOOD,
    PAIR_BORDER,
    PAIR_TITLE,
    PAIR_MESSAGE
};

/** A pálya egy része – a part_char() ez alapján választ karaktert és színt. */
typedef enum {
    PART_BODY, /**< a kígyó teste */
    PART_HEAD, /**< a kígyó fejének pontja */
    PART_FOOD  /**< az étel szakasza */
} PartKind;

/** Igaz, ha az ncurses fut (az ui_shutdown() többszöri hívása miatt kell). */
static bool ui_active = false;

/** Igaz, ha a terminál tud színeket. */
static bool use_colors = false;

/* A fenti két változó a modul belső állapota (static: más fájlból nem
   látható). Az ncurses maga is globális állapotot tart (stdscr), ezért itt
   nem nyernénk semmit azzal, ha paraméterként adnánk át őket. */

/* ---------- Indítás, leállítás ---------- */

/**
 * @brief Beállítja a színpárokat, ha a terminál tud színeket.
 */
static void init_colors(void)
{
    if (!has_colors() || start_color() == ERR) {
        return;
    }
    /* -1 = a terminál alapértelmezett háttere (pl. átlátszó terminálnál is jól néz ki). */
    use_default_colors();
    init_pair(PAIR_BODY, COLOR_GREEN, -1);
    init_pair(PAIR_HEAD, COLOR_YELLOW, -1);
    init_pair(PAIR_FOOD, COLOR_RED, -1);
    init_pair(PAIR_BORDER, COLOR_CYAN, -1);
    init_pair(PAIR_TITLE, COLOR_GREEN, -1);
    init_pair(PAIR_MESSAGE, COLOR_YELLOW, -1);
    use_colors = true;
}

int ui_init(void)
{
    if (initscr() == NULL) {
        return -1;
    }
    ui_active = true;
    cbreak();              /* a billentyűk Enter nélkül jönnek; a Ctrl+C jelzés marad */
    noecho();              /* a leütött betűk ne jelenjenek meg */
    keypad(stdscr, TRUE);  /* a nyilak egyetlen kódként jöjjenek (KEY_UP stb.) */
    nodelay(stdscr, TRUE); /* a getch() ne várjon: a várakozást a poll() végzi */
    curs_set(0);           /* a kurzor ne villogjon a képen */
    set_escdelay(ESC_DELAY_MS);
    init_colors();
    return 0;
}

void ui_shutdown(void)
{
    if (ui_active) {
        endwin();
        ui_active = false;
    }
}

UiKey ui_read_key(void)
{
    int ch = getch();

    switch (ch) {
    case ERR:        return UI_KEY_NONE;
    case KEY_UP:
    case 'w':
    case 'W':        return UI_KEY_UP;
    case KEY_DOWN:
    case 's':
    case 'S':        return UI_KEY_DOWN;
    case KEY_LEFT:
    case 'a':
    case 'A':        return UI_KEY_LEFT;
    case KEY_RIGHT:
    case 'd':
    case 'D':        return UI_KEY_RIGHT;
    case ' ':        return UI_KEY_SPACE;
    case '\n':
    case '\r':
    case KEY_ENTER:  return UI_KEY_SELECT;
    case 'r':
    case 'R':        return UI_KEY_RESTART;
    case 27:         return UI_KEY_BACK; /* Esc */
    case 'q':
    case 'Q':        return UI_KEY_QUIT;
    case KEY_RESIZE: return UI_KEY_RESIZE;
    default:         return UI_KEY_OTHER;
    }
}

/* ---------- Rajzoló segédfüggvények ---------- */

/**
 * @brief Keretet rajzol a megadott téglalap köré.
 *
 * Az ACS_... vonalrajzoló karaktereket az ncurses a terminálnak megfelelő
 * módon jeleníti meg, ezért a sima -lncurses mellett is működnek.
 *
 * @param top    A felső sor.
 * @param left   A bal oszlop.
 * @param height A teljes magasság (kerettel együtt).
 * @param width  A teljes szélesség (kerettel együtt).
 */
static void draw_box(int top, int left, int height, int width)
{
    int bottom = top + height - 1;
    int right = left + width - 1;

    if (use_colors) {
        attron(COLOR_PAIR(PAIR_BORDER));
    }
    mvhline(top, left + 1, ACS_HLINE, width - 2);
    mvhline(bottom, left + 1, ACS_HLINE, width - 2);
    mvvline(top + 1, left, ACS_VLINE, height - 2);
    mvvline(top + 1, right, ACS_VLINE, height - 2);
    mvaddch(top, left, ACS_ULCORNER);
    mvaddch(top, right, ACS_URCORNER);
    mvaddch(bottom, left, ACS_LLCORNER);
    mvaddch(bottom, right, ACS_LRCORNER);
    if (use_colors) {
        attroff(COLOR_PAIR(PAIR_BORDER));
    }
}

/**
 * @brief Szöveget ír egy terület közepére.
 * @param row   A sor.
 * @param left  A terület bal széle.
 * @param width A terület szélessége.
 * @param text  A szöveg.
 * @param attr  Megjelenítési attribútum (pl. A_BOLD).
 */
static void draw_centered(int row, int left, int width, const char *text, attr_t attr)
{
    int length = (int)strlen(text);
    int col = left + (width - length) / 2;
    if (col < left) {
        col = left;
    }
    attron(attr);
    mvaddnstr(row, col, text, width);
    attroff(attr);
}

/**
 * @brief A játékállapot rövid, ékezet nélküli neve a panelhez.
 * @param state Az állapot.
 * @return Statikus sztring.
 */
static const char *state_label(BoardState state)
{
    switch (state) {
    case BOARD_READY:   return "Indulasra kesz";
    case BOARD_RUNNING: return "Fut";
    case BOARD_PAUSED:  return "Szunet";
    case BOARD_OVER:    return "Vege";
    case BOARD_UNKNOWN: break;
    }
    return "Varakozas...";
}

/** Az állapot-felirat legfeljebb ennyi sorból áll. */
#define OVERLAY_MAX_LINES 3

/**
 * @brief Az állapottól függő felirat a pálya alá.
 *
 * Több sorból állhat, hogy keskeny terminálon is elférjen a pálya alatt.
 *
 * @param state Az állapot.
 * @param lines Ide kerülnek a sorok (statikus sztringek).
 * @return A sorok száma (0, ha nincs felirat).
 */
static int board_overlay(BoardState state, const char *lines[OVERLAY_MAX_LINES])
{
    switch (state) {
    case BOARD_READY:
        lines[0] = " Szokoz: inditas ";
        return 1;
    case BOARD_PAUSED:
        lines[0] = " SZUNET ";
        lines[1] = " Szokoz: folytatas ";
        return 2;
    case BOARD_OVER:
        lines[0] = " VEGE! ";
        lines[1] = " Szokoz: uj jatek ";
        lines[2] = " Enter: ranglista ";
        return 3;
    case BOARD_UNKNOWN:
        lines[0] = " Varakozas a kartyara... ";
        return 1;
    case BOARD_RUNNING:
        break;
    }
    return 0;
}

/* ---------- A képernyő részei ---------- */

/**
 * A pálya elhelyezkedése a képernyőn. A kártya LCD-jéhez hasonlóan a
 * pontok között szakaszokat rajzolunk: két szomszédos pont között
 * vízszintesen node_dx, függőlegesen node_dy karakter a távolság.
 */
typedef struct {
    int node_dx;   /**< két szomszédos pont távolsága oszlopokban */
    int node_dy;   /**< két szomszédos pont távolsága sorokban */
    int width;     /**< a pálya teljes szélessége kerettel együtt */
    int height;    /**< a pálya teljes magassága kerettel együtt */
} BoardLayout;

/** A keret és a szélső pontok közötti üres hely (oszlop, sor). */
#define BOARD_MARGIN_X 2
#define BOARD_MARGIN_Y 1

/**
 * @brief Kiszámolja a pálya méretét egy adott pont-távolsággal.
 * @param gs      A játékállapot (a pályaméret miatt).
 * @param node_dx Két pont távolsága oszlopokban.
 * @return A kitöltött elrendezés.
 */
static BoardLayout make_layout(const GameState *gs, int node_dx)
{
    BoardLayout layout;
    /* A karakterek kb. kétszer olyan magasak, mint szélesek: a fele akkora
       függőleges távolság nagyjából ugyanakkorának látszik. */
    layout.node_dx = node_dx;
    layout.node_dy = node_dx / 2;
    layout.width = (gs->width - 1) * layout.node_dx + 1 + 2 * BOARD_MARGIN_X + 2;
    layout.height = (gs->height - 1) * layout.node_dy + 1 + 2 * BOARD_MARGIN_Y + 2;
    return layout;
}

/**
 * @brief Egy pont sora a képernyőn.
 * @param layout Az elrendezés.
 * @param p      A pont.
 * @return A képernyősor.
 */
static int node_row(const BoardLayout *layout, Point p)
{
    return 1 + BOARD_MARGIN_Y + p.y * layout->node_dy;
}

/**
 * @brief Egy pont oszlopa a képernyőn.
 * @param layout Az elrendezés.
 * @param p      A pont.
 * @return A képernyőoszlop.
 */
static int node_col(const BoardLayout *layout, Point p)
{
    return 1 + BOARD_MARGIN_X + p.x * layout->node_dx;
}

/**
 * @brief Két pont között fizikai szakasz van-e (közvetlen szomszédok).
 *
 * A pálya szélén átjáró lépést (pl. 7,1 → 0,1) a kártya sem jeleníti meg,
 * ezért mi sem rajzoljuk ki.
 *
 * @param a Az egyik pont.
 * @param b A másik pont.
 * @return true, ha szomszédosak.
 */
static bool is_physical_segment(Point a, Point b)
{
    int dx = a.x > b.x ? a.x - b.x : b.x - a.x;
    int dy = a.y > b.y ? a.y - b.y : b.y - a.y;
    return dx + dy == 1;
}

/**
 * @brief A szakaszok és pontok kinézete fajtánként.
 *
 * Színes terminálon kitöltött, színes csíkot rajzolunk (szóköz fordított
 * színekkel), mint egy világító LCD-szegmens; színek nélkül betűket:
 * # = kígyó, * = étel, @ = a fej pontja.
 *
 * @param kind A fajta.
 * @return A rajzolandó karakter attribútumokkal.
 */
static chtype part_char(PartKind kind)
{
    static const char letters[] = { [PART_BODY] = '#', [PART_HEAD] = '@', [PART_FOOD] = '*' };
    static const short pairs[] = { [PART_BODY] = PAIR_BODY, [PART_HEAD] = PAIR_HEAD,
                                   [PART_FOOD] = PAIR_FOOD };
    if (use_colors) {
        return (kind == PART_HEAD ? '@' | A_BOLD : ' ') | A_REVERSE | COLOR_PAIR(pairs[kind]);
    }
    return (chtype)letters[kind] | (kind == PART_HEAD ? A_BOLD : A_NORMAL);
}

/**
 * @brief Kirajzol egy szakaszt két szomszédos pont között (a végpontok nélkül).
 * @param layout Az elrendezés.
 * @param a      Az egyik végpont.
 * @param b      A másik végpont.
 * @param kind   Kígyó, fej vagy étel.
 */
static void draw_segment(const BoardLayout *layout, Point a, Point b, PartKind kind)
{
    chtype ch = part_char(kind == PART_HEAD ? PART_BODY : kind);

    if (a.y == b.y) {
        int row = node_row(layout, a);
        int from = node_col(layout, a.x < b.x ? a : b) + 1;
        for (int col = from; col < from + layout->node_dx - 1; col++) {
            mvaddch(row, col, ch);
        }
    } else {
        int col = node_col(layout, a);
        int from = node_row(layout, a.y < b.y ? a : b) + 1;
        for (int row = from; row < from + layout->node_dy - 1; row++) {
            mvaddch(row, col, ch);
        }
    }
}

/**
 * @brief Kirajzolja a pályát: keret, pontrács, étel, kígyó, állapot-felirat.
 * @param gs     A játékállapot.
 * @param layout Az elrendezés.
 */
static void draw_board(const GameState *gs, const BoardLayout *layout)
{
    draw_box(0, 0, layout->height, layout->width);

    /* A pontrács halványan: ezek a „nem világító” LCD-szegmensek végpontjai,
       így látszik, hol haladhat a kígyó. */
    attron(A_DIM);
    for (int y = 0; y < gs->height; y++) {
        for (int x = 0; x < gs->width; x++) {
            Point p = { x, y };
            mvaddch(node_row(layout, p), node_col(layout, p), ACS_BULLET);
        }
    }
    attroff(A_DIM);

    if (gs->has_food && is_physical_segment(gs->food.a, gs->food.b)) {
        draw_segment(layout, gs->food.a, gs->food.b, PART_FOOD);
        mvaddch(node_row(layout, gs->food.a), node_col(layout, gs->food.a), part_char(PART_FOOD));
        mvaddch(node_row(layout, gs->food.b), node_col(layout, gs->food.b), part_char(PART_FOOD));
    }

    /* A kígyó: a szakaszok, majd a pontok (a pontok kitöltik a szakaszok
       közötti réseket, így a kígyó folytonos vonalnak látszik). */
    for (size_t i = 0; i + 1 < gs->point_count; i++) {
        if (is_physical_segment(gs->snake[i], gs->snake[i + 1])) {
            draw_segment(layout, gs->snake[i], gs->snake[i + 1], PART_BODY);
        }
    }
    /* Hátulról előre, hogy a fej pontja biztosan látsszon. */
    for (size_t i = gs->point_count; i-- > 0;) {
        Point p = gs->snake[i];
        if (p.x < gs->width && p.y < gs->height) {
            mvaddch(node_row(layout, p), node_col(layout, p),
                    part_char(i == 0 ? PART_HEAD : PART_BODY));
        }
    }

    /* Az állapot-felirat a pálya ALÁ kerül: a 3 soros pályán a közepére
       írva eltakarná a kígyót. */
    const char *overlay[OVERLAY_MAX_LINES];
    int count = board_overlay(gs->state, overlay);
    for (int i = 0; i < count; i++) {
        draw_centered(layout->height + i, 0, layout->width, overlay[i], A_REVERSE | A_BOLD);
    }
}

/**
 * @brief Kirajzolja a statisztika panelt a pálya mellé.
 * @param left       A panel bal széle.
 * @param gs         A játékállapot.
 * @param stats      A Linux oldali statisztika.
 * @param port_name  A soros port neve.
 * @param connection A kapcsolat állapota szövegesen.
 * @param message    Utolsó üzenet (vagy NULL).
 */
static void draw_panel(int left, const GameState *gs, const GameStats *stats,
                       const char *port_name, const char *connection, const char *message)
{
    long long seconds = stats->play_time_ms / 1000;
    int row = 0;

    attron(A_BOLD | (use_colors ? COLOR_PAIR(PAIR_TITLE) : 0));
    mvaddstr(row++, left, "K I G Y O");
    attroff(A_BOLD | (use_colors ? COLOR_PAIR(PAIR_TITLE) : 0));
    row++;

    mvprintw(row++, left, "Allapot:  %s", state_label(gs->state));
    mvprintw(row++, left, "Pont:     %d", gs->score);
    mvprintw(row++, left, "Hossz:    %d", game_state_snake_length(gs));
    mvprintw(row++, left, "Ido:      %lld:%02lld", seconds / 60, seconds % 60);
    mvprintw(row++, left, "Rekord:   %d", stats->best_score);
    row++;

    attron(A_BOLD);
    mvaddstr(row++, left, "Iranyitas");
    attroff(A_BOLD);
    mvaddstr(row++, left, "nyilak/wasd  irany");
    mvaddstr(row++, left, "szokoz       start/szunet");
    mvaddstr(row++, left, "r            ujrakezdes");
    mvaddstr(row++, left, "Esc/q        menu");
    row++;

    mvaddstr(row, left, "Port: ");
    mvaddnstr(row++, left + 6, port_name, PANEL_WIDTH - 6);
    mvaddstr(row, left, "Kapcsolat: ");
    mvaddnstr(row++, left + 11, connection, PANEL_WIDTH - 11);

    if (message != NULL && message[0] != '\0') {
        attron(use_colors ? COLOR_PAIR(PAIR_MESSAGE) : A_BOLD);
        mvaddnstr(row + 1, left, message, PANEL_WIDTH);
        attroff(use_colors ? COLOR_PAIR(PAIR_MESSAGE) : A_BOLD);
    }
}

/**
 * @brief Ha a terminál kisebb a szükségesnél, ezt kiírja, és true-t ad.
 *
 * Minden képernyő ezzel kezd: túl kicsi terminálon a sorok egymásra
 * csúsznának vagy lelógnának, ezért inkább egy egyértelmű üzenetet
 * mutatunk. Átméretezéskor (KEY_RESIZE) a képernyő újrarajzolódik, és ha
 * már elég nagy, magától megjelenik a rendes tartalom.
 *
 * @param need_cols  A szükséges oszlopszám.
 * @param need_lines A szükséges sorszám.
 * @return true, ha a terminál túl kicsi (ekkor a hívó ne rajzoljon tovább).
 */
static bool screen_too_small(int need_cols, int need_lines)
{
    if (COLS >= need_cols && LINES >= need_lines) {
        return false;
    }
    char text[64];
    snprintf(text, sizeof text, "Tul kicsi a terminal: legalabb %dx%d kell", need_cols, need_lines);
    erase();
    draw_centered(LINES / 2, 0, COLS, text, A_BOLD);
    refresh();
    return true;
}

/**
 * @brief Kirajzol egy képernyőcímet (vastag, színes, középre igazítva).
 * @param row  A sor.
 * @param text A cím.
 */
static void draw_title(int row, const char *text)
{
    draw_centered(row, 0, COLS, text, A_BOLD | (use_colors ? COLOR_PAIR(PAIR_TITLE) : 0));
}

/**
 * @brief Kirajzol egy választható sort; a kijelöltet fordított színnel.
 *
 * Minden sor azonos szélességű (szóközzel kitöltve), hogy a kijelölés
 * egyforma hosszú csíkként jelenjen meg.
 *
 * @param row      A sor.
 * @param text     A sor szövege.
 * @param selected Ki van-e jelölve.
 */
static void draw_item(int row, const char *text, bool selected)
{
    char padded[40];
    snprintf(padded, sizeof padded, "  %-24s", text);
    draw_centered(row, 0, COLS, padded, selected ? A_REVERSE | A_BOLD : A_NORMAL);
}

/**
 * @brief Kirajzol egy súgósort a képernyő aljára.
 * @param text A súgó szövege.
 */
static void draw_footer(const char *text)
{
    draw_centered(LINES - 1, 0, COLS, text, A_DIM);
}

/** A menü és a beállítások legkisebb mérete (a leghosszabb sor a súgósor). */
#define MENU_MIN_COLS  52
#define MENU_MIN_LINES 13

void ui_draw_menu(MenuItem selected, const char *status, const char *message)
{
    static const char *const labels[MENU_COUNT] = {
        [MENU_PLAY] = "Jatek",
        [MENU_SETTINGS] = "Beallitasok",
        [MENU_LEADERBOARD] = "Ranglista",
        [MENU_QUIT] = "Kilepes",
    };
    /* A menü függőlegesen középen legyen: cím + üres sor + menüpontok. */
    int top = (LINES - (MENU_COUNT + 2)) / 2;

    if (screen_too_small(MENU_MIN_COLS, MENU_MIN_LINES)) {
        return;
    }
    erase();
    draw_title(top, "K I G Y O");
    for (int i = 0; i < MENU_COUNT; i++) {
        draw_item(top + 2 + i, labels[i], (MenuItem)i == selected);
    }
    draw_centered(top + MENU_COUNT + 3, 0, COLS, status, A_NORMAL);
    if (message != NULL && message[0] != '\0') {
        draw_centered(top + MENU_COUNT + 4, 0, COLS, message,
                      use_colors ? COLOR_PAIR(PAIR_MESSAGE) : A_BOLD);
    }
    draw_footer("fel/le: valasztas   Enter: kivalaszt   q: kilepes");
    refresh();
}

void ui_draw_settings(const Config *cfg, SettingsItem selected)
{
    char text[SETTINGS_COUNT][40];
    int top = (LINES - (SETTINGS_COUNT + 5)) / 2;

    if (screen_too_small(MENU_MIN_COLS, MENU_MIN_LINES)) {
        return;
    }

    snprintf(text[SETTINGS_SPEED], sizeof text[0], "Sebesseg:    < %2d >", cfg->speed);
    snprintf(text[SETTINGS_LENGTH], sizeof text[0], "Kezdohossz:  < %2d >", cfg->length);
    snprintf(text[SETTINGS_BACK], sizeof text[0], "Vissza");

    erase();
    draw_title(top, "B E A L L I T A S O K");
    for (int i = 0; i < SETTINGS_COUNT; i++) {
        draw_item(top + 2 + i, text[i], (SettingsItem)i == selected);
    }

    char range[64];
    snprintf(range, sizeof range, "Sebesseg: %d..%d   Kezdohossz: %d..%d",
             CONFIG_SPEED_MIN, CONFIG_SPEED_MAX, CONFIG_LENGTH_MIN, CONFIG_LENGTH_MAX);
    draw_centered(top + SETTINGS_COUNT + 3, 0, COLS, range, A_DIM);
    draw_centered(top + SETTINGS_COUNT + 4, 0, COLS,
                  "A kezdohossz az uj jatektol ervenyes.", A_DIM);
    draw_footer("fel/le: valasztas   bal/jobb: ertek   Esc: vissza");
    refresh();
}

/** A ranglista legkisebb mérete: cím, fejléc, 10 sor, összesítő, megjegyzés, súgó. */
#define LEADERBOARD_MIN_COLS  52
#define LEADERBOARD_MIN_LINES (SCORES_TOP + 9)

void ui_draw_leaderboard(const ScoreTable *table, int highlight)
{
    size_t shown = table->count < SCORES_TOP ? table->count : SCORES_TOP;
    /* cím + üres sor + fejléc + elválasztó + sorok + üres sor + összesítő + megjegyzés */
    int top = (LINES - (int)(SCORES_TOP + 7)) / 2;
    char row_text[64];

    if (screen_too_small(LEADERBOARD_MIN_COLS, LEADERBOARD_MIN_LINES)) {
        return;
    }

    erase();
    draw_title(top, "R A N G L I S T A");

    if (table->count == 0) {
        draw_centered(top + 2, 0, COLS, "Meg nincs mentett eredmeny.", A_NORMAL);
    } else {
        draw_centered(top + 2, 0, COLS, " #   Pont  Hossz   Ido    Datum            ", A_BOLD);
        draw_centered(top + 3, 0, COLS, "-------------------------------------------", A_DIM);

        for (size_t i = 0; i < shown; i++) {
            const ScoreEntry *e = &table->entries[i];
            snprintf(row_text, sizeof row_text, "%2zu. %5d  %5d  %2d:%02d   %s ",
                     i + 1, e->score, e->length, e->seconds / 60, e->seconds % 60, e->date);
            draw_centered(top + 4 + (int)i, 0, COLS, row_text,
                          (int)i == highlight ? A_REVERSE | A_BOLD : A_NORMAL);
        }

        /* Strukturált összesítő: a tárolt eredmények száma, átlaga, legjobbja. */
        snprintf(row_text, sizeof row_text, "Mentett jatekok: %zu   Atlag: %.1f   Legjobb: %d",
                 table->count, scores_average(table), scores_best(table));
        draw_centered(top + 5 + SCORES_TOP, 0, COLS, row_text, A_NORMAL);
    }

    /* A top 10-en kívüli friss eredményt is jelezzük, ne tűnjön úgy, hogy elveszett. */
    if (highlight >= SCORES_TOP) {
        snprintf(row_text, sizeof row_text, "A legutobbi eredmeny a(z) %d. helyen van.",
                 highlight + 1);
        draw_centered(top + 6 + SCORES_TOP, 0, COLS, row_text, A_DIM);
    }

    draw_footer("Enter/Esc: vissza a menube");
    refresh();
}

/** A panel magassága: a legalsó sora az üzenet (lásd draw_panel). */
#define PANEL_LINES 18

/** A pontok közötti távolságok (oszlopban), a legnagyobbtól: amelyik elfér. */
static const int NODE_DX_CHOICES[] = { 8, 6, 4 };

void ui_draw_game(const GameState *gs, const GameStats *stats, const char *port_name,
                  const char *connection, const char *message)
{
    /* Amíg nem jött MAP üzenet (vagy megszakadt a kapcsolat), nincs pálya:
       csak a port, a kapcsolat állapota és az esetleges üzenet látszik. */
    if (gs->width == 0 || gs->height == 0) {
        erase();
        draw_centered(LINES / 2 - 1, 0, COLS, "Varakozas a kartyara...", A_BOLD);
        draw_centered(LINES / 2, 0, COLS, port_name, A_NORMAL);
        draw_centered(LINES / 2 + 1, 0, COLS, connection, A_NORMAL);
        if (message != NULL && message[0] != '\0') {
            draw_centered(LINES / 2 + 3, 0, COLS, message,
                          use_colors ? COLOR_PAIR(PAIR_MESSAGE) : A_BOLD);
        }
        draw_footer("Esc/q: menu");
        refresh();
        return;
    }

    /* A legnagyobb pont-távolságot választjuk, amivel a pálya és a panel
       elfér; ha egyik sem fér el, a legkisebbel jelezzük, mekkora hely kell. */
    size_t choices = sizeof NODE_DX_CHOICES / sizeof NODE_DX_CHOICES[0];
    BoardLayout layout = make_layout(gs, NODE_DX_CHOICES[choices - 1]);
    for (size_t i = 0; i < choices; i++) {
        BoardLayout candidate = make_layout(gs, NODE_DX_CHOICES[i]);
        if (candidate.width + 1 + PANEL_WIDTH <= COLS &&
            candidate.height + OVERLAY_MAX_LINES <= LINES) {
            layout = candidate;
            break;
        }
    }
    int need_cols = layout.width + 1 + PANEL_WIDTH;
    /* A pálya alatt az állapot-feliratnak is hely kell. */
    int board_lines = layout.height + OVERLAY_MAX_LINES;
    int need_lines = (board_lines > PANEL_LINES) ? board_lines : PANEL_LINES;

    if (screen_too_small(need_cols, need_lines)) {
        return;
    }

    erase();
    draw_board(gs, &layout);
    draw_panel(layout.width + 1, gs, stats, port_name, connection, message);
    refresh();
}
