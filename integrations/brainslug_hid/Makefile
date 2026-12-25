# Modulo Brainslug MaizoWii HID generico.
# Precisa so do devkitPPC (headers e linker scripts do Brainslug, MIT,
# estao vendorizados nesta pasta). Uso:
#   export DEVKITPPC=/opt/devkitpro/devkitPPC
#   make            -> bin/maizo-hid.mod
# Sem devkitPPC local, o CI/host valida sintaxe e mapeamento
# (tools/test_brainslug_hid.py); o .mod so sai com a toolchain PPC.
ifeq ($(strip $(DEVKITPPC)),)
$(error Defina DEVKITPPC, ex.: export DEVKITPPC=/opt/devkitpro/devkitPPC)
endif

PREFIX  := $(DEVKITPPC)/bin/powerpc-eabi-
CC      := $(PREFIX)gcc
LD      := $(PREFIX)ld
BUILD   := build
TARGET  := bin/maizo-hid.mod

CFLAGS  := -O2 -Wall -Wextra -std=gnu99 -nostdinc -ffreestanding \
           -DGEKKO -DHW_RVL -D__wii__ -mrvl -mcpu=750 -meabi \
           -mhard-float -fshort-wchar -fno-common -msdata=none -memb \
           -ffunction-sections -fdata-sections -DNDEBUG \
           -Iinclude -I. \
           -I$(DEVKITPPC)/lib/gcc/powerpc-eabi/$(shell $(PREFIX)gcc -dumpversion)/include

# --relocatable: o Brainslug precisa das relocacoes para linkar no jogo.
LDFLAGS := --relocatable -s --gc-sections -u bslug_load -u bslug_meta \
           -T bslug.ld -Map $(BUILD)/maizo-hid.map
LD1FLAGS := --relocatable -s -T bslug_elf.ld

all: $(TARGET)

$(TARGET): $(BUILD)/output.elf | bin
	$(LD) $< $(LDFLAGS) -o $@

$(BUILD)/output.elf: $(BUILD)/main.o | $(BUILD)
	$(LD) $< $(LD1FLAGS) -o $@

$(BUILD)/main.o: main.c maizo_pad_map.h ../maizo_report.h \
                 include/bslug.h include/rvl/ipc.h include/rvl/Pad.h \
                 include/rvl/cache.h include/string.h | $(BUILD)
	$(CC) -c $(CFLAGS) $< -o $@

$(BUILD) bin:
	mkdir -p $@

clean:
	rm -rf $(BUILD) bin

.PHONY: all clean
