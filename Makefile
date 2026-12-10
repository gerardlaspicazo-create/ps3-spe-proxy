PPU_CC      = ppu-lv2-gcc
PPU_OBJCOPY = ppu-lv2-objcopy
SPU_CC      = spu-lv2-gcc
MAKE_FSELF  = make_fself

PPU_CFLAGS  = -Os -Wall -mcpu=cell -ffunction-sections -fdata-sections -Ivsh/include
PPU_LDFLAGS = -mprx -Wl,--gc-sections -Lvsh/lib -lnet_stub -lsysutil_stub -lsysmodule_stub
SPU_CFLAGS  = -Os -Wall -std=c99

all: spe_proxy.sprx

spu/spu_main.elf: spu/spu_main.c
	$(SPU_CC) $(SPU_CFLAGS) $< -o $@

spu_embedded.o: spu/spu_main.elf
	$(PPU_OBJCOPY) -I binary -O elf64-powerpc-cell -B powerpc:common64 $< $@

spe_proxy.prx: ppu/main.c spu_embedded.o
	$(PPU_CC) $(PPU_CFLAGS) $^ $(PPU_LDFLAGS) -o $@

spe_proxy.sprx: spe_proxy.prx
	$(MAKE_FSELF) $< $@

clean:
	rm -f spu/spu_main.elf spu_embedded.o spe_proxy.prx spe_proxy.sprx
