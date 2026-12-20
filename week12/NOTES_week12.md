# Week 12 notes: utilization and timing report

## Summary

- The week 6 design (CustomPeriph added, framebuffer removed) is **smaller** than the week 4 design and **meets timing**.
- Removing the framebuffer saved far more than CustomPeriph costs: −797 LUTs, −581 flip-flops and −6 block RAM tiles after placement.
- The VexRiscv CPU core is identical in both builds (2847 LUTs, 2156 FFs at synthesis), so all changes come from the SoC around it.
- The device is lightly used: 13 % of the LUTs, 6 % of the flip-flops, 20 % of the block RAM and 1.7 % of the DSPs. There is plenty of room for an accelerator next semester.

## Sources

| File | Content |
|------|---------|
| `week4/nexys4ddr_utilization_place.rpt` | Week 4, after placement |
| `week4/nexys4ddr_timing.rpt` | Week 4 timing (failed) |
| `phase2/reports_week6/nexys4ddr_utilization_place.rpt` | Week 6, after placement |
| `phase2/reports_week6/nexys4ddr_utilization_hierarchical_synth.rpt` | Week 6, per module, after synthesis |
| `phase2/reports_week6/nexys4ddr_utilization_hierarchical_place.rpt` | Week 6, per module, after placement |
| `phase2/reports_week6/nexys4ddr_timing.rpt` | Week 6 timing (met) |
| `week4/nexys4ddr_utilization_synth.rpt` | Week 4, after synthesis |
| `week4/nexys4ddr_utilization_hierarchical_synth.rpt` | Week 4, per module, after synthesis |
| `week4/nexys4ddr_utilization_hierarchical_place.rpt` | Week 4, per module, after placement |

All builds: Vivado 2025.2, XC7A100T-1CSG324, sys_clk 75 MHz.

## Whole design after placement

| Resource | Available | Week 4 | Week 6 | Change | Week 6 use |
|----------|-----------|--------|--------|--------|------------|
| Slice LUTs | 63 400 | 9172 | 8375 | −797 | 13.2 % |
| ↳ LUT as logic | 63 400 | 8487 | 7957 | −530 | 12.6 % |
| ↳ LUT as memory (LUTRAM, SRL) | 19 000 | 685 | 418 | −267 | 2.2 % |
| Slice registers (FFs) | 126 800 | 8051 | 7470 | −581 | 5.9 % |
| Occupied slices | 15 850 | 3500 | 3013 | −487 | 19.0 % |
| Block RAM tiles | 135 | 33 | 27 | −6 | 20.0 % |
| DSP48E1 | 240 | 4 | 4 | 0 | 1.7 % |
| Bonded IOB | 210 | 99 | 101 | +2 | 48.1 % |
| BUFG | 32 | 7 | 6 | −1 | 18.8 % |

- **LUT as memory −267:** the framebuffer's clock-crossing FIFO was built from LUTRAM (`storage_17_reg_*`, cells of type RAMD32). These are the same cells that failed timing in week 4.
- **Block RAM −6:** the framebuffer's line buffers.
- **IOB +2:** −14 VGA pins, +16 switch pins.
- **BUFG −1:** the 40 MHz VGA pixel clock (`crg_clkout5`) is gone.

## Week 6 per module (hierarchical report)

| Module | LUTs (synth) | FFs (synth) | LUTs (place) | FFs (place) | BRAM (36/18) | DSP |
|--------|-------------|------------|-------------|------------|--------------|-----|
| **Whole design** | 8652 | 7544 | 8375 | 7470 | 24 / 6 | 4 |
| VexRiscv SMP cluster | 5264 | 3805 | 5071 | 3731 | 2 / 2 | 4 |
| ↳ VexRiscv CPU core | 2847 | 2156 | 2746 | 2116 | 2 / 2 | 4 |
| ↳ peripheral bridge (BMB → Wishbone) | 1241 | 114 | 1235 | 114 | 0 | 0 |
| ↳ data bridge (BMB → LiteDRAM) | 525 | 161 | 470 | 161 | 0 | 0 |
| ↳ instruction bridge (BMB → LiteDRAM) | 186 | 96 | 181 | 96 | 0 | 0 |
| ↳ CLINT (timer, software interrupts) | 198 | 163 | 198 | 163 | 0 | 0 |
| Rest of the SoC (LiteX top level) | 3388 | 3739 | 3321 | 3739 | 22 / 4 | 0 |

Notes:

- **The CPU core did not change.** The week 4 hierarchical synthesis report gives the same 2847 LUTs / 2156 FFs for the core. After placement the core differs by 3 LUTs (2743 → 2746), because Vivado optimizes across module boundaries.

### Week 4 vs week 6 per module (after synthesis)

