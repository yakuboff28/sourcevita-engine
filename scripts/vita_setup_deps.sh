#!/bin/bash
set -e

# Full PS Vita SDK + dependencies setup for Source Engine
# Run this in WSL (Arch Linux recommended)
# Usage: bash scripts/vita_setup_deps.sh

SRC_DIR="$(cd "$(dirname "$0")/.." && pwd)"
DEPS_DIR="$(cd "$SRC_DIR/../dependencies" && pwd)"
VITASDK="${VITASDK:-/usr/local/vitasdk}"

echo "=== Source Engine PS Vita Toolchain Setup ==="
echo "Source dir: $SRC_DIR"
echo "Deps dir:   $DEPS_DIR"
echo "VITASDK:    $VITASDK"
echo ""

# Step 1: Install vitasdk toolchain
echo "=== Step 1: Install vitasdk toolchain ==="
if [ ! -f "$VITASDK/bin/arm-vita-eabi-gcc" ]; then
	echo "Building vitasdk from buildscripts..."
	cd "$DEPS_DIR/buildscripts-master"
	
	# Set up prerequisites if needed
	if command -v pacman &>/dev/null; then
		pacman -S --needed --noconfirm base-devel git cmake python texinfo patch 2>/dev/null || true
	elif command -v apt-get &>/dev/null; then
		sudo apt-get update -qq
		sudo apt-get install -y -qq build-essential git cmake python3 texinfo patch libtool libtool-bin 2>/dev/null || true
	fi
	
	export VITASDK
	mkdir -p "$VITASDK"
	./build-all.sh
	
	# Add to PATH
	echo "export VITASDK=$VITASDK" >> ~/.bashrc
	echo 'export PATH=$VITASDK/bin:$PATH' >> ~/.bashrc
	
	echo "vitasdk installed to $VITASDK"
else
	echo "vitasdk already installed at $VITASDK"
fi
export PATH="$VITASDK/bin:$PATH"

# Step 2: Build vitaGL
echo ""
echo "=== Step 2: Build vitaGL ==="
cd "$DEPS_DIR/vitaGL-master"
make HAVE_GLSL_SUPPORT=1 HAVE_FFP_SHADER_SUPPORT=0 install 2>&1 || {
	echo "Retrying vitaGL build with clean..."
	make clean 2>/dev/null || true
	make HAVE_GLSL_SUPPORT=1 HAVE_FFP_SHADER_SUPPORT=0 install
}

# Step 3: Build SDL2 for Vita
echo ""
echo "=== Step 3: Build SDL2 for Vita ==="
if [ -f "$DEPS_DIR/SDL-Vita-master/Makefile.vita" ]; then
	cd "$DEPS_DIR/SDL-Vita-master"
	make -f Makefile.vita install 2>&1 || {
		echo "Trying cmake build for SDL2..."
		cmake -S. -Bbuild \
			-DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
			-DCMAKE_BUILD_TYPE=Release \
			-DVIDEO_VITA_PVR=ON
		cmake --build build
		cmake --install build
	}
elif [ -f "$DEPS_DIR/SDL-vitagl/CMakeLists.txt" ]; then
	cd "$DEPS_DIR/SDL-vitagl"
	cmake -S. -Bbuild \
		-DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
		-DCMAKE_BUILD_TYPE=Release \
		-DVIDEO_VITA_PVR=ON
	cmake --build build
	cmake --install build
fi

# Step 4: Verify installation
echo ""
echo "=== Step 4: Verification ==="
echo ""
echo "Toolchain:"
ls -la "$VITASDK/bin/arm-vita-eabi-gcc" 2>/dev/null && echo "  gcc OK" || echo "  gcc MISSING!"
echo ""
echo "Libraries:"
for lib in libSDL2.a libvitaGL.a; do
	if [ -f "$VITASDK/arm-vita-eabi/lib/$lib" ]; then
		echo "  $lib OK"
	else
		echo "  $lib MISSING!"
	fi
done
echo ""
echo "Headers:"
ls "$VITASDK/arm-vita-eabi/include/psp2/"*.h 2>/dev/null | head -5 && echo "  vita-headers OK" || echo "  vita-headers MISSING!"

echo ""
echo "=== Setup complete! ==="
echo ""
echo "To build engine:"
echo "  cd $SRC_DIR"
echo "  export VITASDK=$VITASDK"
echo "  export PATH=\$VITASDK/bin:\$PATH"
echo "  python ./waf configure --vita"
echo "  python ./waf build"
