#
# test_custom_periph.py - Simulation test for CustomPeriph (no FPGA needed)
# Run:  python3 test_custom_periph.py
#

from migen import Signal, run_simulation
from custom_periph import CustomPeriph

leds_pads = Signal(16)
sw_pads   = Signal(16)
dut = CustomPeriph(leds_pads, sw_pads)
# In a real SoC the CSR bank pulls in each register's internal logic (e.g. the
# wiring from ctrl.storage to the enable/clear fields). Standalone, we add the
# ctrl register as a submodule so that logic is simulated too.
dut.ctrl.finalize(32, "big")          # 32-bit CSR bus, as in the SoC
dut.submodules.ctrl_logic = dut.ctrl

results = []

def check(name, got, expected):
    ok = (got == expected)
    results.append(ok)
    print(f"{'PASS' if ok else 'FAIL'}  {name}: got {got:#x}, expected {expected:#x}")

def csr_write(csr, value):
    # Imitates one CPU bus write: the CSR bank loads .storage and pulses
    # the write strobe .re for one cycle (this is what the real bus does).
    yield csr.storage.eq(value)
    yield csr.re.eq(1)
    yield
    yield csr.re.eq(0)
    yield

def tb():
    # 1. After reset the counter is 0 and holds (not enabled).
    for _ in range(5): yield
    check("counter idle after reset", (yield dut.counter.status), 0)

    # 2. Enable: counter must increase.
    yield from csr_write(dut.ctrl, 0b01)
    for _ in range(10): yield
    c1 = (yield dut.counter.status)
    check("counter running (>0)", int(c1 > 0), 1)

    # 3. Disable: counter must hold its value.
    yield from csr_write(dut.ctrl, 0b00)
    held = (yield dut.counter.status)
    for _ in range(10): yield
    check("counter holds when disabled", (yield dut.counter.status), held)

    # 4. Clear (write 0b10): counter returns to 0, clear bit self-resets.
    yield from csr_write(dut.ctrl, 0b10)
    check("counter cleared", (yield dut.counter.status), 0)
    check("clear signal is a 1-cycle pulse", (yield dut.ctrl.fields.clear), 0)

    # 5. Clear + enable (0b11): restarts from 0 and counts.
    #    First let the counter run, so it is NOT already 0.
    yield from csr_write(dut.ctrl, 0b01)
    for _ in range(20): yield
    yield from csr_write(dut.ctrl, 0b11)
    for _ in range(4): yield
    v = (yield dut.counter.status)
    check("clear+enable restarts low", int(0 < v < 10), 1)

    # 6. LEDs follow the leds register.
    yield from csr_write(dut.leds, 0xA5A5)
    check("LED pins = 0xA5A5", (yield leds_pads), 0xA5A5)
    check("leds register reads back", (yield dut.leds.storage), 0xA5A5)

    # 7. Switches reach the register after the 2-flop synchronizer.
    yield sw_pads.eq(0x1234)
    yield
    check("switch not visible after 1 cycle", (yield dut.switches.status), 0)
    for _ in range(3): yield
    check("switches register = 0x1234", (yield dut.switches.status), 0x1234)

run_simulation(dut, tb(), vcd_name="custom_periph.vcd")
print(f"\n{sum(results)}/{len(results)} checks passed")
