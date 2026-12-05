/**
 * @file main.c
 * @brief A program belépési pontja: indítás, főciklus (poll), állapotgép.
 *
 * A főciklus egyetlen poll() hívással egyszerre figyeli a billentyűzetet
 * (stdin) és a soros portot, a poll() időkorlátja pedig az időzítő: legalább
 * TICK_MS ezredmásodpercenként lefut a handle_tick(). Így a program egy
 * szálon, blokkolás nélkül „párhuzamosan” kezeli mindhárom eseményforrást.
 */

/* A poll(), sigaction() és clock_gettime() POSIX függvények;
   -std=c11 mellett ezzel lesznek láthatók. */
#define _POSIX_C_SOURCE 200809L

#include "config.h"
#include "game_state.h"
#include "protocol.h"
#include "scores.h"
#include "serial.h"
#include "ui.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/** Az időzítő periódusa (ms): ilyen gyakran frissül a játékidő és (ha kell) a kép. */
#define TICK_MS 100

/** Ennyi ideig nem érkező adat után jelezzük, hogy „nincs adat” (ms). */
#define NO_DATA_TIMEOUT_MS 3000

/** Megszakadt kapcsolatnál ilyen gyakran próbáljuk újra megnyitni a portot (ms). */
#define RECONNECT_INTERVAL_MS 1000

/** A felületen megjelenő üzenet maximális hossza. */
#define MESSAGE_MAX 64

/** A poll() által figyelt fájlleírók indexei. */
enum { POLL_KEYBOARD, POLL_SERIAL, POLL_COUNT };

/**
 * Jelzés (Ctrl+C = SIGINT, kill = SIGTERM, bezárt terminál = SIGHUP)
 * érkezett, ki kell lépni.
 *
 * Ez az egyetlen globális változó a programban, és nem is lehet másképp:
 * a jelzéskezelő függvény nem kaphat paramétert, csak globálison keresztül
 * tud üzenni. A volatile sig_atomic_t típus garantálja, hogy az írása nem
 * szakadhat félbe, és a fordító nem „optimalizálja ki” az olvasását.
 */
static volatile sig_atomic_t stop_requested = 0;

/** Miért ért véget a főciklus – ez alapján írunk ki üzenetet kilépéskor. */
typedef enum {
    EXIT_REASON_QUIT,  /**< a felhasználó kilépett (q, Ctrl+C, bezárt terminál) */
    EXIT_REASON_ERROR  /**< rendszerhiba */
} ExitReason;

/** A kapcsolat állapota a kártyával. */
typedef enum {
    CONNECTION_OK,      /**< nyitva a port, és nemrég jött adat */
    CONNECTION_NO_DATA, /**< nyitva a port, de NO_DATA_TIMEOUT_MS óta nem jött semmi */
    CONNECTION_LOST     /**< a port megszűnt (pl. kihúzták a kártyát); újracsatlakozunk */
} ConnectionState;

/**
 * Az állapotgép állapotai: melyik képernyő látszik.
 * Szokásos sorrend: MENU → SETTINGS → PLAYING → GAME_OVER → LEADERBOARD → MENU.
 */
typedef enum {
    SCREEN_MENU,
    SCREEN_SETTINGS,
    SCREEN_PLAYING,
    SCREEN_GAME_OVER,
    SCREEN_LEADERBOARD
} AppScreen;

/** A program teljes állapota; a main()-ben él, a függvények pointerként kapják. */
typedef struct {
    AppScreen screen;                 /**< az állapotgép aktuális állapota */
    MenuItem menu_selected;           /**< a kijelölt menüpont */
    SettingsItem settings_selected;   /**< a kijelölt sor a Beállításokban */
    bool settings_changed;            /**< változott-e beállítás (kell-e CFG-t küldeni) */
    Config cfg;
    SerialPort port;
    GameState gs;
    GameStats stats;
    ScoreTable scores;                /**< az eredménytábla (a fájl tartalma a memóriában) */
    int last_rank;                    /**< a legutóbbi eredmény helye a táblában, vagy -1 */
    BoardState prev_state;     /**< az előző tick-beli állapot (játékidő-méréshez) */
    long long last_tick_ms;    /**< az előző tick időpontja */
    bool dirty;                /**< változott-e valami az utolsó kirajzolás óta */
    ConnectionState connection;  /**< a kapcsolat állapota */
    long long last_rx_ms;        /**< mikor jött utoljára teljes sor a kártyától */
    long long next_reconnect_ms; /**< mikor próbáljuk újra megnyitni a portot */
    bool config_pending;         /**< el kell küldeni a CFG-t, amint a kártya megszólal */
    char message[MESSAGE_MAX]; /**< a panel alján megjelenő utolsó üzenet */
    int error_code;            /**< az errno értéke, ha a főciklus hibával állt le */
} App;

