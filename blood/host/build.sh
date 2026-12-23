#!/usr/bin/env bash
# Builds out/bin/bbhost.dll and its import library for the Blood linker. Runs in an MSYS2 CLANG64 shell
# with the packages packaging/windows needs.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$(cd .. && pwd); fsr="$root/gpu/third_party/fsr-vulkan"
for patch in "$root"/gpu/patches/fsr-vulkan/*.patch; do
    git -C "$fsr" apply --reverse --check "$patch" 2>/dev/null || git -C "$fsr" apply "$patch"
done
cmake -S host -B out/host -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBB_PGO=off -DBB_LTO=OFF \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ > out/cmake.log 2>&1 || { tail -30 out/cmake.log; exit 1; }
ninja -C out/host bbhost > out/host-build.log 2>&1 || { grep -v '^\[' out/host-build.log | tail -40; exit 1; }
# What host/quick.sh links with.
awk '/^build bbhost.dll/{on=1} on && /LINK_LIBRARIES =/{sub(/.*LINK_LIBRARIES = */,""); print; exit}' out/host/build.ninja | tr ' ' '\n' | sed 's/\$:/:/g' | grep -v '^$' > out/host/libs.txt
# The copy with debug information stays in out/host.
mkdir -p out/bin guest/lib && llvm-strip --strip-debug -o out/bin/bbhost.dll out/host/bbhost.dll
llvm-dlltool -m i386:x86-64 -d host/bbhost.def -l guest/lib/bbhost.lib
cp -u /clang64/lib/libSDL3.dll.a guest/lib/SDL3.lib
# FFmpeg's libraries, which only Blood calls (gpu/video.blood).
for l in avformat avcodec avutil swscale swresample; do cp -u /clang64/lib/lib$l.dll.a guest/lib/$l.lib; cp -u /clang64/bin/$l-*.dll out/bin/; done
# The MSYS2 DLLs that all these need, beside them. The Vulkan loader is the graphics driver's own.
todo=(out/bin/{bbhost,avformat-*,avcodec-*,avutil-*,swscale-*,swresample-*}.dll); declare -A seen=([vulkan-1.dll]=1)
while ((${#todo[@]})); do
    f=${todo[0]}; todo=("${todo[@]:1}")
    for d in $(llvm-objdump -p "$f" | awk '/DLL Name:/{print $3}'); do
        [[ -n ${seen[$d]:-} || ! -f /clang64/bin/$d ]] && continue
        seen[$d]=1; cp -u "/clang64/bin/$d" out/bin/; todo+=("/clang64/bin/$d")
    done
done
echo "Built out/bin/bbhost.dll with $((${#seen[@]} - 1)) DLLs"
