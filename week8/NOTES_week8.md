# Week 8 notes: own Linux, module support, device tree node

## Summary

- I built Linux myself from source with Buildroot. It is Linux 6.12 with loadable-module support, and it boots on the week 6 CustomPeriph bitstream.
- A test kernel module (`hello`) loads and unloads cleanly.
- CustomPeriph now has a device tree node. Linux sees it as a platform device waiting for a driver, which is the starting point for week 9.

## Setup

| Item | Value |
|------|-------|
| Buildroot | 2025.02.19 (LTS). Newer releases no longer offer GCC 13, which the project defconfig expects. |
| Defconfig | `litex_vexriscv_defconfig` from linux-on-litex-vexriscv 05fc5e4 |
| Toolchain | GCC 13.4.0, `riscv32-buildroot-linux-gnu-` (glibc) |
| Kernel | Linux 6.12.0, plus `kernel_modules.config` (`CONFIG_MODULES=y`, `CONFIG_MODULE_UNLOAD=y`) |
| OpenSBI | 1.3.1 (litex/vexriscv), output `fw_jump.bin`, linked as `images/opensbi.bin` |
| Rootfs overlay | `~/projects/nexys4ddr-linux/rootfs_overlay`, added to `BR2_ROOTFS_OVERLAY` |
| Build time | About 15 min (Ryzen 7 9700X, WSL2 ext4) |
| Bitstream | Week 6 build (`C:\fpga\week6_build\nexys4ddr.bit`), unchanged |

## Steps

1. Clone Buildroot into `~/projects/buildroot` (next to `linux-on-litex-vexriscv`):
   `git clone --depth 1 --branch 2025.02.19`
2. Configure:
   `make BR2_EXTERNAL=../linux-on-litex-vexriscv/buildroot/ litex_vexriscv_defconfig`
3. Add the kernel config fragment to `.config`, then run `make olddefconfig`:
   `BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES=".../phase2/kernel_modules.config"`
4. Build. WSL's PATH contains Windows folders with spaces, which Buildroot rejects, so set a clean PATH first:
   `export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin`, then `make`
5. The post-image script then:
   - links `Image`, `rootfs.cpio.gz` and `opensbi.bin` into `linux-on-litex-vexriscv/images/`;
   - updates `linux,initrd-end` in `rv32.dtb`.
   After this, use the normal `images/boot.json`. The 2022 prebuilt files and `boot_week6.json` are no longer used.
6. Build the `hello` module out of tree:
   `make -C .../output/build/linux-6.12 M=$PWD ARCH=riscv CROSS_COMPILE=.../riscv32-buildroot-linux-gnu- modules`
   The resulting vermagic is `6.12.0 SMP mod_unload riscv`.
7. Copy `hello.ko` into `rootfs_overlay/root/`, then run Buildroot `make` again. It takes about 1 min.
8. Apply the device tree overlay:
   - `dtc -q -@ -I dts -O dtb -o custom_periph.dtbo custom_periph_overlay.dts`
   - `fdtoverlay -i images/rv32.dtb -o images/rv32.dtb custom_periph.dtbo`
9. Boot with `litex_term --images=images/boot.json /dev/ttyUSB1` and press CPU RESET. The upload takes about 20 min.

## Results

### Linux boot

```
Linux buildroot 6.12.0 #1 SMP Sun Nov 22 22:12:22 +03 2026 riscv32 GNU/Linux
```

- `/proc/modules` exists.
- `free -m` reports 118 MB total.
- `devmem 0xf0000808 32 0xA5A5` lights the LEDs.

### Module test

```
# insmod /root/hello.ko
hello: loading out-of-tree module taints kernel.
hello: module loaded on Nexys 4 DDR
# lsmod
Module                  Size  Used by    Tainted: G
hello                  12288  0
# rmmod hello
hello: module unloaded
```

- "Taints kernel" only means that the module is not part of the official kernel tree.
- Tainted `G` means every loaded module is GPL.

### Device tree node

```
# cat /proc/device-tree/soc/custom_periph@f0000800/compatible
nexys4ddr,custom-periph
# ls /sys/bus/platform/devices/ | grep f0000800
f0000800.custom_periph
```

Linux has created the platform device from the overlay. The week 9 driver will bind to it through `compatible = "nexys4ddr,custom-periph"`.

## Rule for `rv32.dtb`

Running `./make.py` regenerates `images/rv32.dtb` and drops the custom node. After every `make.py` run:

1. Apply the overlay again, or pass `--fdtoverlays=`.
2. Run Buildroot `make` again, so that `linux,initrd-end` matches the current rootfs.

Running Buildroot `make` on its own keeps the node.

## Problems and fixes

| Problem | Fix |
|---------|-----|
| Buildroot rejects WSL's PATH because it contains spaces | Run `export PATH=...` (clean PATH) in a dedicated "Buildroot tab" |
| `litex_term: command not found` in that tab | That clean PATH lacks `~/.local/bin`, so use a normal tab for litex_term |
| No `opensbi.bin` in `output/images` | It is now called `fw_jump.bin`. The post-image script links it as `opensbi.bin`. |
| Vivado Hardware Manager does not see the FPGA | The board is still attached to WSL. Run `usbipd detach --busid 4-10`, program, then attach again and `chmod 666 /dev/ttyUSB1`. |
| The USB busid changed (2-10 / 4-10) | It depends on the USB socket. Check `usbipd list` for `0403:6010`. |
| litex_term exited by accident while Linux kept running | Reconnect without `--images` (`litex_term /dev/ttyUSB1`) and press Enter. Do not reset. |
| Long pasted lines lose characters over serial | Type or paste short lines only |

