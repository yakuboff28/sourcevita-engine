import struct, os

fname = "build/launcher_main/hl2_launcher.velf"
fsize = os.path.getsize(fname)

with open(fname, "rb") as f:
    data = f.read()

# LOOS+0 header says offset=0x1fc6574, filesz=0x47f8c8
# But the data there is not valid SCE_RELA.
# We need to find where the VALID LOOS+0 data actually ended up.

# After fix_velf_align.py inserts:
#   align_pad=0xc90 at rx_end=0xa93580
#   bss_pad=0xa941c4 at bss_insert_pos=0xa9fa9c
# Everything after position X is pushed by the sum of inserts before X.
# The original LOOS+0 was at offset 0x1531720.
# Both inserts are at positions < 0x1531720, so LOOS+0 shifts by BOTH.
# Shift amount = align_pad + bss_pad = 0xa94e54
# EXPECTED new position = 0x1531720 + 0xa94e54 = 0x1FC6574

# But the script computes total_shift = align_pad + bss_pad
# and does: new_offset = original_offset + total_shift
# But this double-counts combined shift.
# The bug: total_shift should account for the gaps in the file.

# Let's verify by finding where the data migrates to:
# Read the LOAD segments from the ORIGINAL (before-fix) VELF
# and compare with current file.

# Check: what's the computed offset vs where the data actually is?
# The CORRECT new offset after inserts:
# After 1st insert (0xc90 at 0xa93580): orig_loos + 0xc90 = 0x1531720 + 0xc90 = 0x1531db0
# After 2nd insert (0xa941c4 at 0xa9fa9c): 0x1531db0 + 0xa941c4 = ?

pos_after_1st = 0x1531720 + 0xc90
pos_after_2nd = pos_after_1st + 0xa941c4
print(f"LOOS+0 expected after 1st insert: 0x{pos_after_1st:x}")
print(f"LOOS+0 expected after 2nd insert: 0x{pos_after_2nd:x}")
print(f"LOOS+0 header says: 0x{0x1fc6574:x}")
print(f"Difference: 0x{0x1fc6574 - pos_after_2nd:x}")

# Now check what's at the EXPECTED position vs HEADER position
for off, label in [(pos_after_2nd, "EXPECTED"), (0x1fc6574, "HEADER")]:
    d = data[off:off+24]
    t1, o1, a1 = struct.unpack("<III", d[:12])
    t2, o2, a2 = struct.unpack("<III", d[12:24])
    print(f"\n{label} position 0x{off:x}:")
    print(f"  [0] type=0x{t1:08x} off=0x{o1:08x} add=0x{a1:08x}")
    print(f"  [1] type=0x{t2:08x} off=0x{o2:08x} add=0x{a2:08x}")

    # Check what type of data this is (ASCII if printable)
    chunk = data[off:off+64]
    ascii_repr = ''.join(chr(b) if 32 <= b < 127 else '.' for b in chunk)
    print(f"  ASCII: {ascii_repr[:48]}")
