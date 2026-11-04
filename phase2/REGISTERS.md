# custom_periph — Register Map

Peripheral: `CustomPeriph` (`custom_periph.py`), Nexys 4 DDR, LiteX + VexRiscv.

- **Bus:** LiteX CSR bus, 32-bit data width, so each register is 32 bits wide and sits 4 bytes after the previous one.
- **Base address:** LiteX assigns this when the SoC is built. It is the `csr_base,custom_periph,...` line in `build/nexys4ddr/csr.csv` (expected form: `0xf000_x800`). Below, `BASE` means that value.
- **Clock:** sys_clk = 75 MHz (period 13.33 ns).
- **Reset values:** all registers are 0 after reset. That means the counter is stopped and all LEDs are off.

## Summary

| Offset | Name       | Access | Width | Reset | Purpose                                  |
|--------|------------|--------|-------|-------|------------------------------------------|
| +0x00  | `ctrl`     | RW     | 2     | 0x0   | Counter enable / clear                    |
| +0x04  | `counter`  | RO     | 32    | 0x0   | Free-running clock-cycle counter          |
| +0x08  | `leds`     | RW     | 16    | 0x0   | Drives LED0–LED15                         |
| +0x0C  | `switches` | RO     | 16    | —     | Current position of SW0–SW15              |

RW means read/write and RO means read-only. Writes to RO registers are ignored. Bits not listed below read as 0 and should be written as 0.

The offsets were checked by elaborating the module in a minimal LiteX SoC. The generated `csr.csv` placed `ctrl`, `counter`, `leds` and `switches` at +0x0, +0x4, +0x8 and +0xC. Confirm them again in the real Nexys 4 DDR `csr.csv` after the week 6 build.

## ctrl (+0x00, RW)

| Bit  | Field    | Access    | Description |
|------|----------|-----------|-------------|
| 0    | `enable` | RW        | 1 = counter adds 1 every clock cycle. 0 = counter holds its value. |
| 1    | `clear`  | W, pulse  | Writing 1 sets the counter to 0 on the cycle of the write. It acts only at the moment of the write and has no lasting effect. |
| 31:2 | —        | —         | Reserved, write 0. |

A single write sets **both** bits, so choose the value according to what the counter should do next:

| Write value | Effect |
|-------------|--------|
| `0x1` | Start counting (or keep counting) |
| `0x0` | Stop and hold the current value |
| `0x2` | Clear to 0 **and stop** (enable bit is now 0) |
| `0x3` | Clear to 0 **and keep counting** from 0 |

## counter (+0x04, RO)

| Bit  | Field   | Description |
|------|---------|-------------|
| 31:0 | `count` | Number of sys_clk cycles counted while `enable` = 1. |

- **Time conversion:** elapsed seconds = `count / 75 000 000`. One tick is 13.33 ns.
- **Overflow:** the counter goes back to 0 after 2^32 cycles, which is about **57.3 s** at 75 MHz. To measure an interval, subtract two readings as unsigned 32-bit numbers (`uint32_t dt = b - a;`). That gives the right answer even if the counter rolled over once in between.

## leds (+0x08, RW)

| Bit   | Field | Description |
|-------|-------|-------------|
| 15:0  | `led` | Bit *n* = 1 turns LED*n* on. LED0 is the rightmost LED on the board. |
| 31:16 | —     | Reserved, write 0. |

The LEDs change on the clock edge after the write. Reading the register returns the value last written.

## switches (+0x0C, RO)

| Bit   | Field | Description |
|-------|-------|-------------|
| 15:0  | `sw`  | Bit *n* = 1 when SW*n* is in the up (ON) position. SW0 is the rightmost switch. |
| 31:16 | —     | Read as 0. |

- The switch pins pass through a 2-flip-flop synchronizer (`MultiReg`) before they reach the register. A new switch position therefore shows up about 2 clock cycles (≈27 ns) later. The synchronizer protects against metastability, which can happen when a signal that changes at any time is sampled by a clock.
- Mechanical switches bounce for a few milliseconds when they move. Hardware does not debounce them, so if software needs to detect clean edges, it should read the register twice about 10–20 ms apart.
- No interrupt is generated, so software must poll (read the register repeatedly).

## Quick test from the LiteX BIOS

Replace `BASE` with the address from `csr.csv`:

```
mem_write BASE+0x08 0xA5A5     # LEDs show 1010 0101 1010 0101
mem_read  BASE+0x0C            # shows switch positions
mem_write BASE+0x00 0x3        # clear and start counter
mem_read  BASE+0x04            # read it twice: second value is larger
mem_read  BASE+0x04
mem_write BASE+0x00 0x0        # stop: repeated reads return the same value
```

## C access (bare metal or Linux driver)

```c
#define CP_CTRL      0x00
#define CP_COUNTER   0x04
#define CP_LEDS      0x08
#define CP_SWITCHES  0x0C

#define CP_CTRL_ENABLE  (1u << 0)
#define CP_CTRL_CLEAR   (1u << 1)
```

In the Linux driver, `ioremap(BASE, 0x10)` maps the block. After that, use `readl(base + CP_COUNTER)`, `writel(val, base + CP_LEDS)` and so on.
