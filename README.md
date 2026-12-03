# Custom Peripheral and Linux Driver on a RISC-V SoC (Nexys 4 DDR)

A complete hardware-to-software stack on an FPGA: a custom peripheral written in **Migen**, integrated into a **LiteX** system-on-chip with a **VexRiscv** RISC-V CPU at 75 MHz, running **Linux 6.12**, with a **device-tree platform driver** and **C user-space programs** on top.

```
Migen hardware  →  LiteX SoC  →  device tree  →  Linux driver  →  user-space app
custom_periph.py   Vivado build   overlay .dts     /dev/custom_periph   cpmon, cp_test, cp_selftest
```

**Demo video (6:40)**, click to watch on YouTube:

[![Demo video: custom peripheral and Linux driver on the Nexys 4 DDR](https://img.youtube.com/vi/2g4RFgvTPtU/hqdefault.jpg)](https://youtu.be/2g4RFgvTPtU)

Video link: https://youtu.be/2g4RFgvTPtU

> Status: hardware, driver and app complete and tested on the board. Utilization report and final write-up in progress.

## Highlights

- **Custom IP in Migen:** 32-bit cycle counter, 16 LEDs and 16 switches behind 4 memory-mapped registers, with a 2-flip-flop synchronizer on the switch inputs. Verified with a 10-check simulation testbench.
- **SoC integration:** added to a LiteX SoC on the Nexys 4 DDR (Artix-7 XC7A100T). Timing met at 75 MHz (WNS +0.329 ns).
- **Own Linux build:** Buildroot 2025.02.19, Linux 6.12, GCC 13.4, with loadable module support; network boot over Ethernet/TFTP.
- **Device-tree platform driver:** gets its address from the device tree, maps the registers with `ioremap`, and creates `/dev/custom_periph` with a text interface (shell) and an ioctl interface (C). Mutex-protected, input-checked, loaded automatically at boot.
- **User-space programs:**
  - `cpmon`: live terminal dashboard. The switches select LED modes, or keyboard control lets the program drive the LEDs.
  - `cp_test`: command-line tool and benchmarks.
  - `cp_selftest`: 16 automatic hardware checks, **16/16 pass**.

## Measured results

| Measurement | Result |
|---|---|
| Simulation testbench | 10/10 checks pass |
| Hardware self-test through the driver | 16/16 checks pass |
| Timing at 75 MHz | WNS +0.329 ns, WHS +0.018 ns (all constraints met) |
| One ioctl call | ≈ 46–51 µs (≈ 3 500 CPU cycles) |
| LED update: `devmem` / shell `echo` / C ioctl | 141.6 ms / 4.35 ms / 0.046 ms |
| `sleep(1 s)` accuracy, timed with the hardware counter | +2.6 ms typical, +7.2 ms worst |

## Repository layout

| Folder | Contents |
|---|---|
| `phase1/` | Booting the prebuilt Linux-on-LiteX image (notes, image lists, checksums) |
| `week4/` | The first full SoC build in Vivado: timing and utilization reports, CSR map, BIOS log |
| `phase2/` | The Migen peripheral (`custom_periph.py`), its testbench, the SoC integration patch, the register map (`REGISTERS.md`), simulation screenshots, the week 6 build reports and the week 5–6 notes |
| `week8/` | Buildroot setup and build log, a minimal "hello" kernel module, the device tree overlay (`dt/`) and the network-boot notes |
| `week9/driver/` | The platform driver (`custom_periph_drv.c`), the shared ioctl header (`custom_periph.h`) and its Makefile |
| `week10/` | The driver documentation (`DRIVER.md`), and `cp_test` and `cp_selftest` in `apps/` |
| `week11/app/` | `cpmon`, the dashboard app |
| `rootfs_overlay/` | Files added to the board's root filesystem: the boot script that loads the driver, the network config, helper scripts |

Most folders have a `NOTES` file with the steps, results and problems solved.

## How it fits together

1. **Hardware.** `custom_periph.py` defines the registers (ctrl, counter, leds, switches). LiteX places them at `0xf0000800` (from `csr.csv`), and Vivado builds the bitstream.
2. **Device tree.** `custom_periph_overlay.dts` adds a node with `compatible = "nexys4ddr,custom-periph"` and `reg = <0xf0000800 0x10>`, merged into the LiteX device tree with `fdtoverlay`.
3. **Driver.** At boot, `S60custom_periph` runs `insmod`. The kernel matches the `compatible` string and calls `probe`, which maps the registers and creates `/dev/custom_periph`.
4. **Apps.** The programs open `/dev/custom_periph` and use the ioctl commands from `custom_periph.h`. They never touch hardware addresses directly.

## Quick usage on the board

```sh
echo 0xA5A5 > /dev/custom_periph     # set the LEDs
cat /dev/custom_periph               # leds=0xa5a5 switches=0x.... counter=...
cp_selftest                          # 16 hardware checks
cpmon                                # live dashboard (k = keyboard control, q = quit)
```

## Tools and versions

LiteX, Migen, VexRiscv · Vivado 2025.2 · Buildroot 2025.02.19 · Linux 6.12 · GCC 13.4 (riscv32) · WSL2 Ubuntu 22.04

## License

Driver and kernel module code: GPL-2.0 (required for Linux kernel modules). Other code: MIT, see `LICENSE`.
