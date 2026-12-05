# Integrációs terv: Linux program ↔ kártya firmware

Kígyós játék – *Beágyazott Linux és platformjai* (VIMIAC19) házi feladat.

- **Linux program:** a `hazi/src/` mappa (ncurses felület, soros port).
- **Firmware:** a `bszf-kigyos-jatek/` mappa (STK3700, EFM32GG990F1024,
  Simplicity Studio, Gecko SDK 4.5.1).

**Döntések:**

- A játéklogika a **kártyán** marad.
- A pálya formátuma a **firmware-é**: 8×3 pont, a kígyó a pontok közötti
  szakaszokon halad, a pálya szélén átjár a túloldalra.
- A pontos protokollt a [protokoll.md](protokoll.md) rögzíti; eltérés esetén
  az a mérvadó.

## A firmware jelenlegi állapota

| Terület | Jelenleg |
|---|---|
| Pálya | 8×3 pont, 37 szakasz (21 vízszintes, 16 függőleges); a kígyó a szegmens-LCD alsó 7 karakterén jelenik meg |
| Étel | egy szakasz; a kígyó akkor eszi meg, ha végigmegy rajta |
| Fal | nincs; a pálya szélén a kígyó a túloldalon jön vissza |
| Irányítás | érintőcsúszka: bal oldal = balra, jobb oldal = jobbra fordulás (a kígyóhoz képest) |
| Pont | a kígyó hossza (`snakeLength`), a felső számkijelzőn |
| Sebesség, kezdőhossz | fix: `#define STEP_SPEED 500` (`game.h`); a kezdőhossz mindig 1 |
| Játékciklus | blokkoló: a `game()` a `Delay(500)`-zal vár a lépések között |
| Játék vége | a `game_over_blink()` vég nélkül villog; újraindítás csak reset gombbal |
| Soros kommunikáció | **nincs**: nincs UART komponens, a VCOM ki van kapcsolva (`config/sl_board_control_config.h`: `SL_BOARD_ENABLE_VCOM 0`) |
| Gombok | a BTN0 be van állítva, de a kód nem használja |

## A) Közös protokoll

Szöveges sorok, mindegyik `\n`-re végződik. Soros port: 115200 baud, 8N1,
raw mód. Koordináták: x = oszlop (0–7), y = sor (0–2).

| Irány | Üzenet | Jelentés |
|---|---|---|
| kártya → Linux | `MAP 8 3` | a pálya pontjainak száma |
| kártya → Linux | `SNAKE x,y x,y ...` | a kígyó pontjai, a fej elöl |
| kártya → Linux | `FOOD x1,y1 x2,y2` | az étel szakasza (két szomszédos pont) |
| kártya → Linux | `SCORE <n>` | a megevett ételek száma (lásd E/1) |
| kártya → Linux | `STATE READY\|RUNNING\|PAUSED\|OVER` | játékállapot |
| Linux → kártya | `DIR L\|R\|U\|D` | abszolút irány; a visszafordulást a kártya figyelmen kívül hagyja |
| Linux → kártya | `START` / `PAUSE` / `RESTART` | vezérlés |
| Linux → kártya | `CFG SPEED <n>` / `CFG LENGTH <n>` | sebesség 1–10, kezdőhossz 1–5 (lásd E/2) |

A kártya **minden lépés és minden állapotváltás után** elküldi a teljes
keretet (MAP, SNAKE, FOOD, SCORE, STATE). Ha a játék nem fut, másodpercenként
újraküldi, így egy később induló Linux program is megkapja. Az ismeretlen
vagy hibás sort mindkét oldal eldobja.

Példa keretre (a kezdő kígyó a középső sorban, jobbra halad):

```
MAP 8 3
SNAKE 1,1 0,1
FOOD 2,0 2,1
SCORE 0
STATE READY
```

## B) A firmware változtatásai (`bszf-kigyos-jatek/`)

1. **Soros port bekapcsolása.**
   - Simplicity Studióban fel kell venni az UART-kezelő komponenst
     (`emlib_usart` vagy `iostream_usart`).
   - Engedélyezni kell a virtuális COM portot:
     `config/sl_board_control_config.h` → `SL_BOARD_ENABLE_VCOM 1`.
   - Ellenőrizendő a kártya leírásában, melyik UART-on és lábakon van a
     VCOM (az STK3700-on várhatóan UART0, PE0/PE1, engedélyező láb: PF7).
2. **Új UART modul** (`uart.c/.h`):
   - 115200 baud, 8N1;
   - a beérkező bájtok megszakításból egy körpufferbe kerülnek, és csak a
     teljes (`\n`-re végződő) sorok kerülnek feldolgozásra;
   - `uart_send_line()` a küldéshez.
3. **Új protokoll modul:** a parancsok feldolgozása, a hibás vagy ismeretlen
   sor eldobása, és a kimenő keret összeállítása.
4. **Nem blokkoló játékciklus** (ez a legnagyobb változás):
   - a blokkoló `game()` helyett egy `game_tick()` függvény kell, amit az
     `app_process_action()` minden körben meghív;
   - az időzítés az `msTicks` számlálóval történjen, ne `Delay()`-jel, mert
     a `Delay()` alatt a kártya nem tud parancsot fogadni;
   - a végtelen ciklusú `game_over_blink()` helyett a villogás is tickből
     menjen.
