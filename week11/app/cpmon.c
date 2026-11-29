// SPDX-License-Identifier: GPL-2.0
/*
 * cpmon - live dashboard and LED modes for CustomPeriph (week 11 / Phase 3)
 *
 * Runs on the board in the serial terminal. Talks to the hardware only
 * through /dev/custom_periph and the ioctl commands in custom_periph.h.
 *
 * Two kinds of control, switched with the k key:
 *
 * SWITCH control (default): the two top switches (SW15, SW14) choose the mode
 *   00  MIRROR    LEDs copy the switches
 *   01  BINARY    LEDs show the hardware counter in binary
 *   10  SCANNER   one light runs back and forth
 *   11  CPU LOAD  LEDs fill up as Linux gets busier
 *   and SW2..SW0 set the speed of BINARY and SCANNER.
 *
 * KEYBOARD control: the program decides, the switches are only read
 *   1-5      choose the mode (5 = MANUAL: LEDs show a value you set)
 *   + / -    speed 0..7
 *   <- / ->  move the MANUAL pattern left / right (switches to MANUAL)
 *   x        type a hex value, Enter sets it, Esc cancels (switches to MANUAL)
 *
 * Always: q quit, c clear counter, s start/stop counter, p pause LED updates,
 *         r redraw the whole screen
 *
 * Build for the board with the Makefile; for a quick test on a PC:
 *   gcc -DCPMON_FAKE -o cpmon_fake cpmon.c   (simulated hardware)
 */
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "custom_periph.h"

#define DEV_PATH	"/dev/custom_periph"
#define LOOP_MS		2	/* LED update period */
#define DRAW_MS		100	/* screen refresh period (10 per second) */
#define CPU_MS		500	/* CPU load sampling period */

enum mode { MODE_MIRROR, MODE_BINARY, MODE_SCANNER, MODE_CPU, MODE_MANUAL };
static const char *const mode_name[] = { "MIRROR", "BINARY", "SCANNER", "CPU LOAD", "MANUAL" };
static const char *const mode_help[] = {
	"LEDs copy the switches",
	"LEDs show the hardware counter in binary",
	"one light runs back and forth",
	"LEDs fill up with Linux CPU load",
	"LEDs show a value set from the keyboard",
};

/* Keyboard control state (k key). */
static int kb_control;			/* 0 = switches decide, 1 = keyboard decides */
static enum mode kb_mode = MODE_MANUAL;
static unsigned int kb_speed = 3;	/* 0..7 */
static uint32_t manual = 0x0001;	/* LED value in MANUAL mode */
static int entering;			/* typing a hex value after x */
static char hexbuf[5];
static int hexlen;

static volatile sig_atomic_t quit;
static struct termios saved_tio;
static int tio_saved;

/* ------------------------------------------------------------------ */
/* Hardware access (real device, or simulated with -DCPMON_FAKE)       */
/* ------------------------------------------------------------------ */
#ifndef CPMON_FAKE
static int fd = -1;

static int hw_open(void)
{
	fd = open(DEV_PATH, O_RDWR);
	return fd < 0 ? -1 : 0;
}

static uint32_t hw_get(unsigned long cmd)
{
	uint32_t v = 0;

	if (ioctl(fd, cmd, &v) < 0) {
		perror("ioctl");
		quit = 1;
	}
	return v;
}

static void hw_set_leds(uint32_t v)
{
	if (ioctl(fd, CP_IOC_SET_LEDS, &v) < 0) {
		perror("SET_LEDS");
		quit = 1;
	}
}

static void hw_cmd(unsigned long cmd)
{
	if (ioctl(fd, cmd) < 0) {
		perror("ioctl");
		quit = 1;
	}
}

static void hw_close(void)
{
	close(fd);
}
#else
/* Simulated registers so the screen can be tested on a normal PC. */
static uint32_t f_leds, f_cnt_base, f_running = 1;
static double f_t0;