## Files

- `week8/hello/`: `hello.c` and `Makefile`
- `week8/dt/custom_periph_overlay.dts`
- `phase2/kernel_modules.config`
- `rootfs_overlay/`
- `week8/buildroot_defconfig`: saved Buildroot config
- `week8/linux_boot_week8.log`

## Part E: Ethernet / TFTP boot

The LiteX BIOS can now load Linux over Ethernet. This replaces the 20-min serial upload.

### Network

| Item | Value |
|------|-------|
| Home LAN | 192.168.1.0/24 (Türk Telekom modem at 192.168.1.1) |
| Board, built into the bitstream | 192.168.1.50 |
| TFTP server expected by the BIOS | 192.168.1.100 (make.py defaults `--local-ip` / `--remote-ip`) |
| Cabling | Board RJ45 to a modem LAN port; PC on Ethernet to the same modem |

### PC setup (Windows)

1. Give the Ethernet adapter the **only** IPv4 address 192.168.1.100:
   ```
   netsh interface ipv4 set address "Ethernet" static 192.168.1.100 255.255.255.0 192.168.1.1
   netsh interface ipv4 set dnsservers "Ethernet" static 192.168.1.1 primary
   ```
   To undo: `netsh interface ipv4 set address "Ethernet" dhcp` and `... set dnsservers "Ethernet" dhcp`.
2. Firewall rules, because the connection is marked Public:
   ```
   New-NetFirewallRule -DisplayName "TFTP for FPGA" -Direction Inbound -Protocol UDP -LocalPort 69 -Action Allow
   New-NetFirewallRule -DisplayName "TFTP for FPGA data" -Direction Inbound -Protocol UDP -RemoteAddress 192.168.1.50 -Action Allow
   ```
3. Tftpd64 (Service Edition) settings:
   - TFTP server only; the DHCP server is off.
   - Base directory `C:\fpga\tftp`.
   - Security: None.
   - Not bound to one address.
   - After changing settings, run `Get-Service *tftp* | Restart-Service`.
4. Copy the boot files (from WSL, after every rebuild):
   ```
   cp -L images/boot.json images/Image images/rv32.dtb images/rootfs.cpio.gz images/opensbi.bin /mnt/c/fpga/tftp/
   ```
   Copy `rv32.dtb` together with `rootfs.cpio.gz`, because Buildroot writes the rootfs size into the dtb.

### Boot routine

1. Press CPU RESET.
2. Press **Esc** at "Press Q or ESC". The automatic SD-card step hangs when no card is inserted.
3. Type `netboot`.

Linux 6.12 is up in under a minute.

### Problems found on the way

| Symptom | Cause / fix |
|---------|-------------|
| BIOS stops at "Booting from SDCard ... boot.json" | No SD card, and the BIOS hangs. Press Esc and run `netboot` manually. |
| Tftpd64 log empty, netboot fails | Windows Firewall dropped the requests. Fix: the two inbound rules above. |
| Tftpd64 shows the request but "0 Bytes sent", board retries | The PC had two addresses (.182 DHCP and .100 manual) and replied from .182. The LiteX BIOS TFTP client (`libliteeth/tftp.c`, `check_server()`) accepts replies only from the configured server IP. Fix: make .100 the PC's only address. |
| "Bind TFTP to this address" lists only 169.254.x.x | Those belong to disconnected adapters. Leave binding unticked so Tftpd64 listens on all addresses. |
| `Set-NetIPInterface -DhcpStaticIPCoexistence` not found | Use netsh instead (the command must be on one line). In the end this was not needed. |
| Console froze after the network change; `ttyUSB0..3` appeared | The network change dropped the usbipd link, and WSL kept the old pair. Attach again and use the highest new port (`ttyUSB3`), or run `wsl --shutdown` to reset the numbering. |

### Linux networking

- The kernel ignores `ip=192.168.1.50:...` on the command line: "Unknown kernel command line parameters". The project kernel config has no IP autoconfiguration (`CONFIG_IP_PNP`).
- The LiteEth driver itself works (`liteeth f0002800.mac eth0`), but `eth0` stays down.
- Manual bring-up on the board:
  ```
  ip link set eth0 up
  ip addr add 192.168.1.50/24 dev eth0
  ```
- After that, `tftp -g -r boot.json 192.168.1.100` fetches files from `C:\fpga\tftp` while Linux runs. Week 9 can therefore load new driver builds without a rebuild or reboot.
- `ping` from the board to the PC gets no reply. Windows Firewall blocks ICMP echo by default. This is harmless, because TFTP works.
- To do: bring up `eth0` automatically with an `/etc/network/interfaces` file in our rootfs overlay (next rebuild).

## Next

- Week 9: the platform driver (`probe`, `devm_ioremap`, `/dev/custom_periph`). Test builds go to the board over TFTP.
