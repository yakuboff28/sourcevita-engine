#!/bin/bash
set -e
# Copy unprocessed VELF from Windows
cp /mnt/g/CAP/srceng-vita/sourcevita-engine-master/build/launcher_main/hl2_launcher.velf ~/srceng-vita/build/launcher_main/hl2_launcher.velf
# Copy updated fix_velf_align.py from Windows
cp /mnt/g/CAP/srceng-vita/sourcevita-engine-master/tools/fix_velf_align.py ~/srceng-vita/tools/fix_velf_align.py

cd ~/srceng-vita

# Verify it is unprocessed (p_filesz < p_memsz)
python3 -c "
import struct
with open('build/launcher_main/hl2_launcher.velf', 'rb') as f:
    d = f.read()
print('File size:', len(d), 'bytes')
e_phoff=struct.unpack_from('<I',d,0x1c)[0]
e_phentsize=struct.unpack_from('<H',d,0x2a)[0]
e_phnum=struct.unpack_from('<H',d,0x2c)[0]
for i in range(e_phnum):
    off=e_phoff+i*e_phentsize
    pt=struct.unpack_from('<I',d,off)[0]
    po=struct.unpack_from('<I',d,off+4)[0]
    pf=struct.unpack_from('<I',d,off+0x10)[0]
    pm=struct.unpack_from('<I',d,off+0x14)[0]
    pfl=struct.unpack_from('<I',d,off+0x18)[0]
    print(f'  [{i}] type=0x{pt:x} off=0x{po:x} filesz=0x{pf:x} memsz=0x{pm:x} flags=0x{pfl:x}')
    if pt==1 and (pfl&6):
        print(f'      BSS=0x{pm-pf:x}')
"

echo ""
echo "=== Running NEW fix_velf_align.py ==="
python3 tools/fix_velf_align.py build/launcher_main/hl2_launcher.velf

echo ""
echo "=== Creating eboot.bin ==="
VITASDK=/usr/local/vitasdk
$VITASDK/bin/vita-make-fself -c -na build/launcher_main/hl2_launcher.velf build/launcher_main/eboot.bin

echo ""
echo "=== Creating hl2.vpk ==="
$VITASDK/bin/vita-pack-vpk -s build/launcher_main/param.sfo -b build/launcher_main/eboot.bin build/launcher_main/hl2.vpk

echo ""
echo "=== Results ==="
ls -la build/launcher_main/eboot.bin build/launcher_main/hl2.vpk
sha256sum build/launcher_main/eboot.bin build/launcher_main/hl2.vpk

# Copy back to Windows
cp build/launcher_main/eboot.bin /mnt/g/CAP/srceng-vita/sourcevita-engine-master/build/launcher_main/eboot.bin
cp build/launcher_main/hl2.vpk /mnt/g/CAP/srceng-vita/sourcevita-engine-master/build/launcher_main/hl2.vpk

echo ""
echo "=== Copied to Windows ==="
ls -la /mnt/g/CAP/srceng-vita/sourcevita-engine-master/build/launcher_main/eboot.bin /mnt/g/CAP/srceng-vita/sourcevita-engine-master/build/launcher_main/hl2.vpk
