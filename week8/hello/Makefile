# Makefile for out-of-tree kernel modules (Linux-on-LiteX, Nexys 4 DDR)
#
# KDIR  = the kernel build tree Buildroot produced (must match the running kernel)
# CROSS = the Buildroot RISC-V cross-compiler prefix

obj-m := hello.o

BR    ?= $(HOME)/projects/buildroot
KDIR  ?= $(BR)/output/build/linux-6.12
CROSS ?= $(BR)/output/host/bin/riscv32-buildroot-linux-gnu-

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=riscv CROSS_COMPILE=$(CROSS) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=riscv CROSS_COMPILE=$(CROSS) clean

.PHONY: all clean
