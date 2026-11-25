# custom_periph Linux driver

The custom_periph driver gives programs access to CustomPeriph through `/dev/custom_periph`. CustomPeriph is the peripheral on the Nexys 4 DDR (Linux-on-LiteX, VexRiscv, Linux 6.12) that provides a 32-bit counter, 16 LEDs and 16 switches.

The hardware registers are documented in `REGISTERS.md`. This file covers the driver's interface.

## Files

| File | Purpose |
|------|---------|
| `week9/driver/custom_periph_drv.c` | Platform driver (kernel module `custom_periph_drv.ko`) |
| `week9/driver/custom_periph.h` | ioctl interface, included by the driver and by user programs |
| `week9/driver/Makefile` | Builds the module against `buildroot/output/build/linux-6.12` |
| `week8/dt/custom_periph_overlay.dts` | Device tree node for the peripheral |
| `week10/apps/cp_test.c` | Command-line tool using the ioctl interface |
| `week10/apps/cp_selftest.c` | Automatic PASS/FAIL hardware test |

## Device tree

The driver is a platform driver. It starts (`probe`) only when the device tree contains a matching, enabled node:

```dts
&{/soc} {
	custom_periph@f0000800 {
		compatible = "nexys4ddr,custom-periph";
		reg = <0xf0000800 0x10>;	/* base from csr.csv, 4 registers */
		status = "okay";
	};
};
```

- The address is read from `reg`. The driver contains no fixed address.
- If the CSR base changes after a `make.py` rebuild, update `reg` from `csr.csv` and apply the overlay again (see `NOTES_week8.md`).
- With `status = "disabled"`, the module still loads but `probe` is not called and `/dev/custom_periph` is not created. This was verified in week 10.

## Building

The driver module (on the PC, WSL):
```
cd week9/driver && make            # -> custom_periph_drv.ko
```
The user programs:
```
cd week10/apps && make             # -> cp_test, cp_selftest (RISC-V, Buildroot gcc)
```
Check the result with `modinfo custom_periph_drv.ko`. It should report `vermagic 6.12.0 SMP mod_unload riscv` and `alias of:N*T*Cnexys4ddr,custom-periph`.

## Loading

```
insmod /root/custom_periph_drv.ko      # probe runs
rmmod custom_periph_drv                # remove runs
```

A successful probe logs:
```
custom_periph f0000800.custom_periph: mapped [mem 0xf0000800-0xf000080f], counter=... switches=0x...., /dev/custom_periph ready
```

The driver can also be detached and re-attached through sysfs, without unloading the module:
```
echo f0000800.custom_periph > /sys/bus/platform/drivers/custom_periph/unbind
echo f0000800.custom_periph > /sys/bus/platform/drivers/custom_periph/bind
```

`rmmod` is refused while a program has `/dev/custom_periph` open, because of `.owner = THIS_MODULE`.

## Text interface (shell)

| Operation | Effect |
|-----------|--------|
| `echo VALUE > /dev/custom_periph` | Sets the LEDs. VALUE is decimal or `0x` hex, 0..0xFFFF. Anything else gives `write error: Invalid argument` and the LEDs do not change. |
| `cat /dev/custom_periph` | Prints one line, `leds=0xXXXX switches=0xXXXX counter=N`, then EOF |

## ioctl interface (C)

Include `custom_periph.h`, open `/dev/custom_periph` with `O_RDWR`, then call `ioctl(fd, CMD, &value)`.

| Command | Data | Effect |
|---------|------|--------|
| `CP_IOC_SET_LEDS` | `__u32` in | Set the LEDs. Values above 0xFFFF give `EINVAL` and the LEDs do not change. |
| `CP_IOC_GET_LEDS` | `__u32` out | Read the LED register |
| `CP_IOC_GET_SWITCHES` | `__u32` out | Read the switches (bits 15..0, 1 = up) |
| `CP_IOC_GET_COUNTER` | `__u32` out | Read the counter (75 MHz ticks, wraps every 57.3 s) |
| `CP_IOC_COUNTER_START` | none | Writes ctrl = 0x1 |
| `CP_IOC_COUNTER_STOP` | none | Writes ctrl = 0x0 |
| `CP_IOC_COUNTER_CLEAR` | none | Resets the counter to 0 and keeps it running or stopped as before (writes 0x3 or 0x2) |

`CP_CLOCK_HZ` (75 000 000) converts ticks to seconds. To measure an interval, subtract two reads as unsigned 32-bit values: `uint32_t dt = b - a;`. This is correct across one wrap.

Example:
```c
int fd = open("/dev/custom_periph", O_RDWR);
uint32_t v = 0xA5A5, sw;
ioctl(fd, CP_IOC_SET_LEDS, &v);
ioctl(fd, CP_IOC_GET_SWITCHES, &sw);
```

## Error codes

| errno | When |
|-------|------|
| `EINVAL` | LED value above 0xFFFF, or non-numeric text written |
| `ENOTTY` | Unknown ioctl command |
| `EFAULT` | Bad user-space pointer passed to ioctl/read/write |
| `ENOENT` (on open) | Driver not loaded, or the node is disabled, so `/dev/custom_periph` does not exist |
| `EAGAIN` (rmmod) | Module in use: a program has the device open |

## Concurrency

All register access sequences are protected by a mutex, so several programs can use the device at the same time. For example, `cp_test mirror` can run in the background while other programs read the device.

## Performance (measured on the board, VexRiscv @ 75 MHz)

| Method | Cost per LED change |
|--------|---------------------|
| `devmem` (new process each time) | 141.6 ms |
| `echo > /dev/custom_periph` (shell; opens and closes each time) | 4.35 ms |
| ioctl from C (`cp_test bench`) | 46 µs (≈ 3 460 CPU cycles, about 21 700 changes/s) |

## Limitations and future work

- No interrupt: switch changes must be polled. An interrupt (and later DMA for high-rate sampling) is a possible extension.
- The driver does not reset the LEDs or the counter on probe or remove. The register values persist in the FPGA.
- The LED and switch masks are fixed at 16 bits.
