#!/usr/bin/env bash
# Build the native Linux host library used by native Vulkan programs. Install Vulkan headers and VMA
# (for example libvulkan-dev and libvulkan-memory-allocator-dev), or set VMA_INCLUDE_DIR. For a cross build set
# BB_TARGET (for example x86_64-linux-gnu) and, when needed, BB_SYSROOT and BB_GCC_TOOLCHAIN.
set -euo pipefail
cd "$(dirname "$0")/.."

cc=${CC:-}
cxx=${CXX:-}
if [[ -z $cc ]]; then
    for candidate in clang clang-19 clang-18 clang-17 clang-16; do
        if command -v "$candidate" >/dev/null 2>&1; then cc=$candidate; break; fi
    done
fi
if [[ -z $cxx ]]; then
    for candidate in clang++ clang++-19 clang++-18 clang++-17 clang++-16; do
        if command -v "$candidate" >/dev/null 2>&1; then cxx=$candidate; break; fi
    done
fi
if [[ -z $cc || -z $cxx ]]; then
    printf 'Clang 16 or newer with its C++ driver is required\n' >&2
    exit 1
fi

target=${BB_TARGET:-}
suffix=${target:+-$target}
build=out/host-linux$suffix
generator=${CMAKE_GENERATOR:-}
if [[ -z $generator ]]; then
    if command -v ninja >/dev/null 2>&1; then generator=Ninja; else generator="Unix Makefiles"; fi
fi
args=(
    -S host -B "$build" -G "$generator"
    -DCMAKE_BUILD_TYPE=RelWithDebInfo
    -DCMAKE_C_COMPILER="$cc"
    -DCMAKE_CXX_COMPILER="$cxx"
)
if [[ -n $target ]]; then
    args+=(
        -DCMAKE_SYSTEM_NAME=Linux
        -DCMAKE_SYSTEM_PROCESSOR="${target%%-*}"
        -DCMAKE_C_COMPILER_TARGET="$target"
        -DCMAKE_CXX_COMPILER_TARGET="$target"
    )
fi
if [[ -n ${BB_SYSROOT:-} ]]; then
    args+=(
        -DCMAKE_SYSROOT="$BB_SYSROOT"
        -DCMAKE_FIND_ROOT_PATH="$BB_SYSROOT"
        -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=BOTH
        -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=BOTH
        -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH
    )
fi
if [[ -n ${VMA_INCLUDE_DIR:-} ]]; then
    args+=(-DVMA_INCLUDE_DIR="$VMA_INCLUDE_DIR")
fi
if [[ -n ${VULKAN_INCLUDE_DIR:-} ]]; then
    args+=(-DVULKAN_INCLUDE_DIR="$VULKAN_INCLUDE_DIR")
fi
if [[ -n ${BB_GCC_TOOLCHAIN:-} ]]; then
    args+=(
        -DCMAKE_C_FLAGS="--gcc-toolchain=$BB_GCC_TOOLCHAIN"
        -DCMAKE_CXX_FLAGS="--gcc-toolchain=$BB_GCC_TOOLCHAIN"
    )
fi

cmake "${args[@]}"
cmake --build "$build" ${BB_JOBS:+--parallel "$BB_JOBS"} --target bbhost
mkdir -p out/bin vk_smoke/lib loader/lib gpu/lib
cp "$build/libbbhost.so" out/bin/libbbhost.so
cp "$build/libbbhost.so" vk_smoke/lib/libbbhost.so
cp "$build/libbbhost.so" loader/lib/libbbhost.so
cp "$build/libbbhost.so" gpu/lib/libbbhost.so
printf 'Built out/bin/libbbhost.so%s\n' "${target:+ for $target}"
