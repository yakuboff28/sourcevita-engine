#!/bin/bash
cd ~/srceng-vita
echo "=== __bss_start / _end symbols ==="
arm-vita-eabi-nm -n build/launcher_main/hl2_launcher.stripped 2>/dev/null | grep -E "__bss_start|_end$" | head -10
echo "=== RW LOAD segment ==="
arm-vita-eabi-objdump -p build/launcher_main/hl2_launcher.stripped 2>/dev/null | grep -A10 "LOAD" | head -30
echo "=== init_array ==="
arm-vita-eabi-objdump -h build/launcher_main/hl2_launcher.stripped 2>/dev/null | grep -E "init_array|bss|data"
