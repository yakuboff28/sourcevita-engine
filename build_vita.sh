#!/bin/bash
cd ~/srceng-vita
cp /mnt/g/CAP/srceng-vita/sourcevita-engine-master/engine/cmodel.cpp engine/cmodel.cpp
cp /mnt/g/CAP/srceng-vita/sourcevita-engine-master/engine/cmodel_bsp.cpp engine/cmodel_bsp.cpp
cp /mnt/g/CAP/srceng-vita/sourcevita-engine-master/engine/sv_main.cpp engine/sv_main.cpp
python3 waf build --targets=hl2_launcher -v 2>&1
