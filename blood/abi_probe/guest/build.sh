#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"; mkdir -p ../../out
if [[ "${OS:-}" == "Windows_NT" ]]; then
    CC=${CC:-clang}
    if [[ -z "${LLD:-}" ]]; then
        LLD=$(ls ~/.rustup/toolchains/*/lib/rustlib/x86_64-pc-windows-msvc/bin/gcc-ld/ld.lld.exe | head -1)
    fi
else
    CC=${CC:-$(command -v clang || command -v clang-19 || command -v cc)}
    LLD=${LLD:-$(command -v ld.lld || command -v ld.lld-19)}
fi
"$CC" --target=x86_64-unknown-freebsd -O2 -mavx -ffreestanding -fPIC -fno-stack-protector -c guest.c -o ../../out/guest.o
"$LLD" -T flat.ld --oformat=binary ../../out/guest.o -o ../../out/guest.bin
