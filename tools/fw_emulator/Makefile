# Makefile – a firmware-emulátor fordítása (a firmware logikája a PC-n)
#
# A bszf-kigyos-jatek/ valódi forrásait fordítja le, a hardverfüggő részek
# helyett a stub/ fejlécekkel és a host_hw.c-vel.
#
# Használat (ebből a mappából):
#   make         – fordítás (a futtatható fájl: build/fw_emulator)
#   make clean   – a fordítás során keletkezett fájlok törlése
#
# Miért másoljuk a forrásokat? A firmware mappájában valódi segmentlcd.h és
# caplesense.h is van, és az idézőjeles #include mindig a forrásfájl saját
# mappájában keres először – így a pótló fejléceink nem érvényesülnének.
# A build/src mappában viszont csak a szükséges fájlok vannak.

CC      := gcc
CFLAGS  := -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -g

# Ha a firmware máshol van: make FW_DIR=/útvonal/a/firmware-hez
FW_DIR  ?= ../../bszf-kigyos-jatek
BUILD   := build
TARGET  := $(BUILD)/fw_emulator

# A hardvertől független firmware-modulok (a uart.c és a timing.c helyett a host_hw.c fut).
FW_MODULES := app game protocol display random input
FW_HEADERS := app.h game.h protocol.h display.h random.h input.h \
              timing.h uart.h segmentlcd_individual.h

FW_SRCS   := $(FW_MODULES:%=$(BUILD)/src/%.c)
FW_COPIES := $(FW_SRCS) $(FW_HEADERS:%=$(BUILD)/src/%)
HOST_SRCS := host_main.c host_hw.c

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(HOST_SRCS) $(FW_COPIES) host_hw.h $(wildcard stub/*.h)
	$(CC) $(CFLAGS) -Istub -I$(BUILD)/src -I. -o $@ $(HOST_SRCS) $(FW_SRCS)

# A firmware-fájl csak akkor másolódik újra, ha az eredeti megváltozott.
$(BUILD)/src/%: $(FW_DIR)/% | $(BUILD)/src
	cp $< $@

$(BUILD)/src:
	mkdir -p $@

clean:
	rm -rf $(BUILD)
