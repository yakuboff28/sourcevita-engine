#!/usr/bin/env python3
"""Fix VELF RW LOAD segment p_offset alignment AND BSS zero-padding.

vita-elf-create inserts metadata (module info + SCE_RELA) that shifts the RW
LOAD segment's p_offset, breaking page alignment. FW 3.65 kernel requires
page-aligned p_offset for LOAD segments.

Additionally, FW 3.65 kernel does NOT zero-fill BSS from VELF segment table
entries. Setting fileoff=0 for BSS causes the kernel to read from file offset 0,
filling BSS with ELF header bytes (garbage pointers). The fix: expand p_filesz
to p_memsz and pad the file with zeros, so ALL segment table entries (including
BSS) point to valid file data.

Usage: fix_velf_align.py <velf_file>
Modifies the file in-place.
"""

import struct
import sys

PAGE_SIZE = 0x1000
PT_LOAD = 1


def align_up(x, align):
    return (x + align - 1) & ~(align - 1)


def read_phdr32(data, offset):
    return {
        'p_type': struct.unpack_from('<I', data, offset)[0],
        'p_offset': struct.unpack_from('<I', data, offset + 0x04)[0],
        'p_vaddr': struct.unpack_from('<I', data, offset + 0x08)[0],
        'p_paddr': struct.unpack_from('<I', data, offset + 0x0c)[0],
        'p_filesz': struct.unpack_from('<I', data, offset + 0x10)[0],
        'p_memsz': struct.unpack_from('<I', data, offset + 0x14)[0],
        'p_flags': struct.unpack_from('<I', data, offset + 0x18)[0],
        'p_align': struct.unpack_from('<I', data, offset + 0x1c)[0],
    }


