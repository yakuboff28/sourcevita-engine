#!/bin/bash
cd ~/srceng-vita
arm-vita-eabi-nm -n build/launcher_main/hl2_launcher 2>/dev/null | grep -E "__bss_start|_end$" | head -10
