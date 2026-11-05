#!/usr/bin/env python3
#
# prep_vivado.py - copy a LiteX gateware folder to Windows so Windows Vivado can build it.
#
# LiteX writes the Vivado script (.tcl) with Linux paths such as
#   read_verilog {/home/fpga/.../VexRiscvLitexSmpCluster_....v}
# Windows Vivado cannot open those. This script copies every file the build
# needs into one Windows folder and rewrites the paths to plain file names.
#
# Usage (from linux-on-litex-vexriscv):
#   python3 prep_vivado.py build/nexys4ddr/gateware /mnt/c/fpga/week6_build
#

import os, re, shutil, sys

src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)

# 1. Copy everything LiteX generated (Verilog, .xdc, .tcl, .init memory files ...).
for name in os.listdir(src):
    p = os.path.join(src, name)
    if os.path.isfile(p):
        shutil.copy2(p, dst)
print(f"copied {len(os.listdir(src))} generated files")

# 2. Find absolute Linux paths in the .tcl and .v files, copy what they point to,
#    and replace each path with just the file name.
path_re = re.compile(r'(/(?:home|usr|opt|tmp|mnt)/[^\s{}"\']+)')
extra = set()
for name in os.listdir(dst):
    if not name.endswith((".tcl", ".v", ".sv")):
        continue
    fn = os.path.join(dst, name)
    text = open(fn, encoding="utf-8", errors="replace").read()
    paths = set(path_re.findall(text))
    for p in paths:
        if os.path.isfile(p):
            base = os.path.basename(p)
            if not os.path.exists(os.path.join(dst, base)):
                shutil.copy2(p, dst)
                extra.add(base)
            text = text.replace(p, base)
        elif os.path.isdir(p):
            text = text.replace(p, ".")
        else:
            print(f"  WARNING: {name} mentions {p}, which does not exist here")
    open(fn, "w", encoding="utf-8").write(text)

for base in sorted(extra):
    print(f"  also copied {base}")

# 3. Final check: no Linux paths may be left.
left = []
for name in os.listdir(dst):
    if name.endswith((".tcl", ".v", ".sv")):
        t = open(os.path.join(dst, name), encoding="utf-8", errors="replace").read()
        left += [f"{name}: {p}" for p in set(path_re.findall(t))]
if left:
    print("Linux paths still present:")
    for l in left:
        print("  " + l)
    sys.exit(1)
print(f"ready: {dst}")
