#!/bin/bash
set -e
cd ~/srceng-vita
VITASDK=/usr/local/vitasdk
python3 waf build --targets=hl2_launcher -v 2>&1 | grep -E "undefined|error:" | head -30