/* ---------- Jelzéskezelés ---------- */

/**
 * @brief Jelzéskezelő: csak egy jelzőt állít be.
 *
 * Jelzéskezelőben szinte semmit nem szabad csinálni (pl. printf-et sem),
 * mert a program bármelyik pontján megszakíthat. A tényleges kilépést
 * a főciklus végzi, amikor észreveszi a jelzőt.
 *
 * @param signal_number A jelzés száma (nem használjuk).
 */
static void handle_stop_signal(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

/**
 * @brief Beállítja a SIGINT, SIGTERM és SIGHUP kezelőjét.
 *
 * Az sa_flags = 0 (nincs SA_RESTART) miatt a jelzés megszakítja a poll()-t
 * (EINTR hibával tér vissza), így a főciklus azonnal észreveszi a kilépést.
 *
 * @return 0 siker esetén, -1 hiba esetén.
 */
static int install_signal_handlers(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = handle_stop_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    /* SIGHUP: bezárták a terminálablakot – ilyenkor is rendben lépjünk ki. */
    if (sigaction(SIGINT, &sa, NULL) != 0 || sigaction(SIGTERM, &sa, NULL) != 0 ||
        sigaction(SIGHUP, &sa, NULL) != 0) {
        return -1;
    }
    return 0;
}

/* ---------- Segédfüggvények ---------- */

/**
 * @brief A jelenlegi idő ezredmásodpercben.
 *
 * CLOCK_MONOTONIC: egyenletesen nő, akkor sem ugrik, ha valaki átállítja
 * a rendszerórát – időtartam mérésére ez a megfelelő.
 *
 * @return Ezredmásodpercek egy tetszőleges kezdőponttól.
 */
static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/**
 * @brief Beállítja a felületen megjelenő üzenetet.
 * @param app  Az alkalmazás állapota.
 * @param text Az üzenet (ékezet nélkül, mert az ncurses jeleníti meg).
 */
static void set_message(App *app, const char *text)
{
    snprintf(app->message, sizeof app->message, "%s", text);
    app->dirty = true;
}

/**
 * @brief Elküld egy parancsot a kártyának; hibánál üzenetet jelenít meg.
 * @param app     Az alkalmazás állapota.
 * @param command A parancs (\n nélkül).
 */
static void send_command(App *app, const char *command)
{
    if (app->connection == CONNECTION_LOST) {
        set_message(app, "Nincs kapcsolat a kartyaval");
        return;
    }
    if (serial_write_line(&app->port, command) != 0) {
        char text[MESSAGE_MAX];
        snprintf(text, sizeof text, "Kuldes sikertelen: %s", command);
        set_message(app, text);
    }
}

/**
 * @brief Elküldi a beállításokat (CFG) a kártyának.
 * @param app Az alkalmazás állapota.
 */
static void send_config(App *app)
{
    char command[PROTOCOL_COMMAND_MAX];

    if (protocol_format_cfg_speed(app->cfg.speed, command, sizeof command) == 0) {
        send_command(app, command);
    }
    if (protocol_format_cfg_length(app->cfg.length, command, sizeof command) == 0) {
        send_command(app, command);
    }
}

/* ---------- Állapotgép: képernyőváltás ---------- */

/**
 * @brief Átvált egy másik képernyőre.
 *
 * Az előző képernyő üzenete törlődik, mert az új képernyőn már nem
 * lenne értelme (pl. egy régi „Kuldes sikertelen”).
 *
 * @param app    Az alkalmazás állapota.
 * @param screen Az új képernyő.
 */
static void go_to_screen(App *app, AppScreen screen)
{
    app->screen = screen;
    app->message[0] = '\0';
    app->dirty = true;
}

/**
 * @brief Új játékot indít: RESTART, majd START, és átvált a játéktérre.
 *
 * A RESTART azért kell, hogy a kártya mindig friss játékot kezdjen
 * (az új kezdőhosszal), akkor is, ha az előző véget ért vagy szünetel.
 *
 * @param app Az alkalmazás állapota.
 */
static void start_new_game(App *app)
{
    char command[PROTOCOL_COMMAND_MAX];

    if (protocol_format_command(CMD_RESTART, command, sizeof command) == 0) {
        send_command(app, command);
    }
    if (protocol_format_command(CMD_START, command, sizeof command) == 0) {
        send_command(app, command);
    }
    go_to_screen(app, SCREEN_PLAYING);
}

/**
 * @brief Elhagyja a játékteret a menü felé; futó játékot előtte szüneteltet.
 * @param app Az alkalmazás állapota.
 */
static void leave_game_to_menu(App *app)
{
    char command[PROTOCOL_COMMAND_MAX];

    if (app->gs.state == BOARD_RUNNING &&
        protocol_format_command(CMD_PAUSE, command, sizeof command) == 0) {
        send_command(app, command);
    }
    go_to_screen(app, SCREEN_MENU);
}

/**
 * @brief Elmenti a véget ért játék eredményét az eredménytáblába és a fájlba.
 *
 * A 0 pontos játékokat nem mentjük, hogy ne töltsék meg a listát.
 * A helyezést és a mentés sikerességét üzenetben jelezzük.
 *
 * @param app Az alkalmazás állapota.
 */
static void record_game_result(App *app)
{
    ScoreEntry entry;
    char text[MESSAGE_MAX];

    if (app->gs.score <= 0) {
        return;
    }
    scores_make_entry(&entry, app->gs.score, game_state_snake_length(&app->gs),
                      (int)(app->stats.play_time_ms / 1000));
    app->last_rank = scores_add(&app->scores, &entry);
    app->stats.best_score = scores_best(&app->scores);

    if (scores_save(&app->scores, app->cfg.scores_file) != 0) {
        snprintf(text, sizeof text, "Mentes sikertelen: %s", strerror(errno));
    } else if (app->last_rank == 0) {
        snprintf(text, sizeof text, "UJ REKORD! Eredmeny mentve.");
    } else if (app->last_rank > 0) {
        snprintf(text, sizeof text, "Eredmeny mentve: %d. hely", app->last_rank + 1);
    } else {
        snprintf(text, sizeof text, "Nem fert be a ranglistaba.");
    }
    set_message(app, text);
}

/**
 * @brief Reagál arra, ha a kártya szerint megváltozott a játék állapota.
 *
 * A kártya gombjaival is lehet játszani, ezért a Linux oldalnak követnie
 * kell, ha a kártyán indul el vagy ér véget egy játék.
 *
 * @param app       Az alkalmazás állapota.
 * @param old_state Az állapot az üzenet előtt.
 * @param new_state Az állapot az üzenet után.
 */
static void on_board_state_change(App *app, BoardState old_state, BoardState new_state)
{
    /* Csak a VÁLTÁSRA reagálunk: ha egy régi, már OVER állapotú keret jön
       be (pl. közvetlenül az új játék indítása után), az nem okoz váltást.
       Az UNKNOWN → OVER sem játék vége: ilyenkor a program úgy indult,
       hogy a kártyán már egy korábban véget ért játék állt. */
    if (new_state == BOARD_OVER && old_state != BOARD_OVER && old_state != BOARD_UNKNOWN) {
        if (app->screen == SCREEN_PLAYING) {
            go_to_screen(app, SCREEN_GAME_OVER);
        }
        /* Az eredményt akkor is mentjük, ha épp nem a játékteret nézzük
           (pl. a kártya gombjával folytatták a játékot). A go_to_screen()
           után hívjuk, mert az törölné a helyezésről szóló üzenetet. */
        record_game_result(app);
    }
    /* A kártyán indított játék: a menüből és a ranglistáról is a játéktérre
       váltunk. A Beállításokból nem, hogy ne vesszen el a félkész módosítás. */
    if (new_state == BOARD_RUNNING && old_state != BOARD_RUNNING &&
        (app->screen == SCREEN_MENU || app->screen == SCREEN_GAME_OVER ||
         app->screen == SCREEN_LEADERBOARD)) {
        go_to_screen(app, SCREEN_PLAYING);
    }
}

/* ---------- Billentyűkezelés képernyőnként ---------- */

/**
 * @brief Lépteti a kijelölést egy listában, körbefordulva.
 * @param current A jelenlegi index.
 * @param delta   +1 (le) vagy -1 (fel).
 * @param count   A lista hossza.
 * @return Az új index.
 */
static int wrap_index(int current, int delta, int count)
{
    return (current + delta + count) % count;
}

/**
 * @brief Billentyű a főmenüben.
 * @param app Az alkalmazás állapota.
 * @param key A billentyű.
 * @return false, ha ki kell lépni a programból.
 */
static bool handle_menu_key(App *app, UiKey key)
{
    switch (key) {
    case UI_KEY_UP:
        app->menu_selected = (MenuItem)wrap_index(app->menu_selected, -1, MENU_COUNT);
        break;
    case UI_KEY_DOWN:
        app->menu_selected = (MenuItem)wrap_index(app->menu_selected, +1, MENU_COUNT);
        break;
    case UI_KEY_SELECT:
    case UI_KEY_SPACE:
        switch (app->menu_selected) {
        case MENU_PLAY:
            start_new_game(app);
            break;
        case MENU_SETTINGS:
            app->settings_selected = SETTINGS_SPEED;
            app->settings_changed = false;
            go_to_screen(app, SCREEN_SETTINGS);
            break;
        case MENU_LEADERBOARD:
            go_to_screen(app, SCREEN_LEADERBOARD);
            break;
        case MENU_QUIT:
        case MENU_COUNT:
            return false;
        }
        return true;
    case UI_KEY_QUIT:
        return false;
    default:
        return true;
    }
    app->dirty = true;
    return true;
}

/**
 * @brief Megváltoztat egy számértéket a megadott határok között.
 * @param value A módosítandó érték.
 * @param delta +1 vagy -1.
 * @param min   A legkisebb érték.
 * @param max   A legnagyobb érték.
 * @return true, ha az érték változott.
 */
static bool adjust_value(int *value, int delta, int min, int max)
{
    int new_value = *value + delta;
    if (new_value < min || new_value > max) {
        return false;
    }
    *value = new_value;
    return true;
}

/**
 * @brief Kilép a Beállításokból; ha változott valami, elküldi a kártyának.
 * @param app Az alkalmazás állapota.
 */
static void leave_settings(App *app)
{
    go_to_screen(app, SCREEN_MENU);
    if (app->settings_changed) {
        send_config(app);
        /* A send_config() hibánál saját üzenetet állít be; csak akkor írjuk
           felül, ha nem volt hiba. */
        if (app->message[0] == '\0') {
            set_message(app, "Beallitasok elkuldve a kartyanak");
        }
    }
}

/**
 * @brief Billentyű a Beállítások képernyőn.
 * @param app Az alkalmazás állapota.
 * @param key A billentyű.
 */
static void handle_settings_key(App *app, UiKey key)
{
    int delta = 0;

    switch (key) {
    case UI_KEY_UP:
        app->settings_selected =
            (SettingsItem)wrap_index(app->settings_selected, -1, SETTINGS_COUNT);
        break;
    case UI_KEY_DOWN:
        app->settings_selected =
            (SettingsItem)wrap_index(app->settings_selected, +1, SETTINGS_COUNT);
        break;
    case UI_KEY_LEFT:
        delta = -1;
        break;
    case UI_KEY_RIGHT:
        delta = +1;
        break;
    case UI_KEY_SELECT:
        if (app->settings_selected == SETTINGS_BACK) {
            leave_settings(app);
        }
        return;
    case UI_KEY_BACK:
    case UI_KEY_QUIT:
        leave_settings(app);
        return;
    default:
        return;
    }

    if (app->settings_selected == SETTINGS_SPEED &&
        adjust_value(&app->cfg.speed, delta, CONFIG_SPEED_MIN, CONFIG_SPEED_MAX)) {
        app->settings_changed = true;
    } else if (app->settings_selected == SETTINGS_LENGTH &&
               adjust_value(&app->cfg.length, delta, CONFIG_LENGTH_MIN, CONFIG_LENGTH_MAX)) {
        app->settings_changed = true;
    }
    app->dirty = true;
}

/**
 * @brief Billentyű játék közben.
 * @param app Az alkalmazás állapota.
 * @param key A billentyű.
 */
static void handle_playing_key(App *app, UiKey key)
{
    char command[PROTOCOL_COMMAND_MAX];
    int result = -1;

    switch (key) {
    case UI_KEY_UP:    result = protocol_format_dir(DIR_UP, command, sizeof command); break;
    case UI_KEY_DOWN:  result = protocol_format_dir(DIR_DOWN, command, sizeof command); break;
    case UI_KEY_LEFT:  result = protocol_format_dir(DIR_LEFT, command, sizeof command); break;
    case UI_KEY_RIGHT: result = protocol_format_dir(DIR_RIGHT, command, sizeof command); break;
    case UI_KEY_SPACE:
        /* A szóköz attól függ, hol tart a játék: futó játékot szüneteltet
           (vagy folytat), egyébként elindít. */
        if (app->gs.state == BOARD_RUNNING || app->gs.state == BOARD_PAUSED) {
            result = protocol_format_command(CMD_PAUSE, command, sizeof command);
        } else {
            result = protocol_format_command(CMD_START, command, sizeof command);
        }
        break;
    case UI_KEY_RESTART:
        result = protocol_format_command(CMD_RESTART, command, sizeof command);
        break;
    case UI_KEY_BACK:
    case UI_KEY_QUIT:
        leave_game_to_menu(app);
        return;
    default:
        return;
    }

    if (result == 0) {
        send_command(app, command);
    }
}

/**
 * @brief Billentyű a játék vége képernyőn.
 * @param app Az alkalmazás állapota.
 * @param key A billentyű.
 */
static void handle_game_over_key(App *app, UiKey key)
{
    switch (key) {
    case UI_KEY_SPACE:
    case UI_KEY_RESTART:
        start_new_game(app);
        break;
    case UI_KEY_SELECT:
        go_to_screen(app, SCREEN_LEADERBOARD);
        break;
    case UI_KEY_BACK:
    case UI_KEY_QUIT:
        go_to_screen(app, SCREEN_MENU);
        break;
    default:
        break;
    }
}

/**
 * @brief Billentyű a ranglistán.
 * @param app Az alkalmazás állapota.
 * @param key A billentyű.
 */
static void handle_leaderboard_key(App *app, UiKey key)
{
    if (key == UI_KEY_SELECT || key == UI_KEY_BACK || key == UI_KEY_QUIT ||
        key == UI_KEY_SPACE) {
        go_to_screen(app, SCREEN_MENU);
    }
}

/**
 * @brief Egy billentyű feldolgozása: az aktuális képernyő kezelőjéhez irányítja.
 * @param app Az alkalmazás állapota.
 * @param key A billentyű.
 * @return false, ha ki kell lépni a programból; egyébként true.
 */
static bool handle_key(App *app, UiKey key)
{
    if (key == UI_KEY_RESIZE) {
        app->dirty = true; /* új méret: bármelyik képernyőt újra kell rajzolni */
        return true;
    }

    switch (app->screen) {
    case SCREEN_MENU:
        return handle_menu_key(app, key);
    case SCREEN_SETTINGS:
        handle_settings_key(app, key);
        break;
    case SCREEN_PLAYING:
        handle_playing_key(app, key);
        break;
    case SCREEN_GAME_OVER:
        handle_game_over_key(app, key);
        break;
    case SCREEN_LEADERBOARD:
        handle_leaderboard_key(app, key);
        break;
    }
    return true;
}

/* ---------- Eseménykezelők ---------- */

/**
 * @brief Feldolgozza az összes várakozó billentyűt.
 *
 * Minden ciklusban meghívjuk, nem csak ha a poll() jelzett a stdin-en:
 * az ncurses maga is pufferelhet bájtokat (pl. egy nyílbillentyű
 * jelsorozatából), és az ablak átméretezését (KEY_RESIZE) is így kapjuk meg.
 *
 * @param app Az alkalmazás állapota.
 * @return false, ha ki kell lépni; egyébként true.
 */
static bool handle_keyboard(App *app)
{
    UiKey key;
    while ((key = ui_read_key()) != UI_KEY_NONE) {
        if (!handle_key(app, key)) {
            return false;
        }
    }
    return true;
}

/**
 * @brief Beolvassa a soros porton érkezett adatot, és feldolgozza a teljes sorokat.
 * @param app Az alkalmazás állapota.
 * @return false, ha a kapcsolat megszakadt; egyébként true.
 */
static bool handle_serial(App *app)
{
    char line[SERIAL_BUFFER_SIZE];

    if (serial_read(&app->port) == SERIAL_READ_DISCONNECTED) {
        return false;
    }
    while (serial_next_line(&app->port, line, sizeof line)) {
        BoardState old_state = app->gs.state;

        /* Ha a kártya hosszabb csend után szólal meg, lehet, hogy közben
           újraindult (és elfelejtette a beállításainkat): küldjük újra.
           Az állapotot azonnal OK-ra állítjuk (nem várunk a tickre), különben
           a kártya CFG-re küldött válaszsorai újra és újra CFG-küldést
           váltanának ki – végtelen „pingpong” lenne. */
        if (app->connection == CONNECTION_NO_DATA) {
            app->config_pending = true;
            app->connection = CONNECTION_OK;
        }
        /* Hibás sor is azt jelenti, hogy a kártya él, ezért már itt frissítjük. */
        app->last_rx_ms = now_ms();

        if (protocol_parse_line(&app->gs, line) != PROTOCOL_OK) {
            set_message(app, "Hibas uzenet eldobva");
            continue;
        }
        app->dirty = true;
        /* A beállításokat csak akkor küldjük, amikor már biztosan figyel a
           kártya: ha a port megnyitása után azonnal küldenénk, egy épp
           bekapcsoló kártya elveszítené (a szimulátor is eldobja, ami a
           megnyitása előtt érkezett). */
        if (app->config_pending) {
            app->config_pending = false;
            send_config(app);
        }
        if (app->gs.state != old_state) {
            on_board_state_change(app, old_state, app->gs.state);
        }
    }
    if (app->gs.score > app->stats.best_score) {
        app->stats.best_score = app->gs.score;
    }
    return true;
}

/* ---------- Kapcsolatfigyelés ---------- */

/**
 * @brief Megszakadt a kapcsolat: lezárja a portot, és elindítja az újracsatlakozást.
 *
 * A programból nem lépünk ki: a kártya kihúzása után a felület megmarad,
 * és ha a kártyát visszadugják, a try_reconnect() magától újra megnyitja
 * a portot. A játékállapotot töröljük, mert a kártya újraindulhat, és
 * a régi kép már nem érvényes.
 *
 * @param app Az alkalmazás állapota.
 * @param now A jelenlegi idő (ms).
 */
static void handle_disconnect(App *app, long long now)
{
    serial_close(&app->port);
    game_state_init(&app->gs);
    app->connection = CONNECTION_LOST;
    app->next_reconnect_ms = now + RECONNECT_INTERVAL_MS;
    set_message(app, "Kapcsolat megszakadt, ujracsatlakozas...");
}

/**
 * @brief Megszakadt kapcsolatnál időnként megpróbálja újra megnyitni a portot.
 * @param app Az alkalmazás állapota.
 * @param now A jelenlegi idő (ms).
 */
static void try_reconnect(App *app, long long now)
{
    if (app->connection != CONNECTION_LOST || now < app->next_reconnect_ms) {
        return;
    }
    if (serial_open(&app->port, app->cfg.port) != 0) {
        app->next_reconnect_ms = now + RECONNECT_INTERVAL_MS;
        return;
    }
    app->connection = CONNECTION_OK;
    app->last_rx_ms = now;
    /* Az újraindult kártya az alapbeállításaival indul, ezért újraküldjük
       a miénket – amint megjön tőle az első üzenet (lásd handle_serial). */
    app->config_pending = true;
    set_message(app, "Kartya ujra csatlakoztatva");
}

/**
 * @brief Frissíti a kapcsolat állapotát (OK / nincs adat); változáskor újrarajzol.
 * @param app Az alkalmazás állapota.
 * @param now A jelenlegi idő (ms).
 */
static void update_connection_state(App *app, long long now)
{
    if (app->connection == CONNECTION_LOST) {
        return;
    }
    ConnectionState state =
        (now - app->last_rx_ms > NO_DATA_TIMEOUT_MS) ? CONNECTION_NO_DATA : CONNECTION_OK;
    if (state != app->connection) {
        app->connection = state;
        app->dirty = true;
    }
}

/**
 * @brief A kapcsolat állapota szövegesen (ékezet nélkül, a felülethez).
 * @param state Az állapot.
 * @return Statikus sztring.
 */
static const char *connection_label(ConnectionState state)
{
    switch (state) {
    case CONNECTION_OK:      return "OK";
    case CONNECTION_NO_DATA: return "nincs adat";
    case CONNECTION_LOST:    return "megszakadt";
    }
    return "?";
}

/**
 * @brief Felirat a menü aljára a kártya állapotáról.
 * @param app    Az alkalmazás állapota.
 * @param buf    Ide kerül a szöveg.
 * @param size   A buf mérete.
 */
static void format_board_status(const App *app, char *buf, size_t size)
{
    if (app->connection != CONNECTION_OK) {
        snprintf(buf, size, "Kartya: %s (%s)", connection_label(app->connection), app->cfg.port);
    } else if (app->gs.state == BOARD_UNKNOWN) {
        snprintf(buf, size, "Kartya: varakozas... (%s)", app->cfg.port);
    } else {
        snprintf(buf, size, "Kartya: %s (%s)", protocol_state_name(app->gs.state),
                 app->cfg.port);
    }
}

/**
 * @brief Kirajzolja az aktuális képernyőt.
 * @param app Az alkalmazás állapota.
 */
static void draw_screen(const App *app)
{
    char status[MESSAGE_MAX + CONFIG_PATH_MAX];

    switch (app->screen) {
    case SCREEN_MENU:
        format_board_status(app, status, sizeof status);
        ui_draw_menu(app->menu_selected, status, app->message);
        break;
    case SCREEN_SETTINGS:
        ui_draw_settings(&app->cfg, app->settings_selected);
        break;
    case SCREEN_PLAYING:
    case SCREEN_GAME_OVER:
        ui_draw_game(&app->gs, &app->stats, app->cfg.port,
                     connection_label(app->connection), app->message);
        break;
    case SCREEN_LEADERBOARD:
        ui_draw_leaderboard(&app->scores, app->last_rank);
        break;
    }
}

/**
 * @brief Az időzítő eseménye: játékidő mérése és (ha kell) újrarajzolás.
 *
 * Az újrarajzolást nem minden beérkező sornál végezzük, hanem legfeljebb
 * tickenként egyszer: egy keret 5 sorból áll, fölösleges ötször rajzolni.
 *
 * @param app Az alkalmazás állapota.
 * @param now A jelenlegi idő (ms).
 */
static void handle_tick(App *app, long long now)
{
    BoardState state = app->gs.state;

    /* Új játék kezdődött: nullázzuk a játékidőt. */
    if (state == BOARD_READY && app->prev_state != BOARD_READY) {
        app->stats.play_time_ms = 0;
        app->dirty = true;
    }
    /* Az időt csak akkor számoljuk, ha a játék fut (szünetben nem). */
    if (state == BOARD_RUNNING) {
        long long old_seconds = app->stats.play_time_ms / 1000;
        app->stats.play_time_ms += now - app->last_tick_ms;
        if (app->stats.play_time_ms / 1000 != old_seconds) {
            app->dirty = true;
        }
    }
    app->prev_state = state;
    app->last_tick_ms = now;

    update_connection_state(app, now);
    try_reconnect(app, now);

    if (app->dirty) {
        draw_screen(app);
        app->dirty = false;
    }
}

/* ---------- Főciklus ---------- */

/**
 * @brief A főciklus: eseményekre vár, és a megfelelő kezelőt hívja.
 * @param app Az alkalmazás állapota.
 * @return Miért ért véget a ciklus.
 */
static ExitReason run_main_loop(App *app)
{
    struct pollfd fds[POLL_COUNT] = {
        [POLL_KEYBOARD] = { .fd = STDIN_FILENO, .events = POLLIN },
        [POLL_SERIAL] = { .fd = app->port.fd, .events = POLLIN },
    };
    long long next_tick = now_ms() + TICK_MS;

    app->last_tick_ms = now_ms();
    handle_tick(app, app->last_tick_ms); /* az első kép azonnal megjelenik */

    while (!stop_requested) {
        /* A port fájlleírója újracsatlakozáskor megváltozhat; megszakadt
           kapcsolatnál -1, amit a poll() egyszerűen figyelmen kívül hagy. */
        fds[POLL_SERIAL].fd = app->port.fd;

        /* Annyit várunk, amennyi a következő tickig hátravan – így a poll()
           az időzítő szerepét is betölti. */
        long long timeout = next_tick - now_ms();
        if (timeout < 0) {
            timeout = 0;
        }

        int ready = poll(fds, POLL_COUNT, (int)timeout);
        if (ready < 0 && errno != EINTR) {
            /* Elmentjük, mert a kilépésig más hívások felülírhatják az errno-t. */
            app->error_code = errno;
            return EXIT_REASON_ERROR;
        }
        /* EINTR: jelzés szakította meg a poll()-t – Ctrl+C esetén a while
           feltétele lép ki, ablak-átméretezésnél a KEY_RESIZE-t az alábbi
           handle_keyboard() olvassa ki. */

        if (!handle_keyboard(app)) {
            return EXIT_REASON_QUIT;
        }
        if (ready > 0 && fds[POLL_SERIAL].fd >= 0 &&
            (fds[POLL_SERIAL].revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL))) {
            if (!handle_serial(app)) {
                handle_disconnect(app, now_ms());
            }
        }

        long long now = now_ms();
        if (now >= next_tick) {
            handle_tick(app, now);
            /* Ha valamiért nagyon lemaradtunk, nem próbáljuk „behozni” a tickeket. */
            next_tick = (now - next_tick > TICK_MS) ? now + TICK_MS : next_tick + TICK_MS;
        }
    }
    return EXIT_REASON_QUIT;
}

