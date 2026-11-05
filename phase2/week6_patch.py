# week6_patch.py - adds CustomPeriph to the Nexys 4 DDR build (run inside linux-on-litex-vexriscv)
mk = open("make.py").read()

a1 = "        # SoC creation -----"
b1 = '''        # Week 6: CustomPeriph owns the LEDs/switches, so turn off the LED chaser.
        if board_name == "nexys4ddr":
            soc_kwargs.update(with_led_chaser=False)

''' + a1
a2 = "        # Build ------------------------------------------------------------------------------------\n"
b2 = '''        # Week 6: add CustomPeriph (counter + LEDs + switches) ------------------------------------
        if board_name == "nexys4ddr":
            from migen import Cat
            from custom_periph import CustomPeriph
            soc.custom_periph = CustomPeriph(
                led_pads    = Cat(board.platform.request_all("user_led")),
                switch_pads = Cat(board.platform.request_all("user_sw")),
            )

''' + a2
assert "CustomPeriph" not in mk, "make.py already patched"
assert mk.count(a1) == 1 and mk.count(a2) == 1, "make.py anchors not found"
mk = mk.replace(a1, b1, 1).replace(a2, b2, 1)
open("make.py", "w").write(mk)

bd = open("boards.py").read()
start = bd.index("class Nexys4DDR(Board):")
end = bd.index("class ", start + 10)
block = bd[start:end]
old = '            "framebuffer",\n'
assert block.count(old) == 1, "framebuffer line not found in Nexys4DDR"
block = block.replace(old, '            # "framebuffer",  # Week 6: removed, failed timing in week 4\n')
open("boards.py", "w").write(bd[:start] + block + bd[end:])
print("make.py and boards.py patched")
