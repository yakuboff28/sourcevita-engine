import struct

fname = "build/launcher_main/hl2_launcher.velf"

with open(fname, "rb") as f:
    # Check size
    import os
    size = os.path.getsize(fname)
    print(f"VELF file size: {size}")

    # Check LOAD segments at new offsets
    for off, label in [(0x1531720, "OLD"), (0x1fc6574, "NEW")]:
        f.seek(off)
        d = f.read(12)
        t, o, a = struct.unpack("<III", d)
        print(f"  {label} LOOS+0 at 0x{off:x}: type=0x{t:08x} off=0x{o:08x} add=0x{a:08x}")

    # Check what's right after RW
    # RW start = 0xa95000, filesz = 0xb3eb60
    rw_end = 0xa95000 + 0xb3eb60
    f.seek(rw_end)
    d3 = f.read(12)
    t3, o3, a3 = struct.unpack("<III", d3)
    print(f"  End of RW at 0x{rw_end:x}: type=0x{t3:08x} off=0x{o3:08x} add=0x{a3:08x}")

    # Scan for first non-zero data after RW
    f.seek(rw_end)
    buf = f.read(0x200000)
    for i in range(0, len(buf), 4):
        val = struct.unpack("<I", buf[i:i+4])[0]
        if val != 0:
            print(f"  First non-zero after RW at 0x{rw_end + i:x}: value=0x{val:08x}")
            break
