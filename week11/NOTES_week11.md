# Week 11 notes: cpmon, the Phase 3 user-space app

## Summary

`cpmon` is a live terminal dashboard that runs on the board. It shows the switches, LEDs and counter, and drives the LEDs in five modes.

- In SWITCH control, the two top switches choose the mode (hardware drives software).
- In KEYBOARD control (`k` key), the program chooses the mode and can set any LED pattern (software drives hardware).

- It uses only `/dev/custom_periph` and the ioctl interface (`custom_periph.h`), so the week 9 driver is the only way it touches the hardware.
- The driver now loads automatically at boot.
- `cpmon`, `cp_test` and `cp_selftest` are installed as normal commands. After `netboot` and login, typing `cpmon` starts the demo.

## Features

| Feature | Details |
|---------|---------|
| Live dashboard | Switches and LEDs drawn as boxes in board order (bit 15 left). Also shows the mode, the counter (ticks and seconds, running/STOPPED), the Linux CPU load, the LED update rate, switch changes and the app uptime. |
| LED modes (SW15..14) | `00` MIRROR: the LEDs copy the switches.<br>`01` BINARY: the hardware counter in binary, `(counter >> (26 − speed)) & 0xFFFF`. The LSB toggles at ≈0.56–72 Hz.<br>`10` SCANNER: one light runs back and forth, one step every 2^(24−speed) ticks, ≈4.5–570 steps/s.<br>`11` CPU LOAD: a bar of 0–16 LEDs from `/proc/stat`. |
| Speed (SW2..0) | Speed for BINARY and SCANNER (0 = slow, 7 = fast) |
| KEYBOARD control (`k`, added 2026-11-29) | `1`–`5` choose the mode, the switches are only read.<br>`+`/`-` set the speed (0–7).<br>`5` MANUAL: the LEDs show a value set from the program.<br>`←`/`→` rotate the MANUAL pattern (arrow keys arrive as `ESC [ D` / `ESC [ C`).<br>`x` + up to 4 hex digits + Enter sets the value; Esc cancels; Backspace deletes. |
| Keys (raw terminal, no Enter) | `q` quit (LEDs off, terminal restored), `c` clear counter, `s` start/stop counter, `p` pause LED updates, `r` redraw the screen, `k` switch/keyboard control |
| Signals | Ctrl+C / SIGTERM exit cleanly and restore the terminal |
| PC test build | `gcc -DCPMON_FAKE` simulates the registers, so the screen can be checked on a PC without the board |

## Design

- **Main loop every 2 ms:**
  1. read the keys (non-blocking);
  2. `GET_SWITCHES` and `GET_COUNTER`;
  3. compute the mode and the LED value;
  4. `SET_LEDS`.

  CPU load is sampled every 500 ms. The screen is refreshed every 100 ms.
- **Timing comes from the 75 MHz hardware counter.** BINARY and SCANNER derive their patterns from counter bits, so their speed does not depend on how fast the loop runs.
- **Screen.** The fixed lines (separators, mode table, key help) are drawn once. Each refresh only sends the lines whose text changed, positioned with `ESC[row;1H` and ended with `ESC[K`.

### Screen refresh, before and after the change

| | Before | After |
|---|---|---|
| Refresh rate | 4 Hz | 10 Hz |
| How it redraws | Full redraw each time | Changed lines only |
| Serial bandwidth | ≈4 KB/s | ≈1.6 KB/s (measured in a virtual terminal) |
| Share of the 115 200-baud console (≈11.5 KB/s) | about a third | about 15 % |

### Screen delay versus the LEDs

- The LEDs are updated every 2 ms through the driver, which is effectively instant.
- The dashboard is a sampled view. It is refreshed at 10 Hz and travels over the serial console, then USB, usbipd, WSL, litex_term and Windows Terminal.
- In the fast modes the LEDs change many times between two frames, so the screen can appear to skip steps.
- Refreshing even faster would not help. Once the output exceeds the serial bandwidth it backs up, and the screen falls further and further behind.

