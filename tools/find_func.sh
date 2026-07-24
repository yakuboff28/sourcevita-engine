#!/bin/bash
cd ~/srceng-vita
readelf -s build/launcher_main/hl2_launcher 2>/dev/null | grep -i "CClockSpeed\|InitEv" | grep -v "CLog\|_GLOBAL\|sub_I" | head -10
