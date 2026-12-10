PSL1GHT     ?= /usr/local/ps3dev
PS3DEV      ?= /usr/local/ps3dev
export PATH := $(PATH):$(PS3DEV)/bin:$(PS3DEV)/ppu/bin:$(PS3DEV)/spu/bin:$(PSL1GHT)/bin

all:
	@find $(PS3DEV) -name "*prx*" -o -name "*.ld" 2>/dev/null
