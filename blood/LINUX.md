# Native Linux in Blood — status

This is a work-in-progress port of the Windows-only Blood rewrite to native Linux. It uses the
official `deadinside28/bloodborne_pc` Linux runtime as the behavioral reference. The original C/C++
sources remain in this repository for comparison and attribution; new platform code in this port is
written in Blood, not a Win32-to-C compatibility shim.

**The Blood Linux port does not boot the game yet. Do not install it expecting a playable build.**
No game files are included or downloaded by the build.

## Implemented and tested

- Blood 0.0.21 dependency pins and the small source migration required by that compiler.
- Native Linux `mmap`, fixed/low mappings, protection, unmapping, and guarded reads.
- x86-64 System V guest/host adapters and a Linux ABI probe. Native x86-64 CI verifies fixed and
  variadic guest calls, guarded writes, Blood signal recovery, and 200,000 guest round trips.
- Native Linux preparation (`bb-prep`): filesystem paths, mod views, links, saves, permissions,
  environment, child processes, process locking, and CPU topology.
- Native Linux guest-kernel operations: C memory and strings, mapping ownership, zero-on-decommit,
  clocks and calendar conversion, environment and stdio, pthread rwlocks, futex conditions/waits,
  and pthread-key TLS/FLS with destructors.
- Windows implementations remain in the tree, but have not been run on Windows during this port.

Current local verification on aarch64 Linux:

- `blood check --all-errors`
- `blood test bridge`: 5 tests
- `blood test guest`: 3 native integration tests, also run in release, ASan, and TSan modes
- `blood test prep`: 17 tests
- Native `bb-prep` and ABI-probe builds
- x86-64 ABI-probe and guest-payload cross-builds

Native x86-64 verification also runs in [Linux CI](https://github.com/AbdSattout/bloodborne/actions/workflows/linux.yml):
all package tests and the complete main-thread ABI probe pass. Foreign-thread stress is still skipped.

## Build the current milestones

Requirements: Linux, Blood 0.0.21, Clang 16+ with LLD, and the native toolchain required by Blood.
The game itself ultimately requires **x86-64 Linux** because the original PS4 machine code executes
natively. ARM64 can build and test the architecture-independent pieces only.

From `blood/`:

```sh
blood pkg fetch
blood check --all-errors
blood test bridge
blood test guest
blood test prep
blood build prep.main -o out/bin/bb-prep --release
blood build abi_probe.main -o out/bin/abi-probe --release
```

On x86-64, also build and run the guest payload:

```sh
bash abi_probe/guest/build.sh
out/bin/abi-probe out/guest.bin
```

The full workspace still contains pre-existing lint findings under Blood 0.0.21; `blood lint` is
not currently a clean gate.

## Remaining work before the game can run

1. Finish the Linux runtime host backends, beginning with direct/flexible memory, threads, GS-based
   guest TLS, and synchronization. Preserve the shared PS4 semantics already written in Blood.
2. Complete SysV non-unwinding entry/exit, guarded calls, and foreign-thread probe coverage.
3. Add the Linux loader: low main stack, `memfd` aliases, `sigaction`/`ucontext_t` fault recovery,
   and a core-only startup path that does not require GPU/network initialization.
4. Port the remaining POSIX file, audio, input, networking, and service backends and run their
   differential tests.
5. Build and validate the Vulkan renderer with the Blood runtime on x86-64 Linux.
6. Provide a native Linux launcher and packaging. The current Blood launcher is Windows-only.

The official native C Linux runtime and launcher are retained as references. Their presence does
not mean the new Blood Linux binaries are complete.

## License and game data

The repository remains under **GNU GPL-2.0**, with the original license, copyright notices, and
upstream attribution retained. This derivative work is distributed under the same license.

You must provide your own legally obtained, decrypted Bloodborne game dump. Never commit game files,
extracted game assets, save files, or other copyrighted game data.
