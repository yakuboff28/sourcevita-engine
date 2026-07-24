#!/usr/bin/env python3
"""Find actual SCE_RELA entries in VELF, dump section headers, and verify LOOS+0."""
import struct, sys

path = sys.argv[1] if len(sys.argv) > 1 else "build/launcher_main/hl2_launcher.velf"
with open(path, 'rb') as f:
    data = f.read()

e_shoff = struct.unpack_from('<I', data, 0x20)[0]
e_shnum = struct.unpack_from('<H', data, 0x30)[0]
e_shentsize = struct.unpack_from('<H', data, 0x2e)[0]
e_shstrndx = struct.unpack_from('<H', data, 0x32)[0]
print(f"Section headers: off=0x{e_shoff:x}, num={e_shnum}, entsize={e_shentsize}, strndx={e_shstrndx}")

# Get section name string table
if e_shstrndx < e_shnum and e_shstrndx >= 0:
    stroff = e_shoff + e_shstrndx * e_shentsize
    sh_name_str = struct.unpack_from('<I', data, stroff)[0]
    sh_offset_str = struct.unpack_from('<I', data, stroff + 0x10)[0]
    sh_size_str = struct.unpack_from('<I', data, stroff + 0x14)[0]
    strtab = data[sh_offset_str:sh_offset_str + sh_size_str]
    print(f"String table: offset=0x{sh_offset_str:x}, size=0x{sh_size_str:x}")
else:
    strtab = b""
    print("No string table found")

# Parse all section headers
print(f"\nSection headers:")
for i in range(e_shnum):
    soff = e_shoff + i * e_shentsize
    sh_name_idx = struct.unpack_from('<I', data, soff)[0]
    sh_type = struct.unpack_from('<I', data, soff + 0x04)[0]
    sh_flags = struct.unpack_from('<I', data, soff + 0x08)[0]
    sh_addr = struct.unpack_from('<I', data, soff + 0x0c)[0]
    sh_offset = struct.unpack_from('<I', data, soff + 0x10)[0]
    sh_size = struct.unpack_from('<I', data, soff + 0x14)[0]
    sh_link = struct.unpack_from('<I', data, soff + 0x18)[0]
    sh_info = struct.unpack_from('<I', data, soff + 0x1c)[0]
    
    # Get name from string table
    name = ""
    if sh_name_idx < len(strtab):
        end = strtab.find(b'\x00', sh_name_idx)
        if end > sh_name_idx:
            name = strtab[sh_name_idx:end].decode('ascii', errors='replace')
    
    type_names = {
        0: 'NULL', 1: 'PROGBITS', 2: 'SYMTAB', 3: 'STRTAB', 
        4: 'RELA', 8: 'NOBITS', 9: 'REL',
        0x60000000: 'SCE_RELA', 0x61000000: 'SCE_REL',
        0x70000001: 'ARM_EXIDX', 0x70000000: 'ARM_ATTRIBUTES',
    }
    tname = type_names.get(sh_type, f'0x{sh_type:x}')
    
    print(f"  [{i:2d}] {name:30s} type={tname:12s} addr=0x{sh_addr:08x} "
          f"off=0x{sh_offset:08x} size=0x{sh_size:x} "
          f"flags=0x{sh_flags:02x}")

# Now find and dump SCE_RELA section
print(f"\nSearching for SCE_RELA section...")
for i in range(e_shnum):
    soff = e_shoff + i * e_shentsize
    sh_offset = struct.unpack_from('<I', data, soff + 0x10)[0]
    sh_size = struct.unpack_from('<I', data, soff + 0x14)[0]
    sh_type = struct.unpack_from('<I', data, soff + 0x04)[0]
    sh_flags = struct.unpack_from('<I', data, soff + 0x08)[0]
    
    # Check for SCE_RELA section (type 0x60000000)
    if sh_type == 0x60000000:
        print(f"\nSCE_RELA section at offset=0x{sh_offset:x} size=0x{sh_size:x} ({sh_size} bytes, {sh_size//12} entries)")
        # Check first/last/random entries
        n_entries = sh_size // 12
        for j in range(min(5, n_entries)):
            off_entry = sh_offset + j*12
            t = struct.unpack_from('<I', data, off_entry)[0]
            o = struct.unpack_from('<I', data, off_entry + 4)[0]
            a = struct.unpack_from('<I', data, off_entry + 8)[0]
            print(f"    [{j}] type={t} (0x{t:x}) offset=0x{o:08x} addend=0x{a:08x}")
        if n_entries > 5:
            # Check last few
            print(f"    ... ({n_entries - 10} more entries)")
            for j in range(max(5, n_entries - 5), n_entries):
                off_entry = sh_offset + j*12
                t = struct.unpack_from('<I', data, off_entry)[0]
                o = struct.unpack_from('<I', data, off_entry + 4)[0]
                a = struct.unpack_from('<I', data, off_entry + 8)[0]
                print(f"    [{j}] type={t} (0x{t:x}) offset=0x{o:08x} addend=0x{a:08x}")
        
        # Count types
        types = {}
        for j in range(min(100000, n_entries)):
            off_entry = sh_offset + j*12
            t = struct.unpack_from('<I', data, off_entry)[0]
            types[t] = types.get(t, 0) + 1
        print(f"    Type distribution (first {min(100000, n_entries)} entries):")
        for t, c in sorted(types.items()):
            print(f"      type={t} (0x{t:x}): {c} entries")

# Check LOOS+0 program header data more carefully
print(f"\nLOOS+0 program header analysis:")
print(f"  LOOS+0 at offset 0x1302550 ({0x1302550} = {0x1302550} bytes)")
chunk = data[0x1302550:0x1302550+min(64, 0x1c20)]
print(f"  First 64 bytes hex: {chunk[:64].hex()}")
print(f"  ASCII: {''.join(chr(b) if 32 <= b < 127 else '.' for b in chunk[:64])}")

# Search for actual RELA entries (type=2) in the file
print(f"\nSearching for R_ARM_ABS32 (type=2) entries in file...")
count = 0
first_offsets = []
stride = 12  # each RELA entry is 12 bytes
for off in range(0, len(data) - 12, 4):  # step by 4 for speed
    t = struct.unpack_from('<I', data, off)[0]
    if t == 2:  # R_ARM_ABS32
        o = struct.unpack_from('<I', data, off + 4)[0]
        a = struct.unpack_from('<I', data, off + 8)[0]
        count += 1
        if count <= 5:
            first_offsets.append((off, o, a))
        if count > 100000:
            break

print(f"  Found {count} R_ARM_ABS32 entries")
for off, o, a in first_offsets:
    print(f"    at file offset 0x{off:08x}: offset=0x{o:08x} addend=0x{a:08x}")

# Search for type 25 (R_ARM_BASE_PREL) - should be ~54 entries
print(f"\nSearching for R_ARM_BASE_PREL (type=25) entries...")
count25 = 0
for off in range(0, len(data) - 12, 4):
    t = struct.unpack_from('<I', data, off)[0]
    if t == 25:
        count25 += 1
        if count25 <= 3:
            o = struct.unpack_from('<I', data, off + 4)[0]
            a = struct.unpack_from('<I', data, off + 8)[0]
            print(f"    at file offset 0x{off:08x}: offset=0x{o:08x} addend=0x{a:08x}")
print(f"  Found {count25} R_ARM_BASE_PREL entries")
