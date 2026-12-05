# Kipróbálás az igazi kártyán (STK3700)

Az igazi hardveren még semmi nem futott (csak szimulátorral teszteltünk), ezért
minden eltérés hasznos információ. A végén töltsd ki a
[visszajelző táblázatot](#6-visszajelzés).

## 1. A firmware feltöltése

1. A módosított firmware a fork **`uart-protokoll`** ágán van. A saját
   `bszf-kigyos-jatek` mappádban:
   ```sh
   git remote add fork https://github.com/Stanko0042/bszf-kigyos-jatek.git
   git fetch fork
   git checkout -b uart-protokoll fork/uart-protokoll
   ```
   (Visszaváltás a régi kódra: `git checkout main`.) Új fájlok: `uart.c/.h`,
   `protocol.c/.h`; a Studióban **Refresh**, hogy lássa őket.
2. Fordítás a **Debug** konfigurációval (a Release-ből ki van zárva az `app.c`).
3. Feltöltés, majd futtatás.
4. **Önálló próba (PC-program nélkül)** – az eredeti játék működjön ugyanúgy:

   | Mit csinálj | Mit kell látni |
   |---|---|
   | bekapcsolás után | LCD alsó sorában a kígyó (1 szakasz) és az étel; a számkijelzőn 0; a kígyó **áll** |
   | BTN0 | a kígyó elindul jobbra |
   | csúszka **bal** széle / **jobb** széle | a kígyó balra / jobbra fordul (a haladási irányához képest) |
   | a kígyó megeszi az ételt | a pont 1-gyel nő, a kígyó hosszabb lesz, új étel jelenik meg |
   | BTN0 játék közben | szünet (a kígyó megáll); újra BTN0: folytatás |
   | BTN1 | újrakezdés: a kígyó a kezdőhelyre kerül, áll, pont 0 |
   | a kígyó magába harap | vége: a tizedespontok villognak; BTN0 → új játék indul |

---

## 2. A Linux gép előkészítése

```sh
sudo apt install build-essential libncurses-dev picocom
cd hazi
make            # elvárt: hiba és figyelmeztetés nélkül létrejön a ./snake
```

**A soros port.** Dugd be a kártyát, és nézd meg, milyen néven jelent meg:

```sh
ls /dev/ttyACM*          # elvárt: /dev/ttyACM0
```

Ha nem `/dev/ttyACM0`, hanem pl. `ttyACM1`, akkor a lenti parancsokban azt
kell használni (`make board PORT=/dev/ttyACM1`).

**Jogosultság.** Ha a lenti parancsok „Permission denied” hibát adnak:

```sh
sudo usermod -aG dialout $USER     # utána ki kell jelentkezni és vissza
```

**Ubuntu: ModemManager.** A bedugás utáni pár másodpercben a ModemManager
„megszagolja” az új soros portot (modemnek hiszi). Ilyenkor a port foglalt
lehet. Bedugás után várj kb. 10 másodpercet, vagy állítsd le:
`sudo systemctl stop ModemManager`.

---

## 3. Kézi próba picocom-mal (a kártya „beszél”-e)

Ez a legegyszerűbb próba: kézzel gépelünk parancsokat, és látjuk, mit
válaszol a kártya.

```sh
picocom -b 115200 --echo --omap crcrlf /dev/ttyACM0
```

(Kilépés a picocom-ból: **Ctrl+A, majd Ctrl+X**.)

**Elvárt:** másodpercenként megjelenik egy ilyen 5 soros „keret”:

```
MAP 8 3
SNAKE 1,1 0,1
FOOD 4,0 4,1
SCORE 0
STATE READY
```

Most gépeld be a parancsokat (mindegyik után Enter). Nem baj, ha közben
érkező keretek összekeverednek a gépeléssel.

| Parancs | Mit kell látni (LCD és a picocom kimenete) |
|---|---|
| `START` | a kígyó elindul; a keretek gyorsan jönnek, `STATE RUNNING` |
| `DIR U` | a kígyó felfelé fordul |
| `DIR D` | (felfelé haladva) **nem** történik semmi: visszafordulni nem lehet |
| `PAUSE` | a kígyó megáll, `STATE PAUSED`; újra `PAUSE`: folytatja |
| `CFG SPEED 10` | a kígyó azonnal sokkal gyorsabb (`CFG SPEED 1`: nagyon lassú) |
| `RESTART` | kezdőállapot, `STATE READY` |
| `CFG LENGTH 3` | (READY állapotban) a kígyó azonnal 3 szakasz hosszú lesz |
| `FOO` vagy `CFG SPEED 99` | **semmi** nem történik (a hibás parancsot eldobja) |
| BTN0, BTN1, csúszka | ugyanúgy működnek, és a `STATE`/`SNAKE` sorokban látszik a változás |

**Ha semmi nem jön:** lásd a [Hibaelhárítás](#7-hibaelhárítás) részt.

Zárd be a picocom-ot, mielőtt továbblépsz (egyszerre csak egy program használhatja a portot).

---

## 4. Automatikus protokoll-teszt

Ez a szkript kb. 30 másodperc alatt 23 dolgot ellenőriz (keretek, CFG, hibás
parancsok, mozgás, lépésidő, szünet, evés, játék vége). Közben **ne nyúlj a
kártyához**.

```sh
make test-board
```

**Elvárt** a végén:

```
MINDEN OK: 23/23 ellenőrzés sikeres
```

Ha valamelyik ellenőrzés nem sikerül, `HIBA:` kezdetű sor jelzi. A teljes
kimenetet másold be a visszajelzésbe.

---

## 5. A Linux program a kártyával

```sh
make board
```

(Kapcsolókkal is indítható, pl. `make board ARGS="-s 3 -l 2"`, vagy
közvetlenül: `./snake -p /dev/ttyACM0 -s 3 -l 2`. Súgó: `./snake -h`.)

Menü: **fel/le** = választás, **Enter** = kiválasztás, **Esc** = vissza, **q** = kilépés.

| # | Mit csinálj | Mit kell látni |
|---|---|---|
| 5.1 | indítás | menü; az alján `Kartya: READY (/dev/ttyACM0)` |
| 5.2 | *Jatek* | a képernyőn ugyanaz a pálya, mint az LCD-n; a kígyó elindul |
| 5.3 | nyilak (vagy `w a s d`) | a kígyó a megfelelő irányba fordul a képernyőn és az LCD-n is |
| 5.4 | szóköz | szünet (`SZUNET` felirat), újra szóköz: folytatás |
| 5.5 | **a kártyán**: csúszka bal/jobb | a kígyó fordul, a képernyő követi |
| 5.6 | **a kártyán**: BTN0 | szünet/folytatás, a képernyőn is látszik |
| 5.7 | **a kártyán**: BTN1 | újrakezdés, a képernyőn `Indulasra kesz` |
| 5.8 | egyél meg pár ételt | a jobb oldali panelen a *Pont* és a *Hossz* nő, megegyezik az LCD-vel |
| 5.9 | legalább 1 étel után harapj magadba | `VEGE!` felirat, alul „Eredmeny mentve: N. hely” vagy „UJ REKORD!” (a 0 pontos játék nem kerül a ranglistára) |
| 5.10 | Enter → ranglista | az előbbi eredmény kiemelve a listában |
| 5.11 | menü → *Beallitasok*: sebesség 9, kezdőhossz 4 (bal/jobb nyíl), majd Esc | „Beallitasok elkuldve a kartyanak”; új játéknál a kígyó gyors és 4 hosszú |
| 5.12 | Esc játék közben | vissza a menübe, a kígyó a kártyán megáll (szünet) |
| 5.13 | a menüben állva **BTN0 a kártyán** | a program magától átvált a játéktérre |
| 5.14 | játék közben **húzd ki az USB-kábelt** | a program nem lép ki, a panelen `Kapcsolat: megszakadt` |
| 5.15 | dugd vissza | pár másodperc múlva „Kartya ujra csatlakoztatva”, újra megy minden (ModemManager miatt lehet ~10 mp) |
| 5.16 | Ctrl+C | a program kilép, a terminál rendben marad (látszik a kurzor, működik a gépelés) |

**Képek a dokumentációhoz:** ha lehet, készíts pár fotót a kártyáról játék
közben (LCD), és képernyőképet a programról (menü, játék, ranglista).

---

## 6. Visszajelzés

Másold ki ezt a táblázatot, és töltsd ki (✅ / ❌ + megjegyzés). A ❌-nál
írd le, mit csinált helyette, és ha van, a hibaüzenetet vagy a kimenetet.

| Pont | Eredmény | Megjegyzés |
|---|---|---|
| 1.2 Fordítás (hibák, figyelmeztetések) | | |
| 1.4 Önálló játék a kártyán (BTN0, BTN1, csúszka iránya, evés, vége) | | |
| 2. `ls /dev/ttyACM*` – milyen nevű a port | | |
| 3. picocom: jönnek-e keretek, működnek-e a parancsok | | |
| 4. `make test-board` (hány / 23) | | |
| 5.1–5.4 Játék a billentyűzetről | | |
| 5.5–5.7 Kártya kezelőszervei a programmal | | |
| 5.8–5.10 Pont, hossz, ranglista | | |
| 5.11 Beállítások | | |
| 5.12–5.13 Menü ↔ kártya | | |
| 5.14–5.16 Kábel ki/be, Ctrl+C | | |

---

## 7. Hibaelhárítás

| Tünet | Lehetséges ok és teendő |
|---|---|
| nincs `/dev/ttyACM*` | `sudo dmesg \| tail` a bedugás után: megjelent-e USB-eszköz (SEGGER J-Link). Virtuális gépnél az USB-eszközt át kell adni a VM-nek. |
| `Permission denied` | `dialout` csoport, lásd 2. pont |
| `Device or resource busy` | másik program használja a portot (picocom, a Studio konzolja, ModemManager) |
| a picocom-ban **semmi** nem jön, de az LCD-n megy a játék | a VCOM nincs bekapcsolva, vagy rossz lábakon van az UART. Ellenőrizd: `config/sl_board_control_config.h` → `SL_BOARD_ENABLE_VCOM 1`; az `uart.c` az **UART0, LOC1** (PE0 = TX, PE1 = RX) beállítást használja – ezt érdemes az STK3700 felhasználói kézikönyvében (VCOM fejezet) ellenőrizni. |
| „krix-krax” karakterek jönnek | rossz sebesség: a picocom-nál `-b 115200` kell. Ha mégis így van, a UART órajel-osztója rossz (`uart.c`, `uart_init`). |
| a keretek jönnek, de a parancsokra nem reagál | a kártya felé irányú vonal (RX, PE1) nem jó; vagy a picocom nem küld sorvéget (`--omap crcrlf` kell) |
| a csúszka fordítva fordít | `input.c`: a `TURN_LEFT` / `TURN_RIGHT` felcserélése |
| BTN1 nem csinál semmit | `input.c`: `BUTTON1_PORT` / `BUTTON1_PIN` (PB10, felhúzással) |
| a program: `Kapcsolat: nincs adat` | a port nyitva, de a kártya nem küld → mint a picocom-os „semmi nem jön” |
| a program: `Varakozas a kartyara...` | ugyanaz: nem érkezett még keret |
