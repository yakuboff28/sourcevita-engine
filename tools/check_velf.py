import struct
import sys

with open(sys.argv[1], "rb") as f:
    d = f.read()
es = struct.unpack_from("<I", d, 0x20)[0]
en = struct.unpack_from("<H", d, 0x30)[0]
sz = struct.unpack_from("<H", d, 0x2e)[0]
print("e_shoff=0x%x e_shnum=%d e_shentsize=%d" % (es, en, sz))
print("File size: %d" % len(d))
rw = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x81b40000
fe = d.find(struct.pack("<II", 3, rw))
print("First type-3 RW entry at 0x%x" % fe)
print("Within kernel scan [0x%x, 0x%x): %s" % (fe, es, fe < es))
c = 0
for i in range(fe, min(fe+5000, len(d)), 16):
    if struct.unpack_from("<I", d, i)[0] == 3:
        c += 1
    else:
        break
print("Consecutive entries: %d (expected 188)" % c)
print("Entries end at 0x%x, e_shoff=0x%x" % (fe+c*16, es))
print("Entries fully before e_shoff: %s" % (fe+c*16 <= es))
