#!/usr/bin/env bash
# Rebuilds out/bin/bbhost.dll in seconds: compiles only the C of the runtime and links it with the graphics
# libraries that host/build.sh has built, in this checkout or in $BB_BUILT (another checkout's blood
# folder). With `ref` it builds out/ref/bbref.dll instead: the unchanged C, for tests/. With `gpuref`
# out/ref/bbgpuref.dll: the unchanged graphics, for gpu_tests/; with `netref` out/ref/bbnetref.dll: the unchanged online
# side, for net_tests/. Runs in an MSYS2 CLANG64 shell.
# $BB_GPU_OBJECTS: objects that take the place of the same ones in the graphics library
# (shader/ref/build.sh makes them), or the tests' doors of the pieces whose classes the tests use as C++ does; with
# those comes gpu_tests/glue: what only they still call of these classes.
set -euo pipefail
cd "$(dirname "$0")/.."
built=$(cygpath -m "${BB_BUILT:-$PWD}"); tree=$built/..; obj=out/quick; ref=${1:-}; [[ -z $ref ]] || obj=out/quick-ref
mkdir -p "$obj" out/bin out/ref guest/lib
flags=(-O2 -g -DNDEBUG -DMINIZ_STATIC_DEFINE -DNOMINMAX -DPROTOBUF_USE_DLLS -DVK_USE_PLATFORM_WIN32_KHR -DWIN32_LEAN_AND_MEAN
    -Ihost -I.. -I../src -I"$tree" -I"$tree/gpu/third_party/magic_enum/include" -I"$tree/gpu/third_party/magic_enum/include/magic_enum"
    -I/clang64/include/vma -I"$tree/gpu/third_party/miniz" -I"$built/out/host/gpu/third_party/miniz"
    -I"$tree/gpu/third_party/sirit/include" -I"$tree/gpu/third_party/sirit/externals/SPIRV-Headers/include")
