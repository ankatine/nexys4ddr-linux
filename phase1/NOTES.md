# Phase 1 notes

- Board: Nexys 4 DDR, Artix-7 100T, Vivado 2025.2 (2026.1 needs a license), WSL2 Ubuntu 22.04
- Bitstream: antmicro/linux-on-litex-vexriscv-prebuilt, build/nexys4ddr/gateware/top.bit, commit be6a829 (2019-07-09)
- Working images: same commit (kernel 5.0.13 built 2019-07-09), saved as set_0709 via images_0709.json
- Failed: HEAD images (kernel built 2019-07-29, commit 17e9e02) hung silently after "Booting Linux"; the kernel was newer than the bitstream and firmware
- Result: Linux 5.0.13 boots to root shell; free -m shows 19 MB total (BIOS reports 128 MB, device tree boot args say mem=32M)
- Command: litex_term --images=images_0709.json /dev/ttyUSB1, then press CPU RESET; upload takes about 12 min at ~11 KB/s
- Serial: usbipd bind/attach --busid 4-10, chmod 666 /dev/ttyUSB1 (resets on each attach)