/**
 * @brief Tipp a felhasználónak, ha a port nem nyitható meg.
 * @param error_code Az errno értéke.
 * @return Statikus sztring, vagy NULL, ha nincs külön tipp.
 */
static const char *port_error_hint(int error_code)
{
    switch (error_code) {
    case ENOENT:
        return "Nincs ilyen eszköz. Csatlakoztatva van a kártya? (ls /dev/ttyACM* /dev/ttyUSB*)\n"
               "Szimulátorral: előbb indítsd el a socat-ot és a fake_board.py-t (lásd README).";
    case EACCES:
        return "Nincs jogosultság a port megnyitásához. Soros porthoz add hozzá magad\n"
               "a dialout csoporthoz: sudo usermod -aG dialout $USER (utána jelentkezz ki és be).";
    case ENOTTY:
    case EISDIR:
        return "Ez nem soros port. A -p kapcsolónak a kártya eszközfájlját add meg, pl. /dev/ttyACM0.";
    case EBUSY:
        return "A portot most egy másik program használja (pl. picocom). Zárd be, és próbáld újra.";
    default:
        return NULL;
    }
}

/**
 * @brief A program belépési pontja.
 * @param argc A parancssori argumentumok száma.
 * @param argv A parancssori argumentumok.
 * @return EXIT_SUCCESS sikeres futás (vagy -h) esetén, EXIT_FAILURE hibánál.
 */
