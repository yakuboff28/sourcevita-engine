#!/usr/bin/env python3
import struct, sys

path = sys.argv[1]

with open(path, "rb") as f:
    d = f.read()

# Frame #6: RX + 0xa50c88
# RX: offset=0x1000 vaddr=0x81000000
off6 = 0x1000 + 0xa50c88
print(f"Frame #6 at file offset 0x{off6:x}:")
print(" ".join(f"{d[off6+i]:02x}" for i in range(48)))

# Also check: what about .got section?
# DFAR = 0x81bd2410, RW vaddr = 0x81bc0000
# offset in RW = 0x12410
# What symbol is nearest?
print(f"\nDFAR = 0x81bd2410 = RW + 0x12410")

# Entry point
e_entry = struct.unpack_from("<I", d, 0x18)[0]
print(f"Entry point: 0x{e_entry:08x}")

# Check: the VELF entry point
# 0x81000cff is frame #5 - very early
off5 = 0x1000 + 0xcff
print(f"\nFrame #5 at file offset 0x{off5:x}:")
print(" ".join(f"{d[off5+i]:02x}" for i in range(48)))

# 0x81002b21 is frame #4
off4 = 0x1000 + 0x2b21
print(f"\nFrame #4 at file offset 0x{off4:x}:")
print(" ".join(f"{d[off4+i]:02x}" for i in range(48)))
