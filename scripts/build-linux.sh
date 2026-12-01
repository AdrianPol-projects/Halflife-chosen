#!/bin/sh
# Builds Half-Life Chosen for Linux into build/out: the engine (Xash3D FWGS, waf) and the Half-Life
# game libraries with the online lobbies (game/, CMake). Copy the "valve" folder of your Half-Life
# next to build/out/xash3d and run it.
#   needs: a C/C++ compiler, python3, cmake, SDL2 development files, freetype/fontconfig (optional)
set -e
cd "$(dirname "$0")/.."
ROOT=$PWD
OUT=$ROOT/build/out
JOBS=${JOBS:-$(nproc)}

git submodule update --init --recursive --depth 1 \
    engine/3rdparty/mainui/miniutl engine/3rdparty/extras/xash-extras engine/3rdparty/opus/opus \
    engine/3rdparty/bzip2/bzip2 engine/3rdparty/MultiEmulator engine/3rdparty/libogg/libogg \
    engine/3rdparty/vorbis/vorbis-src engine/3rdparty/opusfile/opusfile engine/3rdparty/libbacktrace/libbacktrace \
    engine/3rdparty/library_suffix engine/3rdparty/mbedtls/mbedtls engine/3rdparty/freevgui \
    engine/3rdparty/mpg123/mpg123 game/freevgui

# engine (64-bit; the game libraries below match it)
cd "$ROOT/engine"
python3 waf configure -T release --64bits --enable-bundled-deps
python3 waf build -j"$JOBS"
python3 waf install --destdir="$OUT"

# Half-Life game code: cl_dlls/client_amd64.so and dlls/hl_amd64.so in valve/
cmake -S "$ROOT/game" -B "$ROOT/build/game" -DCMAKE_BUILD_TYPE=Release -D64BIT=ON -DGAMEDIR=valve
cmake --build "$ROOT/build/game" -j"$JOBS"
cmake --install "$ROOT/build/game" --prefix "$OUT"

echo "Built into $OUT. Copy your Half-Life 'valve' folder there (the libraries above stay), then run $OUT/xash3d"
