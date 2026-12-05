#!/usr/bin/env python3
"""Protokoll-megfelelőségi teszt (docs/protokoll.md).

Egy „kártyát” tesztel a soros porton keresztül: parancsokat küld neki, és
ellenőrzi, hogy a válaszkeretek megfelelnek-e a protokoll leírásának.
Bármelyik kártyaoldali megvalósítás tesztelhető vele:
  - a szimulátor (tools/fake_board.py),
  - a firmware-emulátor (tools/fw_emulator/),
  - később az igazi kártya (/dev/ttyACM0).

Használat:
    python3 tools/conformance.py <port>

A <port> a Linux oldali vég (pl. /tmp/ttyLINUX), a „kártya” a másik végen fut.
A teszt nem nyúl a kezelőszervekhez (csúszka, gombok), azokat kézzel kell kipróbálni.
Kilépési kód: 0, ha minden ellenőrzés sikeres, különben 1.
"""

import os
import select
import sys
import termios
import time
import tty

# Lépésidő SPEED 10-nél: 150 ms; ekkora eltérést még elfogadunk.
STEP_MIN_SEC = 0.10
STEP_MAX_SEC = 0.22

# Nem futó játékban a kártya ~1 mp-enként újraküldi a keretet; ennyit várunk rá.
IDLE_FRAME_WAIT_SEC = 1.6

# Kitöltő keret arra az esetre, ha egyáltalán nem jön válasz (hogy a teszt
# ne szálljon el, hanem HIBA-ként jelezze).
EMPTY_FRAME = {"STATE": "?", "SNAKE": "0,0", "SCORE": "?", "FOOD": "0,0 0,1", "t": 0}


class Board:
    """A soros port kártya felőli kezelése: sorok küldése, keretek fogadása."""

    def __init__(self, path):
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        tty.setraw(self.fd)
        termios.tcflush(self.fd, termios.TCIOFLUSH)
        self.buf = b""

    def send(self, line):
        os.write(self.fd, (line + "\n").encode())

    def lines(self, timeout):
        """Generátor: a beérkező teljes sorok, legfeljebb timeout másodpercig."""
        end = time.time() + timeout
        while True:
            # Előbb a pufferben már bent lévő teljes sorok, csak utána várunk újra.
            while b"\n" in self.buf:
                line, self.buf = self.buf.split(b"\n", 1)
                yield line.decode(errors="replace")
            if time.time() >= end:
                return
            ready, _, _ = select.select([self.fd], [], [], max(0, end - time.time()))
            if ready:
                self.buf += os.read(self.fd, 4096)

    def frame(self, timeout=2.0):
        """Egy teljes keret szótárként (kulcs = üzenet neve), vagy None.

        A keret végét a STATE sor jelzi; a "t" kulcs az érkezés ideje.
        """
        frame = {}
        for line in self.lines(timeout):
            word, _, rest = line.partition(" ")
            frame[word] = rest
            if word == "STATE":
                frame["t"] = time.time()
                return frame
        return None

    def drain(self):
        """Eldobja a már beérkezett sorokat."""
        for _ in self.lines(0.05):
            pass

    def expect(self, line, pred, timeout=1.5):
        """Elküld egy parancsot, és az első olyan keretet adja, amelyre pred igaz.

        A közben érkező, még a korábbi állapotot mutató kereteket átlépi.
        Ha nem jön ilyen, az utolsó keretet adja (az ellenőrzés majd jelzi a hibát).
        """
        if line is not None:
            self.send(line)
        end = time.time() + timeout
        last = None
        while time.time() < end:
            frame = self.frame(end - time.time())
            if frame is None:
                break
            last = frame
            if pred(frame):
                return frame
        return last or dict(EMPTY_FRAME)

    def step_frame(self, prev_head, timeout=2.0):
        """Vár egy keretre, amelyben a fej elmozdult (vagy a játék már nem fut)."""
        end = time.time() + timeout
        while time.time() < end:
            frame = self.frame(end - time.time())
            if frame and (snake(frame)[0] != prev_head or frame["STATE"] != "RUNNING"):
                return frame
        return dict(EMPTY_FRAME)


def point(text):
    """"x,y" → (x, y)"""
    x, y = text.split(",")
    return int(x), int(y)


def snake(frame):
    """A kígyó pontjai (első = fej)."""
    return [point(p) for p in frame["SNAKE"].split()]


