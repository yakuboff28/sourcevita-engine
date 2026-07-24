#!/bin/bash
cd ~/srceng-vita
OBJDUMP=$(which arm-vita-eabi-objdump 2>/dev/null || which objdump 2>/dev/null || echo "/usr/local/vitasdk/bin/arm-vita-eabi-objdump")
echo "Using objdump: $OBJDUMP"
echo "=== force_zero_bss symbol in ELF ==="
readelf -s build/launcher_main/hl2_launcher 2>&1 | grep -i "force_zero_bss"
echo "=== Disassembly ==="
FUNC_ADDR=$(readelf -s build/launcher_main/hl2_launcher 2>&1 | grep force_zero_bss | awk "{print \$2}")
if [ -n "$FUNC_ADDR" ]; then
    echo "Function at: 0x$FUNC_ADDR"
    $OBJDUMP -d --start-address=0x$FUNC_ADDR --stop-address=0x$(printf "%x" $(($(printf "%d" 0x$FUNC_ADDR) + 64))) build/launcher_main/hl2_launcher 2>&1
fi
