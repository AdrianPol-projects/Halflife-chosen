#!/bin/sh
# Builds the web version of Half-Life Chosen into build/web and HalfLifeChosen-<version>-web.zip (the
# download the relay serves at /play/): Xash3D FWGS as the main WebAssembly module, its libraries and the
# Half-Life game code as side modules (web/hl-emscripten.cmake), the Chosen web launcher (web/launcher).
# Needs the Emscripten SDK (emcc on the PATH), python3, cmake, ninja, zip.
set -e
cd "$(dirname "$0")/.."
ROOT=$PWD
OUT=$ROOT/build/webout
VERSION=$(sed -n 's/.*#define CHOSEN_VERSION "\(.*\)".*/\1/p' game/cl_dll/chosen/online.cpp | head -1)
rm -rf "$OUT" && mkdir -p "$OUT"

git submodule update --init --recursive --depth 1 \
    engine/3rdparty/mainui/miniutl engine/3rdparty/extras/xash-extras engine/3rdparty/opus/opus \
    engine/3rdparty/bzip2/bzip2 engine/3rdparty/MultiEmulator engine/3rdparty/libogg/libogg \
    engine/3rdparty/vorbis/vorbis-src engine/3rdparty/opusfile/opusfile engine/3rdparty/libbacktrace/libbacktrace \
    engine/3rdparty/library_suffix engine/3rdparty/mbedtls/mbedtls engine/3rdparty/mpg123/mpg123 game/freevgui

python3 web/patch-library-suffix.py

# engine: software renderer (SDL2 surfaces; no GL to translate)
cd "$ROOT/engine"
CC=emcc CXX=em++ AR=emar python3 waf configure -T release --disable-gl --enable-soft --enable-bundled-deps --disable-werror
python3 waf build
python3 waf install --destdir="$OUT"
for f in $(find build -maxdepth 2 -name "xash*" -type f); do
    case "$f" in *.wasm) cp "$f" "$ROOT/build/xash.wasm";; *.js|*/xash) cp "$f" "$ROOT/build/xash.js";; esac
done

# Half-Life game code (valve/cl_dlls, valve/dlls)
cd "$ROOT"
emcmake cmake -S game -B build/gameweb -G Ninja -DCMAKE_BUILD_TYPE=Release -DGAMEDIR=valve \
    -DCMAKE_PROJECT_INCLUDE="$ROOT/web/hl-emscripten.cmake"
cmake --build build/gameweb
cmake --install build/gameweb --prefix "$OUT"

# every library and file next to the page under a flat name; the launcher puts it where the engine
# looks: the engine's own next to it (/), the game's in the read-only game folder (/rodir/valve)
JS=build/web-game.js
cp web/game.js "$JS"
LIST=""
FILES=""
mkdir -p build/webflat
for f in $(cd "$OUT" && find . -type f | sed 's#^\./##'); do
    case "$f" in xash|xash.js|xash.wasm|*.a|*.h) continue;; esac
    flat=$(echo "$f" | tr '/' '-')
    cp "$OUT/$f" "build/webflat/$flat"
    case "$f" in valve/*) dst=/rodir/$f;; *) dst=/$f;; esac
    LIST="$LIST{ url: '$flat', path: '$dst' }, "
    FILES="$FILES build/webflat/$flat"
done
echo "window.CHOSEN_GAME.extra = window.CHOSEN_GAME.extra.concat([$LIST]);" >> "$JS"
sh web/launcher/build-site.sh "$ROOT/build/web" "$JS" "$VERSION" "$ROOT/HalfLifeChosen-$VERSION-web.zip" \
    build/xash.js build/xash.wasm $FILES