| Module | LUTs wk 4 | FFs wk 4 | LUTs wk 6 | FFs wk 6 | Change (LUTs) |
|--------|----------|---------|----------|---------|---------------|
| **Whole design** | 9493 | 8125 | 8652 | 7544 | −841 |
| VexRiscv SMP cluster | 5369 | 3805 | 5264 | 3805 | −105 |
| ↳ VexRiscv CPU core | 2847 | 2156 | 2847 | 2156 | 0 |
| ↳ peripheral bridge (BMB → Wishbone) | 1334 | 114 | 1241 | 114 | −93 |
| ↳ data bridge | 524 | 161 | 525 | 161 | +1 |
| ↳ instruction bridge | 200 | 96 | 186 | 96 | −14 |
| ↳ CLINT | 185 | 163 | 198 | 163 | +13 |
| Rest of the SoC (LiteX top level) | 4124 | 4320 | 3388 | 3739 | −736 |

- All flip-flop savings (−581) are in the LiteX top level; the cluster's flip-flops are unchanged.
- The peripheral bridge shrank by 93 LUTs. Its address decoding depends on the SoC's memory map, which changed when the framebuffer was removed.
- **The 4 DSPs are in the CPU.** They implement the hardware multiplier (the "M" in rv32ima). Nothing else in the design uses DSPs yet.
- **The CPU reaches memory directly.** The SMP cluster has its own bridges to LiteDRAM for instructions and data. Only peripheral accesses (CSRs, Ethernet buffers, ROM, SRAM) go through the BMB → Wishbone bridge.
- **"Rest of the SoC"** holds LiteDRAM (controller and PHY), LiteEth, the UART, the timer, the SD card controller, the CSR bus, ROM and SRAM, and CustomPeriph. LiteX flattens these into the top module, so the report does not list them separately.

## CustomPeriph's own cost (estimate)

CustomPeriph is merged into the top module, so its cost must be estimated from the code:

| Part | FFs | LUTs (rough) |
|------|-----|--------------|
| 32-bit counter | 32 | ≈ 32 (adder on the carry chain) + clear/enable logic |
| `leds` register | 16 | — |
| `ctrl` register (enable; clear is a pulse) | 2 | a few |
| Switch synchronizer (2 × 16 FFs, MultiReg) | 32 | — |
| CSR read multiplexer (4 registers) | — | ≈ 30–50 |
| **Total** | **≈ 82** | **≈ 70–100** |

That is about 1 % of the design. The exact number needs a build without CustomPeriph but with the framebuffer still removed. This build is optional and was not done because of the report deadline.

## Timing

| | Week 4 | Week 6 |
|---|---|---|
| WNS (setup) | **−1.174 ns** | **+0.329 ns** |
| TNS | −11.451 ns | 0.000 ns |
| Failing endpoints | 13 of 25 484 | 0 of 22 005 |
| WHS (hold) | +0.023 ns | +0.018 ns |
| Result | Failed | All user-specified timing constraints are met |

### Why week 4 failed

All 13 failing paths go from `crg_clkout0` (sys_clk, 75 MHz, 13.333 ns) to `crg_clkout5` (VGA pixel clock, 40 MHz, 25 ns), through the framebuffer FIFO:

```
Source:       storage_17_reg_0_3_0_5/RAMC/CLK   (RAMD32, crg_clkout0)
Destination:  storage_17_dat1_reg[14]/D         (FDRE,   crg_clkout5)
Requirement:  1.667 ns  (crg_clkout5 rise@175.000 ns - crg_clkout0 rise@173.333 ns)
Data path:    2.180 ns  (logic 1.336 ns, route 0.844 ns)
Slack:        -1.174 ns (VIOLATED)
```

- Vivado treats the two clocks as related, because both come from the same MMCM. It therefore checks the closest pair of edges: 175.000 − 173.333 = 1.667 ns.
- A LUTRAM read alone takes 1.3 ns, so a 2.18 ns path cannot fit in 1.667 ns.
- Inside each clock domain, timing was fine (sys_clk WNS +1.237 ns).
- **Fix:** the framebuffer was not needed, so it was removed. A proper fix would mark the crossing as asynchronous, or use a FIFO with Gray-code pointers that Vivado is told not to time.

### Week 6 margin

- WNS +0.329 ns on a 13.333 ns clock is only 2.5 % margin. Logic added next semester (an accelerator inside the CPU pipeline) must keep this in mind.
- Hold is met with +0.018 ns.

## Conclusions

1. Adding CustomPeriph is cheap (≈ 1 % of the design). The timing problem came from an unused block, not from the new peripheral.
2. The CPU is the largest single block. Its memory and peripheral bridges cost almost as much as the core itself.
3. The free resources (≈ 87 % of the LUTs, 80 % of the block RAM, 236 of the 240 DSPs) leave room for a hardware accelerator.

## Still open (optional)

- A build without CustomPeriph (framebuffer still removed) to measure its exact cost.
