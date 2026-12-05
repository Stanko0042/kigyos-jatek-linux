#!/usr/bin/env python3
"""Kártyaszimulátor: az STK3700 kártyát és a firmware-t utánozza egy (virtuális) soros porton.

A játékszabályok a firmware-ével (bszf-kigyos-jatek/) azonosak, a protokollt
a docs/protokoll.md írja le:

  - a pálya 8×3 pont, a kígyó a pontok közötti szakaszokon halad;
  - nincs fal: a pálya szélén a kígyó a túloldalon jön vissza;
  - az étel egy szakasz; a pont a megevett ételek száma;
  - állapotgép: READY → RUNNING ⇄ PAUSED → OVER.

A kártya kezelőszervei a szimulátor ablakában billentyűkkel utánozhatók:

  a / bal nyíl     csúszka bal oldala (balra fordulás)
  d / jobb nyíl    csúszka jobb oldala (jobbra fordulás)
  0 / szóköz       BTN0: indítás / szünet / folytatás
  1 / r            BTN1: újrakezdés
  q                kilépés (Ctrl+C is)

Használat:
    socat -d -d pty,raw,echo=0,link=/tmp/ttyBOARD pty,raw,echo=0,link=/tmp/ttyLINUX
    python3 tools/fake_board.py /tmp/ttyBOARD [-v]

Csak a Python szabványos könyvtárát használja (nem kell pyserial).
"""

import argparse
import os
import random
import select
import sys
import termios
import time
import tty

# A pálya mérete pontokban (a kártya LCD-jének alsó sora).
BOARD_WIDTH, BOARD_HEIGHT = 8, 3
# A fizikai szakaszok száma: 3·7 vízszintes + 2·8 függőleges. Ennél hosszabb
# kígyó nem lehet; ha eléri, vége a játéknak (mint a firmware-ben).
MAX_SNAKE_LENGTH = BOARD_HEIGHT * (BOARD_WIDTH - 1) + (BOARD_HEIGHT - 1) * BOARD_WIDTH

# Irány betűje -> (dx, dy). A (0, 0) a bal felső pont, y lefelé nő.
DIRECTIONS = {"L": (-1, 0), "R": (1, 0), "U": (0, -1), "D": (0, 1)}
OPPOSITE = {"L": "R", "R": "L", "U": "D", "D": "U"}
# Relatív fordulás (a csúszka): balra / jobbra a haladási irányhoz képest.
TURN_LEFT = {"R": "U", "U": "L", "L": "D", "D": "R"}
TURN_RIGHT = {"R": "D", "D": "L", "L": "U", "U": "R"}

SPEED_MIN, SPEED_MAX, SPEED_DEFAULT = 1, 10, 5
LENGTH_MIN, LENGTH_MAX, LENGTH_DEFAULT = 1, 5, 1

# Ha nem fut a játék, ilyen gyakran küldjük újra a teljes állapotot, hogy egy
# később csatlakozó Linux program is megkapja.
IDLE_RESEND_SEC = 1.0

# Ennél hosszabb beérkező sort eldobunk (docs/protokoll.md, 2. pont).
MAX_LINE_LENGTH = 255


