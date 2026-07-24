import struct
import sys

with open(sys.argv[1], "rb") as f:
    d = f.read()

rx_vaddr = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x81000000

# Find FIRST type-3 with rx_vaddr (the VPK segment table start)
first = -1
for i in range(0, min(len(d), 0x200000), 16):
    t = struct.unpack_from("<I", d, i)[0]
    v = struct.unpack_from("<I", d, i+4)[0]
    if t == 3 and v == rx_vaddr:
        first = i
        break

if first < 0:
    print("No RX type-3 entry found in first 2MB")
    # Try broader search
    for i in range(0, min(len(d), 0x200000), 4):
        t = struct.unpack_from("<I", d, i)[0]
        v = struct.unpack_from("<I", d, i+4)[0]
        if t == 3 and v == rx_vaddr:
            first = i
            break

if first < 0:
    print("Still not found. Searching for ANY type=3 in first 2MB...")
    for i in range(0, min(len(d), 0x200000), 16):
        t = struct.unpack_from("<I", d, i)[0]
        if t == 3:
            v = struct.unpack_from("<I", d, i+4)[0]
            print("  type=3 at 0x%x: vaddr=0x%x" % (i, v))
else:
    print("First RX entry at 0x%x" % first)
    for j in range(12):
        off = first + j * 16
        t = struct.unpack_from("<I", d, off)[0]
        v = struct.unpack_from("<I", d, off+4)[0]
        f_off = struct.unpack_from("<I", d, off+8)[0]
        sz = struct.unpack_from("<I", d, off+12)[0]
        if t == 0 and v == 0 and f_off == 0 and sz == 0:
            print("  [%d] ZEROED (was type=3)" % j)
        else:
            print("  [%d] type=%d vaddr=0x%x fileoff=0x%x size=0x%x" % (j, t, v, f_off, sz))
