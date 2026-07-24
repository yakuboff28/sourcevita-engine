#!/bin/bash
cd ~/srceng-vita
echo "=== VELF program headers ==="
readelf -l build/launcher_main/hl2_launcher.velf 2>&1 | head -40
echo "=== VELF sections ==="
readelf -S build/launcher_main/hl2_launcher.velf 2>&1 | grep -E "bss|data|text|rodata|got|init" | head -10
echo "=== VELF __bss_start / _end ==="
readelf -s build/launcher_main/hl2_launcher.velf 2>&1 | grep -E "__bss_start| _end" | head -5