def write_phdr32(data, offset, ph):
    struct.pack_into('<I', data, offset, ph['p_type'])
    struct.pack_into('<I', data, offset + 0x04, ph['p_offset'])
    struct.pack_into('<I', data, offset + 0x08, ph['p_vaddr'])
    struct.pack_into('<I', data, offset + 0x0c, ph['p_paddr'])
    struct.pack_into('<I', data, offset + 0x10, ph['p_filesz'])
    struct.pack_into('<I', data, offset + 0x14, ph['p_memsz'])
    struct.pack_into('<I', data, offset + 0x18, ph['p_flags'])
    struct.pack_into('<I', data, offset + 0x1c, ph['p_align'])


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
    e_shentsize = struct.unpack_from('<H', data, 0x2e)[0]
    e_shnum = struct.unpack_from('<H', data, 0x30)[0]

    # Parse program headers
    phdrs = []
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        phdrs.append(read_phdr32(data, off))

    # Find RX LOAD (PF_R | PF_X), RW LOAD (PF_R | PF_W), and LOOS+0 (SCE_RELA)
    PF_R = 4
    PF_W = 2
    PF_X = 1

    rx_idx = rw_idx = loos_idx = None
    for i, ph in enumerate(phdrs):
        if ph['p_type'] == PT_LOAD:
            flags = ph['p_flags']
            if (flags & PF_X) and (flags & PF_R):
                rx_idx = i
            elif (flags & PF_W) and (flags & PF_R):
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

    # --- Step 1: Page-align RW p_offset ---
    rx_end = rx['p_offset'] + rx['p_filesz']
    rw_offset = rw['p_offset']

    if rw_offset % PAGE_SIZE == 0:
        align_padding = 0
        new_rw_offset = rw_offset
        print(f"RW p_offset=0x{rw_offset:x} already page-aligned")
    else:
        target = align_up(rw_offset, PAGE_SIZE)
        align_padding = target - rw_offset
        new_rw_offset = rw_offset + align_padding

        insert_pos = rx_end
        print(f"RX: offset=0x{rx['p_offset']:x} size=0x{rx['p_filesz']:x} end=0x{rx_end:x}")
        print(f"RW: offset=0x{rw_offset:x} size=0x{rw['p_filesz']:x} target=0x{target:x}")
        print(f"Page-align padding: 0x{align_padding:x} ({align_padding} bytes)")

        # Insert padding bytes at rx_end
        data[insert_pos:insert_pos] = b'\x00' * align_padding

    # --- Step 2: Expand p_filesz to p_memsz (BSS zero-padding) ---
    bss_pad = rw['p_memsz'] - rw['p_filesz']
    if bss_pad > 0:
        # Position of BSS zero-padding = end of RW file data after alignment shift
        bss_insert_pos = new_rw_offset + rw['p_filesz']
        print(f"BSS padding: 0x{bss_pad:x} ({bss_pad} bytes)")
        print(f"Inserting BSS zeros at file offset 0x{bss_insert_pos:x}")

        data[bss_insert_pos:bss_insert_pos] = b'\x00' * bss_pad

        # Update RW p_filesz = p_memsz
        rw_phdr_off = e_phoff + rw_idx * e_phentsize
        struct.pack_into('<I', data, rw_phdr_off + 0x10, rw['p_memsz'])
        rw['p_filesz'] = rw['p_memsz']
        print(f"RW p_filesz: 0x{rw['p_filesz']:x} -> 0x{rw['p_memsz']:x}")
    else:
        print("No BSS padding needed (p_filesz == p_memsz)")

    total_shift = align_padding + bss_pad

    # --- Step 3: Update RW LOAD p_offset ---
    if align_padding > 0:
        rw['p_offset'] = new_rw_offset
        write_phdr32(data, e_phoff + rw_idx * e_phentsize, rw)
        print(f"RW p_offset: 0x{rw_offset:x} -> 0x{new_rw_offset:x}")

    # --- Step 4: Update LOOS+0 segment p_offset ---
    if loos_idx is not None and total_shift > 0:
        loos = phdrs[loos_idx]
        if loos['p_offset'] >= rw_offset:
            old_loos_off = loos['p_offset']
            loos['p_offset'] += total_shift
            write_phdr32(data, e_phoff + loos_idx * e_phentsize, loos)
            print(f"LOOS+0 p_offset: 0x{old_loos_off:x} -> 0x{loos['p_offset']:x}")

    # --- Step 5: Update section header table offset ---
    if e_shoff >= rw_offset and total_shift > 0:
        e_shoff += total_shift
        struct.pack_into('<I', data, 0x20, e_shoff)

    # --- Step 6: Patch VELF segment table entries (in VELF appendix) ---
    # FW 3.65 kernel uses the VELF segment table (NOT program headers) to map
    # RW pages. With p_filesz = p_memsz, ALL entries (data + BSS) get correct
    # fileoff = new_rw_offset + (vaddr - rw_vaddr). NO entries with fileoff=0.
    # The kernel reads zero bytes from the file for what was BSS.
    rw_vaddr = rw['p_vaddr']
    rw_memsz = rw['p_memsz']
    init_end_vaddr = rw_vaddr + rw['p_filesz']

    first_entry = data.find(struct.pack('<II', 3, rw['p_vaddr']), 0)
    if first_entry < 0:
        print("ERROR: segment table entry not found", file=sys.stderr)
        return 1

    scan_start = first_entry
    scan_end = e_shoff + e_shnum * e_shentsize
    if scan_end > len(data):
        scan_end = len(data)

    patched = 0
    for i in range(scan_start, scan_end - 15):
        t = struct.unpack_from('<I', data, i)[0]
        if t != 3:
            continue
        v = struct.unpack_from('<I', data, i + 4)[0]
        if not (rw_vaddr <= v < rw_vaddr + rw_memsz):
            continue

        old_f = struct.unpack_from('<I', data, i + 8)[0]
        old_s = struct.unpack_from('<I', data, i + 12)[0]
        correct_fileoff = new_rw_offset + (v - rw_vaddr)
        struct.pack_into('<I', data, i + 8, correct_fileoff)

        bss_tag = " BSS" if v >= init_end_vaddr else ""
        print(f"  Patched type=3 entry{bss_tag} at 0x{i:x}: vaddr=0x{v:x} fileoff=0x{old_f:x} -> 0x{correct_fileoff:x} size=0x{old_s:x}")
        patched += 1

    print(f"  Patched {patched} total segment table entries for RW range")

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
