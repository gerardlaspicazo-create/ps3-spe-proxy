PSL1GHT     ?= /usr/local/ps3dev
PS3DEV      ?= /usr/local/ps3dev
export PATH := $(PATH):$(PS3DEV)/bin:$(PS3DEV)/ppu/bin:$(PS3DEV)/spu/bin:$(PSL1GHT)/bin

PPU_CC      = ppu-gcc
PPU_OBJCOPY = ppu-objcopy
SPU_CC      = spu-gcc
FSELF       = fself.py
SPRX        = sprx.py

2. PPU_CFLAGS  = -O2 -Wall -mcpu=cell -ffunction-sections -fdata-sections -I$(PSL1GHT)/ppu/include -I$(PS3DEV)/ppu/include
PPU_LDFLAGS = -B$(PSL1GHT)/ppu/lib -Wl,--gc-sections -L$(PSL1GHT)/ppu/lib -L$(PS3DEV)/ppu/lib -lnet -lsysutil -lsysmodule -lrt -llv2
SPU_CFLAGS  = -Os -Wall -std=c99 -I$(PSL1GHT)/spu/include -I$(PS3DEV)/spu/include

all: info spe_proxy.sprx

info:
	@echo "PS3DEV=$(PS3DEV) PSL1GHT=$(PSL1GHT)"
	@ls -la $(PSL1GHT)/ppu/lib/prx* $(PS3DEV)/ppu/lib/prx* 2>/dev/null || true

spu/spu_main.elf: spu/spu_main.c
	$(SPU_CC) $(SPU_CFLAGS) $< -o $@

spu_embedded.o: spu/spu_main.elf
	$(PPU_OBJCOPY) -I binary -O elf64-powerpc -B powerpc:common64 $< $@

spe_proxy.elf: ppu/main.c spu_embedded.o
	$(PPU_CC) $(PPU_CFLAGS) $^ $(PPU_LDFLAGS) -o $@

spe_proxy.prx: spe_proxy.elf
	$(SPRX) $< $@

spe_proxy.sprx: spe_proxy.prx
	$(FSELF) -n $< $@

clean:
	rm -f spu/spu_main.elf spu_embedded.o spe_proxy.elf spe_proxy.prx spe_proxy.sprx
