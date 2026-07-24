import struct

import struct, os

fname = "build/launcher_main/hl2_launcher.velf"
fsize = os.path.getsize(fname)

# Scan the ENTIRE file for the valid SCE_RELA signature
# Valid entries have types 0x01-0x65 (not 0x00) 
# Look for a RUN of entries with valid types
print(f"Scanning {fsize} bytes for SCE_RELA data...\n")

best_pos = None
best_score = 0
with open(fname, "rb") as f:
    for pos in range(0, fsize - 48, 12):
        f.seek(pos)
        d = f.read(48)
        score = 0
        for i in range(4):
            r_type = struct.unpack("<I", d[i*12:i*12+4])[0]
            t = r_type & 0xff
            if 1 <= t <= 0x65:
                score += 1
        if score > best_score:
            best_score = score
            best_pos = pos

print(f"Best match: offset=0x{best_pos:x} score={best_score}/4")
if best_pos:
    with open(fname, "rb") as f:
        f.seek(best_pos)
        d = f.read(120)
    for i in range(min(10, len(d)//12)):
        entry = d[i*12:(i+1)*12]
        r_type, r_offset, r_addend = struct.unpack("<III", entry)
        arm_t = r_type & 0xff
        print(f"  [{i}] type=0x{r_type:08x} (arm=0x{arm_t:02x}) off=0x{r_offset:08x} add=0x{r_addend:08x}")
