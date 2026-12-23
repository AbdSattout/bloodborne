#!/usr/bin/env bash
# Rebuilds out/bin/bbhost.dll in seconds: compiles only the C of the runtime and links it with the graphics
# libraries that host/build.sh has built, in this checkout or in $BB_BUILT (another checkout's blood
# folder). With `ref` it builds out/ref/bbref.dll instead: the unchanged C, for tests/. With `gpuref`
# out/ref/bbgpuref.dll: the unchanged graphics, for gpu_tests/. Runs in an MSYS2 CLANG64 shell.
set -euo pipefail
cd "$(dirname "$0")/.."
built=${BB_BUILT:-$PWD}; tree=$built/..; obj=out/quick; ref=${1:-}; [[ -z $ref ]] || obj=out/quick-ref
mkdir -p "$obj" out/bin out/ref guest/lib
flags=(-O2 -g -DNDEBUG -DMINIZ_STATIC_DEFINE -DNOMINMAX -DPROTOBUF_USE_DLLS -DVK_USE_PLATFORM_WIN32_KHR -DWIN32_LEAN_AND_MEAN
    -Ihost -I.. -I../src -I"$tree" -I"$tree/gpu/third_party/magic_enum/include" -I"$tree/gpu/third_party/magic_enum/include/magic_enum"
    -I/clang64/include/vma -I"$tree/gpu/third_party/miniz" -I"$built/out/host/gpu/third_party/miniz"
    -I"$tree/gpu/third_party/sirit/include" -I"$tree/gpu/third_party/sirit/externals/SPIRV-Headers/include")
files=(host/host.c ../src/compat_win.c ../src/local_chalice.cpp ../src/lc_desc.cpp ../src/lc_platform.cpp ../src/offline_slot.cpp)
for f in ../src/runtime*.c ../src/local_chalice.cpp; do
    [[ -z $ref && -f host/ported/$(basename "$f") || $f == *.cpp ]] || files+=("$f")
done
for f in host/ported/*.c; do [[ -z $ref && -f $f ]] && files+=("$f"); done
objects=(); jobs=()
for f in "${files[@]}"; do
    o=$obj/$(echo "$f" | tr '/.' '__').o; objects+=("$o")
    if [[ ! $o -nt $f || ! $o -nt host/port.h || ! $o -nt ../src/runtime.h ]]; then
        case $f in *.cpp) clang++ "${flags[@]}" -c "$f" -o "$o" & ;; *) clang -std=gnu11 "${flags[@]}" -c "$f" -o "$o" & ;; esac
        jobs+=($!)
    fi
done
# The graphics side: glue of the pieces that are Blood, or the tests' doors into the original.
. host/gpu_flags.sh
gpu=(host/ported_gpu/*.cpp); python tools/cut.py "$tree" out "${gpu[@]}"
[[ -z $ref ]] || gpu=(); [[ $ref != gpuref ]] || gpu=(gpu_tests/ref/*.cpp)
for f in "${gpu[@]}"; do
    o=$obj/$(echo "$f" | tr '/.' '__').o; objects+=("$o")
    if [[ ! $o -nt $f || ! $o -nt host/ported_gpu/port_gpu.h ]]; then
        gpu_flags "$built" "$f" "$o.flags"
        clang++ "@$o.flags" -w -Ihost/ported_gpu -Iout -c "$f" -o "$o" & jobs+=($!)
    fi
done
for j in "${jobs[@]:-}"; do [[ -z $j ]] || wait "$j"; done
# The libraries of the full build's link (host/build.sh writes them down).
libs=$(sed -E "s#^gpu/#$built/out/host/gpu/#" "$built/out/host/libs.txt")
if [[ $ref == gpuref ]]; then
    clang++ -O2 -g -shared -mwindows -o out/ref/bbgpuref.dll "${objects[@]}" $libs
    echo "Built out/ref/bbgpuref.dll"; exit
fi
if [[ -n $ref ]]; then
    # Everything the header declares, so that tests can call it.
    { cat host/bbhost.def; grep -ohE '\bruntime_[a-z0-9_]+ ?\(' ../src/runtime.h | tr -d ' (' | sort -u | grep -vxFf <(awk '{print $1}' host/bbhost.def) | sed 's/^/    /'; } |
        sed 's/^LIBRARY.*/LIBRARY bbref.dll/' > "$obj/bbref.def"
    clang++ -O2 -g -shared -mwindows "$obj/bbref.def" -o out/ref/bbref.dll "${objects[@]}" $libs
    echo "Built out/ref/bbref.dll"; exit
fi
clang++ -O2 -g -shared -mwindows host/bbhost.def -o "$obj/bbhost.dll" "${objects[@]}" $libs
llvm-strip --strip-debug -o out/bin/bbhost.dll "$obj/bbhost.dll"
llvm-dlltool -m i386:x86-64 -d host/bbhost.def -l guest/lib/bbhost.lib
# The other DLLs, from the checkout that has them.
[[ $built == "$PWD" ]] || for f in "$built"/out/bin/*.dll; do n=out/bin/$(basename "$f"); [[ -e $n ]] || ln "$f" "$n"; done
echo "Built out/bin/bbhost.dll"
