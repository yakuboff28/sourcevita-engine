#!/bin/bash
for f in /root/srceng-vita/build/vita_gl_objs/*.o; do
  /usr/local/vitasdk/bin/arm-vita-eabi-objdump -h "$f" 2>/dev/null | grep -q init_array && echo "INIT: $f"
done
