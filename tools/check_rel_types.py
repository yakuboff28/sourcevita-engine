import struct, os, sys

path = sys.argv[1]
with open(path, "rb") as f:
    data = f.read()

# Find .rel.text section offset and size
# We'll use the section header table
e_shoff = struct.unpack_from("<I", data, 0x20)[0]
e_shentsize = struct.unpack_from("<H", data, 0x2E)[0] if len(data) > 0x2E else 0x28
e_shnum = struct.unpack_from("<H", data, 0x30)[0] if len(data) > 0x30 else 0
e_shstrndx = struct.unpack_from("<H", data, 0x32)[0] if len(data) > 0x32 else 0

# Get section name string table
shstrtab_off = e_shoff + e_shstrndx * e_shentsize
sh_name_strtab_off = struct.unpack_from("<I", data, shstrtab_off + 0x10)[0]
sh_name_strtab_size = struct.unpack_from("<I", data, shstrtab_off + 0x14)[0]

# Parse all section headers
types_total = {}
for i in range(e_shnum):
    sh_off = e_shoff + i * e_shentsize
    sh_name_idx = struct.unpack_from("<I", data, sh_off)[0]
    sh_type = struct.unpack_from("<I", data, sh_off + 4)[0]
    sh_offset = struct.unpack_from("<I", data, sh_off + 0x10)[0] if sh_off + 0x14 <= len(data) else 0
    sh_size = struct.unpack_from("<I", data, sh_off + 0x14)[0] if sh_off + 0x18 <= len(data) else 0
    sh_link = struct.unpack_from("<I", data, sh_off + 0x18)[0] if sh_off + 0x1C <= len(data) else 0
    
    # Get section name
    name_end = data.index(b'\x00', sh_name_strtab_off + sh_name_idx)
    sec_name = data[sh_name_strtab_off + sh_name_idx:name_end].decode('ascii', errors='replace')
    
    # SHT_REL = 9, SHT_RELA = 4
    if sh_type == 9:  # REL section
        types = {}
        for j in range(0, sh_size, 8):
            _, r_info = struct.unpack_from("<II", data, sh_offset + j)
            r_type = r_info & 0xff
            types[r_type] = types.get(r_type, 0) + 1
            types_total[r_type] = types_total.get(r_type, 0) + 1
        print(f"\n{sec_name} ({sh_size} bytes):")
        for t, c in sorted(types.items(), key=lambda x: -x[1]):
            print(f"  type {t:3d}: {c}")

print("\n=== TOTAL ===")
for t, c in sorted(types_total.items(), key=lambda x: -x[1]):
    print(f"type {t:3d}: {c}")