5. **Állapotgép:** READY → RUNNING ⇄ PAUSED → OVER → (RESTART) → READY.
6. **Beállítható sebesség és kezdőhossz.** A `STEP_SPEED` helyére változó
   kerül, és a `game_start_init()` a beállított hosszal indítsa a kígyót.
   Mindkettő a `CFG` üzenettel módosítható.
7. **Abszolút irány a Linux felől:** a `DIR U/D/L/R` közvetlenül beállítja a
   `direction` változót, kivéve a visszafordulást. A csúszka relatív
   fordulása változatlanul működik.
8. **A kártya gombjai** (a „kártyáról is irányítható” követelményhez):
   - BTN0 = indítás/szünet (már be van állítva, csak használni kell);
   - BTN1 = újrakezdés (fel kell venni).

   Enélkül a kártyán csak kormányozni lehetne, elindítani nem.
9. **Apró javítások:**
   - a `game_init()` deklarálva van a `game.h`-ban, de nincs megírva
     (a `game_start_init()` létezik helyette);
   - a `new_food()` darabszámot ad vissza `bool`-ként;
   - az UART megszakítás és a főciklus által közösen használt változók
     legyenek `volatile`-ok.

## C) A Linux program változtatásai (`src/`, `tools/`)

1. **`game_state.h`:** az étel két pont lesz (szakasz); a hossz a szakaszok
   száma (pontok − 1).
2. **`protocol.c`:**
   - a `FOOD` feldolgozása két ponttal;
   - a két pontnak szomszédosnak kell lennie (vagy a pálya szélén átjárónak);
   - minden pont a pályán belül legyen.
3. **`ui.c`: új, az LCD-t utánzó kirajzolás.**
   - Pontok, köztük vízszintes és függőleges szakaszok, kb. 6 oszlopos és
     3 soros közökkel, hogy a 8×3-as pálya ne legyen apró.
   - A fej kiemelve, az étel szakasza más színnel.
   - A pálya szélén átjáró szakasz nem rajzolódik ki, ahogy a kártyán sem.
   - A minimális terminálméret ehhez igazodik.
4. **`config.h`:** új tartományok és alapértékek a sebességhez és a
   kezdőhosszhoz (lásd E/2).
5. **`main.c`:** csak apró igazítás (a hossz kijelzése). Az állapotgép, a
   mentés és az újracsatlakozás változatlan marad.
6. **`tools/fake_board.py`:** a firmware szabályai szerint működjön:
   - 8×3 pont, átjárás, szakasz-étel, a firmware-rel azonos pont- és
     hosszszámítás, a fenti állapotgép és `CFG` tartományok;
   - **új:** a szimulátor ablakában billentyűvel utánozható a csúszka
     (balra/jobbra fordulás) és a BTN0/BTN1, így a „kártyáról irányítás”
     kártya nélkül is tesztelhető.
7. **Dokumentáció:** a `CLAUDE.md` protokoll-táblázata és ütemterve, a
   `README.md`, majd a LaTeX-dokumentáció.

## D) Követelmények a változtatás után

| Követelmény | Állapot |
|---|---|
| Pszeudo-párhuzamos működés, kapcsolók, help, fájlkezelés, menü, ranglista, kommentek | ✅ kész, a változás nem érinti |
| Kommunikáció beágyazott rendszerrel | ⚠️ a B1–B3 pontok után |
| Játéktér és kígyó a Linux programban | ⚠️ a C1–C3 pontok után (új pályaformátum) |
| Irányítás Linuxról **és** a kártyáról | ⚠️ a B7–B8 pontok után (`DIR`, csúszka, gombok) |
| Konfigurálás kapcsolókkal → `CFG` | ⚠️ a B6 és a C4 pontok után |
| Játékstatisztika a Linux oldalon | ✅ kész (pont, hossz, idő, rekord) |
| Verziókezelés | ❌ nyitott: `git init`, GitHub, lépésenkénti commitok |

## E) Döntések (2026-12-04)

1. **Pont:** a megevett ételek száma, 0-ról indul. Így a kezdőhossz
   beállítása nem torzítja a ranglistát. A kártya felső számkijelzője is
   ezt mutatja (eddig a kígyó hosszát mutatta).
2. **CFG tartományok:**
   - sebesség 1–10, alapérték 5; lépésidő = 800 − (sebesség − 1) · 650 / 9 ms
     (1 = 800 ms, 5 = 512 ms, 10 = 150 ms);
   - kezdőhossz 1–5 szakasz, alapérték 1 (mint eddig a firmware-ben).
3. **Gombok:** BTN0 = indítás / szünet / folytatás, BTN1 = újrakezdés.
4. **A firmware részt** (B pontok) mi írjuk meg, a Linux oldal után.
   Fordítás és feltöltés Simplicity Studióval.

## F) Javasolt sorrend

1. ✅ A protokoll (A) és a döntések (E) rögzítése: [protokoll.md](protokoll.md).
2. ✅ A Linux oldal és a szimulátor átírása (C). Így a firmware UART-része egy
   működő ellenpárral tesztelhető.
3. ✅ A firmware változtatásai (B), a `bszf-kigyos-jatek` repó `uart-protokoll`
   ágán. Kártyán még nem tesztelve; első próba `picocom`-mal:
   `picocom -b 115200 --echo --omap crcrlf /dev/ttyACM0`.
4. Közös teszt az igazi kártyával: `./snake -p /dev/ttyACM0`.
5. Közben: git repó és GitHub, majd a README és a dokumentáció.
