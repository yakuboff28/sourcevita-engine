import struct, sys

with open(sys.argv[1], "rb") as f:
    d = f.read()

# Parse ELF header for program headers
e_phoff = struct.unpack_from("<I", d, 0x1c)[0]
e_phentsize = struct.unpack_from("<H", d, 0x2a)[0]
e_phnum = struct.unpack_from("<H", d, 0x2c)[0]

print("phoff=0x%x phentsize=%d phnum=%d" % (e_phoff, e_phentsize, e_phnum))

# Find LOOS+0
loos_off = loos_sz = None
for i in range(e_phnum):
    off = e_phoff + i * e_phentsize
    p_type = struct.unpack_from("<I", d, off)[0]
    if p_type == 0x60000000:
        loos_off = struct.unpack_from("<I", d, off + 4)[0]
        loos_sz = struct.unpack_from("<I", d, off + 0x10)[0]
        print("LOOS+0: type=0x60000000 offset=0x%x filesz=0x%x" % (loos_off, loos_sz))
        break

if loos_off is None:
    print("ERROR: LOOS+0 not found")
    sys.exit(1)

# First RW type=3 entry
rw_vaddr = 0x81b40000
fe = d.find(struct.pack("<II", 3, rw_vaddr))
print("First type-3 RW entry at: 0x%x" % fe)
if fe >= 0:
    print("Within LOOS+0: %s" % (loos_off <= fe < loos_off+loos_sz))

    # Count consecutive
    n = 0
    for i in range(fe, min(fe+5000, len(d)), 16):
        if struct.unpack_from("<I", d, i)[0] == 3:
            n += 1
        else:
            break
    print("Consecutive type=3 from first: %d" % n)

    for j in range(min(n, 10)):
        off2 = fe + j * 16
        t, v, fo, sz = struct.unpack_from("<IIII", d, off2)
        print("  [%d]: t=%d va=0x%08x fo=0x%08x sz=0x%x" % (j, t, v, fo, sz))
    if n > 10:
        tw = min(n-10, 5)
        for j in range(n-tw, n):
            off2 = fe + j * 16
            t, v, fo, sz = struct.unpack_from("<IIII", d, off2)
            print("  [%d]: t=%d va=0x%08x fo=0x%08x sz=0x%x" % (j, t, v, fo, sz))

# Count all type-3 in RW range in LOOS+0
c3 = 0
for i in range(loos_off, min(loos_off + loos_sz, len(d) - 15)):
    if struct.unpack_from("<I", d, i)[0] == 3:
        v = struct.unpack_from("<I", d, i+4)[0]
        if 0x81b40000 <= v < 0x81c00000:
            c3 += 1
print("Total RW type-3 in LOOS+0: %d" % c3)

# Count type=2 in LOOS+0
c2 = 0
for i in range(loos_off, min(loos_off + loos_sz, len(d) - 11)):
    if struct.unpack_from("<I", d, i)[0] == 2:
        c2 += 1
print("Total type-2 in LOOS+0: %d" % c2)