files=(host/host.c ../src/compat_win.c)
for f in ../src/runtime*.c; do [[ -z $ref && -f host/ported/$(basename "$f") ]] || files+=("$f"); done
# The four files of the chalice module are one: ported/local_chalice.c takes them all out.
[[ -z $ref && -f host/ported/local_chalice.c ]] || files+=(../src/local_chalice.cpp ../src/lc_desc.cpp ../src/lc_platform.cpp ../src/offline_slot.cpp)
for f in host/ported/*.c; do [[ -z $ref && -f $f ]] && files+=("$f"); done
objects=(); jobs=(); old="|$(python tools/old.py "$obj" "${files[@]}" | tr -d '\r' | tr '\n' '|')"
room() { while (($(jobs -rp | wc -l) >= 6)); do sleep .1; done; }
for f in "${files[@]}"; do
    o=$obj/$(echo "$f" | tr '/.' '__').o; objects+=("$o")
    if [[ $old == *"|$f|"* ]]; then
        room
        case $f in *.cpp) clang++ "${flags[@]}" -c "$f" -o "$o" & ;; *) clang -std=gnu11 "${flags[@]}" -c "$f" -o "$o" & ;; esac
        jobs+=($!)
    fi
done
# The graphics and online side: glue of the pieces that are Blood and the router, or the tests' doors into the original.
. host/gpu_flags.sh
gpu=(host/ported_gpu/*.cpp host/ported_net/*.cpp); python tools/cut.py "$tree" out "${gpu[@]}"
[[ -z $ref ]] || gpu=(); [[ $ref != gpuref ]] || gpu=(gpu_tests/ref/*.cpp); [[ $ref != netref ]] || gpu=(net_tests/ref/*.cpp)
# (not those that a door into the original includes itself)
[[ -n $ref || -z ${BB_GPU_OBJECTS:-} ]] || for f in gpu_tests/glue/*.cpp; do grep -q "include \"../glue/$(basename "$f")\"" gpu_tests/ref/*.cpp || gpu+=("$f"); done
[[ ${#gpu[@]} == 0 ]] || old="|$(python tools/old.py "$obj" "${gpu[@]}" | tr -d '\r' | tr '\n' '|')"
for f in "${gpu[@]}"; do
    o=$obj/$(echo "$f" | tr '/.' '__').o; objects+=("$o")
    if [[ $old == *"|$f|"* ]]; then
        gpu_flags "$built" "$f" "$o.flags"
        room
        clang++ "@$o.flags" -w -Ihost/ported_gpu -Igpu_tests/glue -Iout -c "$f" -o "$o" & jobs+=($!)
    fi
done
for j in "${jobs[@]:-}"; do [[ -z $j ]] || wait "$j"; done
# The libraries of the full build's link (host/build.sh writes them down).
libs=$built/out/host/libs.txt
if [[ -n $ref ]] && ! grep -q libbbnet.a "$libs"; then
    # The references have the original's online side too.
    libs=$built/out/host/libs-refs.txt; [[ -f $libs ]] || { echo "Build the references' libraries first: bash host/build.sh refs, in $built" >&2; exit 1; }
fi
libs=$(sed -E "s#^gpu/#$built/out/host/gpu/#" "$libs")
if [[ $ref == gpuref ]]; then
    clang++ -O2 -g -shared -mwindows -o out/ref/bbgpuref.dll "${objects[@]}" $libs
    echo "Built out/ref/bbgpuref.dll"; exit
fi
if [[ $ref == netref ]]; then
    clang++ -O2 -g -shared -mwindows -o out/ref/bbnetref.dll "${objects[@]}" $libs
    echo "Built out/ref/bbnetref.dll"; exit
fi
if [[ -n $ref ]]; then
    # Everything the headers of C and C++ declare, so that tests can call it, without what only host/ported has.
    { grep -vwFf <(grep -hoE '\b(host|bb)_[a-z0-9_]+' host/ported/*.c host/ported_gpu/*.cpp host/ported_net/*.cpp | sort -u) host/bbhost.def; printf '    %s\n' bbgpu_register_kernel bbgpu_resolve lc_install lc_set_host runtime_thread_tcb_offset; grep -ohE '\bruntime_[a-z0-9_]+ ?\(' ../src/runtime.h ../gpu/shim/bbgpu.cpp | tr -d ' (' | sort -u | grep -vxFf <(awk '{print $1}' host/bbhost.def) | sed 's/^/    /'; } |
        sed 's/^LIBRARY.*/LIBRARY bbref.dll/' > "$obj/bbref.def"
    clang++ -O2 -g -shared -mwindows "$obj/bbref.def" -o out/ref/bbref.dll "${objects[@]}" $libs
    echo "Built out/ref/bbref.dll"; exit
fi
clang++ -O2 -g -shared -mwindows host/bbhost.def -o "$obj/bbhost.dll" "${objects[@]}" ${BB_GPU_OBJECTS:-} $libs
llvm-strip --strip-debug -o out/bin/bbhost.dll "$obj/bbhost.dll"
llvm-dlltool -m i386:x86-64 -d host/bbhost.def -l guest/lib/bbhost.lib
cp -u /clang64/lib/libSDL3.dll.a guest/lib/SDL3.lib
for l in avformat avcodec avutil swscale swresample; do cp -u /clang64/lib/lib$l.dll.a guest/lib/$l.lib; done
# The other DLLs, from the checkout that has them.
[[ $built == "$(cygpath -m "$PWD")" ]] || for f in "$built"/out/bin/*.dll; do n=out/bin/$(basename "$f"); [[ -e $n ]] || ln "$f" "$n"; done
mkdir -p out/bin/LocalChalice; cp ../data/local_chalice/catalog.bin out/bin/LocalChalice/
# The original's pad by itself, for tests/pad.blood.
if [[ ! out/bin/padref.dll -nt tests/pad_ref.c ]]; then
    clang -std=gnu11 -O2 -w -pthread -DWIN32_LEAN_AND_MEAN -I.. -I../src -shared tests/pad_ref.c -o out/bin/padref.dll guest/lib/SDL3.lib
fi
echo "Built out/bin/bbhost.dll"
