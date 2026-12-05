# Kígyós játék – Linux felület

> **Kipróbálás az igazi kártyán:** lépésről lépésre a
> [TESZT-A-KARTYAN.md](TESZT-A-KARTYAN.md) írja le (firmware feltöltése, tesztek, visszajelzés).

Házi feladat a *Beágyazott Linux és platformjai* (VIMIAC19) tárgyhoz.

A kígyós játék az **STK3700 fejlesztőkártyán** fut: a kígyót a kártya
szegmens-LCD-je mutatja, és a kártya érintőcsúszkájával és gombjaival
irányítható. Ez a **Linux oldali program** soros porton kapcsolódik a
kártyához, és:

- megjeleníti a játékteret és a kígyót (ncurses, a kártya LCD-jét utánozva);
- billentyűzetről is irányítja a játékot;
- statisztikát mutat (pontszám, hossz, játékidő, rekord);
- menüből és parancssori kapcsolókkal is beállítható (sebesség, kezdőhossz);
- elmenti az eredményeket, és rendezett ranglistát mutat.

## Készítők

| Rész | Készítő |
|---|---|
| Linux oldali program, szimulátor, tesztek | *(név)* |
| A kártya firmware-je (`bszf-kigyos-jatek/`) | *(név)*, a soros kommunikáció és az állapotgép: *(név)* |

## Tartalom

```
hazi/
├── TESZT-A-KARTYAN.md    útmutató a kártyás kipróbáláshoz
├── Makefile              fordítás; make board / make test-board a kártyához
├── src/
│   ├── main.c            indítás, főciklus (poll), állapotgép
│   ├── config.c/.h       parancssori kapcsolók (getopt), súgó
│   ├── serial.c/.h       soros port (termios), sorpufferelés
│   ├── protocol.c/.h     üzenetek feldolgozása ↔ GameState
│   ├── game_state.h      a játék állapota (pálya, kígyó, étel, pont)
│   ├── ui.c/.h           ncurses felület: menü, játéktér, ranglista
│   └── scores.c/.h       eredménytábla: beolvasás, mentés, rendezés
├── tools/
│   ├── fake_board.py     kártyaszimulátor (Python)
│   ├── fw_emulator/      a valódi firmware PC-re fordítva
│   └── conformance.py    protokoll-megfelelőségi teszt
├── docs/
│   ├── protokoll.md      a soros protokoll pontos leírása
│   └── integracio-terv.md  a Linux program és a firmware összekapcsolása
└── bszf-kigyos-jatek/    a kártya firmware-je (Simplicity Studio projekt)
```

## Függőségek

```sh
sudo apt install build-essential libncurses-dev socat
```

A szimulátorhoz és a teszthez Python 3 kell, külön csomag nem.

## Fordítás

```sh
make              # fordítás → ./snake
make board        # futtatás a kártyával (/dev/ttyACM0; más port: PORT=...)
make test-board   # automatikus protokoll-teszt a kártyán
make clean        # takarítás
```

## Használat

```sh
./snake -p /dev/ttyACM0
```

### Parancssori kapcsolók

| Kapcsoló | Jelentés | Alapérték |
|---|---|---|
| `-p <port>` | soros port | `/dev/ttyACM0` |
| `-s <sebesség>` | a kígyó sebessége, 1–10 (1 = 800 ms, 10 = 150 ms lépésenként) | 5 |
| `-l <hossz>` | a kígyó kezdőhossza szakaszokban, 1–5 | 1 |
| `-f <fájl>` | eredménytábla fájl | `scores.txt` |
| `-h` | súgó | – |

Példa: `./snake -p /tmp/ttyLINUX -s 7 -l 3`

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

A program a kilépéskor (`q`, Ctrl+C, a terminál bezárása) mindig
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
kihagyja (és szól róluk). A mentés egy ideiglenes fájlba, majd átnevezéssel
történik, így egy félbeszakadt mentés sem rontja el a régi táblát.
A 0 pontos játékok nem kerülnek be.

## A kártya és a protokoll

A kártya és a program szöveges sorokat küld egymásnak (115200 baud, 8N1).
A kártya minden változás után elküldi a teljes állapotot, a program pedig
parancsokat küld:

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
szakaszokon halad, és a pálya szélén átjár a túloldalra.
A pontos leírás: [docs/protokoll.md](docs/protokoll.md).

### A firmware

A firmware külön git repó, Simplicity Studio projekt (Gecko SDK 4.5.1).
A Linux programmal együttműködő változat a fork (`Stanko0042/bszf-kigyos-jatek`)
`uart-protokoll` ágán van.
Ebben a repóban nincs benne (a `.gitignore` kizárja); ide, a
`bszf-kigyos-jatek/` mappába kell letölteni:

```sh
git clone -b uart-protokoll https://github.com/Stanko0042/bszf-kigyos-jatek.git
```

A Linux programnak, a szimulátornak és a tesztnek nincs rá szüksége, csak
a firmware-emulátornak (`tools/fw_emulator/`). Fordítás: Simplicity Studióban a projekt
megnyitása, **Debug** konfiguráció, majd feltöltés a kártyára. A kártya a
VCOM-on (USB) keresztül `/dev/ttyACM0`-ként jelenik meg.

Gyors kézi próba a kártyával:

```sh
picocom -b 115200 --echo --omap crcrlf /dev/ttyACM0
```

Másodpercenként jönnie kell egy keretnek; a `START` begépelésével indul a játék.

## Tesztelés kártya nélkül

### Szimulátorral

Három terminálban:

```sh
# 1. két összekötött virtuális soros port
socat -d -d pty,raw,echo=0,link=/tmp/ttyBOARD pty,raw,echo=0,link=/tmp/ttyLINUX

# 2. a „kártya”
python3 tools/fake_board.py /tmp/ttyBOARD

# 3. a program
./snake -p /tmp/ttyLINUX
```

A szimulátor ablakában a kártya kezelőszervei: `a`/`d` vagy nyilak = csúszka,
`0`/szóköz = BTN0, `1`/`r` = BTN1, `q` = kilépés.

### Firmware-emulátorral

A `tools/fw_emulator/` a kártya **valódi firmware-forrásait**
(`bszf-kigyos-jatek/`) fordítja le PC-re. A hardvert (LCD, csúszka, gombok,
soros port) PC-s pótlás helyettesíti. Így a firmware játéklogikája és
protokollja kártya nélkül is kipróbálható.

```sh
make -C tools/fw_emulator                          # fordítás
tools/fw_emulator/build/fw_emulator /tmp/ttyBOARD  # a szimulátor helyett (2. lépés)
```

Billentyűk az emulátor ablakában: `a`/`d` = csúszka, `0` = BTN0, `1` = BTN1, `q` = kilépés.

### Protokoll-megfelelőségi teszt

A `tools/conformance.py` a `docs/protokoll.md` szerint ellenőriz egy „kártyát”
(23 ellenőrzés: keretek, CFG, hibás sorok, mozgás, szünet, evés, játék vége).
A `./snake` helyett indítsd el (3. lépés), a kártya oldalon a szimulátorral vagy az emulátorral:

```sh
python3 tools/conformance.py /tmp/ttyLINUX
```

Az igazi kártyán is futtatható: `python3 tools/conformance.py /dev/ttyACM0`.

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
