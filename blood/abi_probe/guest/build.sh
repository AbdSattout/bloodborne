#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"; mkdir -p ../../out
find_tool() { for candidate in "$@"; do command -v "$candidate" && return 0; done; return 1; }
if [[ "${OS:-}" == "Windows_NT" ]]; then
    CC=${CC:-clang}
    if [[ -z "${LLD:-}" ]]; then
        LLD=$(ls ~/.rustup/toolchains/*/lib/rustlib/x86_64-pc-windows-msvc/bin/gcc-ld/ld.lld.exe | head -1)
    fi
else
    CC=${CC:-$(find_tool clang clang-20 clang-19 clang-18 clang-17 clang-16 || true)}
    LLD=${LLD:-$(find_tool ld.lld ld.lld-20 ld.lld-19 ld.lld-18 ld.lld-17 ld.lld-16 || true)}
fi
[[ -n $CC ]] || { echo 'Need Clang 16 or newer (set CC).' >&2; exit 1; }
[[ -n $LLD ]] || { echo 'Need LLD 16 or newer (set LLD).' >&2; exit 1; }
"$CC" --target=x86_64-unknown-freebsd -O2 -mavx -ffreestanding -fPIC -fno-stack-protector -c guest.c -o ../../out/guest.o
"$LLD" -T flat.ld --oformat=binary ../../out/guest.o -o ../../out/guest.bin
