# Makefile for the custom_periph user-space tools (cross-compiled for the board)

BR      ?= $(HOME)/projects/buildroot
CC      := $(BR)/output/host/bin/riscv32-buildroot-linux-gnu-gcc
CFLAGS  := -O2 -Wall -Wextra -I../../week9/driver

PROGS   := cp_test cp_selftest

all: $(PROGS)

%: %.c ../../week9/driver/custom_periph.h
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(PROGS)

.PHONY: all clean
