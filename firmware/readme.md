# Kígyós játék
Ez a játék az STK3700-as fejlesztői kártyára készült. Lényege, hogy az érintő csúszkával vezérelhető kígyóval a lehető legtöbb ételt kell megszerezni. Minden egyes megevett étellel a kígyó hossza eggyel nő. Ha a kígyó saját magába harap, a játéknak vége van.

> **Kipróbálás a Linux programmal:** a [`TESZT-A-KARTYAN.md`](../TESZT-A-KARTYAN.md) lépésről
> lépésre leírja a feltöltést és a teszteket.

## Kezelés a kártyán

| Kezelőszerv | Funkció |
|---|---|
| Érintőcsúszka bal / jobb oldala | fordulás balra / jobbra |
| BTN0 | indítás / szünet / folytatás |
| BTN1 | újrakezdés |

Az LCD alsó sora a pálya, a felső számkijelző a pontszám (a megevett ételek
száma). Játék végén a tizedespontok villognak.

## Kommunikáció a Linux programmal

A kártya a virtuális COM porton (USB, Linuxon `/dev/ttyACM0`) szöveges
protokollal kommunikál: 115200 baud, 8N1. A Linux program innen kapja a
pályát (`MAP`, `SNAKE`, `FOOD`, `SCORE`, `STATE`), és innen irányít
(`DIR`, `START`, `PAUSE`, `RESTART`, `CFG SPEED`, `CFG LENGTH`).
A pontos leírás: [`docs/protokoll.md`](../docs/protokoll.md).

Kézi teszt: `picocom -b 115200 --echo --omap crcrlf /dev/ttyACM0`, majd
pl. `START`, `DIR U`, `PAUSE`.

## Modulok

| Fájl | Feladat |
|---|---|
| `app.c` | indítás és nem blokkoló főciklus |
| `game.c` | játéklogika és állapotgép (READY / RUNNING / PAUSED / OVER) |
| `uart.c` | UART0 a virtuális COM porton, megszakításos körpufferekkel |
| `protocol.c` | parancsok feldolgozása, keret küldése |
| `input.c` | csúszka és gombok |
| `display.c` | LCD-kijelzés |
| `random.c` | véletlen mag (ADC) és ételsorsolás |
| `timing.c` | ezredmásodperces időalap (SysTick) |
