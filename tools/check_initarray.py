import struct, subprocess

result = subprocess.run(
    ["/usr/local/vitasdk/bin/arm-vita-eabi-readelf", "-S",
     "/root/srceng-vita/build/launcher_main/hl2_launcher"],
    capture_output=True, text=True)

text_addr = 0
text_off = 0
for line in result.stdout.split("\n"):
    if ".text" in line and "PROGBITS" in line:
        parts = line.split()
        for j, p in enumerate(parts):
            if "PROGBITS" == p and j >= 2:
                text_addr = int(parts[j-2], 16)
                text_off = int(parts[j-1], 16)
                break

print(f"text vaddr=0x{text_addr:08x} fileoff=0x{text_off:x}")

with open("/root/srceng-vita/build/launcher_main/hl2_launcher", "rb") as f:
    for addr in [0x810016f0, 0x810016f4, 0x810016f8]:
        file_off = text_off + (addr - text_addr)
        f.seek(file_off)
        val = struct.unpack("<I", f.read(4))[0]
        computed = val + ((addr + 2 + 4) & ~3)
        print(f"  literal@0x{addr:08x} file_off=0x{file_off:x} val=0x{val:08x} computed_addr=0x{computed:08x}")
