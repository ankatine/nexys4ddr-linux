# Week 10 notes: test tools, robustness, measurements

## Summary

- Two user-space programs now use the driver's ioctl interface: `cp_test`, a command-line tool, and `cp_selftest`, an automatic PASS/FAIL test.
- The self-test passes **16/16** on the board, which is the hardware counterpart of the 10/10 Migen simulation.
- The driver survived the robustness tests and the device tree enable/disable test.
- I measured the cost of a driver call, compared the driver with `devmem`, and measured how precisely Linux `sleep` runs, using the hardware counter.
- `checkpatch.pl` (Linux 6.12) reports 0 errors. The only warning was a cosmetic one, which I fixed.

## Files

- `week10/apps/cp_test.c`, `cp_selftest.c`, `Makefile`. These are cross-compiled with `riscv32-buildroot-linux-gnu-gcc`. `file` reports `ELF 32-bit LSB executable, UCB RISC-V`.
- `week8/dt/custom_periph_disabled.dts`: the overlay with `status = "disabled"`, used for the device tree test.
- `DRIVER.md`: the driver documentation.

## Deploying to the board

1. PC: `make`, then `cp cp_test cp_selftest /mnt/c/fpga/tftp/`
2. Board: `tget cp_test cp_selftest`, then `chmod +x cp_test cp_selftest`. TFTP does not keep the executable bit.

## cp_test results

| Command | Result |
|---------|--------|
| `status` / `leds 0xA5A5` / `switches` | Correct values. The switches followed the board (0x1000, 0x0200, 0x0245 ...). |
| `start` → `counter` ×2 | 473 912 839 → 671 942 163 (grows) |
| `stop` → `counter` ×2 | 1 176 912 454, twice (holds) |
| `clear` → `counter` | 0 |
| `second 5` | 75.195 / 75.538 / 75.216 / 75.214 / 75.213 "MHz apparent". The average is 75.275. |
| `bench` | GET_COUNTER 3801 ticks = 50.7 µs per call. SET_LEDS 3460 ticks = 46.1 µs per call (21 678 changes/s). |
| `mirror` | 11 602 updates/s (43 s run). Each update is 2 ioctls ≈ 86 µs, which agrees with `bench`. |

### Interpreting `second`

- The counter clock is exactly 75 MHz.
- The extra ticks show that `sleep(1 s)` in Linux lasts longer than 1 s, typically by about 2.6 ms and in the worst run by about 7.2 ms.
- The reason: a sleeping task only wakes at the next timer tick and must then be scheduled. Across the five runs the sleep length varied by 4.6 ms.

### Interpreting `bench`

- One system call round trip costs about 3 500 CPU cycles on the 75 MHz VexRiscv.
- The register access itself takes only a few cycles. Most of the cost is entering and leaving the kernel.

## cp_selftest: 16/16 PASS

```
PASS  LEDs: set 0xA5A5, read back
PASS  LEDs: set 0x5A5A, read back
PASS  LEDs: 0x1FFFF rejected with EINVAL           ret -1, errno 22
PASS  LEDs: unchanged after rejected value
PASS  unknown ioctl rejected with ENOTTY           ret -1, errno 25
PASS  counter: stop + clear reads 0, stays 0
PASS  counter: runs after start (10 ms sleep)      delta 1081748 ticks
PASS  counter: holds after stop
PASS  counter: clear while running restarts from 0 after clear 3693, 10 ms later 1481795
PASS  counter: 1 s sleep = 75 MHz (74..77 M ticks) 75166037 ticks
PASS  text write "0x1234" accepted
PASS  text read shows leds=0x1234
PASS  text read returns EOF on second call
PASS  text write "hello" rejected with EINVAL      errno 22
PASS  switches: only lower 16 bits used
PASS  switches: pattern SW15+SW0 = 0x8001
16/16 checks passed
```

## Driver vs devmem (200 LED changes each)

| Method | Total | Per change | Relative to devmem |
|--------|-------|------------|---------------------|
| `devmem` loop | 28.32 s (user 8.36, sys 17.81) | 141.6 ms | 1× |
| `echo $i > /dev/custom_periph` loop | 0.87 s | 4.35 ms | ≈ 33× faster |
| ioctl from C (`cp_test bench`) | — | 0.046 ms | ≈ 3 000× faster |

- `devmem` starts a new process for each access, which explains the high `sys` time.
- The shell loop through the driver still opens and closes the device file each time.
- A C program opens the device once and makes one system call per change.

## Robustness

| Test | Result |
|------|--------|
| Two programs at once: `cp_test mirror &` plus `cat` and `cp_test status` | All worked. `leds == switches` (0x8193) throughout. The mutex prevented interference. |
| `mirror` beyond 57.3 s (the counter wrap) | Ran 57.7 s, and the rate was still correct (11 524/s). The wrap-safe accumulation works. |
| 20× `rmmod`/`insmod` loop | 20 clean removed / probe pairs, about 0.33 s each, no errors. `lsmod` shows the module once. |
| `rmmod` while the device is open (week 9) | Refused (EAGAIN), and allowed after the program closed the device |
| Bad input to `cp_test` | `0x10000` and `abc` are rejected. An unknown command prints usage. |
| `cp_test` with the driver unloaded | "cannot open /dev/custom_periph ... (is the driver loaded?)", with no crash |

## Device tree enable/disable test

1. I built `rv32_disabled.dtb` from `images/rv32.dtb` plus an overlay setting `status = "disabled"`, and placed it only in the TFTP folder.
2. Results with the disabled node:
   - `/proc/device-tree/soc/custom_periph@f0000800/status` → `disabled`
   - No `f0000800.custom_periph` in `/sys/bus/platform/devices/`
   - `insmod` succeeds and `lsmod` lists the module, but **no probe message** appears and `/dev/custom_periph` does not exist.
3. After restoring the normal `rv32.dtb` and rebooting, `insmod` prints the `mapped ... /dev/custom_periph ready` probe message again.

So the device tree, not the driver code, decides whether the hardware is used.

## Code style

- I ran `scripts/checkpatch.pl --no-tree -f` from Linux 6.12 on `custom_periph_drv.c` and `custom_periph.h`. It found 0 errors and 1 warning per file ("filename in the file").
- I fixed that warning by removing the file name from the header comment.

## Phase 2 checklist

- [x] Migen/LiteX peripheral (counter + LED register + switches), simulated and integrated (weeks 5–6)
- [x] LiteDRAM calibration study (week 7)
- [x] Kernel char driver using ioremap at `/dev/custom_periph`. It is a platform driver, and the address comes from the device tree (weeks 8–10).

## Next: Phase 3 (weeks 11–14)

- Week 11: user-space telemetry app built on `custom_periph.h`.
- Week 12: finish the app, plus the utilization report.
- Week 13: IEEE report draft.
- Week 14: final demo and submission.
