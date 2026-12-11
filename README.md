# Kígyós játék – STK3700 és Linux

Házi feladat a *Beágyazott Linux és platformjai* (VIMIAC19) tárgyhoz.

A kígyós játék az **STK3700 fejlesztőkártyán** fut: a kígyót a kártya
szegmens-LCD-je mutatja, és a kártya érintőcsúszkájával és gombjaival
irányítható. A **Linux oldali program** soros porton kapcsolódik a
kártyához, és:

- megjeleníti a játékteret és a kígyót (ncurses, a kártya LCD-jét utánozva);
- billentyűzetről is irányítja a játékot;
- statisztikát mutat (pontszám, hossz, játékidő, rekord);
- menüből és parancssori kapcsolókkal is beállítható (sebesség, kezdőhossz);
- elmenti az eredményeket, és rendezett ranglistát mutat.

A játéklogika a kártyán fut, a Linux program megjelenít és parancsokat küld.

## Készítők

| Rész | Készítő |
|---|---|
| Linux oldali program, protokoll, szimulátor, tesztek | Stankovics Márk |
| Firmware: játéklogika, LCD, csúszka, gombok | Horváth Mátyás |
| Firmware: soros kommunikáció és állapotgép | Stankovics Márk, Horváth Mátyás |

## Tartalom

```
kigyos-jatek-linux/
├── Makefile              a Linux program fordítása, futtatás a kártyával
├── TESZT-A-KARTYAN.md    lépésről lépésre: kipróbálás az STK3700 kártyán
├── src/                  a Linux program
│   ├── main.c            indítás, főciklus (poll), állapotgép
│   ├── config.c/.h       parancssori kapcsolók (getopt), súgó
│   ├── serial.c/.h       soros port (termios), sorpufferelés
│   ├── protocol.c/.h     üzenetek feldolgozása → GameState
│   ├── game_state.h      a játék állapota (pálya, kígyó, étel, pont)
│   ├── ui.c/.h           ncurses felület: menü, játéktér, ranglista
│   └── scores.c/.h       eredménytábla: beolvasás, mentés, rendezés
├── firmware/             a kártya programja (Simplicity Studio projekt)
│   ├── app.c             indítás és nem blokkoló főciklus
│   ├── game.c            játéklogika és állapotgép
│   ├── uart.c            UART0 a virtuális COM porton, körpufferekkel
│   ├── protocol.c        parancsok feldolgozása, állapot küldése
│   ├── input.c           csúszka és gombok
│   ├── display.c         LCD-kijelzés
│   ├── random.c          véletlen mag és ételsorsolás
│   ├── timing.c          ezredmásodperces időalap (SysTick)
│   └── gecko_sdk_4.5.1/  a felhasznált Gecko SDK részek
├── tools/
│   ├── fake_board.py     kártyaszimulátor (Python)
│   ├── fw_emulator/      a firmware PC-re fordítva
│   └── conformance.py    protokoll-megfelelőségi teszt
└── docs/
    └── protokoll.md      a soros protokoll pontos leírása
```

## Gyors kezdés

