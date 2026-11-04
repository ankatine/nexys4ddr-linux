#
# custom_periph.py - Custom LiteX peripheral for the Nexys 4 DDR
#
# Register map (offsets from the block's CSR base, 32-bit registers):
#   +0x00 ctrl      RW  bit0 = enable counter, bit1 = clear counter (pulse)
#   +0x04 counter   RO  32-bit cycle counter (sys_clk, 75 MHz)
#   +0x08 leds      RW  bit n drives LEDn (16 LEDs)
#   +0x0C switches  RO  bit n = position of SWn (16 switches)
#

from migen import Signal, If
from migen.genlib.cdc import MultiReg

from litex.gen import LiteXModule
from litex.soc.interconnect.csr import CSRStorage, CSRStatus, CSRField


class CustomPeriph(LiteXModule):
    def __init__(self, led_pads, switch_pads):
        # --- Registers (declared in register-map order) ---------------------
        self.ctrl = CSRStorage(fields=[
            CSRField("enable", size=1, offset=0,
                     description="1 = counter runs, 0 = counter holds its value."),
            CSRField("clear",  size=1, offset=1, pulse=True,
                     description="Write 1 to reset the counter to 0. Reads back as 0."),
        ], description="Counter control.")
        self.counter  = CSRStatus(32, description="Clock-cycle counter (sys_clk).")
        self.leds     = CSRStorage(16, description="LED outputs, bit n = LEDn.")
        self.switches = CSRStatus(16, description="Slide switch inputs, bit n = SWn.")

        # --- Counter --------------------------------------------------------
        count = Signal(32)
        self.sync += [
            If(self.ctrl.fields.clear,
                count.eq(0)
            ).Elif(self.ctrl.fields.enable,
                count.eq(count + 1)
            )
        ]
        self.comb += self.counter.status.eq(count)

        # --- LEDs -----------------------------------------------------------
        self.comb += led_pads.eq(self.leds.storage)

        # --- Switches (2-flip-flop synchronizer into sys_clk) ---------------
        self.specials += MultiReg(switch_pads, self.switches.status)
