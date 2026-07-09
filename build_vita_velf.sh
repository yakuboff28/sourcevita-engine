#!/bin/bash
SDK=/usr/local/vitasdk
export PATH=$SDK/bin:$SDK/arm-vita-eabi/bin:$PATH
cd /mnt/g/CAP/srceng-vita/source-vita-main
echo "=== Copy without rel sections, keep symbols ==="
arm-vita-eabi-objcopy -R ".rel.text" -R ".rel.rodata" -R ".rel.ARM.extab" -R ".rel.ARM.exidx" -R ".rel.init_array" -R ".rel.fini_array" -R ".rel.data.rel.ro" -R ".rel.data" build/launcher_main/stripped.elf build/launcher_main/stripped_norel.elf 2>&1
echo "=== objcopy exit: $? ==="
ls -la build/launcher_main/stripped_norel.elf 2>&1
echo "=== Creating VELF ==="
vita-elf-create -s build/launcher_main/stripped_norel.elf build/launcher_main/velf 2>&1
echo "=== VELF exit: $? ==="
ls -la build/launcher_main/velf 2>&1
echo "=== Creating eboot.bin ==="
vita-make-fself -s build/launcher_main/velf build/launcher_main/eboot.bin 2>&1
echo "=== FELF exit: $? ==="
ls -la build/launcher_main/eboot.bin 2>&1
echo "=== Copy to deploy ==="
cp build/launcher_main/eboot.bin /mnt/c/Users/roman/AppData/Roaming/Vita3K/Vita3K/ux0/app/HL2VITA01/eboot.bin 2>&1
cp build/launcher_main/velf /mnt/c/Users/roman/AppData/Roaming/Vita3K/Vita3K/ux0/app/HL2VITA01/hl2_launcher.velf 2>&1
echo "Done"
