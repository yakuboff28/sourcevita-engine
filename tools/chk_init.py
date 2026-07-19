import struct, subprocess
r = subprocess.run(["/usr/local/vitasdk/bin/arm-vita-eabi-readelf", "-S",
  "/root/srceng-vita/build/launcher_main/hl2_launcher"], capture_output=True, text=True)
ta = to = 0
for l in r.stdout.split("\n"):
    if ".text" in l and "PROGBITS" in l:
        ps = l.split()
        for j,p in enumerate(ps):
            if "PROGBITS" == p and j >= 2:
                ta = int(ps[j-2], 16)
                to = int(ps[j-1], 16)
                break
print("text vaddr=0x%08x file_off=0x%x" % (ta, to))
with open("/root/srceng-vita/build/launcher_main/hl2_launcher", "rb") as f:
    for a in [0x810016f0, 0x810016f4, 0x810016f8]:
        fo = to + (a - ta)
        f.seek(fo)
        val = struct.unpack("<I", f.read(4))[0]
        print("  0x%08x fo=0x%x val=0x%08x" % (a, fo, val))
