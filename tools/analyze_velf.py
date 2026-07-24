#!/usr/bin/env python3
"""Analyze VELF layout: check if BSS padding would overlap LOOS+0."""
import struct, sys

path = sys.argv[1] if len(sys.argv) > 1 else "build/launcher_main/hl2_launcher.velf"
with open(path, 'rb') as f:
    data = f.read()

e_phoff = struct.unpack_from('<I', data, 0x1c)[0]
e_phentsize = struct.unpack_from('<H', data, 0x2a)[0]
e_phnum = struct.unpack_from('<H', data, 0x2c)[0]
e_shoff = struct.unpack_from('<I', data, 0x20)[0]
e_shnum = struct.unpack_from('<H', data, 0x30)[0]
e_type = struct.unpack_from('<H', data, 0x10)[0]

print(f"File: {path} ({len(data)} bytes)")
print(f"e_type=0x{e_type:04x}, e_phnum={e_phnum}, e_shoff=0x{e_shoff:x}, e_shnum={e_shnum}")
print()

# Parse program headers
phdrs = []
for i in range(e_phnum):
    off = e_phoff + i * e_phentsize
    ph = {
        'idx': i,
        'p_type': struct.unpack_from('<I', data, off)[0],
        'p_offset': struct.unpack_from('<I', data, off + 0x04)[0],
        'p_vaddr': struct.unpack_from('<I', data, off + 0x08)[0],
        'p_filesz': struct.unpack_from('<I', data, off + 0x10)[0],
        'p_memsz': struct.unpack_from('<I', data, off + 0x14)[0],
        'p_flags': struct.unpack_from('<I', data, off + 0x18)[0],
    }
    phdrs.append(ph)
    flags_str = f"R{'W' if ph['p_flags'] & 2 else ''}{'X' if ph['p_flags'] & 1 else ''}"
    print(f"  [{i}] type=0x{ph['p_type']:08x} {flags_str} "
          f"offset=0x{ph['p_offset']:08x} vaddr=0x{ph['p_vaddr']:08x} "
          f"filesz=0x{ph['p_filesz']:x} memsz=0x{ph['p_memsz']:x}")

print()

# Find RW and LOOS+0
rw = None
loos = None
for ph in phdrs:
    if ph['p_type'] == 1:
        if (ph['p_flags'] & 2) and (ph['p_flags'] & 4):  # PF_W | PF_R
            rw = ph
    elif ph['p_type'] == 0x60000000:
        loos = ph

if not rw:
    print("ERROR: No RW segment")
    sys.exit(1)
if not loos:
    print("ERROR: No LOOS+0 segment")
    sys.exit(1)

# Analyze BSS padding overlap
rw_p_offset = rw['p_offset']
rw_filesz = rw['p_filesz']
rw_memsz = rw['p_memsz']
rw_vaddr = rw['p_vaddr']
loos_off = loos['p_offset']
loos_filesz = loos['p_filesz']

rw_data_end = rw_p_offset + rw_filesz
bss_pad = rw_memsz - rw_filesz
bss_insert_end = rw_data_end + bss_pad

print(f"RW:  offset=0x{rw_p_offset:x} vaddr=0x{rw_vaddr:08x}")
print(f"RW data in file: 0x{rw_p_offset:x} - 0x{rw_data_end:x}")
print(f"BSS needed: 0x{bss_pad:x} ({bss_pad} bytes)")
print(f"BSS would fill: 0x{rw_data_end:x} - 0x{bss_insert_end:x}")
print(f"LOOS+0: offset=0x{loos_off:x} size=0x{loos_filesz:x}")
print(f"LOOS+0 data: 0x{loos_off:x} - 0x{loos_off+loos_filesz:x}")

# Check overlap
if bss_insert_end > loos_off:
    overlap_start = max(rw_data_end, loos_off)
    overlap_end = min(bss_insert_end, loos_off + loos_filesz)
    overlap = overlap_end - overlap_start
    print(f"\n*** OVERLAP DETECTED: {overlap} bytes ***")
    print(f"*** BSS range 0x{rw_data_end:x}-0x{bss_insert_end:x} ***")
    print(f"*** LOOS+0 at 0x{loos_off:x}-0x{loos_off+loos_filesz:x} ***")
    if rw_data_end < loos_off:
        print(f"*** LOOS+0 starts INSIDE BSS padding (at offset {loos_off - rw_data_end} into BSS) ***")
    else:
        print(f"*** RW data already overlaps LOOS+0 ***")
else:
    print(f"\nNo overlap: BSS ends at 0x{bss_insert_end:x}, LOOS+0 starts at 0x{loos_off:x}")

# Check what's at LOOS+0
print(f"\nLOOS+0 content at 0x{loos_off:x}:")
for j in range(min(5, loos_filesz // 12)):
    if loos_off + (j+1)*12 > len(data):
        print(f"  [{j}] (truncated at file end)")
        break
    t = struct.unpack_from('<I', data, loos_off + j*12)[0]
    off_val = struct.unpack_from('<I', data, loos_off + j*12 + 4)[0]
    add = struct.unpack_from('<I', data, loos_off + j*12 + 8)[0]
    print(f"  [{j}] type=0x{t:08x} ({t}) off=0x{off_val:08x} add=0x{add:08x}")

# Also check what's at rw_data_end (where BSS would be inserted)
print(f"\nFirst 32 bytes after RW data (at 0x{rw_data_end:x}):")
print(f"  {data[rw_data_end:rw_data_end+32].hex()}")
print(f"  ASCII: {''.join(chr(b) if 32 <= b < 127 else '.' for b in data[rw_data_end:rw_data_end+64])}")

# Check section header table location
if e_shoff > 0 and e_shoff < len(data):
    print(f"\nSection header table at 0x{e_shoff:x}")
    if rw_data_end < e_shoff < loos_off:
        print("  Section headers are between RW end and LOOS+0 (will be shifted correctly)")
    elif e_shoff > loos_off:
        print("  Section headers are AFTER LOOS+0 (will be shifted correctly by LOOS+0 offset update)")
