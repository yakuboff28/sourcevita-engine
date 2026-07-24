#!/bin/bash
cd ~/srceng-vita
FUNC_LINE=$(readelf -s build/launcher_main/hl2_launcher 2>/dev/null | grep "InitEv$" | head -1)
FUNC_ADDR=$(echo "$FUNC_LINE" | awk '{print $2}')
ALIGNED_ADDR=$(printf "%x" $((0x$FUNC_ADDR & 0xFFFFFFFE)))
echo "Function at: 0x$ALIGNED_ADDR"
/usr/local/vitasdk/bin/arm-vita-eabi-objdump -d -M force-thumb --start-address=0x$ALIGNED_ADDR --stop-address=0x$(printf "%x" $(($(printf "%d" 0x$ALIGNED_ADDR) + 180))) build/launcher_main/hl2_launcher 2>/dev/null | head -80
