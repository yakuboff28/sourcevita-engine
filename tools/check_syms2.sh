#!/bin/bash
cd ~/srceng-vita
echo "=== Searching for __bss_start ==="
readelf -s build/launcher_main/hl2_launcher 2>&1 | grep "bss_start"
echo "=== Searching for _end ==="
readelf -s build/launcher_main/hl2_launcher 2>&1 | grep " _end\b"
echo "=== Section .bss boundaries ==="
readelf -S build/launcher_main/hl2_launcher 2>&1 | grep -E "bss|\.data[^.]" | head -5
echo "=== init_array ==="
readelf -S build/launcher_main/hl2_launcher 2>&1 | grep init_array
echo "=== RW vaddr ==="
readelf -l build/launcher_main/hl2_launcher 2>&1 | grep "LOAD" | tail -1