static double now_s(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static int hw_open(void) { f_t0 = now_s(); return 0; }
static void hw_close(void) { }
static void hw_set_leds(uint32_t v) { f_leds = v; }

static uint32_t f_counter(void)
{
	return f_running ? f_cnt_base + (uint32_t)((now_s() - f_t0) * CP_CLOCK_HZ) : f_cnt_base;
}

static uint32_t hw_get(unsigned long cmd)
{
	if (cmd == CP_IOC_GET_LEDS)
		return f_leds;
	if (cmd == CP_IOC_GET_SWITCHES)
		return 0x4000 | ((uint32_t)now_s() & 0x7);	/* BINARY mode, changing speed */
	return f_counter();
}

static void hw_cmd(unsigned long cmd)
{
	uint32_t c = f_counter();

	f_t0 = now_s();
	if (cmd == CP_IOC_COUNTER_CLEAR)
		f_cnt_base = 0;
	else
		f_cnt_base = c;
	if (cmd == CP_IOC_COUNTER_START)
		f_running = 1;
	if (cmd == CP_IOC_COUNTER_STOP)
		f_running = 0;
}
#endif

/* ------------------------------------------------------------------ */
/* Helpers                                                              */
/* ------------------------------------------------------------------ */
static uint64_t now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void sleep_ms(long ms)
{
	struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };

	nanosleep(&ts, NULL);
}

static void on_signal(int sig)
{
	(void)sig;
	quit = 1;
}

/* Keyboard: no Enter needed, no echo, reads do not block. */
static void term_raw(void)
{
	struct termios t;

	if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &saved_tio) < 0)
		return;
	tio_saved = 1;
	t = saved_tio;
	t.c_lflag &= ~(ICANON | ECHO);
	t.c_cc[VMIN] = 0;
	t.c_cc[VTIME] = 0;
	tcsetattr(STDIN_FILENO, TCSANOW, &t);
}

static void term_restore(void)
{
	if (tio_saved)
		tcsetattr(STDIN_FILENO, TCSANOW, &saved_tio);
	printf("\033[?25h\n");		/* show cursor again */
	fflush(stdout);
}

static int read_key(void)
{
	unsigned char c;

	return read(STDIN_FILENO, &c, 1) == 1 ? c : -1;
}

/* CPU load in percent from /proc/stat (difference since last call). */
static int cpu_load_percent(void)
{
	static unsigned long long last_total, last_idle;
	unsigned long long u, n, s, idle, iow, irq, sirq, total, d_total, d_idle;
	FILE *f = fopen("/proc/stat", "r");
	int pct = 0;

	if (!f)
		return 0;
	if (fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu",
		   &u, &n, &s, &idle, &iow, &irq, &sirq) == 7) {
		total = u + n + s + idle + iow + irq + sirq;
		d_total = total - last_total;
		d_idle = (idle + iow) - last_idle;
		if (last_total && d_total)
			pct = (int)(100 * (d_total - d_idle) / d_total);
		last_total = total;
		last_idle = idle + iow;
	}
	fclose(f);
	return pct;
}

/* Format 16 bits as boxes, bit 15 on the left like on the board. */
static void fmt_bits(char *out, size_t n, const char *label, uint32_t v)
{
	int i, len = snprintf(out, n, " %-9s 15 ", label);

	for (i = 15; i >= 0 && len < (int)n; i--) {
		len += snprintf(out + len, n - len, "%s%s", (v >> i) & 1 ? "[#]" : "[ ]",
				(i % 4 == 0 && i) ? " " : "");
	}
	if (len < (int)n)
		snprintf(out + len, n - len, " 0   0x%04x", v & 0xFFFF);
}

/* ------------------------------------------------------------------ */
/* LED modes                                                            */
/* ------------------------------------------------------------------ */
static uint32_t scanner(uint32_t counter, unsigned int speed)
{
	/* one step every 2^(24-speed) ticks: speed 0 = ~4.5 steps/s, 7 = ~570/s */
	uint32_t step = counter >> (24 - speed);
	unsigned int pos = step % 30;	/* 0..15 going left, 16..29 coming back */

	return 1u << (pos < 16 ? pos : 30 - pos);
}

static uint32_t cpu_bar(int pct)
{
	int n = (pct * 16 + 50) / 100;	/* 0..16 LEDs */

	return n >= 16 ? 0xFFFF : (1u << n) - 1;
}

static uint32_t rotl16(uint32_t v)
{
	return ((v << 1) | (v >> 15)) & 0xFFFF;
}

static uint32_t rotr16(uint32_t v)
{
	return ((v >> 1) | (v << 15)) & 0xFFFF;
}

static uint32_t leds_for_mode(enum mode m, uint32_t sw, uint32_t counter, int cpu,
			      unsigned int speed)
{
	switch (m) {
	case MODE_MIRROR:
		return sw;
	case MODE_BINARY:
		return (counter >> (26 - speed)) & 0xFFFF;	/* LSB ~0.56 .. 72 Hz */
	case MODE_SCANNER:
		return scanner(counter, speed);
	case MODE_CPU:
		return cpu_bar(cpu);
	case MODE_MANUAL:
	default:
		return manual;
	}
}