def food(frame):
    """Az étel szakaszának két végpontja."""
    a, b = frame["FOOD"].split()
    return point(a), point(b)


class Checker:
    """Számolja az ellenőrzéseket, és kiírja a sikerteleneket."""

    def __init__(self):
        self.checks = 0
        self.fails = 0

    def __call__(self, cond, msg):
        self.checks += 1
        if not cond:
            self.fails += 1
            print("  HIBA:", msg)


def test_power_on(board, check):
    """1. Bekapcsolás után magától jön keret; RESTART → kezdőállapot."""
    f = board.frame(2.5)
    check(f is not None, "nincs keret 2,5 mp alatt (READY-ben másodpercenként kell)")
    check(f is not None and f.get("MAP") == "8 3", "MAP 8 3")

    f = board.expect("RESTART", lambda f: f["STATE"] == "READY")
    check(f["STATE"] == "READY" and f["SCORE"] == "0", "RESTART -> READY, SCORE 0")
    a, b = food(f)
    is_segment = abs(a[0] - b[0]) + abs(a[1] - b[1]) == 1
    check(is_segment and a not in snake(f) and b not in snake(f),
          "FOOD fizikai szakasz, nem a kígyón")


def test_cfg_length(board, check):
    """2. CFG LENGTH: a kezdőhossz (szakaszok száma) a READY állapotú pályán."""
    f = board.expect("CFG LENGTH 1", lambda f: len(snake(f)) == 2)
    check(snake(f) == [(1, 1), (0, 1)], "CFG LENGTH 1 -> SNAKE 1,1 0,1 (%s)" % f.get("SNAKE"))
    f = board.expect("CFG LENGTH 3", lambda f: len(snake(f)) == 4)
    check(snake(f) == [(3, 1), (2, 1), (1, 1), (0, 1)], "CFG LENGTH 3 -> 4 pont")


def test_bad_lines(board, check):
    """3. Hibás sorok: nem jöhet rájuk válaszkeret, és nem változtatnak semmit."""
    board.drain()
    for bad in ["CFG LENGTH 9", "CFG LENGTH 0", "CFG SPEED 11", "CFG SPEED abc",
                "CFG SPEED -1", "FOO", "DIR X", "START extra", "start", "x" * 300]:
        board.send(bad)
    check(board.frame(0.4) is None, "hibás sorokra nem jöhet azonnali keret")
    f = board.frame(IDLE_FRAME_WAIT_SEC)
    check(f is not None and len(snake(f)) == 4, "a hibás CFG LENGTH 9 nem változtatott")


def test_movement(board, check):
    """4. Sebesség, irányítás, visszafordulás tilalma, átjárás a szélen."""
    # A mozgási próbák 1 hosszú kígyóval: a 3 soros pályán egy 3 hosszú kígyó
    # függőlegesen haladva (átjárással) a 3. lépésben a saját farkába harapna.
    board.send("CFG SPEED 10")
    board.expect("CFG LENGTH 1", lambda f: len(snake(f)) == 2)
    f = board.expect("START", lambda f: f["STATE"] == "RUNNING")
    check(f["STATE"] == "RUNNING", "START -> RUNNING")

    f1 = board.step_frame(snake(f)[0])
    f2 = board.step_frame(snake(f1)[0])
    dt = f2["t"] - f1["t"]
    check(STEP_MIN_SEC < dt < STEP_MAX_SEC,
          "SPEED 10 lépésideje ~150 ms (mért: %.0f ms)" % (dt * 1000))
    h1, h2 = snake(f1)[0], snake(f2)[0]
    check(h2[1] == 1 and (h2[0] - h1[0]) % 8 == 1, "jobbra halad")

    board.send("DIR L")
    f3 = board.step_frame(h2)
    h3 = snake(f3)[0]
    check((h3[0] - h2[0]) % 8 == 1, "DIR L (visszafordulás) figyelmen kívül")

    board.send("DIR U")
    f4 = board.step_frame(h3)
    h4 = snake(f4)[0]
    check(h4 == (h3[0], 0), "DIR U -> felfelé (%s -> %s)" % (h3, h4))

    f5 = board.step_frame(h4)
    check(snake(f5)[0] == (h4[0], 2), "felfelé átjárás a túloldalra (%s)" % (snake(f5)[0],))


