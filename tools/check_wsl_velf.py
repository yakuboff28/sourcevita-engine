#!/usr/bin/env python3
import struct
with open("build/launcher_main/hl2_launcher.velf", "rb") as f:
    data = f.read()
print("File size:", len(data), "bytes")
e_phoff = struct.unpack_from("<I", data, 0x1c)[0]
e_phentsize = struct.unpack_from("<H", data, 0x2a)[0]
e_phnum = struct.unpack_from("<H", data, 0x2c)[0]
e_shoff = struct.unpack_from("<I", data, 0x20)[0]
e_type = struct.unpack_from("<H", data, 0x10)[0]
print("e_type=0x%04x phoff=0x%x phentsize=%d phnum=%d" % (e_type, e_phoff, e_phentsize, e_phnum))
print("e_shoff=0x%x" % e_shoff)
for i in range(e_phnum):
    off = e_phoff + i * e_phentsize
    p_type = struct.unpack_from("<I", data, off)[0]
    p_offset = struct.unpack_from("<I", data, off + 0x04)[0]
    p_vaddr = struct.unpack_from("<I", data, off + 0x08)[0]
    p_filesz = struct.unpack_from("<I", data, off + 0x10)[0]
    p_memsz = struct.unpack_from("<I", data, off + 0x14)[0]
    p_flags = struct.unpack_from("<I", data, off + 0x18)[0]
    type_names = {1: "LOAD", 0x60000000: "LOOS+0"}
    tname = type_names.get(p_type, "0x%x" % p_type)
    print("  [%d] %s off=0x%x vaddr=0x%x filesz=0x%x memsz=0x%x flags=0x%x" % (i, tname, p_offset, p_vaddr, p_filesz, p_memsz, p_flags))
    if p_type == 1 and (p_flags & 6):
        bss = p_memsz - p_filesz
        print("      BSS=0x%x (%d bytes)" % (bss, bss))
