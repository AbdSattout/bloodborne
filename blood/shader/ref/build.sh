#!/usr/bin/env bash
# The C++ side of the shader tests. Compiles only what differs from the graphics library that
# host/build.sh built, here or in $BB_BUILT (another checkout's blood folder), in an MSYS2 CLANG64 shell.
# It needs hooks in gpu/, which are not in the tree so that gpu/ stays the original's: first, from the checkout,
#   git apply blood/shader/ref/capture.patch
#   build.sh objects   what the game's capture needs; prints the objects for BB_GPU_OBJECTS of host/quick.sh
#   build.sh replay    out/bin/bb-shader-ref.exe: the C++ recompiler on golden files (shader/ref/replay.cpp)
set -euo pipefail
cd "$(dirname "$0")/../.."
built=${BB_BUILT:-$PWD}; tree=$(cd "$built/.." && pwd -W); here=$(cd .. && pwd -W); obj=out/shader-ref; mkdir -p "$obj" out/bin
built=$(cd "$built" && pwd -W)
rule=$(awk '/^build .*shader_recompiler\/recompiler.cpp.obj:/{on=1} on && / DEFINES = | FLAGS = | INCLUDES = /{sub(/^[^=]*= /,""); print} on && /^$/{exit}' "$built/out/host/build.ninja")
# This checkout's own sources; the submodules and generated headers of the built one.
flags=$(echo "$rule" | tr '\n' ' ' | sed 's/\\"/\x22/g; s/"\([^"]*\)"/\1/g' | sed "s#$tree/gpu/shim#$here/gpu/shim#g; s#$tree/gpu/shadps4#$here/gpu/shadps4#g; s#$tree/gpu/mingw#$here/gpu/mingw#g" | sed 's/-DBB_FONT_PATH=[^ ]*//')
compile() { # source, object, more flags
    if [[ ! $2 -nt $1 || -n $(find ../gpu/shim/bb_shader_*.h ../gpu/shadps4/shader_recompiler shader/ref -newer "$2" \( -name '*.h' -o -name '*.inc' \) | head -1) ]]; then
        clang++ $flags ${3:-} -c "$1" -o "$2"
    fi
}
case $1 in
objects)
    list=(../gpu/shim/bb_shader_capture.cpp ../gpu/shadps4/video_core/renderer_vulkan/vk_pipeline_cache.cpp
        ../gpu/shadps4/video_core/renderer_vulkan/vk_graphics_pipeline.cpp ../gpu/shadps4/shader_recompiler/recompiler.cpp)
    jobs=(); made=()
    for f in "${list[@]}"; do o=$obj/$(basename "$f").o; made+=("$o"); compile "$f" "$o" & jobs+=($!); done
    for j in "${jobs[@]}"; do wait "$j"; done
    echo "${made[*]}" ;;
replay)
    passes=../gpu/shadps4/shader_recompiler/ir/passes
    compile shader/ref/replay.cpp $obj/replay.o & compile ../gpu/shadps4/shader_recompiler/recompiler.cpp $obj/recompiler.cpp.o &
    compile ../tests/test_gpu_runtime_stubs.cpp $obj/stubs.o &
    clang -std=gnu11 -O2 -I../src -c ../src/compat_win.c -o $obj/compat.o &
    # The recorded user data in place of the walker's (its tables are not recorded).
    compile $passes/flatten_extended_userdata_pass.cpp $obj/flatten.o "-include shader/ref/replay_flat.h" &
    # The same order of work in every run; the game's depends on addresses.
    compile $passes/phi_simplification_pass.cpp $obj/phi.o "-include shader/ref/replay_phi.h" &
    wait
    libs=$(awk '/^build gpu\/srt-walker-test.exe:/{on=1} on && / LINK_LIBRARIES = /{sub(/^[^=]*= /,""); print; exit}' "$built/out/host/build.ninja" |
        sed -E "s#\\$:#:#g; s#(^| )((gpu|CMakeFiles)/)#\1$built/out/host/\2#g")
    clang++ -O2 -g -o out/bin/bb-shader-ref.exe $obj/replay.o $obj/recompiler.cpp.o $obj/stubs.o $obj/compat.o $obj/flatten.o $obj/phi.o $libs
    echo "Built out/bin/bb-shader-ref.exe" ;;
esac
