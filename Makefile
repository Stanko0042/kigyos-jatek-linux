# Makefile – a kígyós játék Linux oldali programjának fordítása
#
# Használat:
#   make            – fordítás (a futtatható fájl: ./snake)
#   make run        – fordítás és futtatás; kapcsolók: make run ARGS="-p /tmp/ttyLINUX"
#   make clean      – a fordítás során keletkezett fájlok törlése
#
# A kártyával (lásd TESZT-A-KARTYAN.md); más portnál: make board PORT=/dev/ttyACM1
#   make board      – a program indítása a kártyával
#   make test-board – automatikus protokoll-teszt a kártyán

PORT    ?= /dev/ttyACM0

CC      := gcc
CFLAGS  := -std=c11 -Wall -Wextra -g
LDLIBS  := -lncurses

SRC_DIR := src
BUILD   := build
TARGET  := snake

# Minden .c fájlt automatikusan felveszünk, így új modulnál nem kell a Makefile-t bővíteni.
SRCS := $(wildcard $(SRC_DIR)/*.c)
OBJS := $(SRCS:$(SRC_DIR)/%.c=$(BUILD)/%.o)

.PHONY: all run board test-board clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

# -MMD -MP: a fordító .d fájlokba írja, melyik .c melyik .h-t használja,
# így egy header módosítása után a megfelelő fájlok újrafordulnak.
$(BUILD)/%.o: $(SRC_DIR)/%.c | $(BUILD)
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD):
	mkdir -p $@

run: $(TARGET)
	./$(TARGET) $(ARGS)

board: $(TARGET)
	./$(TARGET) -p $(PORT) $(ARGS)

test-board:
	python3 tools/conformance.py $(PORT)

clean:
	rm -rf $(BUILD) $(TARGET)

-include $(OBJS:.o=.d)
