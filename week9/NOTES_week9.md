# Week 9 notes: CustomPeriph platform driver

## Summary

- `custom_periph_drv.ko` is a Linux **platform driver**. It binds to the device tree node `nexys4ddr,custom-periph`.
- It takes the register range from the node's `reg` property and maps it with `devm_ioremap`.
- It creates `/dev/custom_periph`:
  - `write` sets the LEDs,
  - `read` returns the LEDs, switches and counter as text,
  - `ioctl` provides typed commands for C programs (`custom_periph.h`).
- Tested on the board, Linux 6.12.0 on the week 6 bitstream.

## Files

| File | Content |
|------|---------|
| `week9/driver/custom_periph_drv.c` | The driver |
| `week9/driver/custom_periph.h` | ioctl interface, shared with user programs |
| `week9/driver/Makefile` | Out-of-tree build against `buildroot/output/build/linux-6.12` |
| `rootfs_overlay/etc/network/interfaces` | Brings up `eth0` at 192.168.1.50 at boot |
| `rootfs_overlay/usr/bin/tget` | Fetches files from the PC's TFTP folder into `/root` |
| `rootfs_overlay/root/custom_periph_drv.ko` | Driver copy included in the rootfs |

## Driver structure

- **Match:** `of_device_id` = `"nexys4ddr,custom-periph"`, plus `MODULE_DEVICE_TABLE(of, ...)`. `modinfo` shows `alias: of:N*T*Cnexys4ddr,custom-periph`.
- **`probe`:**
  1. `devm_kzalloc` for the driver data, then `mutex_init`.
  2. `platform_get_resource(pdev, IORESOURCE_MEM, 0)` reads the address from the device tree.
  3. `devm_ioremap(dev, res->start, resource_size(res))` maps it. This is the ioremap.
  4. Read the current enable state.
  5. `misc_register` creates `/dev/custom_periph`.
  6. `dev_info` logs the mapped range, counter and switches.
- **`remove`** (`void` in 6.12): calls `misc_deregister`. The mapping and memory are freed automatically by `devm_`.
- **`file_operations`:**
  - `.owner = THIS_MODULE`
  - `open`: `container_of` turns the miscdevice back into the driver data.
  - `read`: `readl` of the LEDs, switches and counter, then `scnprintf` and `simple_read_from_buffer`, which handles EOF.
  - `write`: `kstrtouint_from_user`, check that the value is ≤ 0xFFFF, then `writel` to LEDs. Anything else returns `-EINVAL`.
  - `unlocked_ioctl`:
    - LEDs: `SET_LEDS` / `GET_LEDS`
    - Inputs: `GET_SWITCHES`, `GET_COUNTER`
    - Counter control: `COUNTER_START` / `STOP` / `CLEAR`
    - `CLEAR` keeps the enable state, because one ctrl write sets both bits.
    - Unknown commands return `-ENOTTY`.
- **Mutex:** around every register access sequence.
- **Compatibility note:** `no_llseek` was removed in Linux 6.12, so it is not used (found by a compile test before the first board test).

## Test results (board)

| Test | Result |
|------|--------|
| `insmod` triggers `probe` | `custom_periph f0000800.custom_periph: mapped [mem 0xf0000800-0xf000080f], counter=0 switches=0x8000, /dev/custom_periph ready` ✓ |
| Device file | `crw------- 10, 127 /dev/custom_periph` (misc major 10, dynamic minor) ✓ |
| `echo 0xA5A5 > /dev/custom_periph` | LEDs show A5A5, and `cat` reads back `leds=0xa5a5` ✓ |
| `cat /dev/custom_periph` | One line, then EOF ✓ |
| Switches | `switches=0x0000`, then `0x8421` after setting SW15, SW10, SW5 and SW0 ✓ |
| Counter (started with `devmem 0xf0000800 32 1`) | 3 339 662 496, then 2 326 936 919 on a later read ✓. The counter wraps every 57.3 s, so a smaller later value is expected. |
| `echo hello` / `echo 0x1FFFF` | `write error: Invalid argument`, LEDs unchanged ✓ |
| sysfs | `f0000800.custom_periph` is listed under `/sys/bus/platform/drivers/custom_periph/` ✓ |
| `unbind` | `remove` runs ("removed") and `/dev/custom_periph` disappears ✓ |
| `bind` | `probe` runs again ("mapped ... ready") without unloading the module ✓ |
| `rmmod` while the file is open (`sleep 20 < /dev/custom_periph &`) | Refused: "Resource temporarily unavailable" (module in use) ✓. It succeeds after the program closes the file. |
| `rmmod` | `remove` runs ("removed") ✓ |
| Fast update loop | `rmmod` → `tget custom_periph_drv.ko` → `insmod`. `tget` printed "got /root/custom_periph_drv.ko" ✓ |

### Observations

- The LED value (A5A5) survives `rmmod`/`insmod` and unbind/bind. The registers live in the FPGA, and the driver does not reset them on probe.
- Typed characters over the serial console are sometimes corrupted (`cu�stom`, `custom_�periph`). The fix is to retype the command. A network console (telnet) is a possible improvement.
- The ioctl commands compile and are wired up but are not yet tested from user space. That is week 10, with a C test tool.

## Fast development loop

1. On the PC (WSL):
   ```
   cd ~/projects/nexys4ddr-linux/week9/driver && make
   cp custom_periph_drv.ko /mnt/c/fpga/tftp/
   ```
2. On the board:
   ```
   rmmod custom_periph_drv
   tget custom_periph_drv.ko
   insmod /root/custom_periph_drv.ko
   ```

No rootfs rebuild and no reboot are needed.

## Boot checklist (each session)

1. Windows (Administrator):
   - `Start-Service Tftpd32_svc`
   - `Get-NetIPAddress` must show only 192.168.1.100.
2. Board: Ethernet cable connected. Program the bitstream in Vivado if the board was powered off (detach from WSL first).
3. Run `usbipd attach --wsl --busid 4-10`, then `ls /dev/ttyUSB*` and use the highest number with `chmod` and `litex_term`. Use a normal tab, not the Buildroot tab.
4. CPU RESET → Esc → `netboot`.

## Next: week 10

- `cp_test` C tool using the ioctl interface: `leds`, `switches`, `counter`, `start`/`stop`/`clear`, `mirror`, `second`.
- `cp_selftest`: PASS/FAIL checks on hardware.
- Robustness and device tree tests (`status = "disabled"`), measurements (ioctl cost, driver vs devmem), checkpatch, `DRIVER.md`.
