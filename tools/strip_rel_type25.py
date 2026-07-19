"""Strip unsupported reloc types from stripped ELF before vita-elf-create.

R_ARM_BASE_PREL (25) and R_ARM_GOT_BREL (26) crash vita-elf-create.
Their target values are already correct for a static binary, so removal is safe.

NOTE: R_ARM_ABS32 (2) addends MUST remain ABSOLUTE (not converted to relative).
The FW 3.65 kernel determines the target LOAD segment by checking which segment's
vaddr range contains the addend (absolute address). It then computes:
  target = actual_seg_base + (addend - seg_vaddr)
With relative addends (addend - seg_base), the segment detection fails, producing
wrong addresses. See tools/fix_velf_align.py for the complementary segment-table fix.
"""

import struct, sys

SHT_REL = 9
REL_ENTRY_SIZE = 8

# Types that must be removed before vita-elf-create
UNSUPPORTED_TYPES = frozenset([25, 26])  # R_ARM_BASE_PREL, R_ARM_GOT_BREL

type_names = {
    0: "R_ARM_NONE", 2: "R_ARM_ABS32", 3: "R_ARM_REL32",
    10: "R_ARM_THM_CALL", 23: "R_ARM_RELATIVE",
    25: "R_ARM_BASE_PREL", 26: "R_ARM_GOT_BREL",
    30: "R_ARM_THM_JUMP24", 38: "R_ARM_TARGET1",
    41: "R_ARM_TARGET2", 42: "R_ARM_PREL31",
    47: "R_ARM_THM_MOVW_ABS_NC", 48: "R_ARM_THM_MOVT_ABS",
}


def strip_unsupported(path):
    with open(path, 'r+b') as f:
        data = bytearray(f.read())

        if len(data) < 52:
            print("ERROR: File too small for ELF header", file=sys.stderr)
            return 1

        e_shoff = struct.unpack_from('<I', data, 0x20)[0]
        e_shentsize = struct.unpack_from('<H', data, 0x2e)[0]
        e_shnum = struct.unpack_from('<H', data, 0x30)[0]
        e_shstrndx = struct.unpack_from('<H', data, 0x32)[0]

        if e_shoff == 0 or e_shnum == 0:
            print("ERROR: No section headers found", file=sys.stderr)
            return 1

        shdr = e_shoff + e_shstrndx * e_shentsize
        shstrtab_off = struct.unpack_from('<I', data, shdr + 0x10)[0]
        shstrtab_size = struct.unpack_from('<I', data, shdr + 0x14)[0]
        shstrtab = data[shstrtab_off:shstrtab_off + shstrtab_size]

        total_removed = 0

        for i in range(e_shnum):
            sh_off = e_shoff + i * e_shentsize
            sh_name_idx = struct.unpack_from('<I', data, sh_off)[0]
            sh_type = struct.unpack_from('<I', data, sh_off + 4)[0]
            sh_offset = struct.unpack_from('<I', data, sh_off + 0x10)[0]
            sh_size = struct.unpack_from('<I', data, sh_off + 0x14)[0]

            end = shstrtab.index(b'\x00', sh_name_idx)
            sec_name = shstrtab[sh_name_idx:end].decode('ascii', errors='replace')

            if sh_type != SHT_REL:
                continue

            old_entries = data[sh_offset:sh_offset + sh_size]
            new_data = bytearray()
            removed_count = 0

            for j in range(0, len(old_entries), REL_ENTRY_SIZE):
                r_offset, r_info = struct.unpack_from('<II', old_entries, j)
                r_type = r_info & 0xff

                if r_type in UNSUPPORTED_TYPES:
                    removed_count += 1
                    continue

                new_data.extend(old_entries[j:j + REL_ENTRY_SIZE])

            if removed_count > 0:
                new_size = len(new_data)
                if new_size > 0:
                    data[sh_offset:sh_offset + new_size] = new_data
                for k in range(sh_offset + new_size, sh_offset + sh_size):
                    data[k] = 0
                struct.pack_into('<I', data, sh_off + 0x14, new_size)

                total_removed += removed_count
                print(f"  {sec_name}: stripped={removed_count}, {sh_size} -> {new_size} bytes")

        f.seek(0)
        f.write(data)
        f.truncate()

    print(f"\nTotal: {total_removed} unsupported relocations stripped")
    print(f"Updated {path} ({len(data)} bytes)")
    return 0


if __name__ == '__main__':
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} <elf_file>", file=sys.stderr)
        sys.exit(1)
    sys.exit(strip_unsupported(sys.argv[1]))
