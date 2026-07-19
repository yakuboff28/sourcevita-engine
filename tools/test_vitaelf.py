#!/usr/bin/env python3
"""Direct test of vita-elf-create with the stripped ELF."""
import subprocess, sys

result = subprocess.run(
    ["/usr/local/vitasdk/bin/vita-elf-create",
     "/tmp/test_stripped.elf", "/tmp/test.velf"],
    capture_output=True, text=True, timeout=30
)
print(f"rc={result.returncode}")
for line in result.stderr.split('\n')[:5]:
    print(f"ERR: {line}")
for line in result.stdout.split('\n')[:5]:
    print(f"OUT: {line}")
print("DONE")
