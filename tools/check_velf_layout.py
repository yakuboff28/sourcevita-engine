import struct, os

fname = "build/launcher_main/hl2_launcher.velf"

with open(fname, "rb") as f:
    size = os.path.getsize(fname)
    print(f"VELF size: {size}")
    
    # Read ELF header (52 bytes)
    f.seek(0)
    ehdr = f.read(52)
    e_phoff = struct.unpack_from("<I", ehdr, 28)[0]
    e_phnum = struct.unpack_from("<H", ehdr, 44)[0]
    e_phentsize = struct.unpack_from("<H", ehdr, 42)[0]
    print(f"Program headers: offset=0x{e_phoff:x}, num={e_phnum}, entsize={e_phentsize}")
    
    # Read program headers
    f.seek(e_phoff)
    for i in range(e_phnum):
        phdr = f.read(e_phentsize)
        p_type = struct.unpack_from("<I", phdr, 0)[0]
        p_offset = struct.unpack_from("<I", phdr, 4)[0]
        p_vaddr = struct.unpack_from("<I", phdr, 8)[0]
        p_paddr = struct.unpack_from("<I", phdr, 12)[0]
        p_filesz = struct.unpack_from("<I", phdr, 16)[0]
        p_memsz = struct.unpack_from("<I", phdr, 20)[0]
        p_flags = struct.unpack_from("<I", phdr, 24)[0]
        p_align = struct.unpack_from("<I", phdr, 28)[0]
        
        flg_str = ""
        if p_flags & 1: flg_str += "X"
        if p_flags & 2: flg_str += "W"
        if p_flags & 4: flg_str += "R"
        
        type_str = {1: "LOAD", 0x60000000: "LOOS+0"}.get(p_type, f"0x{p_type:x}")
        
        print(f"  [{i}] {type_str} off=0x{p_offset:x} vaddr=0x{p_vaddr:x} filesz=0x{p_filesz:x} memsz=0x{p_memsz:x} flg={flg_str}""")

    # Check what's at RW offset in file
    rw_off = 0xa94370  # original RW offset from fix output
    f.seek(rw_off)
    rw_data = f.read(16)
    print(f"\nData at original RW offset 0x{rw_off:x}: {rw_data.hex()}")

    # Check what's at new RW offset
    rw_off_new = 0xa95000
    f.seek(rw_off_new)
    rw_data_new = f.read(16)
    print(f"Data at new RW offset 0x{rw_off_new:x}: {rw_data_new.hex()}")

    # Check LOOS+0 locations
    for off, label in [(0x1531720, "OLD"), (0x1fc6574, "NEW")]:
        f.seek(off)
        d = f.read(24)
        print(f"\nData at LOOS+0 {label} 0x{off:x}: {d.hex()}")
        t, off2, add = struct.unpack("<III", d[:12])
        print(f"  Entry: type=0x{t:08x} off=0x{off2:x} add=0x{add:x}")
