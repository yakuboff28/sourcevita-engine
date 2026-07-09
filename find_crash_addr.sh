#!/bin/bash
cd /mnt/g/CAP/srceng-vita/source-vita-main/build/launcher_main
arm-linux-gnueabihf-nm hl2_launcher 2>/dev/null | wc -l
echo "=== addr 0x2ae3ba ==="
arm-linux-gnueabihf-nm hl2_launcher 2>/dev/null | awk '{addr=strtonum("0x"$1); if (addr <= 0x2ae3ba) a=$0} END{print a; print;}' 
echo "=== addr 0x8125fd59 ==="
arm-linux-gnueabihf-nm hl2_launcher 2>/dev/null | awk '{addr=strtonum("0x"$1); if (addr <= 0x8125fd59) a=$0} END{print a; print;}'
echo "=== addr 0x812ae3e7 ==="
arm-linux-gnueabihf-nm hl2_launcher 2>/dev/null | awk '{addr=strtonum("0x"$1); if (addr <= 0x812ae3e7) a=$0} END{print a; print;}'
