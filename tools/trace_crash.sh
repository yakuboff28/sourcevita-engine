#!/bin/bash
cd ~/srceng-vita
echo "=== PC=0x8167afca (crash site) ==="
/usr/local/vitasdk/bin/arm-vita-eabi-addr2line -p -C -f -e build/launcher_main/hl2_launcher 0x8167afca 2>&1
echo "=== LR=0x816791dd (caller) ==="
/usr/local/vitasdk/bin/arm-vita-eabi-addr2line -p -C -f -e build/launcher_main/hl2_launcher 0x816791dd 2>&1
echo "=== stack call chain ==="
/usr/local/vitasdk/bin/arm-vita-eabi-addr2line -p -C -f -e build/launcher_main/hl2_launcher 0x8167afca 0x816791dd 0x8167b0c1 0x8167b09f 0x8167b0b1 0x81001c49 0x81000cff 0x819cd038 2>&1
echo "=== R4=0x81b2a26c ==="
/usr/local/vitasdk/bin/arm-vita-eabi-addr2line -p -C -f -e build/launcher_main/hl2_launcher 0x81b2a26c 2>&1
echo "=== R1=0x817124ad (fault address) ==="
/usr/local/vitasdk/bin/arm-vita-eabi-addr2line -p -C -f -e build/launcher_main/hl2_launcher 0x817124ad 2>&1
echo "=== DFAR=0x817124ad as symbol ==="
readelf -s build/launcher_main/hl2_launcher 2>/dev/null | grep -i "7124" | head -5
echo "=== Disasm around PC ==="
/usr/local/vitasdk/bin/arm-vita-eabi-objdump -d -M force-thumb --start-address=0x8167af80 --stop-address=0x8167b010 build/launcher_main/hl2_launcher 2>/dev/null
