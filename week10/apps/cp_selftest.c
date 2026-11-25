// SPDX-License-Identifier: GPL-2.0
/*
 * cp_selftest.c - automatic PASS/FAIL test of the custom_periph driver
 *                 and hardware, the on-board counterpart of the Migen
 *                 simulation testbench.
 *
 * Usage: cp_selftest            (asks you to set a switch pattern)
 *        cp_selftest --no-switch (skips the switch check)
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "custom_periph.h"

#define DEV_PATH	"/dev/custom_periph"
#define MS_TICKS	(CP_CLOCK_HZ / 1000u)	/* 75 000 ticks per ms */

static int fd;
static int passed, total;

static void check(const char *name, int ok, const char *fmt, unsigned long a, unsigned long b)
{
	total++;
	if (ok)
		passed++;
	printf("%s  %-44s ", ok ? "PASS" : "FAIL", name);
	printf(fmt, a, b);
	printf("\n");
}

static void sleep_ms(long ms)
{
	struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };

	nanosleep(&ts, NULL);
}

static uint32_t get(unsigned long cmd)
{
	uint32_t v = 0xDEADBEEF;

	if (ioctl(fd, cmd, &v) < 0)
		perror("ioctl");
	return v;
}

static int set(unsigned long cmd, uint32_t v)
{
	return ioctl(fd, cmd, &v);
}

int main(int argc, char **argv)
{
	int ask_switches = !(argc > 1 && !strcmp(argv[1], "--no-switch"));
	uint32_t a, b, c, v;
	char buf[128];
	int ret, err;
	ssize_t n;

	fd = open(DEV_PATH, O_RDWR);
	if (fd < 0) {
		printf("FAIL  open %s: %s\n", DEV_PATH, strerror(errno));
		return 1;
	}
	printf("custom_periph self-test\n\n");

	/* --- LEDs via ioctl -------------------------------------------- */
	set(CP_IOC_SET_LEDS, 0xA5A5);
	v = get(CP_IOC_GET_LEDS);
	check("LEDs: set 0xA5A5, read back", v == 0xA5A5, "got 0x%04lx, expected 0x%04lx", v, 0xA5A5);

	set(CP_IOC_SET_LEDS, 0x5A5A);
	v = get(CP_IOC_GET_LEDS);
	check("LEDs: set 0x5A5A, read back", v == 0x5A5A, "got 0x%04lx, expected 0x%04lx", v, 0x5A5A);

	ret = set(CP_IOC_SET_LEDS, 0x1FFFF);
	err = errno;
	v = get(CP_IOC_GET_LEDS);
	check("LEDs: 0x1FFFF rejected with EINVAL", ret < 0 && err == EINVAL,
	      "ret %ld, errno %ld", (unsigned long)ret, (unsigned long)err);
	check("LEDs: unchanged after rejected value", v == 0x5A5A, "got 0x%04lx, expected 0x%04lx", v, 0x5A5A);

	/* --- unknown command ------------------------------------------- */
	ret = ioctl(fd, _IO(CP_IOC_MAGIC, 99));
	err = errno;
	check("unknown ioctl rejected with ENOTTY", ret < 0 && err == ENOTTY,
	      "ret %ld, errno %ld", (unsigned long)ret, (unsigned long)err);

	/* --- counter control ------------------------------------------- */
	ioctl(fd, CP_IOC_COUNTER_STOP);
	ioctl(fd, CP_IOC_COUNTER_CLEAR);
	a = get(CP_IOC_GET_COUNTER);
	sleep_ms(10);
	b = get(CP_IOC_GET_COUNTER);
	check("counter: stop + clear reads 0, stays 0", a == 0 && b == 0, "reads %lu, %lu", a, b);

	ioctl(fd, CP_IOC_COUNTER_START);
	a = get(CP_IOC_GET_COUNTER);
	sleep_ms(10);
	b = get(CP_IOC_GET_COUNTER);
	/* 10 ms = 750 000 ticks; allow 5..100 ms because Linux sleep is approximate */
	check("counter: runs after start (10 ms sleep)",
	      (uint32_t)(b - a) > 5 * MS_TICKS && (uint32_t)(b - a) < 100 * MS_TICKS,
	      "delta %lu ticks (expect ~%lu)", (uint32_t)(b - a), 10 * MS_TICKS);

	ioctl(fd, CP_IOC_COUNTER_STOP);
	a = get(CP_IOC_GET_COUNTER);
	sleep_ms(10);
	b = get(CP_IOC_GET_COUNTER);
	check("counter: holds after stop", a == b, "reads %lu, %lu", a, b);

	ioctl(fd, CP_IOC_COUNTER_START);
	sleep_ms(20);
	ioctl(fd, CP_IOC_COUNTER_CLEAR);
	c = get(CP_IOC_GET_COUNTER);
	sleep_ms(10);
	b = get(CP_IOC_GET_COUNTER);
	check("counter: clear while running restarts from 0", c < 5 * MS_TICKS && b > c,
	      "after clear %lu, 10 ms later %lu", c, b);

	a = get(CP_IOC_GET_COUNTER);
	sleep_ms(1000);
	b = get(CP_IOC_GET_COUNTER);
	check("counter: 1 s sleep = 75 MHz (74..77 M ticks)",
	      (uint32_t)(b - a) >= 74000000u && (uint32_t)(b - a) <= 77000000u,
	      "%lu ticks (expect ~%lu)", (uint32_t)(b - a), CP_CLOCK_HZ);

	/* --- text interface (write/read) ------------------------------- */
	n = write(fd, "0x1234\n", 7);
	check("text write \"0x1234\" accepted", n == 7, "returned %ld, expected %ld", (unsigned long)n, 7);
	n = read(fd, buf, sizeof(buf) - 1);
	buf[n > 0 ? n : 0] = '\0';
	buf[strcspn(buf, "\n")] = '\0';
	check("text read shows leds=0x1234", strstr(buf, "leds=0x1234") != NULL,
	      "%.0lu%.0lu", 0, 0);
	printf("      read: \"%s\"\n", buf);
	n = read(fd, buf, sizeof(buf));
	check("text read returns EOF on second call", n == 0, "returned %ld, expected %ld", (unsigned long)n, 0);

	n = write(fd, "hello\n", 6);
	err = errno;
	check("text write \"hello\" rejected with EINVAL", n < 0 && err == EINVAL,
	      "returned %ld, errno %ld", (unsigned long)n, (unsigned long)err);

	/* --- switches ---------------------------------------------------- */
	v = get(CP_IOC_GET_SWITCHES);
	check("switches: only lower 16 bits used", (v & ~0xFFFFu) == 0, "got 0x%08lx%.0lu", v, 0);

	if (ask_switches) {
		printf("\nSet SW15 and SW0 UP, all other switches DOWN, then press Enter...");
		fflush(stdout);
		if (fgets(buf, sizeof(buf), stdin)) {
			v = get(CP_IOC_GET_SWITCHES);
			check("switches: pattern SW15+SW0 = 0x8001", v == 0x8001,
			      "got 0x%04lx, expected 0x%04lx", v, 0x8001);
		}
	}

	/* restore a friendly state */
	set(CP_IOC_SET_LEDS, 0);
	ioctl(fd, CP_IOC_COUNTER_START);
	close(fd);

	printf("\n%d/%d checks passed\n", passed, total);
	return passed == total ? 0 : 1;
}
