# Makefile for the custom_periph platform driver (Linux-on-LiteX, Nexys 4 DDR)

obj-m := custom_periph_drv.o

BR    ?= $(HOME)/projects/buildroot
KDIR  ?= $(BR)/output/build/linux-6.12
CROSS ?= $(BR)/output/host/bin/riscv32-buildroot-linux-gnu-

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=riscv CROSS_COMPILE=$(CROSS) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=riscv CROSS_COMPILE=$(CROSS) clean

.PHONY: all clean
