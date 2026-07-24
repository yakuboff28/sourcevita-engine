#!/bin/bash
cd ~/srceng-vita
echo "=== PC=0x8105cd84 (crash) ==="
/usr/local/vitasdk/bin/arm-vita-eabi-addr2line -p -C -f -e build/launcher_main/hl2_launcher 0x8105cd84 2>&1
echo "=== LR=0x8106dee9 (caller) ==="
/usr/local/vitasdk/bin/arm-vita-eabi-addr2line -p -C -f -e build/launcher_main/hl2_launcher 0x8106dee9 2>&1
echo "=== Full call chain ==="
/usr/local/vitasdk/bin/arm-vita-eabi-addr2line -p -C -f -e build/launcher_main/hl2_launcher 0x8105cd84 0x8106dee9 0x81059a09 0x81716e7f 0x8105a8c5 0x81055529 0x8105aa85 2>&1
echo "=== DFAR=0x816d5993 ==="
/usr/local/vitasdk/bin/arm-vita-eabi-addr2line -p -C -f -e build/launcher_main/hl2_launcher 0x816d5993 2>&1
echo "=== Disasm PC ==="
/usr/local/vitasdk/bin/arm-vita-eabi-objdump -d -M force-thumb --start-address=0x8105cd60 --stop-address=0x8105cda0 build/launcher_main/hl2_launcher 2>/dev/null
echo "=== Disasm LR caller ==="
/usr/local/vitasdk/bin/arm-vita-eabi-objdump -d -M force-thumb --start-address=0x8106dee0 --stop-address=0x8106df10 build/launcher_main/hl2_launcher 2>/dev/null