def test_pause(board, check):
    """5. Szünet (a \\r\\n sorvéget is el kell fogadni), folytatás, RESTART futás közben."""
    f = board.expect("PAUSE\r", lambda f: f["STATE"] == "PAUSED")
    check(f["STATE"] == "PAUSED", "PAUSE\\r\\n -> PAUSED")
    head = snake(f)[0]
    board.drain()
    f = board.frame(IDLE_FRAME_WAIT_SEC)
    check(f is not None and f["STATE"] == "PAUSED" and snake(f)[0] == head,
          "szünetben áll, és ~1 mp-enként küld")

    f = board.expect("PAUSE", lambda f: f["STATE"] == "RUNNING")
    check(f["STATE"] == "RUNNING", "PAUSE újra -> RUNNING")

    f = board.expect("RESTART", lambda f: f["STATE"] == "READY")
    check(f["STATE"] == "READY" and snake(f) == [(1, 1), (0, 1)] and f["SCORE"] == "0",
          "RESTART -> READY, kezdőhelyzet")


def direction_towards(head, target):
    """Az irány (L/R/U/D), amerre a fejnek mennie kell a cél felé."""
    if target[0] != head[0]:
        return "R" if target[0] > head[0] else "L"
    return "D" if target[1] > head[1] else "U"


def test_eating(board, check):
    """6. Evés: mohó kormányzás az étel felé, amíg a pont nem nő."""
    board.send("CFG LENGTH 1")
    board.send("CFG SPEED 10")
    board.expect("RESTART", lambda f: f["STATE"] == "READY" and len(snake(f)) == 2)
    f = board.expect("START", lambda f: f["STATE"] == "RUNNING")
    eaten = False

    for _ in range(80):
        head = snake(f)[0]
        a, b = food(f)
        # Ha a fej már az étel egyik végén áll, a másik vége felé kell mennie.
        if head == a:
            target = b
        elif head == b:
            target = a
        else:
            target = min([a, b], key=lambda p: abs(p[0] - head[0]) + abs(p[1] - head[1]))
        board.send("DIR " + direction_towards(head, target))
        f = board.step_frame(head)
        if f["STATE"] != "RUNNING":
            break
        if f["SCORE"] != "0":
            eaten = True
            break

    check(eaten, "az étel megevése")
    if eaten:
        check(f["SCORE"] == "1" and len(snake(f)) == 3,
              "evés után SCORE 1, hossz 2 (%s, %s)" % (f["SCORE"], f["SNAKE"]))


def test_game_over(board, check):
    """7. Játék vége: egy 5 hosszú kígyó lefelé, balra, felfelé fordulva önmagába harap."""
    board.send("CFG SPEED 1")
    board.send("CFG LENGTH 5")
    board.expect("RESTART", lambda f: f["STATE"] == "READY" and len(snake(f)) == 6)
    f = board.expect("START", lambda f: f["STATE"] == "RUNNING")
    for d in "DLU":
        board.send("DIR " + d)
        f = board.step_frame(snake(f)[0], 2.5)
    check(f["STATE"] == "OVER", "önmagába harapás -> OVER (%s)" % f["STATE"])

    f = board.frame(IDLE_FRAME_WAIT_SEC)
    check(f is not None and f["STATE"] == "OVER", "OVER-ben is küld ~1 mp-enként")

    f = board.expect("START", lambda f: f["STATE"] == "RUNNING")
    check(f["STATE"] == "RUNNING" and f["SCORE"] == "0" and len(snake(f)) == 6,
          "START OVER-ből -> új játék, RUNNING")


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    board = Board(sys.argv[1])
    check = Checker()

    for test in (test_power_on, test_cfg_length, test_bad_lines, test_movement,
                 test_pause, test_eating, test_game_over):
        print(test.__doc__.splitlines()[0])
        test(board, check)

    # A végén alaphelyzetbe tesszük a „kártyát”, hogy kézzel is folytatható legyen.
    board.send("CFG SPEED 5")
    board.send("CFG LENGTH 1")
    board.send("RESTART")
    board.frame()

    status = "MINDEN OK" if check.fails == 0 else "SIKERTELEN"
    print("%s: %d/%d ellenőrzés sikeres" % (status, check.checks - check.fails, check.checks))
    return 0 if check.fails == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
