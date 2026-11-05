# Phase 2 notes — Weeks 5–6: CustomPeriph

## Summary

CustomPeriph adds three things to the LiteX SoC: a 32-bit cycle counter, the 16 LEDs and the 16 slide switches. It was written in Migen, simulated, built into the Nexys 4 DDR design and tested on the board from the BIOS and from Linux. With the framebuffer removed, the design now meets timing. Linux 5.14 boots with 119 MB of RAM.

## Setup

- Board: Nexys 4 DDR (XC7A100T-1CSG324), sys_clk 75 MHz
- LiteX 58322a1d2, litex-boards c0d9cdf1, linux-on-litex-vexriscv 05fc5e4
- Generate in WSL2 Ubuntu 22.04; build in Windows Vivado 2025.2
- Design changes are on branch `week6-custom-periph` of `linux-on-litex-vexriscv`

## Files in this folder

| File | What it is |
|------|------------|
| `custom_periph.py` | The peripheral (Migen/LiteX) |
| `test_custom_periph.py` | Simulation testbench, 10 checks |
| `REGISTERS.md` | Register map: the spec for the Linux driver |
| `custom_periph.gtkw` | GTKWave layout for `custom_periph.vcd` (regenerate it with the test) |
| `screenshots/` | GTKWave waveforms and LED photo |
| `reports_week6/` | Timing and utilization reports, `csr_week6.csv`, BIOS log, Linux boot log |
| `boot_week6.json` | litex_term image list for Linux on this design |

## Week 5 — Simulation

- `python3 test_custom_periph.py` gives **10/10 checks passed**.
- The GTKWave view confirms that:
  - the counter starts and stops with `enable`;
  - `clear` is a 1-cycle pulse;
  - writing `0x3` clears the counter and keeps it counting;
  - LEDs follow the register;
  - switches arrive 2 cycles late (`regs0` then `regs1`), which shows the synchronizer at work.
- The simulator clock is 10 ns (Migen default). On hardware it is 13.33 ns.
- Experiment A: changing an expected value makes that check FAIL (9/10), so the test really checks something.
- Experiment B: swapping the If/Elif order makes `enable` beat `clear`, so writing `0x3` no longer resets the counter.
  - The original test 5 **did not catch it**. Test 4 had already left the counter at 0, so it counted up from 0 either way.
  - Fix: test 5 now lets the counter run for 20 cycles before writing `0x3`.
  - The improved test catches the bug (9/10) and passes with the correct module (10/10).
  - Lesson: a passing test only proves what it actually checks.
- Gotcha: delete `__pycache__/` when swapping code back and forth. An edit with the same file size made within the same second can make Python load the stale cached copy.

## Week 6 — Integration

Changes, applied with `week6_patch.py`:

1. `make.py`:
   - `with_led_chaser=False` for nexys4ddr. The LedChaser owned the LED pins and was the old `leds` CSR at 0xf0003800.
   - Adds `soc.custom_periph = CustomPeriph(Cat(request_all("user_led")), Cat(request_all("user_sw")))`.
2. `boards.py`: commented out `"framebuffer"` in `Nexys4DDR`. It was the only failing timing path in week 4.

Register addresses from `csr.csv`:

| Register | Address | Access |
|----------|---------|--------|
| ctrl     | `0xf0000800` | RW |
| counter  | `0xf0000804` | RO |
| leds     | `0xf0000808` | RW |
| switches | `0xf000080c` | RO |

- The `leds_out` CSR from the LedChaser is gone.
- UART is at `0xf0001000`.

Build:

- `prep_vivado.py` copies `build/nexys4ddr/gateware` to `C:\fpga\week6_build` and rewrites the Linux paths in the `.tcl`. It does the same job as the manual `sed` step in week 4.
- In the Vivado Tcl console: `cd C:/fpga/week6_build`, then `source nexys4ddr.tcl`.
- The week 4 build is kept unchanged in `C:\fpga\nexys4ddr_build` as a fallback.

## Results

### Timing

| | Week 4 | Week 6 |
|---|---|---|
| WNS (setup) | negative (framebuffer paths) | **+0.329 ns** |
| WHS (hold) | — | +0.018 ns |
| Status | failed | **All user specified timing constraints are met** |

### Utilization (after placement)

