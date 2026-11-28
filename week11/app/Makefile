# Makefile for cpmon (cross-compiled for the board)

BR      ?= $(HOME)/projects/buildroot
CC      := $(BR)/output/host/bin/riscv32-buildroot-linux-gnu-gcc
CFLAGS  := -O2 -Wall -Wextra -I../../week9/driver

all: cpmon

cpmon: cpmon.c ../../week9/driver/custom_periph.h
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f cpmon

.PHONY: all clean