int main(int argc, char *argv[])
{
    App app;

    /* Minden mezőt nullázunk (pl. a statisztikát), utána állítjuk be a valódi kezdőértékeket. */
    memset(&app, 0, sizeof app);
    config_set_defaults(&app.cfg);
    game_state_init(&app.gs);
    scores_init(&app.scores);
    app.last_rank = -1;
    app.screen = SCREEN_MENU;
    app.menu_selected = MENU_PLAY;
    app.prev_state = BOARD_UNKNOWN;
    app.dirty = true;

    switch (config_parse_args(&app.cfg, argc, argv)) {
    case CONFIG_HELP:
        return EXIT_SUCCESS;
    case CONFIG_ERROR:
        return EXIT_FAILURE;
    case CONFIG_OK:
        break;
    }

    /* Az eredménytáblát az ncurses előtt töltjük be, hogy egy esetleges
       hibaüzenet a normál terminálon jelenjen meg. Ha nem sikerül, a program
       üres táblával fut tovább – a játékhoz nincs rá szükség. */
    size_t skipped_lines = 0;
    if (scores_load(&app.scores, app.cfg.scores_file, &skipped_lines) != 0) {
        fprintf(stderr, "Figyelem: nem sikerült beolvasni az eredménytáblát: %s: %s\n",
                app.cfg.scores_file, strerror(errno));
    }
    app.stats.best_score = scores_best(&app.scores);
    if (skipped_lines > 0) {
        char text[MESSAGE_MAX];
        snprintf(text, sizeof text, "%zu hibas sor kihagyva az eredmenytablabol",
                 skipped_lines);
        set_message(&app, text);
    }

    /* A jelzéskezelőt az ncurses ELŐTT állítjuk be, különben az ncurses
       a sajátját telepítené a Ctrl+C-re. */
    if (install_signal_handlers() != 0) {
        perror("sigaction");
        return EXIT_FAILURE;
    }
    /* A portot is az ncurses előtt nyitjuk meg, hogy a hibaüzenet normál
       terminálon jelenjen meg, ne a teljes képernyős felületen. */
    if (serial_open(&app.port, app.cfg.port) != 0) {
        int error_code = errno;
        const char *hint = port_error_hint(error_code);
        fprintf(stderr, "Nem sikerült megnyitni a portot: %s: %s\n",
                app.cfg.port, strerror(error_code));
        if (hint != NULL) {
            fprintf(stderr, "%s\n", hint);
        }
        return EXIT_FAILURE;
    }
    app.connection = CONNECTION_OK;
    app.last_rx_ms = now_ms(); /* induláskor NO_DATA_TIMEOUT_MS türelmi idő */
    app.config_pending = true; /* a CFG az első beérkező üzenetre megy ki */
    if (ui_init() != 0) {
        fprintf(stderr, "Nem sikerült elindítani a felületet (ncurses).\n");
        serial_close(&app.port);
        return EXIT_FAILURE;
    }

    ExitReason reason = run_main_loop(&app);

    /* Minden kilépési úton (q, Ctrl+C, bezárt terminál, hiba) ide jutunk,
       így a terminál biztosan visszaáll. Az üzeneteket az endwin() UTÁN
       írjuk ki, különben eltűnnének a felülettel együtt. */
    ui_shutdown();
    serial_close(&app.port);

    switch (reason) {
    case EXIT_REASON_ERROR:
        fprintf(stderr, "Hiba a főciklusban (poll): %s\n", strerror(app.error_code));
        return EXIT_FAILURE;
    case EXIT_REASON_QUIT:
        break;
    }
    printf("Viszlát! Rekord: %d pont\n", app.stats.best_score);
    return EXIT_SUCCESS;
}