/* ------------------------------------------------------------------ */
/* Screen                                                               */
/*                                                                      */
/* The fixed lines are drawn once. Each refresh only sends the lines   */
/* whose text changed, positioned with "ESC[row;1H". This keeps the     */
/* data on the 115200-baud serial console small, so 10 refreshes per    */
/* second fit easily and the view lags less behind the LEDs.            */
/* ------------------------------------------------------------------ */
#define ROWS		13
#define LINE_LEN	128

static char shown[ROWS + 1][LINE_LEN];	/* what is on screen now, per row */

static void put_line(int row, const char *text)
{
	if (strcmp(shown[row], text) == 0)
		return;				/* unchanged: send nothing */
	printf("\033[%d;1H%s\033[K", row, text);
	snprintf(shown[row], LINE_LEN, "%s", text);
}

static void draw_static(void)
{
	memset(shown, 0, sizeof(shown));
	printf("\033[2J\033[H");
	put_line(2,  " -------------------------------------------------------------------------");
	put_line(10, " -------------------------------------------------------------------------");
	put_line(11, " Switches  SW15..14: 00 MIRROR 01 BINARY 10 SCANNER 11 CPU   SW2..0 speed");
	put_line(12, " Keyboard  1-5 mode (5 MANUAL)  +/- speed  <- -> move  x hex value");
	put_line(13, " Keys      k switch/keyboard  q quit  c clear  s start/stop  p pause  r redraw");
	fflush(stdout);
}

static void draw(enum mode m, unsigned int speed, uint32_t sw, uint32_t leds, uint32_t counter,
		 int running, int paused, int cpu, double rate, uint64_t up_ms,
		 unsigned long sw_changes)
{
	unsigned int up = (unsigned int)(up_ms / 1000);
	char l[LINE_LEN];

	snprintf(l, sizeof(l), " CustomPeriph monitor   (cpmon)          app uptime %02u:%02u:%02u",
		 up / 3600, (up / 60) % 60, up % 60);
	put_line(1, l);
	fmt_bits(l, sizeof(l), "Switches", sw);
	put_line(3, l);
	fmt_bits(l, sizeof(l), "LEDs", leds);
	put_line(4, l);
	if (entering)
		snprintf(l, sizeof(l), " Control   KEYBOARD   hex value: %s_   (Enter = set, Esc = cancel)",
			 hexbuf);
	else if (kb_control)
		snprintf(l, sizeof(l), " Control   KEYBOARD   speed %u        (k = back to switches)", speed);
	else
		snprintf(l, sizeof(l), " Control   SWITCHES   speed %u        (k = keyboard control)", speed);
	put_line(5, l);
	if (kb_control)
		snprintf(l, sizeof(l), " Mode      %-8s  (keyboard)%s", mode_name[m],
			 paused ? "   [LEDs PAUSED]" : "");
	else
		snprintf(l, sizeof(l), " Mode      %-8s  (SW15..14 = %u%u)%s", mode_name[m],
			 (sw >> 15) & 1, (sw >> 14) & 1, paused ? "   [LEDs PAUSED]" : "");
	put_line(6, l);
	snprintf(l, sizeof(l), "           %s", mode_help[m]);
	put_line(7, l);
	snprintf(l, sizeof(l), " Counter   %10u ticks = %8.3f s   %s", counter,
		 (double)counter / CP_CLOCK_HZ, running ? "running" : "STOPPED");
	put_line(8, l);
	snprintf(l, sizeof(l), " Linux     CPU load %3d %%     LED updates %6.0f /s    switch changes %lu",
		 cpu, rate, sw_changes);
	put_line(9, l);
	printf("\033[14;1H");		/* park the cursor below the dashboard */
	fflush(stdout);
}

