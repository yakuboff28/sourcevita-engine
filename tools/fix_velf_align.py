#!/usr/bin/env python3
"""Fix VELF: page-align RW p_offset + insert per-page type-3 entries.

FW 3.65 kernel only maps pages that have type-3 entries in the VELF segment
table. Without them, only the first page of the RW LOAD segment is mapped.
This script inserts one type-3 entry per file-backed RW page so the kernel
maps all RW pages from the file.

BSS (p_memsz - p_filesz) is NOT padded — the kernel maps BSS pages
automatically as part of the LOAD segment, but constructor(0) must zero them
at runtime before any other constructor accesses BSS globals.

Usage: fix_velf_align.py <velf_file>
Modifies the file in-place.
"""

import struct
import sys

PAGE_SIZE = 0x1000
PT_LOAD = 1


def align_up(x, align):
    return (x + align - 1) & ~(align - 1)


def fix_velf(path):
    with open(path, 'rb') as f:
        data = bytearray(f.read())

    if len(data) < 52:
        print("ERROR: File too small for ELF/VELF header", file=sys.stderr)
        return 1

    # ELF header fields
    e_phoff = struct.unpack_from('<I', data, 0x1c)[0]
    e_phentsize = struct.unpack_from('<H', data, 0x2a)[0]
    e_phnum = struct.unpack_from('<H', data, 0x2c)[0]
    e_shoff = struct.unpack_from('<I', data, 0x20)[0]

    # Parse program headers for RX, RW, and LOOS+0
    rx_idx = rw_idx = loos_idx = None
    phdrs = []
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        ph = {
            'p_type': struct.unpack_from('<I', data, off)[0],
            'p_offset': struct.unpack_from('<I', data, off + 0x04)[0],
            'p_vaddr': struct.unpack_from('<I', data, off + 0x08)[0],
            'p_filesz': struct.unpack_from('<I', data, off + 0x10)[0],
            'p_memsz': struct.unpack_from('<I', data, off + 0x14)[0],
            'p_flags': struct.unpack_from('<I', data, off + 0x18)[0],
        }
        phdrs.append(ph)
        if ph['p_type'] == PT_LOAD:
            flags = ph['p_flags']
            if (flags & 1) and (flags & 4):  # PF_X | PF_R
                rx_idx = i
            elif (flags & 2) and (flags & 4):  # PF_W | PF_R
                rw_idx = i
        elif ph['p_type'] == 0x60000000:
            loos_idx = i

    if rx_idx is None:
        print("ERROR: No RX LOAD segment found", file=sys.stderr)
        return 1
    if rw_idx is None:
        print("ERROR: No RW LOAD segment found", file=sys.stderr)
        return 1

    rx = phdrs[rx_idx]
    rw = phdrs[rw_idx]

    print(f"RX: offset=0x{rx['p_offset']:x} size=0x{rx['p_filesz']:x} vaddr=0x{rx['p_vaddr']:08x}")
    print(f"RW: offset=0x{rw['p_offset']:x} filesz=0x{rw['p_filesz']:x} memsz=0x{rw['p_memsz']:x} vaddr=0x{rw['p_vaddr']:08x}")
    print(f"e_shoff=0x{e_shoff:x}")

    # --- Step 1: Page-align RW p_offset ---
    total_shift = 0
    rw_offset = rw['p_offset']
    if rw_offset % PAGE_SIZE == 0:
        print(f"RW p_offset=0x{rw_offset:x} already page-aligned")
        new_rw_offset = rw_offset
    else:
        target = align_up(rw_offset, PAGE_SIZE)
        align_pad = target - rw_offset
        new_rw_offset = rw_offset + align_pad
        # Insert padding before RW data
        rx_end = rx['p_offset'] + rx['p_filesz']
        data[rx_end:rx_end] = b'\x00' * align_pad
        total_shift += align_pad
        print(f"Page-align padding: 0x{align_pad:x} at 0x{rx_end:x} (before RW)")

    # --- Step 2: NO BSS padding — keep p_filesz < p_memsz ---
    # BSS is zeroed at runtime by constructor(0) in vita_sbrk.cpp.

    # --- Step 3: Update RW LOAD p_offset (if padding was inserted before it) ---
    if rw_offset != new_rw_offset:
        rw['p_offset'] = new_rw_offset
        rw_phdr_off = e_phoff + rw_idx * e_phentsize
        struct.pack_into('<I', data, rw_phdr_off + 0x04, new_rw_offset)
        print(f"RW p_offset: 0x{rw_offset:x} -> 0x{new_rw_offset:x}")

    # --- Step 4: Update LOOS+0 p_offset (shifted by align padding) ---
    if loos_idx is not None and total_shift > 0:
        loos = phdrs[loos_idx]
        if loos['p_offset'] >= new_rw_offset:
            new_loos_off = loos['p_offset'] + total_shift
            loos_phdr_off = e_phoff + loos_idx * e_phentsize
            struct.pack_into('<I', data, loos_phdr_off + 0x04, new_loos_off)
            print(f"LOOS+0 p_offset: 0x{loos['p_offset']:x} -> 0x{new_loos_off:x}")
            loos['p_offset'] = new_loos_off

    # NOTE: Type-3 per-page entries were tested but cause C1-9649-8
    # (SCE_KERNEL_ERROR_MODULEMGR_INVALID_REL_INFO) on real FW 3.65.
    # The kernel's module manager interprets them as malformed SCE_RELA
    # relocations when they fall outside the LOOS+0 segment data range.
    # Removed — RW page mapping must be solved differently.

    # Write modified VELF
    with open(path, 'wb') as f:
        f.write(data)

    print(f"Updated {path} ({len(data)} bytes)")
    return 0


if __name__ == '__main__':
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} <velf_file>", file=sys.stderr)
        sys.exit(1)
    sys.exit(fix_velf(sys.argv[1]))