1. A firmware feltöltése a kártyára (lásd [A firmware](#a-firmware)).
2. A Linux program fordítása és indítása:

   ```sh
   sudo apt install build-essential libncurses-dev
   make
   ./snake -p /dev/ttyACM0
   ```

## A Linux program

### Függőségek

```sh
sudo apt install build-essential libncurses-dev socat picocom
```

A `socat` csak a kártya nélküli teszteléshez, a `picocom` a kézi próbához
kell. A szimulátorhoz és a teszthez Python 3 szükséges, külön csomag nem.

### Fordítás

```sh
make              # fordítás → ./snake
make board        # futtatás a kártyával (/dev/ttyACM0; más port: PORT=...)
make test-board   # automatikus protokoll-teszt a kártyán
make clean        # takarítás
```

### Parancssori kapcsolók

| Kapcsoló | Jelentés | Alapérték |
|---|---|---|
| `-p <port>` | soros port | `/dev/ttyACM0` |
| `-s <sebesség>` | a kígyó sebessége, 1–10 (1 = 800 ms, 10 = 150 ms lépésenként) | 5 |
| `-l <hossz>` | a kígyó kezdőhossza szakaszokban, 1–5 | 1 |
| `-f <fájl>` | eredménytábla fájl | `scores.txt` |
| `-h` | súgó | – |

Példa: `./snake -p /dev/ttyACM0 -s 7 -l 3`

Ha a port nem nyitható meg, a program kiírja az okát és egy tippet. Gyakori
eset a jogosultság hiánya: ekkor `sudo usermod -aG dialout $USER`, majd
ki- és bejelentkezés.

### Menü

| Menüpont | Mit csinál |
|---|---|
| Jatek | új játékot indít a kártyán |
| Beallitasok | sebesség és kezdőhossz; kilépéskor elküldi a kártyának |
| Ranglista | a 10 legjobb eredmény, összesítővel (darab, átlag, legjobb) |
| Kilepes | kilépés a programból |

A menüben: fel/le = választás, Enter = kiválasztás, `q` = kilépés.
A Beállításokban: bal/jobb = érték módosítása, Esc = vissza.

### Irányítás játék közben

| Linux (billentyűzet) | Kártya | Hatás |
|---|---|---|
| nyilak vagy `w` `a` `s` `d` | csúszka bal/jobb oldala | irányváltás (billentyűzettel abszolút, a csúszkával balra/jobbra fordulás) |
| szóköz | BTN0 | indítás / szünet / folytatás |
| `r` | BTN1 | újrakezdés |
| Esc vagy `q` | – | vissza a menübe (a futó játékot szünetelteti) |

A játék vége képernyőn: szóköz vagy `r` = új játék, Enter = ranglista,
Esc = menü. A kártyán indított játékra a program magától átvált.

A program kilépéskor (`q`, Ctrl+C, a terminál bezárása) mindig
visszaállítja a terminált. Ha a kártyát kihúzzák, a program nem lép ki:
kiírja, hogy megszakadt a kapcsolat, és visszadugás után magától
újracsatlakozik.

### Az eredménytábla

A `scores.txt` szöveges fájl, soronként egy eredmény:

```
# Kigyos jatek eredmenytabla: pont hossz ido(mp) datum
7 8 42 2026-12-04 15:30
```

A program induláskor beolvassa, minden játék végén elmenti. A hibás sorokat
kihagyja, és szól róluk. A mentés egy ideiglenes fájlba, majd átnevezéssel
történik, így egy félbeszakadt mentés sem rontja el a régi táblát.
A 0 pontos játékok nem kerülnek be.

## A firmware

A `firmware/` mappa egy Simplicity Studio 5 projekt (Gecko SDK 4.5.1,
EFM32GG990F1024). A szükséges SDK-fájlok a projektben vannak, így külön
letöltés nélkül fordítható.

Fordítás és feltöltés:

1. Simplicity Studióban: **File → Import**, majd a `firmware/` mappa
   megnyitása meglévő projektként.
2. A **Debug** build konfiguráció kiválasztása, majd **Build**.
3. A kártya csatlakoztatása USB-n, majd feltöltés (**Run** vagy **Debug**).

A kártya a virtuális COM porton (USB) kommunikál, Linuxon általában
`/dev/ttyACM0` néven jelenik meg.

### Kezelés a kártyán

| Kezelőszerv | Funkció |
|---|---|
| érintőcsúszka bal / jobb oldala | fordulás balra / jobbra |
| BTN0 | indítás / szünet / folytatás |
| BTN1 | újrakezdés |

Az LCD alsó sora a pálya, a felső számkijelző a pontszám. Játék végén a
tizedespontok villognak.

### Felépítés

A főciklus nem blokkol: minden körben megnézi, érkezett-e parancs a soros
porton, lenyomtak-e egy gombot, és letelt-e a lépésidő. A soros porton
érkező bájtokat megszakítás teszi körpufferbe. A játék állapotgépe:
`READY` → `RUNNING` ⇄ `PAUSED` → `OVER`.

## A protokoll

A kártya és a Linux program szöveges sorokat küld egymásnak (115200 baud,
8N1). A kártya minden változás után elküldi a teljes állapotot, a program
pedig parancsokat küld:

```
kártya → Linux   MAP 8 3
                 SNAKE 3,1 2,1 1,1 0,1      (a kígyó pontjai, a fej elöl)
                 FOOD 5,0 5,1               (az étel szakasza)
                 SCORE 0                    (a megevett ételek száma)
                 STATE RUNNING              (READY / RUNNING / PAUSED / OVER)

Linux → kártya   DIR L|R|U|D   START   PAUSE   RESTART
                 CFG SPEED <1–10>   CFG LENGTH <1–5>
```

A pálya a kártya LCD-jéhez igazodik: 8×3 pont, a kígyó a pontok közötti
szakaszokon halad, és a pálya szélén átjár a túloldalra. A hibás sorokat
mindkét oldal eldobja. A pontos leírás: [docs/protokoll.md](docs/protokoll.md).

Gyors kézi próba a kártyával:

```sh
picocom -b 115200 --echo --omap crcrlf /dev/ttyACM0
```

Másodpercenként jönnie kell egy keretnek; a `START` begépelésével indul a
játék.

## Tesztelés

### Az STK3700 kártyán

A részletes, lépésenkénti leírás a
[TESZT-A-KARTYAN.md](TESZT-A-KARTYAN.md) fájlban van. Az automatikus
protokoll-teszt a kártyán:

```sh
make test-board
```

### Kártya nélkül, szimulátorral

Három terminálban:

```sh
# 1. két összekötött virtuális soros port
socat -d -d pty,raw,echo=0,link=/tmp/ttyBOARD pty,raw,echo=0,link=/tmp/ttyLINUX

# 2. a „kártya”
python3 tools/fake_board.py /tmp/ttyBOARD

# 3. a program
./snake -p /tmp/ttyLINUX
```

A szimulátor ablakában a kártya kezelőszervei: `a`/`d` vagy nyilak =
csúszka, `0`/szóköz = BTN0, `1`/`r` = BTN1, `q` = kilépés.

### Kártya nélkül, a firmware-emulátorral

A `tools/fw_emulator/` a `firmware/` mappa valódi forrásait fordítja le
PC-re; a hardvert (LCD, csúszka, gombok, soros port) PC-s pótlás
helyettesíti. Így a firmware játéklogikája és protokollja kártya nélkül is
kipróbálható.

```sh
make -C tools/fw_emulator                          # fordítás
tools/fw_emulator/build/fw_emulator /tmp/ttyBOARD  # a szimulátor helyett (2. lépés)
```

Billentyűk az emulátor ablakában: `a`/`d` = csúszka, `0` = BTN0, `1` = BTN1,
`q` = kilépés.

### Protokoll-megfelelőségi teszt

A `tools/conformance.py` a `docs/protokoll.md` szerint ellenőriz egy
kártyát (23 ellenőrzés: keretek, CFG, hibás sorok, mozgás, szünet, evés,
játék vége). A szimulátorral vagy az emulátorral a `./snake` helyett
indítható (3. lépés):

```sh
python3 tools/conformance.py /tmp/ttyLINUX
```

## Hogyan teljesülnek a követelmények

| Követelmény | Megoldás |
|---|---|
| (Pszeudo-)párhuzamos működés | egyetlen `poll()` figyeli a billentyűzetet és a soros portot, az időkorlátja az időzítő (`main.c`) |
| Rövid kapcsolók, köztük értéket váró | `-p`, `-s`, `-l`, `-f`, `-h` – `getopt()` (`config.c`) |
| Reguláris fájl írása és olvasása | `scores.txt`: beolvasás induláskor, mentés játék végén (`scores.c`) |
| Kommunikáció beágyazott rendszerrel | soros port (`termios`, raw mód), szöveges protokoll (`serial.c`, `protocol.c`) |
| Interaktív, menüs felület, állítható paraméterek | ncurses menü és Beállítások képernyő (`ui.c`) |
| Strukturált adatmegjelenítés | rendezett top 10 ranglista (`qsort`), statisztika panel |
| Help | `./snake -h` |
| Kommentek | fájlfejlécek és Doxygen-stílusú függvényleírások minden modulban |
| Irányítás Linux alól és a kártyáról | billentyűzet → `DIR`/`START`/…; a kártyán csúszka, BTN0, BTN1 |
| Konfigurálás kapcsolókkal | `-s`, `-l` → `CFG` üzenet a kártyának |
