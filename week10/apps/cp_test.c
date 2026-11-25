// SPDX-License-Identifier: GPL-2.0
/*
 * cp_test.c - command-line tool for /dev/custom_periph (ioctl interface).
 *
 * Usage: cp_test <command> [argument]
 *   leds [VALUE]    set LEDs to VALUE (e.g. 0xA5A5), or print them if no VALUE
 *   switches        print the switches
 *   counter         print the counter (ticks and seconds)
 *   status          print LEDs, switches and counter
 *   start | stop | clear
 *                   counter control (clear keeps the run/stop state)
 *   mirror          LEDs follow the switches until Ctrl+C
 *   second [N]      measure 1 s of sleep with the hardware counter, N times
 *   bench [N]       measure the cost of one ioctl call (N repetitions)
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "custom_periph.h"

#define DEV_PATH "/dev/custom_periph"

static int fd = -1;
static volatile sig_atomic_t stop_requested;

static void on_sigint(int sig)
{
	(void)sig;
	stop_requested = 1;
}

/* ioctl helpers: exit with a clear message on failure */
static void cp_cmd(unsigned long cmd, const char *name)
{
	if (ioctl(fd, cmd) < 0) {
		fprintf(stderr, "%s failed: %s\n", name, strerror(errno));
		exit(1);
	}
}

static uint32_t cp_get(unsigned long cmd, const char *name)
{
	uint32_t v;

	if (ioctl(fd, cmd, &v) < 0) {
		fprintf(stderr, "%s failed: %s\n", name, strerror(errno));
		exit(1);
	}
	return v;
}

static void cp_set(unsigned long cmd, uint32_t v, const char *name)
{
	if (ioctl(fd, cmd, &v) < 0) {
		fprintf(stderr, "%s failed: %s\n", name, strerror(errno));
		exit(1);
	}
}

#define GET_COUNTER()	cp_get(CP_IOC_GET_COUNTER, "GET_COUNTER")
#define GET_SWITCHES()	cp_get(CP_IOC_GET_SWITCHES, "GET_SWITCHES")
#define GET_LEDS()	cp_get(CP_IOC_GET_LEDS, "GET_LEDS")
#define SET_LEDS(v)	cp_set(CP_IOC_SET_LEDS, (v), "SET_LEDS")

static void usage(void)
{
	fprintf(stderr,
		"usage: cp_test <command> [argument]\n"
		"  leds [VALUE]  set or print LEDs (VALUE 0..0xFFFF)\n"
		"  switches      print switches\n"
		"  counter       print counter\n"
		"  status        print LEDs, switches, counter\n"
		"  start|stop|clear   counter control\n"
		"  mirror        LEDs follow switches until Ctrl+C\n"
		"  second [N]    measure 1 s with the hardware counter (N times)\n"
		"  bench [N]     measure cost of one ioctl (N repetitions)\n");
	exit(2);
}

static void sleep_ms(long ms)
{
	struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };

	nanosleep(&ts, NULL);
}

/* LEDs follow switches; prints how many updates per second it achieved. */
static void do_mirror(void)
{
	unsigned long loops = 0;
	uint64_t total = 0;		/* elapsed ticks, safe across counter wraps */
	uint32_t last, now;

	signal(SIGINT, on_sigint);
	printf("LEDs follow switches. Press Ctrl+C to stop.\n");
	cp_cmd(CP_IOC_COUNTER_START, "COUNTER_START");
	last = GET_COUNTER();
	while (!stop_requested) {
		SET_LEDS(GET_SWITCHES());
		loops++;
		if ((loops & 0x3FF) == 0) {	/* every 1024 loops, well under 57 s */
			now = GET_COUNTER();
			total += (uint32_t)(now - last);
			last = now;
		}
	}
	now = GET_COUNTER();
	total += (uint32_t)(now - last);
	printf("\n%lu updates in %.3f s = %.0f updates/s\n", loops,
	       (double)total / CP_CLOCK_HZ, loops / ((double)total / CP_CLOCK_HZ));
}

