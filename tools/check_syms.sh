#!/bin/bash
cd ~/srceng-vita
readelf -s build/launcher_main/hl2_launcher 2>&1 | grep -E "__bss_start|_end" | head -5
echo "---"
readelf -h build/launcher_main/hl2_launcher 2>&1 | head -20
echo "---"
readelf -l build/launcher_main/hl2_launcher 2>&1 | head -30
