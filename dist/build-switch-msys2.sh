#!/usr/bin/env bash
# Builds the Switch NRO without Docker, in devkitPro's own MSYS2 shell on Windows
# (C:\devkitPro\msys2\usr\bin\bash.exe -l dist/build-switch-msys2.sh). Same steps as
# dist/build-switch.sh, which does them in the devkitpro/devkita64 container.
set -euo pipefail

repo_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
dkp_native=$(cygpath -m "$DEVKITPRO") # for flags MSYS does not convert
vendor_dir="$repo_root/build/switch/vendor"
sdl_source="$vendor_dir/SDL"
sdl_patch="$vendor_dir/sdl3-switch"
luajit_source="$vendor_dir/LuaJIT"
stage="$sdl_source/build-switch/stage"
jobs=${JOBS:-$(nproc)}
python=${PYTHON:-python3}

mkdir -p "$vendor_dir"
if [[ ! -d "$sdl_source/.git" ]]; then
    git clone --quiet --branch release-3.4.18 --depth 1 https://github.com/libsdl-org/SDL.git "$sdl_source"
fi
if [[ ! -d "$sdl_patch/.git" ]]; then
    git clone --quiet https://github.com/neomody77/sdl3-switch.git "$sdl_patch"
    git -C "$sdl_patch" -c advice.detachedHead=false checkout --quiet --detach 182e511214d7600e4bdab8606d7caf0ef744afd6
fi
if [[ ! -d "$luajit_source/.git" ]]; then
    git clone --quiet https://github.com/LuaJIT/LuaJIT.git "$luajit_source"
    git -C "$luajit_source" checkout --quiet --detach c6ffc141a8762b41703f9287d63d93622a13dd8f
fi
fetch_source() {
    local name=$1 url=$2 digest=$3 directory=$4
    if [[ ! -f "$vendor_dir/$name" ]]; then
        curl --fail --location --retry 3 --output "$vendor_dir/$name" "$url"
    fi
    printf '%s  %s\n' "$digest" "$vendor_dir/$name" | sha256sum --check
    if [[ ! -d "$vendor_dir/$directory" ]]; then tar -xf "$vendor_dir/$name" -C "$vendor_dir"; fi
}
fetch_source freetype-2.13.2.tar.xz https://download.savannah.gnu.org/releases/freetype/freetype-2.13.2.tar.xz \
    12991c4e55c506dd7f9b765933e62fd2be2e06d421505d7950a132e4f1bb484d freetype-2.13.2
fetch_source SDL3_ttf-3.2.2.tar.gz https://github.com/libsdl-org/SDL_ttf/releases/download/release-3.2.2/SDL3_ttf-3.2.2.tar.gz \
    63547d58d0185c833213885b635a2c0548201cc8f301e6587c0be1a67e1e045d SDL3_ttf-3.2.2

[[ $(git -C "$sdl_source" rev-parse HEAD) == 829a65d769d935c4852f8159e964312c0957260a ]]
[[ $(git -C "$sdl_patch" rev-parse HEAD) == 182e511214d7600e4bdab8606d7caf0ef744afd6 ]]
[[ $(git -C "$luajit_source" rev-parse HEAD) == c6ffc141a8762b41703f9287d63d93622a13dd8f ]]

if [[ ! -f "$sdl_source/.openlf2-switch-patched" ]] &&
    ! git -C "$sdl_source" apply --reverse --check -p3 "$sdl_patch/sdl3-switch.patch" 2>/dev/null; then
    git -C "$sdl_source" apply -p3 "$sdl_patch/sdl3-switch.patch"
fi
touch "$sdl_source/.openlf2-switch-patched"
cp -R "$repo_root/dist/switch/sdl3-overrides/." "$sdl_source/src/"
if ! git -C "$luajit_source" apply --reverse --check "$repo_root/dist/switch/luajit-switch.patch" 2>/dev/null; then
    git -C "$luajit_source" apply "$repo_root/dist/switch/luajit-switch.patch"
fi

if [[ ! -f "$repo_root/build/switch/icons/switch/icon.jpg" ]]; then
    "$python" "$repo_root/tools/icons/make_icons.py" "$repo_root/build/switch/icons"
