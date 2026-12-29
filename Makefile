# Emu68Meter, built with bebbo's m68k-amigaos-gcc 6.5.
#   make        build/Emu68Meter (stripped) and build/Emu68Meter.sym (with debug symbols)
#   make clean

AMIGA_CC  ?= $(HOME)/amiga-gcc/bin/m68k-amigaos-gcc
AMIGA_AS  ?= $(HOME)/amiga-gcc/bin/vasmm68k_mot
AMIGA_STRIP ?= $(HOME)/amiga-gcc/bin/m68k-amigaos-strip
SDK_INC   ?= /mnt/c/Developers/SDK/Include_H

# -fno-peephole2: the m68k peephole2 of gcc 6.5.0b merges two clears of adjacent fields of different sizes into one
# clr.l. -fno-if-conversion: it tests a 64-bit value by its high half only.
# -Wno-parentheses: the code uses "if (key = DT_OpenKey(...))".
# -fno-common: libnix opens a library for each base name it finds as a tentative definition.
CFLAGS  = -noixemul -O2 -fno-peephole2 -fno-if-conversion -fno-common -m68020 -std=gnu89 -g -Wall -Wextra \
          -Wno-pointer-sign -Wno-parentheses -Iinclude -idirafter $(SDK_INC)
ASFLAGS = -Fhunk -m68020 -m68882 -quiet

SRC     = src
BUILD   = build
OBJECTS = $(BUILD)/Main.o $(BUILD)/Gui.o $(BUILD)/Meter.o $(BUILD)/Stats.o $(BUILD)/Skin.o $(BUILD)/SkinData.o $(BUILD)/Png.o \
          $(BUILD)/Prefs.o $(BUILD)/Log.o $(BUILD)/Rexx.o $(BUILD)/DeviceTree.o $(BUILD)/MailBox.o $(BUILD)/Thermal.o $(BUILD)/Reader.o $(BUILD)/Ppc.o \
          $(BUILD)/Assembly.o

all: $(BUILD)/Emu68Meter

$(BUILD)/Emu68Meter: $(BUILD)/Emu68Meter.sym
	$(AMIGA_STRIP) -o $@ $<

$(BUILD)/Emu68Meter.sym: $(OBJECTS)
	$(AMIGA_CC) $(CFLAGS) -o $@ $(OBJECTS) -lmui

# -MMD -MP: gcc writes the headers each object reads (build/*.d), a change in one of them, in include/ too, rebuilds it
$(BUILD)/%.o: $(SRC)/%.c Makefile | $(BUILD)
	$(AMIGA_CC) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/Assembly.o: $(SRC)/Assembly.a Makefile | $(BUILD)
	$(AMIGA_AS) $(ASFLAGS) -o $@ $<

$(BUILD):
	mkdir -p $(BUILD)

-include $(OBJECTS:.o=.d)

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(BUILD)/Emu68Meter $(BUILD)/Emu68Meter.sym

.PHONY: all clean
