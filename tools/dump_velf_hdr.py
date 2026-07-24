import struct
import sys

with open(sys.argv[1], "rb") as f:
    d = f.read()

# ELF Hdr
e_type = struct.unpack_from("<H", d, 0x10)[0]
e_machine = struct.unpack_from("<H", d, 0x12)[0]
e_entry = struct.unpack_from("<I", d, 0x14)[0]
e_phoff = struct.unpack_from("<I", d, 0x1c)[0]
e_shoff = struct.unpack_from("<I", d, 0x20)[0]
e_flags = struct.unpack_from("<I", d, 0x24)[0]
e_phnum = struct.unpack_from("<H", d, 0x2c)[0]
e_phentsize = struct.unpack_from("<H", d, 0x2a)[0]
e_shnum = struct.unpack_from("<H", d, 0x30)[0]
e_shentsize = struct.unpack_from("<H", d, 0x2e)[0]

print("e_type: 0x%04x" % e_type)
print("e_machine: 0x%04x" % e_machine)
print("e_entry: 0x%08x" % e_entry)
print("e_phoff: 0x%08x" % e_phoff)
print("e_shoff: 0x%08x" % e_shoff)
print("e_flags: 0x%08x" % e_flags)
print("  low8(seg_off_mult4): 0x%02x" % (e_flags & 0xFF))
print("  bits8-15(nseg): %d" % ((e_flags >> 8) & 0xFF))
print("  bits16-23: 0x%02x" % ((e_flags >> 16) & 0xFF))
print("  bits24-31: 0x%02x" % ((e_flags >> 24) & 0xFF))
print("e_phnum: %d" % e_phnum)
print("e_phentsize: %d" % e_phentsize)
print()

# Program headers
print("Program Headers:")
for i in range(e_phnum):
    off = e_phoff + i * e_phentsize
    p_type = struct.unpack_from("<I", d, off)[0]
    p_offset = struct.unpack_from("<I", d, off+4)[0]
    p_vaddr = struct.unpack_from("<I", d, off+8)[0]
    p_filesz = struct.unpack_from("<I", d, off+0x10)[0]
    p_memsz = struct.unpack_from("<I", d, off+0x14)[0]
    p_flags = struct.unpack_from("<I", d, off+0x18)[0]
    ptype_name = {1: "PT_LOAD", 0x60000000: "LOOS+0", 0x60000001: "LOOS+1"}.get(p_type, "0x%x" % p_type)
    print("  [%d] %s: offset=0x%x vaddr=0x%x filesz=0x%x memsz=0x%x flags=0x%x" % (
        i, ptype_name, p_offset, p_vaddr, p_filesz, p_memsz, p_flags))

print()

# Post-PH: look for SCE/VPK header
ph_end = e_phoff + e_phnum * 32
print("Post-PH data (offset 0x%x):" % ph_end)
for off in range(ph_end, min(ph_end + 256, len(d)), 16):
    vals = [struct.unpack_from("<I", d, off + j)[0] for j in range(0, 16, 4)]
    print("  0x%08x: 0x%08x 0x%08x 0x%08x 0x%08x" % (off, vals[0], vals[1], vals[2], vals[3]))
    if vals[0] != 0:
        break  # stop after first non-zero

# Search entire file for type-3 entries that look like VPK segment entries
# (these would be in the VPK header area, not in the data sections)
print()
print("Searching for VPK segment table (type=3 entries with fileoff < 0x100000):")
found_vpk = []
for i in range(0, min(len(d), 0x200000), 4):
    t = struct.unpack_from("<I", d, i)[0]
    if t != 3:
        continue
    v = struct.unpack_from("<I", d, i+4)[0]
    f_off = struct.unpack_from("<I", d, i+8)[0]
    sz = struct.unpack_from("<I", d, i+12)[0]
    if i <= 0x200000 and f_off < 0x100000:
        found_vpk.append((i, t, v, f_off, sz))

print("Found %d entries in first 2MB with fileoff<1MB" % len(found_vpk))
for pos, t, v, f_off, sz in found_vpk[:20]:
    print("  offset=0x%x: type=%d vaddr=0x%x fileoff=0x%x size=0x%x" % (pos, t, v, f_off, sz))

# Also check for zeroed entries (type=0) with similar characteristics
print()
print("Zeroed VPK-type entries (type=0, fileoff<0x100000, vaddr in RW):")
for i in range(0, min(len(d), 0x200000), 16):
    t = struct.unpack_from("<I", d, i)[0]
    if t != 0:
        continue
    v = struct.unpack_from("<I", d, i+4)[0]
    if v < 0x81b40000 or v >= 0x81c00000:
        continue
    f_off = struct.unpack_from("<I", d, i+8)[0]
    sz = struct.unpack_from("<I", d, i+12)[0]
    if f_off < 0x100000:
        print("  offset=0x%x: type=0 vaddr=0x%x fileoff=0x%x size=0x%x" % (i, v, f_off, sz))
