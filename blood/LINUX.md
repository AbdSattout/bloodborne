# Native Linux in Blood — status

This is a work-in-progress native Linux port of the Windows-only Blood rewrite. It uses the
official `deadinside28/bloodborne_pc` Linux runtime as the behavioral reference. Original C/C++
sources remain for comparison and attribution; the new platform implementation is written in Blood,
with small native libraries only where the existing architecture requires them (VMA, formatting,
XXH3, and similar third-party interfaces).

**The port has not booted Bloodborne and is not a playable release.** No game files are included or
downloaded by the build. Real game input, audio decoding, rendering, saves, and a complete playthrough
still need testing with a legally obtained game dump on x86-64 Linux.

## Implemented

- Blood 0.0.21 dependency pins and source migration.
- Native Linux preparation (`bb-prep`): files, mod views, links, saves, permissions, environment,
  child processes, process locking, and CPU topology.
- Native memory, fixed/low mappings, guarded reads, memfd aliases, zero-on-release, and direct /
  flexible guest memory.
- x86-64 System V guest/host adapters, raw atomics, non-unwinding thread exit, GS-based guest TLS,
  pthreads, futex synchronization, and Linux fault recovery.
- Native `bb-blood` loader with boot mapping, relocations, patches, module initialization, and guest
  entry. CPU-only startup remains headless.
- Non-GPU runtime services: clocks, kernel calls, mounted files, SaveData, AppContent, RTC, and
  selected offline user/system/NetCtl/NP/PlayGo services.
- Dynamic SDL3 audio/gamepad/keyboard and LibAtrac9 loading, with native AJM/audio/pad guest imports
  and graphics callbacks.
- Native X11 window ownership, Vulkan instance/device/surface/swapchain, and renderer startup through
  `gpu.start`/`world_open`, including scheduler, rasterizer, texture cache, presenter, VideoOut, and
  native GNM/VideoOut imports.
- Native Vulkan Memory Allocator and a minimal Linux `libbbhost.so`.

## Verification

[Linux CI](https://github.com/AbdSattout/bloodborne/actions/workflows/linux.yml) runs on x86-64 and
requires all of these to pass:

- Workspace check and bridge, guest, prep, runtime, loader, Vulkan, and renderer regression tests.
- Direct and variadic guest calls, guarded writes, signal recovery, and 200,000 guest round trips.
- Memory aliases, synchronization, low stacks, GS/TLS, guest thread exit, file/FIFO/save safety, and
  native import/lifecycle coverage.
- A real Vulkan compute dispatch with 65,536 verified results using VMA.
- Three real GPU-cleared frames presented through an X11 swapchain under Xvfb/lavapipe.
- Full `gpu.start`/`world_open` renderer initialization under Xvfb/lavapipe.
- A synthetic boot image that reaches and executes x86-64 guest entry through `bb-blood`.

aarch64 Linux can run architecture-independent tests and native Vulkan smoke tests. It cannot execute
the PS4's x86-64 machine code. Physical SDL devices and successful ATRAC9 decoding have not been
exercised by CI.

## Build the current milestones

Requirements: Blood 0.0.21, Clang 16+ with LLD, CMake, Vulkan headers, VMA headers, and a native
Linux toolchain. Debian/Ubuntu packages for the Vulkan tests include `libvulkan-dev`,
`libvulkan-memory-allocator-dev`, `mesa-vulkan-drivers`, `xvfb`, `xauth`, and `libx11-6`.

From `blood/`:

```sh
blood pkg fetch
bash host/build-linux.sh
blood check --all-errors
blood test bridge
blood test guest
blood test prep
blood test runtime
blood test loader --engine vm
blood test vk
blood build prep.main -o out/bin/bb-prep --release
blood build abi_probe.main -o out/bin/abi-probe --release
blood build loader.main -o out/bin/bb-blood --release
blood build vk_smoke.main -o out/bin/vk-smoke --release
blood build vk_smoke.present -o out/bin/vk-present --release
blood build gpu.linux_start_smoke -o out/bin/gpu-start-smoke --release
```

On x86-64, the ABI guest payload is built with:

```sh
bash abi_probe/guest/build.sh
LD_LIBRARY_PATH="$PWD/out/bin" out/bin/abi-probe out/guest.bin
```

The full workspace still contains pre-existing lint findings under Blood 0.0.21; `blood lint` is
not currently a clean gate.

## Remaining work before a playable release

1. Boot a real, legally obtained Bloodborne dump on x86-64 Linux and resolve the remaining imports,
   startup faults, and rendering issues found along that path.
2. Exercise actual game input, audio output and ATRAC9 decoding, saves, and gameplay—not only
   lifecycle and synthetic tests.
3. Complete guarded GPU page-fault recovery and shader-file cache enumeration. The Vulkan driver
   cache remains active.
4. Reintegrate optional FSR3/FSR4, DLSS, ML frame generation, and the ImGui overlay/telemetry. They
   are currently disabled; Blood TAA is used instead.
5. Add Wayland window ownership and native Linux launcher packaging. The current Blood launcher is
   Windows-only, and refresh fallback is 60 Hz.
6. Port the remaining online, Rebirth, Discord, local-chalice, and platform menu integrations.

## License and game data

The repository remains under **GNU GPL-2.0**, with the original license, copyright notices, and
upstream attribution retained. This derivative work is distributed under the same license.

You must provide your own legally obtained, decrypted Bloodborne game dump. Never commit game files,
extracted game assets, save files, or other copyrighted game data.
