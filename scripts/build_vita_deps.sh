#!/bin/bash
set -e

# Build PS Vita dependencies for Source Engine
# Run this inside WSL or Linux with vitasdk installed
# Usage: ./scripts/build_vita_deps.sh <path-to-dependencies>

DEPS_DIR="${1:-../dependencies}"
VITASDK="${VITASDK:-/usr/local/vitasdk}"
SRC_DIR="$(cd "$(dirname "$0")/.." && pwd)"

export PATH="$VITASDK/bin:$PATH"
export VITASDK

echo "=== Building vitaGL ==="
cd "$DEPS_DIR/vitaGL-master"
make HAVE_GLSL_SUPPORT=1 HAVE_FFP_SHADER_SUPPORT=0 install
make clean 2>/dev/null || true

echo "=== Building SDL2 for Vita ==="
cd "$DEPS_DIR/SDL-Vita-master"
make -f Makefile.vita install 2>/dev/null || {
	echo "Trying cmake build..."
	cmake -S. -Bbuild \
		-DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
		-DCMAKE_BUILD_TYPE=Release \
		-DVIDEO_VITA_PVR=ON
	cmake --build build
	cmake --install build
}

echo "=== Verifying libraries ==="
ls -la "$VITASDK/arm-vita-eabi/lib/libSDL2.a" "$VITASDK/arm-vita-eabi/lib/libvitaGL.a" 2>/dev/null || echo "WARNING: Some libraries not found!"

echo ""
echo "=== Build dependencies done! ==="
echo "Now you can configure engine:"
echo "  cd $SRC_DIR"
echo "  VITASDK=$VITASDK python ./waf configure --vita"
echo "  python ./waf"
