#!/bin/bash
cd ~/srceng-vita
FUNC_LINE=$(readelf -s build/launcher_main/hl2_launcher 2>/dev/null | grep force_zero_bss)
echo "line: $FUNC_LINE"
FUNC_ADDR=$(echo "$FUNC_LINE" | awk '{print $2}')
echo "addr: $FUNC_ADDR"
echo "=== disasm ==="
/usr/local/vitasdk/bin/arm-vita-eabi-objdump -d -M force-thumb --start-address=0x$FUNC_ADDR --stop-address=0x$(printf "%x" $(($(printf "%d" 0x$FUNC_ADDR) + 80))) build/launcher_main/hl2_launcher 2>/dev/null
