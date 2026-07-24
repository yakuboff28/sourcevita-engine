#!/usr/bin/env python3
"""Find contiguous blocks of valid SCE_RELA entries in the VELF file."""
import struct, sys

path = sys.argv[1] if len(sys.argv) > 1 else "build/launcher_main/hl2_launcher.velf"
with open(path, 'rb') as f:
    data = f.read()

# Look for contiguous blocks of type=2 (R_ARM_ABS32) entries
# Valid SCE_RELA entries have type in {2, 25, 26} (R_ARM_ABS32, BASE_PREL, GOT_BREL)
valid_types = {2, 25, 26}

blocks = []
in_block = False
block_start = 0
block_count = 0
for off in range(0, len(data) - 12, 12):
    t = struct.unpack_from('<I', data, off)[0]
    o = struct.unpack_from('<I', data, off + 4)[0]
    a = struct.unpack_from('<I', data, off + 8)[0]
    
    is_valid = t in valid_types
    
    if is_valid and not in_block:
        in_block = True
        block_start = off
        block_count = 1
    elif is_valid and in_block:
        block_count += 1
    elif not is_valid and in_block:
        # Only record blocks with >= 5 entries
        if block_count >= 5:
            blocks.append((block_start, off, block_count))
        in_block = False
        block_count = 0

# Catch last block
if in_block and block_count >= 5:
    blocks.append((block_start, len(data), block_count))

# Sort by size (largest first)
blocks.sort(key=lambda b: b[2], reverse=True)

print(f"Found {len(blocks)} contiguous SCE_RELA blocks (>=5 entries):")
for start, end, count in blocks:
    print(f"  0x{start:08x} - 0x{end:08x}: {count} entries")
    
    # Check if this is inside the LOOS+0 range or elsewhere
    loos_start = 0x1302550
    loos_end = 0x1304170
    if loos_start <= start < loos_end:
        print(f"    -> INSIDE LOOS+0 segment")
    
    # Show first/last entries
    for j in range(min(3, count)):
        t = struct.unpack_from('<I', data, start + j*12)[0]
        o = struct.unpack_from('<I', data, start + j*12 + 4)[0]
        a = struct.unpack_from('<I', data, start + j*12 + 8)[0]
        type_name = {2: 'ABS32', 25: 'BASE_PREL', 26: 'GOT_BREL'}.get(t, f'0x{t:x}')
        print(f"    [{j}] type={type_name} offset=0x{o:08x} addend=0x{a:08x}")
    if count > 6:
        print(f"    ...")
        for j in range(count-3, count):
            t = struct.unpack_from('<I', data, start + j*12)[0]
            o = struct.unpack_from('<I', data, start + j*12 + 4)[0]
            a = struct.unpack_from('<I', data, start + j*12 + 8)[0]
            type_name = {2: 'ABS32', 25: 'BASE_PREL', 26: 'GOT_BREL'}.get(t, f'0x{t:x}')
            print(f"    [{j}] type={type_name} offset=0x{o:08x} addend=0x{a:08x}")
    print()

# Also check: is there any LOOS+0 data valid if we interpret from a different offset?
# The program header says LOOS+0 at 0x1302550 size 0x1c20
# Let's try stepping through that range looking for a valid starting point
loos_off = 0x1302550
loos_sz = 0x1c20
print(f"LOOS+0 range: 0x{loos_off:x} - 0x{loos_off+loos_sz:x}")
print(f"Searching for valid RELA block start within LOOS+0 range...")

for align_off in range(0, loos_sz, 4):
    off = loos_off + align_off
    if off + 12 > len(data):
        break
    t = struct.unpack_from('<I', data, off)[0]
    if t in valid_types:
        # Check if next 4 entries are also valid
        all_ok = True
        for j in range(1, 5):
            if off + j*12 + 12 > len(data):
                all_ok = False
                break
            t2 = struct.unpack_from('<I', data, off + j*12)[0]
            if t2 not in valid_types:
                all_ok = False
                break
        if all_ok:
            print(f"  Found valid block at offset {off} (align_off={align_off})")
            # Show first 5
            for j in range(5):
                t = struct.unpack_from('<I', data, off + j*12)[0]
                o = struct.unpack_from('<I', data, off + j*12 + 4)[0]
                a = struct.unpack_from('<I', data, off + j*12 + 8)[0]
                type_name = {2: 'ABS32', 25: 'BASE_PREL', 26: 'GOT_BREL'}.get(t, f'0x{t:x}')
                print(f"    [{j}] type={type_name} offset=0x{o:08x} addend=0x{a:08x}")
            print()
