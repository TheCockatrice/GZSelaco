#!/bin/bash
# Native Apple Silicon build: installs the dependencies, builds ZMusic and the engine.
# Result: build/Selaco.app. Running it again only rebuilds what has changed.
set -euo pipefail
cd "$(dirname "$0")"

ZMUSIC_TAG=1.1.14
ZMUSIC_COMMIT=89f3d65734470fb7ec0c1e69f73a0cfcc88ed557

fail() { echo "error: $*" >&2; exit 1; }

[ "$(uname -s)" = Darwin ] || fail "this script only works on macOS"
[ "$(uname -m)" = arm64 ] || fail "this script needs Apple Silicon and a terminal that does not run under Rosetta"
xcrun --find clang >/dev/null 2>&1 || fail "Apple's command line tools are missing, run: xcode-select --install"
command -v brew >/dev/null || fail "Homebrew is missing, see https://brew.sh"

brew bundle check --no-upgrade --file=Brewfile.osx >/dev/null || brew bundle install --no-upgrade --file=Brewfile.osx
BREW="$(brew --prefix)"

ZMUSIC_SRC="$PWD/build/zmusic-src"
ZMUSIC_BUILD="$PWD/build/zmusic-build"
if [ "$(git -C "$ZMUSIC_SRC" rev-parse --verify -q "HEAD" 2>/dev/null)" != "$ZMUSIC_COMMIT" ] || [ ! -f "$ZMUSIC_SRC/CMakeLists.txt" ]; then
	rm -rf "$ZMUSIC_SRC" "$ZMUSIC_BUILD"
	git -c advice.detachedHead=false clone --depth 1 --branch "$ZMUSIC_TAG" https://github.com/ZDoom/ZMusic.git "$ZMUSIC_SRC"
	[ "$(git -C "$ZMUSIC_SRC" rev-parse HEAD)" = "$ZMUSIC_COMMIT" ] || fail "ZMusic $ZMUSIC_TAG is not the expected commit $ZMUSIC_COMMIT"
fi
cmake -G Ninja -S "$ZMUSIC_SRC" -B "$ZMUSIC_BUILD" \
	-DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_OSX_ARCHITECTURES=arm64 \
	-DCMAKE_PREFIX_PATH="$BREW"
cmake --build "$ZMUSIC_BUILD"

# Loaded at run time, so the linker does not see them and they have to be packaged explicitly
DYLIBS="$BREW/lib/libsndfile.1.dylib;$BREW/opt/openal-soft/lib/libopenal.1.dylib;$BREW/lib/libMoltenVK.dylib;$BREW/lib/libSDL3.dylib"

cmake -G Ninja -B build \
	-DCMAKE_BUILD_TYPE=RelWithDebInfo \
	-DCMAKE_OSX_ARCHITECTURES=arm64 \
	-DOSX_COCOA_BACKEND=OFF \
	-DPK3_QUIET_ZIPDIR=ON \
	-DCMAKE_PREFIX_PATH="$BREW;$BREW/opt/openal-soft" \
	-DZMUSIC_INCLUDE_DIR="$ZMUSIC_SRC/include" \
	-DZMUSIC_LIBRARIES="$ZMUSIC_BUILD/source/libzmusic.dylib" \
	-DOSX_DYNAMIC_LIB="$DYLIBS" .
cmake --build build

echo "Done: $PWD/build/Selaco.app"
