#!/bin/sh
# Builds SDL and LuaJIT from their source into vendor/, so that they go inside the program and work on
# older versions of macOS. Homebrew's copies only work on the version of macOS they were installed on.
# Run it once, before the first build.
set -e
export MACOSX_DEPLOYMENT_TARGET=14.4
SDL=3.4.22
SDL_SHA=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
LUAJIT=b82d612fe6d4d9901e63cb9fb9d7ddd201b03180
LUAJIT_SHA=f3d3ac2702e8fac5e7db30d8ac8092e5180113f769d6f5ae0ac88d1f79c2ae9e

cd "$(dirname "$0")/.."
ROOT=$PWD
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir -p vendor/lib vendor/include vendor/licences

fetch() { # address, file, what its checksum has to be
    curl -fsSL "$1" -o "$WORK/$2"
    echo "$3  $WORK/$2" | shasum -a 256 -c - >/dev/null || { echo "$2 isn't the file we expected."; exit 1; }
    tar -xzf "$WORK/$2" -C "$WORK"
}

# SDL is built with CMake. If it isn't installed, a copy is used for this build only.
CMAKE=$(command -v cmake || true)
if [ -z "$CMAKE" ]; then
    python3 -m venv "$WORK/tools"
    "$WORK/tools/bin/pip" install -q cmake
    CMAKE=$WORK/tools/bin/cmake
fi

fetch "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL3-$SDL.tar.gz" sdl.tar.gz $SDL_SHA
"$CMAKE" -S "$WORK/SDL3-$SDL" -B "$WORK/sdl" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOSX_DEPLOYMENT_TARGET -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF \
    -DSDL_EXAMPLES=OFF -DCMAKE_INSTALL_PREFIX="$WORK/out" > "$WORK/log" 2>&1 || { tail -30 "$WORK/log"; exit 1; }
"$CMAKE" --build "$WORK/sdl" --parallel 6 --target install > "$WORK/log" 2>&1 || { tail -30 "$WORK/log"; exit 1; }
cp "$WORK/out/lib/libSDL3.a" vendor/lib/
rm -rf vendor/include/SDL3 && cp -R "$WORK/out/include/SDL3" vendor/include/
cp "$WORK/SDL3-$SDL/LICENSE.txt" vendor/licences/SDL.txt
grep -E "^Libs" "$WORK/out/lib/pkgconfig/sdl3.pc" || true

fetch "https://github.com/LuaJIT/LuaJIT/archive/$LUAJIT.tar.gz" luajit.tar.gz $LUAJIT_SHA
make -C "$WORK/LuaJIT-$LUAJIT" -j6 amalg BUILDMODE=static > "$WORK/log" 2>&1 || { tail -30 "$WORK/log"; exit 1; }
cp "$WORK/LuaJIT-$LUAJIT/src/libluajit.a" vendor/lib/
mkdir -p vendor/include/luajit-2.1
for f in lua.h lauxlib.h lualib.h luaconf.h luajit.h; do cp "$WORK/LuaJIT-$LUAJIT/src/$f" vendor/include/luajit-2.1/; done
cp "$WORK/LuaJIT-$LUAJIT/COPYRIGHT" vendor/licences/LuaJIT.txt
echo "Built vendor/lib:"; ls -l "$ROOT/vendor/lib"