fi
if [[ ! -f "$repo_root/build/switch/licenses/LICENSE-OpenLF2.txt" ]]; then
    "$python" "$repo_root/dist/collect-licenses.py" "$repo_root/build/switch/licenses" \
        --key ffmpeg-switch --key ffmpeg-switch-notes --key libcurl-switch --key egl-switch \
        --local sdl3="$sdl_source/LICENSE.txt" \
        --local sdl3-ttf="$vendor_dir/SDL3_ttf-3.2.2/LICENSE.txt" \
        --local freetype="$vendor_dir/freetype-2.13.2/docs/FTL.TXT" \
        --local luajit="$luajit_source/COPYRIGHT" \
        --local zlib="$DEVKITPRO/portlibs/switch/licenses/switch-zlib/LICENSE" \
        --local bzip2="$DEVKITPRO/portlibs/switch/licenses/switch-bzip2/LICENSE" \
        --local mbedtls="$DEVKITPRO/portlibs/switch/licenses/switch-mbedtls/LICENSE"
fi

toolchain="$DEVKITPRO/cmake/Switch.cmake"
cmake -S "$sdl_source" -B "$sdl_source/build-switch" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$toolchain" \
    -DCMAKE_INSTALL_PREFIX="$stage" -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
    -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON # its header names a /d/... path the native compiler cannot open
cmake --build "$sdl_source/build-switch" -j"$jobs"
cmake --install "$sdl_source/build-switch"
if [[ ! -f "$stage/lib/libfreetype.a" ]]; then
    cmake -S "$vendor_dir/freetype-2.13.2" -B "$vendor_dir/freetype-2.13.2/build" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DCMAKE_INSTALL_PREFIX="$stage" \
        -DBUILD_SHARED_LIBS=OFF -DFT_DISABLE_ZLIB=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_PNG=ON \
        -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5
    cmake --build "$vendor_dir/freetype-2.13.2/build" -j"$jobs"
    cmake --install "$vendor_dir/freetype-2.13.2/build"
fi
if [[ ! -f "$stage/lib/libSDL3_ttf.a" ]]; then
    cmake -S "$vendor_dir/SDL3_ttf-3.2.2" -B "$vendor_dir/SDL3_ttf-3.2.2/build" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DCMAKE_INSTALL_PREFIX="$stage" \
        -DCMAKE_PREFIX_PATH="$stage" -DBUILD_SHARED_LIBS=OFF -DSDLTTF_VENDORED=OFF -DSDLTTF_HARFBUZZ=OFF \
        -DSDLTTF_PLUTOSVG=OFF -DSDLTTF_SAMPLES=OFF
    cmake --build "$vendor_dir/SDL3_ttf-3.2.2/build" -j"$jobs"
    cmake --install "$vendor_dir/SDL3_ttf-3.2.2/build"
fi
if [[ ! -f "$luajit_source/src/libluajit.a" ]]; then
    make -C "$luajit_source/src" -j"$jobs" libluajit.a \
        HOST_CC=gcc CROSS="$DEVKITPRO/devkitA64/bin/aarch64-none-elf-" \
        TARGET_SYS=Other XCFLAGS="-DLUAJIT_USE_SYSMALLOC -DLUAJIT_DISABLE_JIT" \
        TARGET_CFLAGS="-O2 -fPIC -D__SWITCH__ -I$dkp_native/libnx/include -I$dkp_native/portlibs/switch/include"
fi
cmake -S "$repo_root" -B "$repo_root/build/switch/native" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$toolchain" \
    -DCMAKE_PREFIX_PATH="$stage" \
    -DOPENLF2_SWITCH_LUAJIT_ROOT="$luajit_source" \
    -DOPENLF2_LICENSE_DIR="$repo_root/build/switch/licenses" \
    -DOPENLF2_ICON_DIR="$repo_root/build/switch/icons"
cmake --build "$repo_root/build/switch/native" -j"$jobs"

printf 'Switch build: %s\n' "$repo_root/build/switch/native/openlf2.nro"