def step_interval(speed):
    """Lépésidő másodpercben: 800 - (sebesség - 1) * 650 / 9 ms, egészosztással."""
    return (800 - (speed - 1) * 650 // 9) / 1000


def wrap_step(point, direction):
    """A szomszédos pont a megadott irányban; a pálya szélén átjár a túloldalra."""
    dx, dy = DIRECTIONS[direction]
    return ((point[0] + dx) % BOARD_WIDTH, (point[1] + dy) % BOARD_HEIGHT)


def is_physical(a, b):
    """Két pont között valódi (a kártyán világító) szakasz van-e."""
    return abs(a[0] - b[0]) + abs(a[1] - b[1]) == 1


def same_segment(s1, s2):
    """Két szakasz azonos-e (a végpontok sorrendjétől függetlenül)."""
    return set(s1) == set(s2)


class Game:
    """A kígyós játék állapota és szabályai (a firmware game.c megfelelője)."""

    def __init__(self):
        self.speed = SPEED_DEFAULT
        self.length = LENGTH_DEFAULT
        self.reset()

    def reset(self):
        """Új játék: a kígyó a középső sorban, a bal szélről indul jobbra."""
        y = BOARD_HEIGHT // 2
        # A fej az első elem: (length, y), a farok (0, y).
        self.snake = [(x, y) for x in range(self.length, -1, -1)]
        self.direction = "R"
        self.next_direction = "R"
        self.score = 0
        self.state = "READY"
        self.place_food()

    def place_food(self):
        """Ételt tesz egy véletlen szabad szakaszra.

        A firmware szabálya szerint egy szakasz akkor szabad, ha egyik
        végpontja sincs a kígyón. Ha nincs ilyen, nincs étel (és vége a játéknak).
        """
        occupied = set(self.snake)
        free = []
        for y in range(BOARD_HEIGHT):
            for x in range(BOARD_WIDTH):
                for nx, ny in ((x + 1, y), (x, y + 1)):
                    if nx < BOARD_WIDTH and ny < BOARD_HEIGHT:
                        if (x, y) not in occupied and (nx, ny) not in occupied:
                            free.append(((x, y), (nx, ny)))
        self.food = random.choice(free) if free else None

    def snake_length(self):
        """A kígyó hossza szakaszokban."""
        return len(self.snake) - 1

    def set_direction(self, d):
        """Abszolút irány (DIR parancs); a visszafordulást figyelmen kívül hagyjuk."""
        if d != OPPOSITE[self.direction]:
            self.next_direction = d

    def turn(self, side):
        """Relatív fordulás (csúszka) a jelenlegi haladási irányhoz képest."""
        table = TURN_LEFT if side == "L" else TURN_RIGHT
        self.next_direction = table[self.direction]

    def step(self):
        """Egy lépés a firmware game_step() függvényének sorrendjében."""
        self.direction = self.next_direction
        head = self.snake[0]
        new_head = wrap_step(head, self.direction)

        ate = (self.food is not None and is_physical(head, new_head)
               and same_segment((head, new_head), self.food))
        # Ha nem eszik, előbb a farok mozdul el, így a fej beléphet a helyére.
        if not ate:
            self.snake.pop()
        if new_head in self.snake:
            self.state = "OVER"
        self.snake.insert(0, new_head)

        if ate:
            self.score += 1
            if self.snake_length() >= MAX_SNAKE_LENGTH:
                self.state = "OVER"
            else:
                self.place_food()
                if self.food is None:
                    self.state = "OVER"

    def frame_lines(self):
        """A teljes állapot protokoll-sorokként (a STATE mindig az utolsó)."""
        lines = [
            f"MAP {BOARD_WIDTH} {BOARD_HEIGHT}",
            "SNAKE " + " ".join(f"{x},{y}" for x, y in self.snake),
        ]
        if self.food is not None:
            (x1, y1), (x2, y2) = self.food
            lines.append(f"FOOD {x1},{y1} {x2},{y2}")
        lines.append(f"SCORE {self.score}")
        lines.append(f"STATE {self.state}")
        return lines

    # --- A kártya kezelőszervei és a vezérlő parancsok ---

    def start(self):
        """START parancs (és a BTN0 egy része)."""
        if self.state == "OVER":
            self.reset()
        if self.state in ("READY", "PAUSED"):
            self.state = "RUNNING"

    def pause(self):
        """PAUSE parancs: szünet be/ki."""
        if self.state == "RUNNING":
            self.state = "PAUSED"
        elif self.state == "PAUSED":
            self.state = "RUNNING"

    def button0(self):
        """BTN0: indítás / szünet / folytatás."""
        if self.state == "RUNNING":
            self.state = "PAUSED"
        else:
            self.start()

    def button1(self):
        """BTN1: újrakezdés (mint a RESTART)."""
        self.reset()


class Board:
    """A soros port és a „kártya” billentyűinek kezelése."""

    def __init__(self, port, game, verbose):
        self.game = game
        self.verbose = verbose
        self.rx_buffer = b""
        # O_NONBLOCK: ha a túloldalon senki nem olvas, ne akadjon el az írás,
        # inkább dobjuk el a keretet (az igazi kártya is így viselkedne).
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        tty.setraw(self.fd)
        termios.tcflush(self.fd, termios.TCIOFLUSH)

        # A szimulátor saját terminálja: a billentyűk Enter nélkül jöjjenek.
        self.keyboard = sys.stdin.fileno() if sys.stdin.isatty() else None
        self.saved_terminal = None
        if self.keyboard is not None:
            self.saved_terminal = termios.tcgetattr(self.keyboard)
            tty.setcbreak(self.keyboard)

    def close(self):
        """Visszaállítja a terminált (kilépéskor mindenképp meg kell hívni)."""
        if self.saved_terminal is not None:
            termios.tcsetattr(self.keyboard, termios.TCSADRAIN, self.saved_terminal)

    def log(self, text):
        # A cbreak módban a \n nem viszi a sor elejére a kurzort, ezért \r\n.
        sys.stdout.write(text + "\r\n")
        sys.stdout.flush()

    def send(self, line):
        if self.verbose:
            self.log(f"-> {line}")
        try:
            os.write(self.fd, (line + "\n").encode("ascii"))
        except BlockingIOError:
            pass  # tele a puffer: ezt a sort eldobjuk

    def send_frame(self):
        for line in self.game.frame_lines():
            self.send(line)

    def read_lines(self):
        """Beolvas, ami jött, és visszaadja a teljes (\\n-re végződő) sorokat."""
        try:
            data = os.read(self.fd, 1024)
        except BlockingIOError:
            return []
        self.rx_buffer += data
        *lines, self.rx_buffer = self.rx_buffer.split(b"\n")
        # Egy \n nélküli, túl hosszú „sor” ne nőjön a végtelenségig.
        if len(self.rx_buffer) > MAX_LINE_LENGTH:
            self.rx_buffer = b""
        result = []
        for raw in lines:
            if len(raw) > MAX_LINE_LENGTH:
                self.log("   túl hosszú sor, eldobva")
                continue
            # A \r-t is levágjuk, hátha valaki \r\n-nel küld (pl. picocom).
            result.append(raw.decode("ascii", "replace").strip("\r "))
        return result

    def handle_command(self, line):
        """Egy beérkezett parancs végrehajtása. Hibás parancsot naplózunk és eldobunk."""
        g = self.game
        parts = line.split()
        if not parts:
            return
        self.log(f"<- {line}")
        cmd = parts[0]

        if cmd == "DIR" and len(parts) == 2 and parts[1] in DIRECTIONS:
            if g.state == "RUNNING":
                g.set_direction(parts[1])
        elif cmd == "START" and len(parts) == 1:
            g.start()
        elif cmd == "PAUSE" and len(parts) == 1:
            g.pause()
        elif cmd == "RESTART" and len(parts) == 1:
            g.reset()
        elif cmd == "CFG" and len(parts) == 3 and parts[2].isdigit():
            value = int(parts[2])
            if parts[1] == "SPEED" and SPEED_MIN <= value <= SPEED_MAX:
                g.speed = value
            elif parts[1] == "LENGTH" and LENGTH_MIN <= value <= LENGTH_MAX:
                g.length = value
                # A hossz csak új játéknál érvényesül, futó játékot nem rontunk el.
                if g.state == "READY":
                    g.reset()
            else:
                self.log(f"   hibás CFG érték, eldobva: {line}")
                return
        else:
            self.log(f"   ismeretlen parancs, eldobva: {line}")
            return
        # Minden változás után azonnal küldjük az új állapotot.
        self.send_frame()

    def handle_key(self, key):
        """A „kártya” egy kezelőszerve. False-t ad, ha ki kell lépni."""
        g = self.game
        if key in ("a", "\x1b[D"):
            if g.state == "RUNNING":
                g.turn("L")
                self.log("   csúszka: balra")
            return True
        if key in ("d", "\x1b[C"):
            if g.state == "RUNNING":
                g.turn("R")
                self.log("   csúszka: jobbra")
            return True
        if key in ("0", " "):
            g.button0()
            self.log("   BTN0")
        elif key in ("1", "r"):
            g.button1()
            self.log("   BTN1")
        elif key == "q":
            return False
        else:
            return True
        self.send_frame()
        return True

    def read_keys(self):
        """A szimulátor terminálján leütött billentyűk (a nyilak 3 bájtosak)."""
        data = os.read(self.keyboard, 32).decode("ascii", "replace")
        keys = []
        i = 0
        while i < len(data):
            if data.startswith("\x1b[", i) and i + 2 < len(data):
                keys.append(data[i:i + 3])
                i += 3
            else:
                keys.append(data[i])
                i += 1
        return keys

    def run(self):
        last_step = time.monotonic()
        last_send = 0.0
        prev_state = None
        sources = [self.fd] + ([self.keyboard] if self.keyboard is not None else [])

        while True:
            now = time.monotonic()
            interval = step_interval(self.game.speed)
            # Annyit várunk, amennyi a következő teendőig hátravan: futó
            # játékban a következő lépésig, egyébként a keret újraküldéséig.
            if self.game.state == "RUNNING":
                timeout = max(0.0, last_step + interval - now)
            else:
                timeout = max(0.0, last_send + IDLE_RESEND_SEC - now)

            readable, _, _ = select.select(sources, [], [], timeout)
            was_running = self.game.state == "RUNNING"
            if self.fd in readable:
                for line in self.read_lines():
                    self.handle_command(line)
            if self.keyboard is not None and self.keyboard in readable:
                for key in self.read_keys():
                    if not self.handle_key(key):
                        return

            now = time.monotonic()
            # Indításkor (vagy szünet után) az első lépés egy teljes lépésidő
            # múlva jön, ahogy a firmware game_start() függvényében is.
            if self.game.state == "RUNNING" and not was_running:
                last_step = now
            if self.game.state == "RUNNING" and now - last_step >= interval:
                self.game.step()
                last_step = now
                self.send_frame()
                last_send = now
            elif self.game.state != "RUNNING":
                last_step = now
                if now - last_send >= IDLE_RESEND_SEC:
                    self.send_frame()
                    last_send = now

            if self.game.state != prev_state:
                self.log(f"   állapot: {self.game.state} (pont: {self.game.score}, "
                         f"hossz: {self.game.snake_length()})")
                prev_state = self.game.state


def main():
    parser = argparse.ArgumentParser(description="Kígyós játék kártyaszimulátor (STK3700)")
    parser.add_argument("port", help="a szimulátor oldali virtuális port, pl. /tmp/ttyBOARD")
    parser.add_argument("-v", "--verbose", action="store_true", help="minden küldött sort kiír")
    args = parser.parse_args()

    try:
        board = Board(args.port, Game(), args.verbose)
    except OSError as e:
        sys.exit(f"Nem sikerült megnyitni: {args.port}: {e.strerror}")

    board.log(f"Szimulátor fut: {args.port}, pálya {BOARD_WIDTH}x{BOARD_HEIGHT} pont.")
    board.log("Kártya: a/d vagy nyilak = csúszka, 0/szóköz = BTN0, 1/r = BTN1, q = kilépés")
    try:
        board.run()
    except KeyboardInterrupt:
        pass
    finally:
        board.close()


if __name__ == "__main__":
    main()
