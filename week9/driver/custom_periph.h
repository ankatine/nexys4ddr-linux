/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
/*
 * custom_periph.h - shared interface between the custom_periph driver
 *                   and user-space programs (ioctl commands).
 *
 * Include this file from the driver AND from your C programs, so both
 * always agree on the command numbers.
 *
 * Register map: see REGISTERS.md (ctrl +0x00, counter +0x04,
 *               leds +0x08, switches +0x0C).
 */
#ifndef _CUSTOM_PERIPH_H
#define _CUSTOM_PERIPH_H

#include <linux/ioctl.h>
#include <linux/types.h>

/* One character that marks these ioctl commands as ours. */
#define CP_IOC_MAGIC		'c'

/* LEDs: 16 bits, bit n = LEDn. Values above 0xFFFF are rejected (EINVAL). */
#define CP_IOC_SET_LEDS		_IOW(CP_IOC_MAGIC, 1, __u32)
#define CP_IOC_GET_LEDS		_IOR(CP_IOC_MAGIC, 2, __u32)

/* Switches: 16 bits, bit n = SWn (1 = up). Read-only. */
#define CP_IOC_GET_SWITCHES	_IOR(CP_IOC_MAGIC, 3, __u32)

/* Counter: 32-bit count of 75 MHz clock ticks, wraps every ~57.3 s. */
#define CP_IOC_GET_COUNTER	_IOR(CP_IOC_MAGIC, 4, __u32)

/* Counter control, no data: */
#define CP_IOC_COUNTER_START	_IO(CP_IOC_MAGIC, 5)	/* ctrl = 0x1 */
#define CP_IOC_COUNTER_STOP	_IO(CP_IOC_MAGIC, 6)	/* ctrl = 0x0 */
#define CP_IOC_COUNTER_CLEAR	_IO(CP_IOC_MAGIC, 7)	/* clear, keep run/stop state */

/* Counter clock frequency, for converting ticks to time. */
#define CP_CLOCK_HZ		75000000u

#endif /* _CUSTOM_PERIPH_H */