| Resource | Week 4 | Week 6 | Change |
|----------|--------|--------|--------|
| Slice LUTs | 9172 | 8375 | −797 |
| Flip-flops | 8051 | 7470 | −581 |
| Block RAM tiles | 33 | 27 | −6 |
| BUFG | 7 | 6 | −1 |
| Bonded IOB | 99 | 101 | +2 (−14 VGA, +16 switches) |

- Removing the framebuffer saved much more than CustomPeriph added. CustomPeriph is about 82 FF, an estimate.
- CustomPeriph does not show up separately in the hierarchical report, because LiteX merges it into the top module.

### BIOS test (PuTTY COM4, 115200 8-N-1)

- `mem_write 0xf0000808 0xA5A5` lit every other LED. ✓
- `mem_read 0xf000080c` follows the switches, e.g. `12 a4 00 00` = 0x0000A412 = SW15, 13, 10, 4, 1 up. ✓
- `mem_read` prints **bytes in address order** and the CPU is **little-endian**. Read the bytes backwards to get the number: the first byte is SW7–0 and the second is SW15–8.
- Counter (75 MHz):

  | Step | Bytes | Value | Time |
  |------|-------|-------|------|
  | after `0x3`, read 1 | `37 96 39 cb` | 0xCB399637 | 45.5 s |
  | after `0x3`, read 2 | `55 6b 64 1b` | 0x1B646B55 | 6.1 s, **wrapped** |
  | after `0x0`, two reads | `98 9b 31 9b` | 0x9B319B98 | frozen ✓ |

  - The counter wrapped between the two reads; it wraps every 2^32 / 75 MHz = 57.3 s.
  - The unsigned difference (read 2 − read 1) is 1 344 984 350 ticks = 17.9 s, which matches the time between the commands.
- The 7-segment display stays dark. That is expected, because nothing in this design drives it. It is a possible later extension.

### Linux boot

- Images: `linux_2022_03_23.zip` from linux-on-litex-vexriscv issue #164. It contains Image (5.14.0, built 2021-09-21), `rootfs.cpio` and `opensbi.bin`.
- `rv32.dtb` was generated by `make.py` for this design (don't replace it with the one in the zip).
- `boot_week6.json` is the generated `boot.json` with the file name changed to `rootfs.cpio`, because the zip's rootfs is uncompressed.
- Command:
  `script -c "litex_term --images=images/boot_week6.json /dev/ttyUSB1" .../linux_boot_week6.log`
  then press CPU RESET. The upload takes about 20 min.
- Login: `root`, no password.

| | Phase 1 (2019 prebuilt) | Week 6 |
|---|---|---|
| Kernel | 5.0.13 | 5.14.0 |
| `free -m` total | 19 MB (`mem=32M`) | **119 MB** |
| cmdline | — | `console=liteuart earlycon=liteuart,0xf0001000 root=/dev/ram0` |

- `/proc/cpuinfo` shows `isa rv32i2p0_ma`, `mmu sv32`.
- `devmem` works from Linux:
  - `devmem 0xf0000808 32 0x5A5A` changes the LEDs.
  - `devmem` reads whole 32-bit values, so there is no byte reversing.
  - Results: _(fill in from the log)_

## Problems and fixes

| Problem | Fix |
|---------|-----|
| `git commit`: "Author identity unknown" in the Linux repo | `git config --global user.name/user.email` |
| The rename in `unzip` created a folder named `'   images'` | `mv "images/   images/"* images/` and `rmdir` |
| The generated `boot.json` expects `rootfs.cpio.gz`, but the zip has `rootfs.cpio` | Separate `boot_week6.json` (`make.py` rewrites `boot.json`) |
| `mem_read` bytes looked out of order | Little-endian byte dump; read the bytes backwards |
| `ctrl_re` flat in GTKWave | It is the same wire as `ctrl_wr_stb`; add that one instead |
| Serial port in use | Only one of PuTTY (Windows) or litex_term (WSL) at a time; `usbipd attach` / `detach` |
| Leaving litex_term | Close the WSL tab (Ctrl+C does not work) |

## Next — Week 7

LiteDRAM calibration study: explain the BIOS read-leveling / bitslip output (including the b03 window reaching tap 31).

## Weeks 8–10

Kernel driver: `ioremap(0xf0000800, 0x10)`, `/dev/custom_periph`, register spec in `REGISTERS.md`.
