#!/bin/bash
cd ~/srceng-vita
echo "=== All BSS-related symbols ==="
arm-vita-eabi-nm build/launcher_main/hl2_launcher 2>/dev/null | grep -iE "bss" | head -20
echo "=== End symbols ==="
arm-vita-eabi-nm build/launcher_main/hl2_launcher 2>/dev/null | grep -iE "_end|end_" | head -20
echo "=== Section headers ==="
arm-vita-eabi-objdump -h build/launcher_main/hl2_launcher 2>/dev/null | grep -E "bss|text|data|rodata|got" | head -20
echo "=== RW LOAD ==="
arm-vita-eabi-objdump -p build/launcher_main/hl2_launcher 2>/dev/null | grep -A20 "LOAD" | head -40
