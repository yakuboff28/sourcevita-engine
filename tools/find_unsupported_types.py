"""Iteratively strip unsupported relocation types from ELF until vita-elf-create succeeds.

Scans vita-elf-create output for "Invalid relocation type N!" errors and strips
those types, one iteration per type, until success.
"""

import struct, sys, os, subprocess, re

SHT_REL = 9
REL_ENTRY_SIZE = 8

type_names = {
    0: "R_ARM_NONE",
    2: "R_ARM_ABS32",
    3: "R_ARM_REL32",
    10: "R_ARM_THM_CALL",
    25: "R_ARM_BASE_PREL",
    26: "R_ARM_GOT_BREL",
    30: "R_ARM_THM_JUMP24",
    38: "R_ARM_TARGET1",
    41: "R_ARM_TARGET2",
    42: "R_ARM_PREL31",
    47: "R_ARM_THM_MOVW_ABS_NC",
    48: "R_ARM_THM_MOVT_ABS",
}

def get_rel_types(path):
    """Return dict of type->count for all REL entries in the ELF."""
    with open(path, 'rb') as f:
        data = f.read()
    types = {}
    e_shoff = struct.unpack_from('<I', data, 0x20)[0]
    e_shentsize = struct.unpack_from('<H', data, 0x2e)[0]
    e_shnum = struct.unpack_from('<H', data, 0x30)[0]
    for i in range(e_shnum):
        sh_off = e_shoff + i * e_shentsize
        sh_type = struct.unpack_from('<I', data, sh_off + 4)[0]
        sh_offset = struct.unpack_from('<I', data, sh_off + 0x10)[0]
        sh_size = struct.unpack_from('<I', data, sh_off + 0x14)[0]
        if sh_type != SHT_REL:
            continue
        for j in range(0, sh_size, REL_ENTRY_SIZE):
            r_info = struct.unpack_from('<I', data, sh_offset + j + 4)[0]
            r_type = r_info & 0xff
            types[r_type] = types.get(r_type, 0) + 1
    return types

def strip_rel_types(path, types_to_strip):
    """Remove entries of the given types from all REL sections in-place."""
    with open(path, 'r+b') as f:
        data = bytearray(f.read())
        e_shoff = struct.unpack_from('<I', data, 0x20)[0]
        e_shentsize = struct.unpack_from('<H', data, 0x2e)[0]
        e_shnum = struct.unpack_from('<H', data, 0x30)[0]
        total_removed = 0
        for i in range(e_shnum):
            sh_off = e_shoff + i * e_shentsize
            sh_type = struct.unpack_from('<I', data, sh_off + 4)[0]
            sh_offset = struct.unpack_from('<I', data, sh_off + 0x10)[0]
            sh_size = struct.unpack_from('<I', data, sh_off + 0x14)[0]
            if sh_type != SHT_REL:
                continue
            old_data = data[sh_offset:sh_offset + sh_size]
            new_data = bytearray()
            removed = 0
            for j in range(0, len(old_data), REL_ENTRY_SIZE):
                r_info = struct.unpack_from('<I', old_data, j + 4)[0]
                r_type = r_info & 0xff
                if r_type in types_to_strip:
                    removed += 1
                else:
                    new_data.extend(old_data[j:j + REL_ENTRY_SIZE])
            if removed > 0:
                total_removed += removed
                new_size = len(new_data)
                data[sh_offset:sh_offset + new_size] = new_data
                for k in range(sh_offset + new_size, sh_offset + sh_size):
                    data[k] = 0
                struct.pack_into('<I', data, sh_off + 0x14, new_size)
                types_list = ",".join(str(t) for t in types_to_strip)
                print(f"  removed {removed} entries (types {types_list}) from section {i}")
        if total_removed > 0:
            f.seek(0)
            f.write(data)
            f.truncate()
    return total_removed


if __name__ == '__main__':
    elf_path = sys.argv[1]
    elf_create = os.environ.get('ELFCREATE', '/usr/local/vitasdk/bin/vita-elf-create')
    velf_path = elf_path + '.velf'

    stripped_types = set()

    while True:
        # Try vita-elf-create
        result = subprocess.run([elf_create, elf_path, velf_path],
                               capture_output=True, text=True)
        if result.returncode == 0:
            print("SUCCESS: vita-elf-create completed")
            break

        # Parse error for type number
        m = re.search(r'Invalid relocation type (\d+)', result.stderr)
        if not m:
            print(f"UNKNOWN ERROR: {result.stderr}")
            sys.exit(1)

        bad_type = int(m.group(1))
        name = type_names.get(bad_type, f"UNKNOWN_TYPE_{bad_type}")
        if bad_type in stripped_types:
            print(f"ERROR: type {bad_type} ({name}) still failing after strip!")
            sys.exit(1)

        print(f"Stripping type {bad_type} ({name})...")
        stripped_types.add(bad_type)
        count = strip_rel_types(elf_path, stripped_types)
        print(f"  total removed so far: {count} entries")

    # Print final results
    print(f"\nFinal: stripped types {sorted(stripped_types)}")
    remaining = get_rel_types(elf_path)
    if remaining:
        print(f"Remaining relocation types:")
        for t, c in sorted(remaining.items(), key=lambda x: -x[1]):
            name = type_names.get(t, f"UNKNOWN_TYPE_{t}")
            print(f"  type {t:3d} ({name}): {c}")
    else:
        print("No remaining relocation entries")
