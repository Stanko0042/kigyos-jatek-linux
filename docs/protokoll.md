# Kommunikációs protokoll: Linux program ↔ STK3700 kártya

Kígyós játék – *Beágyazott Linux és platformjai* (VIMIAC19) házi feladat.

Ez a dokumentum a közös szerződés a két oldal között. Ugyanez alapján készül:

- a Linux program (`src/protocol.c`),
- a kártyaszimulátor (`tools/fake_board.py`),
- a firmware (`bszf-kigyos-jatek/`).

Ha valamelyik oldal eltér tőle, előbb ezt a dokumentumot kell módosítani.

## 1. Fizikai réteg

| Beállítás | Érték |
|---|---|
| Csatorna | az STK3700 virtuális COM portja (USB), Linuxon `/dev/ttyACM0` |
| Sebesség | 115200 baud |
| Keret | 8 adatbit, nincs paritás, 1 stopbit (8N1) |
| Forgalomszabályozás | nincs |

## 2. Üzenetformátum

- Szöveges sorok, ASCII karakterekkel.
- Minden sor `\n`-re végződik. A fogadó oldal a sor végi `\r`-t is fogadja el
  (pl. ha valaki `picocom`-mal kézzel küld).
- Egy sor legfeljebb **255 karakter**; a hosszabbat a fogadó eldobja.
- A szavakat egy vagy több szóköz választja el.
- A kulcsszavak nagybetűsek (`MAP`, nem `map`).
- **Hibás vagy ismeretlen sort a fogadó csendben eldob**, és a következő
  sorral folytatja. Hibás bemenet egyik oldalon sem okozhat összeomlást.

## 3. A pálya

A pálya a szegmens-LCD alsó 7 karakteréhez igazodik: **8×3 pont**, és a
kígyó a pontok közötti **szakaszokon** halad.

```
      x=0   1   2   3   4   5   6   7
y=0     o───o───o───o───o───o───o───o
        │   │   │   │   │   │   │   │
y=1     o───o───o───o───o───o───o───o
        │   │   │   │   │   │   │   │
y=2     o───o───o───o───o───o───o───o
```

- Koordináta: `x,y` – x az oszlop (0–7), y a sor (0–2), a (0,0) a bal felső pont.
- Szakasz: két **szomszédos** pont között (21 vízszintes + 16 függőleges = 37).
- **Nincs fal:** a pálya szélén a kígyó a túloldalon jön vissza (pl. a (7,1)
  pontból jobbra lépve a (0,1) pontba). Az ilyen „átjáró” lépés nem
  fizikai szakasz: nem világít, és étel sem lehet rajta.
- Két pont akkor egymás utáni a kígyóban, ha szomszédosak
  (`|dx| + |dy| = 1`), vagy a pálya szélén átjárók (`|dx| = 7, dy = 0`,
  illetve `dx = 0, |dy| = 2`).

## 4. Kártya → Linux

| Üzenet | Jelentés |
|---|---|
| `MAP 8 3` | a pálya pontjainak száma (szélesség, magasság) |
| `SNAKE x,y x,y ...` | a kígyó pontjai, **a fej elöl**; pontok száma = hossz + 1 |
| `FOOD x1,y1 x2,y2` | az étel szakasza: két szomszédos pont (mindig fizikai szakasz) |
| `SCORE <n>` | a megevett ételek száma (0-ról indul) |
| `STATE READY\|RUNNING\|PAUSED\|OVER` | a játék állapota |

**Keret:** a fenti öt sor ebben a sorrendben. A `STATE` mindig a keret utolsó
sora, így a fogadó tudja, hogy a keret teljes.

**Mikor küld a kártya keretet?**

- a játék minden lépése után;
- minden parancs után, ami változást okozott (pl. `START`, `CFG`);
- gombnyomás után (BTN0, BTN1);
- ha a játék nem fut (READY, PAUSED, OVER), **másodpercenként** – így egy
  később induló vagy újracsatlakozó Linux program is megkapja az állapotot.

## 5. Linux → kártya

| Üzenet | Jelentés |
|---|---|
| `DIR L\|R\|U\|D` | abszolút irány: balra, jobbra, fel, le |
| `START` | indítás vagy folytatás |
| `PAUSE` | szünet be/ki |
| `RESTART` | új játék, READY állapotban |
| `CFG SPEED <n>` | sebesség, 1–10 |
| `CFG LENGTH <n>` | kezdőhossz szakaszokban, 1–5 |

