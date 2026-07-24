#!/bin/bash
cd ~/srceng-vita
readelf -l build/launcher_main/hl2_launcher.velf 2>&1 | grep -A 20 "Program Headers" | head -30
echo "---"
readelf -h build/launcher_main/hl2_launcher.velf 2>&1 | head -10