## Boot integration (rootfs overlay)

| File | Purpose |
|------|---------|
| `rootfs_overlay/etc/init.d/S60custom_periph` | Runs at boot after S40network and executes `insmod /root/custom_periph_drv.ko`. Prints `Loading custom_periph driver: OK`. Also supports `stop` / `restart`. |
| `rootfs_overlay/usr/bin/cpmon`, `cp_test`, `cp_selftest`, `tget` | Installed as normal commands |
| `rootfs_overlay/root/custom_periph_drv.ko` | The driver loaded at boot |

The init script must be executable (`-rwxr-xr-x`), otherwise init skips it.

## Tests on the board

- At boot: `Loading custom_periph driver: OK`. After login, `cpmon` starts directly.
- All four modes and the speed switches work as described.
- All keys work.
- CPU LOAD reacts to a background load (`yes > /dev/null &`).
- KEYBOARD control (2026-11-29): `k`, modes `1`–`5`, `+`/`-` speed, MANUAL with the arrow keys and `x` hex entry all work through litex_term on the board. `k` hands control back to the switches.
- The smoother screen was checked by eye: it is noticeably more responsive in BINARY and SCANNER at high speed.
- The LED update rate on the board is **≈88 /s**, not the ≈480 /s seen in the PC simulation.
  - The loop asks for a 2 ms sleep, but Linux on the board only wakes sleeping tasks at its timer tick, so each sleep actually lasts ≈11 ms. This is the same effect `cp_test second` measured in week 10.
  - It has no visible effect: BINARY and SCANNER take their timing from the hardware counter, and MIRROR follows the switches within about 11 ms.

## Development note

The driver now loads at boot. To try a new driver build during a session:

```
rmmod custom_periph_drv
tget custom_periph_drv.ko
insmod /root/custom_periph_drv.ko
```

To make a new build permanent, copy the `.ko` into `rootfs_overlay/root/` and run Buildroot `make` again.

## Demo video plan (next)

| # | Shot | Length | What to show / say |
|---|------|--------|--------------------|
| 1 | Title | 10 s | "Custom peripheral and Linux driver on a RISC-V SoC, Nexys 4 DDR" |
| 2 | Network boot | 30 s | CPU RESET → Esc → `netboot`. Linux arrives in seconds. Point at `Loading custom_periph driver: OK`. |
| 3 | Driver evidence | 20 s | `dmesg \| grep custom_periph` shows the probe line, with the address from the device tree. Also show `ls -l /dev/custom_periph`. |
| 4 | cpmon: MIRROR | 30 s | Flip switches; the LEDs on the board and the boxes on the screen follow. |
| 5 | cpmon: BINARY and SCANNER | 40 s | SW14 up: binary counting, then change the speed with SW2..0. SW15 up: the running light. |
| 6 | cpmon: CPU LOAD | 30 s | Quit, run `yes > /dev/null &`, start `cpmon` again with both top switches up. The bar fills. Then quit and `kill %1`. |
| 7 | Keyboard control | 40 s | Press `k`. Then `5` for MANUAL, `←`/`→` to move the light, `x A5A5` + Enter. Then `2` with `+`/`-` changes the BINARY speed from the keyboard. "Now software controls the hardware." Press `k` to hand control back to the switches. |
| 7b | Counter keys | 15 s | `s` stops the counter (BINARY freezes), `c` clears it, `p` pauses the LEDs. |
| 8 | Self-test | 20 s | `cp_selftest` ends with 16/16 PASS (set SW15+SW0 when asked). |
| 9 | Close | 10 s | "Full stack: Migen hardware → LiteX SoC → device tree → platform driver → user-space app." |

- Film the screen and the board together, using a phone for the LEDs and screen capture for the terminal.
- Make the terminal font large.
- Record the clips separately, then cut them together.