int main(void)
{
	uint64_t t_start, t_draw = 0, t_cpu = 0, t_rate;
	unsigned long loops = 0, loops_rate = 0, sw_changes = 0;
	uint32_t sw = 0, last_sw = 0xFFFFFFFF, leds = 0, counter = 0;
	int running = 1, paused = 0, cpu = 0, key;
	double rate = 0;
	enum mode m = MODE_MIRROR;
	unsigned int speed = 0;

	if (hw_open() < 0) {
		fprintf(stderr, "cannot open %s: %s (is the driver loaded?)\n",
			DEV_PATH, strerror(errno));
		return 1;
	}

	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	term_raw();
	printf("\033[?25l");			/* hide cursor */
	draw_static();

	hw_cmd(CP_IOC_COUNTER_START);
	cpu_load_percent();			/* first sample sets the baseline */
	t_start = t_rate = now_ms();

	while (!quit) {
		uint64_t t = now_ms();

		/* keyboard */
		while ((key = read_key()) >= 0) {
			if (key == 27) {	/* Esc, or the start of an arrow key: ESC [ C / ESC [ D */
				int k2, k3;

				sleep_ms(5);	/* let the rest of the sequence arrive */
				k2 = read_key();
				k3 = read_key();
				if (k2 == '[' && (k3 == 'C' || k3 == 'D') && kb_control) {
					kb_mode = MODE_MANUAL;
					if (manual == 0)
						manual = 0x0001;
					manual = (k3 == 'D') ? rotl16(manual) : rotr16(manual);
				} else if (entering) {
					entering = 0;		/* plain Esc cancels */
				}
				continue;
			}
			if (entering) {		/* typing a hex value */
				if (isxdigit(key) && hexlen < 4) {
					hexbuf[hexlen++] = (char)toupper(key);
					hexbuf[hexlen] = '\0';
				} else if ((key == 127 || key == 8) && hexlen > 0) {
					hexbuf[--hexlen] = '\0';	/* Backspace */
				} else if (key == '\r' || key == '\n') {
					if (hexlen > 0)
						manual = (uint32_t)strtoul(hexbuf, NULL, 16) & 0xFFFF;
					entering = 0;
				}
				continue;
			}
			switch (key) {
			case 'q': case 'Q':
				quit = 1;
				break;
			case 'c': case 'C':
				hw_cmd(CP_IOC_COUNTER_CLEAR);
				break;
			case 's': case 'S':
				running = !running;
				hw_cmd(running ? CP_IOC_COUNTER_START : CP_IOC_COUNTER_STOP);
				break;
			case 'p': case 'P':
				paused = !paused;
				break;
			case 'r': case 'R':		/* redraw everything */
				draw_static();
				break;
			case 'k': case 'K':		/* switch / keyboard control */
				kb_control = !kb_control;
				if (kb_control) {	/* start from what the switches showed */
					kb_mode = m;
					kb_speed = sw & 0x7;
				}
				break;
			case '1': case '2': case '3': case '4': case '5':
				if (kb_control)
					kb_mode = (enum mode)(key - '1');
				break;
			case '+': case '=':
				if (kb_control && kb_speed < 7)
					kb_speed++;
				break;
			case '-': case '_':
				if (kb_control && kb_speed > 0)
					kb_speed--;
				break;
			case 'x': case 'X':
				if (kb_control) {
					kb_mode = MODE_MANUAL;
					entering = 1;
					hexlen = 0;
					hexbuf[0] = '\0';
				}
				break;
			}
		}

		/* hardware */
		sw = hw_get(CP_IOC_GET_SWITCHES);
		counter = hw_get(CP_IOC_GET_COUNTER);
		if (sw != last_sw) {
			if (last_sw != 0xFFFFFFFF)
				sw_changes++;
			last_sw = sw;
		}
		if (kb_control) {
			m = kb_mode;
			speed = kb_speed;
		} else {
			m = (enum mode)((sw >> 14) & 0x3);
			speed = sw & 0x7;
		}

		if (t - t_cpu >= CPU_MS) {
			cpu = cpu_load_percent();
			t_cpu = t;
		}

		if (!paused) {
			leds = leds_for_mode(m, sw, counter, cpu, speed);
			hw_set_leds(leds);
			loops++;
		}

		/* statistics and screen */
		if (t - t_rate >= 1000) {
			rate = (loops - loops_rate) * 1000.0 / (double)(t - t_rate);
			loops_rate = loops;
			t_rate = t;
		}
		if (t - t_draw >= DRAW_MS) {
			draw(m, speed, sw, leds, counter, running, paused, cpu, rate, t - t_start, sw_changes);
			t_draw = t;
		}

		sleep_ms(LOOP_MS);
	}

	hw_set_leds(0);
	hw_close();
	term_restore();
	printf("cpmon stopped. LEDs off.\n");
	return 0;
}
