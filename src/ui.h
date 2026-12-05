/**
 * @file ui.h
 * @brief ncurses felület: menü, beállítások, játéktér, statisztika panel, ranglista.
 *
 * Csak ez a modul hív ncurses függvényeket. A billentyűket is ez olvassa be,
 * és UiKey értékekké alakítja, így a main.c-nek nem kell ismernie az
 * ncurses billentyűkódjait (KEY_UP stb.).
 *
 * A felület szövegei szándékosan ékezet nélküliek: a -lncurses (nem széles
 * karakteres) könyvtár az UTF-8 ékezetes betűket hibásan jelenítené meg.
 */

#ifndef UI_H
#define UI_H

#include "config.h"
#include "game_state.h"
#include "scores.h"

/** A főmenü pontjai, a megjelenés sorrendjében. */
typedef enum {
    MENU_PLAY,
    MENU_SETTINGS,
    MENU_LEADERBOARD,
    MENU_QUIT,
    MENU_COUNT /**< a menüpontok száma (nem menüpont) */
} MenuItem;

/** A Beállítások képernyő sorai, a megjelenés sorrendjében. */
typedef enum {
    SETTINGS_SPEED,
    SETTINGS_LENGTH,
    SETTINGS_BACK,
    SETTINGS_COUNT /**< a sorok száma (nem sor) */
} SettingsItem;

/** A felület által felismert billentyűk. */
typedef enum {
    UI_KEY_NONE,    /**< nincs több leütött billentyű */
    UI_KEY_UP,      /**< fel nyíl vagy w */
    UI_KEY_DOWN,    /**< le nyíl vagy s */
    UI_KEY_LEFT,    /**< bal nyíl vagy a */
    UI_KEY_RIGHT,   /**< jobb nyíl vagy d */
    UI_KEY_SPACE,   /**< szóköz */
    UI_KEY_SELECT,  /**< Enter */
    UI_KEY_RESTART, /**< r */
    UI_KEY_BACK,    /**< Esc */
    UI_KEY_QUIT,    /**< q */
    UI_KEY_RESIZE,  /**< átméretezték a terminált */
    UI_KEY_OTHER    /**< egyéb, nem használt billentyű */
} UiKey;

/**
 * @brief Elindítja az ncurses-t (teljes képernyős mód).
 *
 * A jelzéskezelőket (Ctrl+C) ELŐTTE kell beállítani: az ncurses csak akkor
 * telepíti a sajátját, ha még nincs beállítva semmi.
 *
 * @return 0 siker esetén, -1 hiba esetén.
 */
int ui_init(void);

/**
 * @brief Leállítja az ncurses-t, és visszaállítja a terminált. Többször is hívható.
 */
void ui_shutdown(void);

/**
 * @brief Kiolvas egy leütött billentyűt. Nem blokkol.
 *
 * Ciklusban kell hívni, amíg UI_KEY_NONE-t nem ad, mert egyszerre több
 * billentyű is várakozhat.
 *
 * @return A billentyű, vagy UI_KEY_NONE, ha nincs több.
 */
UiKey ui_read_key(void);

/**
 * @brief Kirajzolja a főmenüt.
 * @param selected A kijelölt menüpont.
 * @param status   Állapotsor a képernyő alján (pl. a kártya állapota).
 * @param message  Utolsó üzenet; NULL vagy "" ha nincs.
 */
void ui_draw_menu(MenuItem selected, const char *status, const char *message);

/**
 * @brief Kirajzolja a Beállítások képernyőt.
 * @param cfg      Az aktuális beállítások.
 * @param selected A kijelölt sor.
 */
void ui_draw_settings(const Config *cfg, SettingsItem selected);

/**
 * @brief Kirajzolja a ranglistát (top SCORES_TOP) és egy összesítő sort.
 * @param table     Az eredménytábla (rendezett).
 * @param highlight A kiemelendő sor indexe (a legutóbbi eredmény), vagy -1.
 */
void ui_draw_leaderboard(const ScoreTable *table, int highlight);

/**
 * @brief Kirajzolja a játékteret és a statisztika panelt.
 * @param gs         A kártyától kapott játékállapot.
 * @param stats      A Linux oldalon mért statisztika.
 * @param port_name  A soros port neve (a panelen jelenik meg).
 * @param connection A kapcsolat állapota szövegesen (pl. "OK", "megszakadt").
 * @param message    Utolsó üzenet (pl. hiba) a panel alján; NULL vagy "" ha nincs.
 */
void ui_draw_game(const GameState *gs, const GameStats *stats, const char *port_name,
                  const char *connection, const char *message);

#endif /* UI_H */