/* Clear+start counter, sleep 1 s, read: shows the real clock rate. */
static void do_second(int n)
{
	double sum = 0, min = 1e30, max = 0;
	int i;

	cp_cmd(CP_IOC_COUNTER_START, "COUNTER_START");
	for (i = 0; i < n; i++) {
		uint32_t a, b;
		double mhz;

		a = GET_COUNTER();
		sleep_ms(1000);
		b = GET_COUNTER();
		mhz = (double)(uint32_t)(b - a) / 1e6;
		printf("run %2d: %10u ticks during sleep(1 s) -> %.3f MHz apparent\n", i + 1, b - a, mhz);
		sum += mhz;
		if (mhz < min)
			min = mhz;
		if (mhz > max)
			max = mhz;
	}
	if (n > 1)
		printf("avg %.3f MHz, min %.3f, max %.3f -> sleep length varied by %.3f ms\n",
		       sum / n, min, max, (max - min) * 1e6 / CP_CLOCK_HZ * 1000.0);
}

/* Cost of one ioctl, measured with the hardware counter itself. */
static void do_bench(int n)
{
	uint32_t a, b;
	double ticks;
	int i;

	cp_cmd(CP_IOC_COUNTER_START, "COUNTER_START");

	/* 1) GET_COUNTER back to back: difference = one ioctl round trip */
	a = GET_COUNTER();
	for (i = 0; i < n; i++)
		(void)GET_COUNTER();
	b = GET_COUNTER();
	ticks = (double)(uint32_t)(b - a) / (n + 1);
	printf("GET_COUNTER : %8.0f ticks = %7.2f us per call\n",
	       ticks, ticks / (CP_CLOCK_HZ / 1e6));

	/* 2) SET_LEDS: how fast can a program change the LEDs */
	a = GET_COUNTER();
	for (i = 0; i < n; i++)
		SET_LEDS(i & 0xFFFF);
	b = GET_COUNTER();
	ticks = (double)(uint32_t)(b - a) / n;
	printf("SET_LEDS    : %8.0f ticks = %7.2f us per call (%.0f changes/s)\n",
	       ticks, ticks / (CP_CLOCK_HZ / 1e6), CP_CLOCK_HZ / ticks);
	SET_LEDS(0);
}

int main(int argc, char **argv)
{
	const char *cmd;

	if (argc < 2)
		usage();
	cmd = argv[1];

	fd = open(DEV_PATH, O_RDWR);
	if (fd < 0) {
		fprintf(stderr, "cannot open %s: %s (is the driver loaded?)\n",
			DEV_PATH, strerror(errno));
		return 1;
	}

	if (!strcmp(cmd, "leds")) {
		if (argc > 2) {
			char *end;
			unsigned long v = strtoul(argv[2], &end, 0);

			if (*end || v > 0xFFFF) {
				fprintf(stderr, "bad LED value '%s' (0..0xFFFF)\n", argv[2]);
				return 2;
			}
			SET_LEDS((uint32_t)v);
		}
		printf("leds=0x%04x\n", GET_LEDS());
	} else if (!strcmp(cmd, "switches")) {
		printf("switches=0x%04x\n", GET_SWITCHES());
	} else if (!strcmp(cmd, "counter")) {
		uint32_t c = GET_COUNTER();

		printf("counter=%u (%.6f s)\n", c, (double)c / CP_CLOCK_HZ);
	} else if (!strcmp(cmd, "status")) {
		printf("leds=0x%04x switches=0x%04x counter=%u\n",
		       GET_LEDS(), GET_SWITCHES(), GET_COUNTER());
	} else if (!strcmp(cmd, "start")) {
		cp_cmd(CP_IOC_COUNTER_START, "COUNTER_START");
	} else if (!strcmp(cmd, "stop")) {
		cp_cmd(CP_IOC_COUNTER_STOP, "COUNTER_STOP");
	} else if (!strcmp(cmd, "clear")) {
		cp_cmd(CP_IOC_COUNTER_CLEAR, "COUNTER_CLEAR");
	} else if (!strcmp(cmd, "mirror")) {
		do_mirror();
	} else if (!strcmp(cmd, "second")) {
		do_second(argc > 2 ? atoi(argv[2]) : 1);
	} else if (!strcmp(cmd, "bench")) {
		do_bench(argc > 2 ? atoi(argv[2]) : 10000);
	} else {
		usage();
	}

	close(fd);
	return 0;
}
