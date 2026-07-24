#!/bin/bash
cd ~/srceng-vita
FUNC_LINE=$(readelf -s build/launcher_main/hl2_launcher 2>/dev/null | grep force_zero_bss)
FUNC_ADDR=$(echo "$FUNC_LINE" | awk '{print $2}')
ALIGNED_ADDR=$(printf "%x" $((0x$FUNC_ADDR & 0xFFFFFFFE)))
echo "Function at: 0x$ALIGNED_ADDR"
# Disassemble and show literal pool at end
/usr/local/vitasdk/bin/arm-vita-eabi-objdump -d -M force-thumb --start-address=0x$ALIGNED_ADDR --stop-address=0x$(printf "%x" $(($(printf "%d" 0x$ALIGNED_ADDR) + 96))) build/launcher_main/hl2_launcher 2>/dev/null
echo "=== __bss_start value ==="
readelf -s build/launcher_main/hl2_launcher 2>/dev/null | grep "__bss_start$" | head -1
echo "=== _end value ==="
readelf -s build/launcher_main/hl2_launcher 2>/dev/null | grep " _end$" | head -1
