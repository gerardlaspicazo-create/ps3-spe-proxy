PSL1GHT     ?= /usr/local/ps3dev
PS3DEV      ?= /usr/local/ps3dev
export PATH := $(PATH):$(PS3DEV)/bin:$(PS3DEV)/ppu/bin:$(PS3DEV)/spu/bin:$(PSL1GHT)/bin

PPU_CC      = ppu-gcc
PPU_OBJCOPY = ppu-objcopy
SPU_CC      = spu-gcc
SPRXLINKER  = sprxlinker
MAKE_SELF   = make_self

SPRX_CRT    = $(PS3DEV)/ppu/powerpc64-ps3-elf/lib/lv2-sprx.o
PPU_CFLAGS  = -O2 -Wall -mcpu=cell -ffunction-sections -fdata-sections -I$(PSL1GHT)/ppu/include -I$(PS3DEV)/ppu/include
PPU_LDFLAGS = -nostartfiles -Wl,-q -B$(PSL1GHT)/ppu/lib -L$(PSL1GHT)/ppu/lib -L$(PS3DEV)/ppu/lib -lnet -lsysutil -lsysmodule -lrt -llv2
SPU_CFLAGS  = -Os -Wall -std=c99 -I$(PSL1GHT)/spu/include -I$(PS3DEV)/spu/include

all: spe_proxy.sprx

spu/spu_main.elf: spu/spu_main.c
	$(SPU_CC) $(SPU_CFLAGS) $< -o $@

spu_embedded.o: spu/spu_main.elf
	$(PPU_OBJCOPY) -I binary -O elf64-powerpc -B powerpc:common64 $< $@

spe_proxy.elf: $(SPRX_CRT) ppu/main.c spu_embedded.o
	$(PPU_CC) $(PPU_CFLAGS) $^ $(PPU_LDFLAGS) -o $@

spe_proxy.sprx: spe_proxy.elf
	$(SPRXLINKER) $<
	$(MAKE_SELF) $< $@

clean:
	rm -f spu/spu_main.elf spu_embedded.o spe_proxy.elf spe_proxy.sprx

