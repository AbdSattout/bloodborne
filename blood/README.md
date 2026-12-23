# blood-borne

Bloodborne in Blood:
[Supermedo's Bloodborne port](https://github.com/Supermedo/bloodborne_pc), piece by piece rewritten in
[Blood](https://blood-lang.org). For fun: to play the game, the original is the better choice.

**[Download the installer](https://github.com/bentsignal/blood-borne/releases/latest/download/blood-borne-Setup.exe)**
(Windows 10 or 11, 64-bit).
Choose your own game folder, press **Install** once and then **Play**. New versions appear in the
launcher as an **Update** button. No game files are included.

It keeps its saves, settings and caches in `%LOCALAPPDATA%\blood-borne`, apart from every
other installation of the port.

## What is Blood so far

| Part | Written in |
| --- | --- |
| Launcher: window, settings, downloads, updates | Blood |
| Loader: maps the game, links its imports, handles faults, starts and restarts it | Blood |
| Calls between the PlayStation's and Windows' conventions | Blood, writing the machine code |
| The system's services: memory, threads, locks, files, saves, sound, pads, small ones | Blood |
| Graphics | C++, from the original port; the first functions are Blood ([plan](GRAPHICS.md)) |
| Preparing the game's files, and mods, patches and save backups | Blood |
| Online play | C++, from shadPS4 and shadNet; the messages and the server check are Blood ([plan](ONLINE.md)) |
| Vulkan, SDL, FFmpeg, DLSS and FSR | libraries |

The game itself is the PlayStation 4 program. Its machine code runs as it is.

## Building

`host/build.sh` builds what is not Blood yet into `bbhost.dll`, in the MSYS2 setup the original port
describes. `tools/release.sh --pack 0.0.1` then builds and packs the rest.

    guest/               raw memory, atomics and locks for the runtime, and the table of the game's imports
    runtime/             the PlayStation's system services, a file for each of the original's src/runtime_*.c
    vk/                  Vulkan for Blood, made from vk.xml; vk_smoke/ tries it without the game
    gpu/                 the graphics that are Blood already; GRAPHICS.md is the plan for the rest
    host/ported_gpu/     what is left in C++ of the graphics files Blood has replaced
    gpu_tests/           runs graphics pieces in Blood and in the original's C++, and compares
    net/                 the online part that is Blood already; ONLINE.md is the plan for the rest. net_gen/ writes
                         its messages from the .proto file, net_tests/ compares it with the original's C++
    host/ported_net/     what is left in C++ of the online files Blood has replaced
    host/ported/         what is left in C of the services Blood has replaced
    shader/              the shader recompiler (SHADER.md)
    tests/               runs services in Blood and in the original's C, and compares
    bridge/              machine code between the two calling conventions, and the memory it lives in
    loader/              bb-blood.exe, which replaces src/probe.c
    prep/                bb-prep.exe, which prepares the game's files and runs the game; see its README
    launcher/            BloodborneBlood.exe
    win/                 the Windows calls the launcher needs
    abi_probe/           a small test of calls and faults across the languages