## 6. Állapotgép (a kártyán)

```
           START / BTN0               PAUSE / BTN0
  READY ───────────────► RUNNING ◄──────────────► PAUSED
    ▲                      │       PAUSE / START / BTN0
    │                      │ ütközés vagy
    │                      ▼ maximális hossz
    │  RESTART / BTN1    OVER ──── START / BTN0 ───► új játék, RUNNING
    └──────────────────── (bármelyik állapotból)
```

| Esemény | READY | RUNNING | PAUSED | OVER |
|---|---|---|---|---|
| `START` | → RUNNING | – | → RUNNING | új játék → RUNNING |
| `PAUSE` | – | → PAUSED | → RUNNING | – |
| `RESTART` | új játék, READY | új játék, READY | új játék, READY | új játék, READY |
| BTN0 | → RUNNING | → PAUSED | → RUNNING | új játék → RUNNING |
| BTN1 | ugyanaz, mint a `RESTART` | | | |
| `DIR`, csúszka | – | irányváltás | – | – |

(– = nincs hatása)

## 7. Játékszabályok

- **Új játék:** a kígyó a középső sorban (y = 1) a bal szélről indul, jobbra
  halad; `LENGTH` szakasz hosszú. A fej az (`LENGTH`, 1) pontban van,
  a farok a (0, 1) pontban. Pl. `LENGTH = 1` → `SNAKE 1,1 0,1`.
- **Lépés:** a kígyó `lépésidő` ezredmásodpercenként egy szakasznyit halad.
- **Evés:** ha a fej az étel szakaszán megy végig, a kígyó egy szakasszal
  hosszabb lesz, a `SCORE` eggyel nő, és új étel jelenik meg egy szabad
  fizikai szakaszon.
- **Játék vége (OVER):** ha a fej a kígyó saját testébe lép, ha a kígyó
  eléri a 37 szakaszt, vagy ha nincs több szabad hely az ételnek.
- **Irányítás:**
  - `DIR`: a következő lépés iránya. A visszafordulást (a jelenlegi irány
    ellentettjét) a kártya figyelmen kívül hagyja.
  - Csúszka: bal oldal = balra, jobb oldal = jobbra fordulás a kígyó
    haladási irányához képest.
  - Egy lépésen belül a legutolsó irányváltás érvényes.

## 8. Beállítások (CFG)

| Beállítás | Tartomány | Alapérték | Mikor érvényes |
|---|---|---|---|
| `SPEED` | 1–10 | 5 | azonnal |
| `LENGTH` | 1–5 | 1 | a következő új játéktól; READY állapotban azonnal (a kígyó újraindul az új hosszal) |

**Lépésidő a sebességből** (egészosztással):

```
lépésidő_ms = 800 - (SPEED - 1) * 650 / 9
```

| SPEED | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| ms | 800 | 728 | 656 | 584 | 512 | 439 | 367 | 295 | 223 | 150 |

A tartományon kívüli vagy nem szám értékű `CFG` üzenetet a kártya eldobja.
A kártya bekapcsoláskor az alapértékekkel indul; a Linux program az első
beérkező keret után elküldi a saját beállításait.

## 9. Kártya gombjai és kijelzője

| Elem | Szerep |
|---|---|
| BTN0 | indítás / szünet / folytatás (lásd az állapotgépet) |
| BTN1 | újrakezdés (mint a `RESTART`) |
| Érintőcsúszka | fordulás balra / jobbra |
| LCD alsó sor | a pálya: a kígyó és az étel szakaszai |
| LCD felső számkijelző | a pontszám (`SCORE`) |
| Tizedespontok villogása | játék vége (OVER) |

## 10. Példa

Bekapcsolás után (READY, másodpercenként ismételve):

```
MAP 8 3
SNAKE 1,1 0,1
FOOD 2,0 2,1
SCORE 0
STATE READY
```

A Linux program elküldi a beállításait, majd elindítja a játékot:

```
CFG SPEED 5
CFG LENGTH 1
START
```

Két lépés után: a kígyó előbb jobbra lépett a (2,1) pontba, majd a `DIR U`
hatására felfelé fordult, és a (2,1)–(2,0) szakaszon megette az ételt:

```
MAP 8 3
SNAKE 2,0 2,1 1,1
FOOD 6,2 7,2
SCORE 1
STATE RUNNING
```
