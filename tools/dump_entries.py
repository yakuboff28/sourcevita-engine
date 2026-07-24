#!/usr/bin/env python3
import struct, sys

path = sys.argv[1]
rw_vaddr = int(sys.argv[2], 16)

with open(path, "rb") as f:
    d = f.read()

es = struct.unpack_from("<I", d, 0x20)[0]
en = struct.unpack_from("<H", d, 0x30)[0]
sz = struct.unpack_from("<H", d, 0x2e)[0]
print(f"e_shoff=0x{es:x} e_shnum={en} e_shentsize={sz}")

fe = d.find(struct.pack("<II", 3, rw_vaddr))
print(f"First type-3 entry at 0x{fe:x}")

for i in range(5):
    off = fe + i * 16
    vals = struct.unpack_from("<IIII", d, off)
    print(f"  [{i}] type={vals[0]} vaddr=0x{vals[1]:08x} p1=0x{vals[2]:08x} p2=0x{vals[3]:08x}")
    if vals[0] != 3:
        break

# Also check: what's just before e_shoff?
print(f"\nData before e_shoff (0x{es:x}):")
for i in range(3):
    off = es - 48 + i * 16
    if off >= 0:
        vals = struct.unpack_from("<IIII", d, off)
        print(f"  [0x{off:x}] type={vals[0]} vaddr=0x{vals[1]:08x} p1=0x{vals[2]:08x} p2=0x{vals[3]:08x}")
