# Porting the graphics to Blood

What is left in C++ is `gpu/`: 70,000 lines of our and shadPS4's code without the shader recompiler, which is Blood
(SHADER.md). 7,300 of them are optional upscalers and frame generators, about 6,000 can never be reached by this game, and
of the rest somewhat more than half the code ran in a scripted game. This file says what the pieces are, how one is moved, and in what order. Read `PORTING.md` first; its rules
hold here too, above all: the C++ in `gpu/` stays unchanged.

**In short.** The graphics need not move in one jump. A piece is one or more C++ files, and Blood can replace a single
function of a file while the rest stays C++ and both work on the same objects. So all pieces below can be worked on at the
same time; only their last step, dropping the C++ objects, has an order.

## Working already

| | |
|---|---|
| `vk/` | Vulkan for Blood: 191 structures, 172 functions, 1,355 constants, made from vk.xml by `vk/gen.py`; VMA |
| `vk_smoke/` | opens the device without a window, fills a buffer with a compute shader, checks 65,536 values |
| `gpu/device.blood` | the game's own device and allocator for Blood: `gpu.device()`, `gpu.allocator()`, `vk.cmd_...` |
| `gpu/tiling.blood`, `gpu/regs.blood` | whole files moved: `amdgpu/tiling.cpp`, `amdgpu/regs.cpp`. No C++ calls them any more, so they have no glue |
| `gpu/queues.blood`, `gpu/pm4.blood`, `gpu/graphics_packets.blood`, `gpu/compute_packets.blood`, `gpu/fences.blood`, `gpu/draw_prep.blood` | whole files moved: `amdgpu/liverpool.cpp`, `vk_draw_prep.cpp`. Pipelines and the rasterizer are called directly |
| `gpu/files.blood`, `gpu/cache_storage.blood` | whole files moved: `video_core/cache_storage.cpp`, `common/`: `io_file`, `path_util`, `string_util`, `thread`, `error`. Only naming a thread is still called from C++ (`thread.cpp`); `string_util` has no caller left |
| `gpu/settings.blood`, `gpu/pc_menu.blood` | whole files moved: `shim/bbport_settings.cpp`, `shim/bbport_pc_menu.cpp`; the C++ of FSR 4 and frame generation reads the settings in Blood's memory. `bbport_toggles.h` and `bbport_pc_fsr.h` are only headers and stay while C++ includes them |
| `gpu/video.blood` | whole files moved: `core/libraries/avplayer/`, `videodec/video_utils.cpp`; FFmpeg is called through its DLLs, by nothing else in the program |
| `gpu/pipelines.blood`, `gpu/shader_hle.blood` | whole files moved: `vk_graphics_pipeline.cpp`, `vk_compute_pipeline.cpp`, `vk_pipeline_common.cpp`, `vk_shader_hle.cpp`. They use the first 0x1000 bytes of `V_PIPELINES`; piece 20 begins behind |
| `gpu/pipeline_*.blood` | whole files moved: `vk_pipeline_cache.cpp`, `vk_pipeline_serialization.cpp`. Shaders go straight to `shader/`. The rasterizer calls it directly: `gpu.pcache_graphics(prepared, vertex_sgpr, instance_sgpr)`, `gpu.pcache_compute()`, `gpu.pcache_note_frame()` and `gpu.pcache_note_stale()`. Not moved: shader patches and shader collection, which this game's settings never turn on |
| `gpu/presenter.blood`, `gpu/present_draw.blood`, `gpu/swapchain.blood`, `gpu/passes.blood`, `gpu/low_latency.blood` | whole files moved: `vk_presenter.cpp`, `vk_swapchain.cpp`, `host_passes/pp_pass.cpp`, `host_passes/fsr_pass.cpp`, `vk_low_latency.cpp`. Everything is called directly |
| `gpu/world.blood` | makes the renderer's objects when the game starts, in Blood's memory: the device, the schedulers, the runtime, the rasterizer with the caches, the scene's targets, motion and the upscaler. The tests' C++ classes have their constructors here, too (`gpu_tests/glue/`) |
| `gpu/overlay*.blood` | whole file moved: `shim/bbport_overlay.cpp`. ImGui and its Vulkan backend stay C++, called by the `bb_gpu_ui_...` functions of `host/ported_gpu/overlay.cpp` |
| `gpu/motion.blood`, `gpu/object_motion.blood`, `gpu/camera_motion.blood`, `gpu/scene_targets.blood` | whole files moved: `vk_object_motion.cpp`, `vk_camera_motion.cpp`, `vk_scene_targets.cpp` |
| `gpu/start.blood` | whole file moved: `shim/bbgpu.cpp`: the settings, the window's thread, the presenter and video out, in this order. It also puts the addresses of what the runtime asks (pad, sound, text dialog, trophies, the game's menu) into the table of `runtime/graphics.blood`, as the `runtime` package cannot call `gpu`. |
| `gpu/window.blood`, `gpu/mouse*.blood`, `gpu/prompts.blood`, `gpu/prompt_icons.blood`, `gpu/video_out.blood`, `gpu/flip_stats.blood`, `gpu/frame_rate.blood`, `gpu/equeue.blood`, `gpu/gnm.blood`, `gpu/hang.blood`, `gpu/write_log.blood`, `gpu/frame_capture.blood` | whole files moved, without glue but for the font (`prompts.cpp`) |
| `gpu/upscaler*.blood` | whole file moved: `renderer_vulkan/vk_temporal_upscaler.cpp`. FSR 3.1 stays C++, called through the functions of `host/ported_gpu/upscaler_sdks.h`; the rest of the renderer is called directly. Its test runs by itself: `./gpu-tests.exe ../ref/bbgpuref.dll upscaler` |
| `gpu/fsr4*.blood` | whole files moved: `vk_fsr4.cpp`, `vk_fsr4vk.cpp`, `fsr4vk_post.cpp`, `vk_fsr411_native.cpp`, `vk_fsr412_driver.cpp`, `fsr411/fsr411.cpp` and `gpu/fsr411_dx12/`. The C of `third_party/fsr-vulkan` (v07) stays and is called through `host/ported_gpu/vk_fsr4.cpp`; AMD's DLLs and fsr4vk's are called directly. v07 and fsr4vk are tested with the real files (`BB_FSR4_DIR`, `BB_FSR4VK_DIR`). What needs an AMD card has only ever run on stand-ins for AMD's DLLs, but with real memory and fences shared between Vulkan and DirectX 12: 4.1.1 on DirectX 12, 4.1.2 on both, the replay. See `gpu_tests/fsr4/make.sh` |
| `gpu/dlss.blood`, `gpu/frame_gen.blood`, `gpu/frame_gen_make.blood`, `gpu/fg401*.blood` | whole files moved: `vk_dlss.cpp`, `vk_frame_generation.cpp`, and `fg401_dx12/` with AMD's ML-FG on DirectX 12. Foreign code stays what it is: FSR 3.1's library (C functions), `bbport_dlss.dll` (`gpu/dlss_bridge`, built apart, never part of this program) and AMD's DLLs, both loaded when they are there. Only FSR 3.1 can really run on the PC this was written on; the others were tested with DLLs that are made up: `gpu_tests/frame_gen.sh` |
| `gpu/buffers.blood`, `gpu/arena.blood`, `gpu/dirty.blood`, `gpu/ranges.blood`, `gpu/copies.blood`, `gpu/faults.blood` | whole files moved: `buffer_cache/`: `buffer_cache.cpp`, `fault_manager.cpp`, and what C++ had in the headers `memory_tracker.h`, `region_manager.h`, `range_set.h`. `gpu/buffers_outside.blood` has the calls that the test replaces |
| `gpu/rast_state.blood`, `gpu/rast_pipe.blood`, `gpu/rast_memory.blood`, `gpu/rast_clears.blood`, `gpu/indirect_guard.blood` | whole file moved: `vk_indirect_guard.cpp`. From `vk_rasterizer.cpp` (piece 22b): the dynamic state of a draw, the draw pipe's packets, drains and pending writes, submissions, fills and copies, faults and mapped memory, clears, resolves and copies by themselves, markers. Not seen in the scripted game, only tested or read: resolves, copies between depth buffers, fills by the GPU, GDS. `BB_PIPE_VERIFY=1` checks the registers of the packets in the game |
| `gpu/rasterizer.blood`, `gpu/rasterizer_bind.blood`, `gpu/rasterizer_targets.blood`, `gpu/rasterizer_says.blood` | `vk_rasterizer.cpp` (piece 22a), so nothing of that file is linked any more: draws and dispatches, their targets, buffers, textures, samplers, vertex inputs and passes. They call the scheduler, runtime, caches, pipelines and upscaler in Blood directly. The test needs a `bbhost.dll` of its own: see `gpu_tests/rasterizer.blood` |
| `gpu_tests/` | Blood and C++ on the same input in one process, compared and timed |
| `tools/cut.py`, `tools/layout.py` | leave functions out of a C++ file; where the fields of a C++ class are |

The game runs with all of this: PASS in `game.sh`, the picture right, 108 FPS, worst frame 96 ms. That it is no slower
than before is all this says: the same script gave 87 FPS for the C++, and other programs were running each time.

## How a piece moves

**1. The Blood side**, `gpu/x.blood`: functions on addresses, `@c_fn("bb_gpu_x_...")` for those C++ calls, an `XOwn`
service with their addresses and `x_ports()`. Two lines in `gpu/all.blood`. Variables are constants in the piece's block
of `gpu/memory.blood` (all blocks are given out there).

**2. The glue**, `host/ported_gpu/x.cpp`. `BLOOD(result, gpu_x, (parameters))` declares a function that Blood gives by
this name. Then either

- *the whole file*: define every function the original defines (`vk_semaphore.cpp`). The glue is linked before
  `libbbgpu.a`, so the linker leaves the original's object alone. "duplicate symbol" means that one is missing.
- *some functions*: name them in `// CUT` lines, include the rest, define those named (`vk_instance.cpp`):

      // CUT video_core/renderer_vulkan/vk_instance.cpp: Instance::Instance(Frontend::WindowSDL& window, s32 physical_device_index,
      #include "port_gpu.h"
      #include "cut/vk_instance.cpp"

  The glue is then in the original's translation unit and can also reach its `static` functions. This is the way for
  every large file: a function, a build, a game, a commit.

`quick.sh` compiles again what is older than itself or than anything of ours it includes (`tools/old.py`).
`quick.sh` and `CMakeLists.txt` find glue files and their compiler flags by themselves. Only one glue file can cut a given
original; two people on one file means two commits after each other.

**3. The objects.** While C++ still uses a class, its objects keep C++'s layout and Blood works on them by address. The
offsets, private fields too, come from the compiler: write the classes into `gpu/layouts/x.txt` and run
`python tools/layout.py gpu/layouts/x.txt` for `gpu/layout_x.blood`. A class belongs in one list; look before adding.

- Functions in headers are compiled into every C++ file that uses them and go on working. Blood writes its own version.
- `std::vector` is begin, end, end of room, and can be read and written in place. `gpu/vector.blood` makes it grow.
  Other containers (`unordered_map`, `robin_map`, `deque`, `small_vector`, `std::function`) are not touched from Blood:
  if only the moved code uses one, Blood keeps its own and leaves C++'s empty; otherwise a small C++ function in the glue
  does the lookup.
- `std::mutex` is a Windows `SRWLOCK` and `std::condition_variable` a `CONDITION_VARIABLE` (this libc++ is built for
  Windows threads); `std::atomic` is a plain word (`guest.add64` and so on). Take C++'s lock by its address with
  `AcquireSRWLockExclusive`; do not put a lock of Blood's beside it.
- Thread locals (`Rasterizer::stage_regs`, `BindHelper::on_helper`, about 20) have no address Blood can know: a getter in
  the glue, called once at the entry, not in the loop.
- `Scheduler::DeferOperation` and friends take C++ lambdas: a glue function that takes a Blood function and up to 4 words.
- A C++ exception must not cross Blood. Where the original catches one, look what throws it: Vulkan's become a check of the result.
- When the last C++ user is gone, the object becomes Blood's own structure and the layout list goes.

**4. Blood calls C++**: an `extern "C"` function in the glue, its name in `host/bbhost.def`, a line in the piece's own
`extern service`. **C++ calls Blood**: `BLOOD`. When two pieces that call each other are both Blood, their calls become
direct; whoever is second does it.

A piece whose neighbours a test makes up has a *door*: the address of a table of functions, or of one function, in its
block of variables (`VO_WORLD`, `UP_PLACES`, `WINDOW_DOORS`, `PROMPTS_MAPPED`, `GNM_DOORS`). In the game it is 0 and Blood calls
Blood; `gpu_tests` puts its own there. The tables' types are in `gpu_tests/ref`. What only the tests still call through
the C++ classes is in `gpu_tests/glue`, which `quick.sh` links with `BB_GPU_OBJECTS`.

**5. Test**, in this order:

- *Pure functions*: `gpu_tests/x.blood` with the doors into the original in `gpu_tests/ref/x.cpp`; every input if there
  are few, else random ones. Time what runs more than 1,000 times a frame.
- *What needs a device*: the same way. `Vulkan::Instance(index, validation)` opens one without a window, and
  `tests/test_scene_resolution.cpp`, `test_camera_motion.cpp`, `test_indirect_guard.cpp` show how to build a scheduler and
  a runtime around it. Record with both sides, read back, compare the bytes, with the validation layer on.
- *What has a state* (caches, trackers): the same random series of calls on both, and after each the answers and the
  state must agree.
- *The game*: `game.sh`, PASS and the picture right. Its FPS vary by 20 percent with what else the PC does, so it
  shows only large losses; judge speed by `gpu_tests`. "ended before the title" with a `run.log` that lacks
  "Loader: written in Blood" means that the PC was too busy, not that the piece is broken: run it again.

`gpu_tests` takes three lines in `gpu_tests/main.blood` per piece.

    # in blood/, after the exports of PORTING.md
    (cd .. && $MAIN/.local/toolchain/sh.sh "BB_BUILT=$BB bash blood/host/quick.sh")          # out/bin/bbhost.dll
    (cd .. && $MAIN/.local/toolchain/sh.sh "BB_BUILT=$BB bash blood/host/quick.sh gpuref")   # out/ref/bbgpuref.dll
    blood build gpu_tests.main -o out/bin/gpu-tests.exe --release    # for times add: --lto thin
    (cd out/bin && ./gpu-tests.exe ../ref/bbgpuref.dll x)

## Vulkan

**Calling.** Vulkan's functions are in a table at a fixed address (`vk.TABLE`), and `vk.cmd_draw(cb, ...)` is one load and
one indirect call, as Vulkan-Hpp does it. Device functions come from `vkGetDeviceProcAddr`, past the loader. Optional ones
are asked for with `vk.has(vk.AT_...)`. The table is filled when C++ has made the device; both sides then use one device,
one queue and one allocator.

**Structures** are Blood structures with C's layout, defaults filled in, `s_type` too. A C check of every size, offset and
constant against the real header (`gen.py --check`) passes. A thread keeps a `vk.Scratch` for them: `put` copies one in and
returns its address, `reset` forgets all, nothing is allocated. A missing structure: add its name to the list in `gen.py`,
run it, commit the result.

**VMA** stays C++; Blood calls 13 `vma...` functions exported by `bbhost.dll` (`vk/vma.blood`).

**Errors.** `vk.check(result, "what")` ends the game with the result's name. What the original handles itself
(out of memory, device lost, swapchain out of date) is compared by hand.

**Cost**, on this PC (RTX 3070):

| | |
|---|---|
| calls in a frame, in the clinic | 5,087, of 72 different functions; about 680 draws and 92 dispatches |
| the most frequent | vkCmdBindPipeline 774, PushConstants 769, SetVertexInputEXT 679, BindVertexBuffers 669, Draw 341, DrawIndexed 337, SetDepthBounds 270, PipelineBarrier2 202, SetScissorWithCount 170, BeginRendering 140, CopyBuffer 111 |
| a call from Blood, without the driver's work | 1.3 ns, so 7 µs a frame |
| vkCmdPushConstants | 7.7 ns |
| vkCmdPipelineBarrier2 with its two structures | 247 ns, nearly all of it the driver |

## Hot paths

Measured with counters in a scripted game, per frame:

| | times a frame |
|---|---|
| register packets (command thread, scanner, 8 workers) | 19,400 |
| packets on the command thread | 11,300 |
| surface format lookups | 930 |
| `ObtainBuffer` | 760 |
| `GetProgram` | 760 |
| `FindTexture` | 290 |
| page faults of the game's writes | 17 |
| tiling and detiling | 2, on the GPU: the CPU only works out sizes |

The packet reader was the test: 280 draws with 26 packets each, random contents. **Blood 15.1 ns a packet, C++ 14.9 ns**
(second run 15.8 and 15.6), with 2,000 random command buffers giving equal registers, dirty bits and checksums. The detiler
is a compute shader and not a hot path of the CPU.

What it takes: `guest.r32`/`w32` on addresses, `@inline` for small functions, `@overflow(wrap)` on the function, no `Vec`,
`str` or closure in the loop. Between C++ and Blood nothing is inlined: a crossing costs about 2 ns, so cross per draw or
per packet, not per register. Move a loop together with what it calls.

## The pieces

Lines are the original's, headers included; *ran* is the share of its code that ran in the scripted game. Difficulty: 1 easy,
2 needs care, 3 threads or caches with consequences everywhere. **All pieces of a wave can run at the same time**: no two
share a C++ file, a Blood file, a glue file or a block of variables. What they share is one line each in `gpu/all.blood`,
`gpu_tests/main.blood` and `host/bbhost.def`.

### Wave 1: the edges

Closed pieces with few functions towards the rest. None needs another.

| piece | C++ files | lines | ran | what C++ keeps calling | test | |
|---|---|---|---|---|---|---|
| **1 formats** | `amdgpu/pixel_format`, `vk_liverpool_to_vk`, `common/number_utils` | 2,250 | 39% | ~40 pure functions, used by 10 files | every input, both sides; format support comes from the device, as an argument | 1 |
| **2 gnm** | `gnmdriver.cpp`, `gnmdriver_init.h` | 4,240, of which **1,400** are wanted | 30% | 4 functions; it calls liverpool 4, presenter 2, low latency 2 | command buffers written by both, byte for byte | 1 |
| **3 equeue** | `kernel/equeue` | 860 | 30% | 5 from gnm, 3 each from videoout | `tests/`, like the semaphores | 2 |
| **4 video out** | `videoout/driver`, `video_out`, `buffer.h`, `bbport_frame_rate`, `flip_tail`, `present_pacing` | 2,420 | 56% | 2 from gnm; it calls presenter 5, low latency 8, equeue 3 | vectors of `tests/test_frame_rate`, `test_flip_tail`, `test_present_pacing`; the flip thread in the game | 2 |
| **5 files** | `cache_storage`, `common/io_file`, `path_util`, `string_util`, `thread`, `error` | 2,070 | 33% | 9 from serialization, 3 each from pipeline cache and recompiler | cache files written by one and read by the other | 1 |
| **6 pages** | `page_manager`, `spin_lock`, `recursive_lock`, `range_lock`, `signal_context` | 970 | 87% | 4 from buffers, 3 from rasterizer, 2 from textures; it calls the rasterizer 4 times | same calls from several threads, then the pages' protection by `VirtualQuery` | 3 |
| **7 prompts** | `bbport_prompt_icons`, `bbport_prompts` | 1,120 | 84% | 3 from window, 1 from textures | `tests/test_prompt_icons` | 1 |
| **8 copying, watching** | `bbport_copy`, `hang`, `hang_snapshot`, `write_log`, `process_memory`, `command_buffers` | 1,110 | 36% | copy 3 each from buffers and scheduler | random overlapping copies against `memcpy`; time it | 2 |
| **9 settings** | `bbport_settings`, `pc_menu`, `toggles`, `pc_fsr` | 1,630 | 21% | the settings structure, read by 14 files: keep its layout | settings files read and written by both | 1 |
| **10 window** | `window`, `mouse`, `bloodborne_cam`, `sdl_window.h`, `pad_use` | 1,540 | 22% | 8 from `bbgpu.cpp`; it calls overlay 5, prompts 3 | camera arithmetic by numbers, the rest in the game | 2 |
| **11 video** | `avplayer/`, `video_utils` | 3,090, 16 of its 27 imports are wanted | 1% | only its registration | the player's calls on a film made by ffmpeg, never the game's; FFmpeg stays a C library | 2 |
| **12 device** | `vk_instance`, `vk_platform`, `vk_checkpoints`, `vk_shader_util` | 2,720 | 70% | ~110 getters in the header that read fields: fill the same fields | equal fields after both opened the device | 2 |

### Wave 2: the core

Rasterizer, texture cache, buffer cache, runtime and scheduler call each other in a circle and share objects. They cannot
be cut apart as C, but they can be moved function by function behind `CUT`, each in its own files. They also can start now;
they are a second wave only because the first is easier, and people learn on it. The order below is by dependence: who
starts at the top finds the fewest calls back into C++.

| piece | C++ files | lines | ran | towards the others | test | |
|---|---|---|---|---|---|---|
| **13 ground** | `vk_semaphore`, `vk_resource_pool`, `vk_barrier_tracker`, `vk_staging_buffer_pool`, `buffer_cache/buffer` | 1,860 | 90% | called by nearly all, calls only instance and scheduler ticks | barrier tracker: random accesses, equal barriers. Pools: random use with a device | 2 |
| **14 image values** | `image`, `image_info`, `image_view`, `sampler`, `host_compatibility`, `tile_manager`, `tile.h`, `types.h` | 2,550 | 83% | 16 from textures, 9 from rasterizer | `image_info`, `sampler`: pure, by registers. Tiling: random images both ways, bytes equal | 2 |
| **15 scheduler** | `vk_scheduler`, `vk_draw_pipe`, `vk_bind_helper`, `vk_constant_ring`, `vk_gpu_profiler` | 2,330 | 76% | 11 from presenter, 9 from rasterizer, 4 to 6 from ten more; half of it is header code | dynamic state: same setters, same Vulkan calls through a recording table | 3 |
| **16 runtime** | `vk_runtime`, `blit_helper` | 1,550 | 39% | 12 from rasterizer, 6 from textures; needs 13, 14 | copies and clears with a device, bytes equal | 2 |
| **17 buffers** | `buffer_cache`, `fault_manager`, `memory_tracker`, `range_set`, `region_manager` | 2,820 | 64% | 13 from rasterizer, 2 from textures; it calls pages 4 | trackers and range sets: random series, equal state. `ObtainBuffer` timed | 3 |
| **18 textures** | `texture_cache`, `multi_level_page_table`, `lru_cache`, `slot_vector`, `object_pool` | 2,830 | 67% | 16 from rasterizer, 4 from presenter, 2 from videoout | page table and lists: random series. `FindTexture`: in the game | 3 |
| **19 pipelines** | `vk_graphics_pipeline`, `vk_compute_pipeline`, `vk_pipeline_common`, `vk_shader_hle` | 1,620 | 82% | needs 1; reads the recompiler's `Info` | equal creation structures for the keys in a pipeline cache | 2 |
| **20 pipeline cache** | `vk_pipeline_cache`, `vk_pipeline_serialization` | 2,500 | 59% | 6 from rasterizer, 5 calls into the recompiler: **agree with that agent on `Info`, `Program` and the cache format, and go last of the two** | caches written by one, read by the other | 3 |
| **21 commands** | `liverpool`, `vk_draw_prep`, `pm4_cmds.h` | 4,060 | 64% | it calls rasterizer 18; `gnm` calls it 4 times | registers: done. Packets: a rasterizer that only notes its calls, for both | 3 |
| **22a rasterizer: binding** | `vk_rasterizer`, functions that bind resources and state for a draw | ~2,300 | 73% | needs 13 to 19 for speed | the game | 3 |
| **22b rasterizer: the rest** | clears, resolves, memory notices, GDS, draw pipe; `vk_indirect_guard` | ~2,400 | 73% | after or before 22a, one glue file: **not at the same time** | `tests/test_indirect_guard`; the game | 3 |

`liverpool.cpp` ran its three queues as C++ coroutines that yield in one macro, when a wait is not over. Blood has an
explicit state instead: position in the buffer, a stack of the indirect buffers, and a step function that returns
"waiting" (`gpu/queues.blood`).

### Wave 3: the picture

| piece | C++ files | lines | ran | note | |
|---|---|---|---|---|---|
| **23 presenter** | `vk_presenter`, `vk_swapchain`, `pp_pass`, `fsr_pass`, `vk_low_latency` | 3,620 | 54% | swapchain, passes and low latency are closed and can go in wave 1; the presenter calls 14 files | 2 |
| **24 motion** | `vk_camera_motion`, `vk_object_motion`, `motion_history`, `vk_scene_resolution`, `ui_composition` | 2,310 | 43% | good tests exist for each | 2 |
| **25 upscaler** | `vk_temporal_upscaler` | 2,920 | 31% | what ran is TAA and the plain path; the rest is reached by the settings of wave 4 | 2 |
| **26 overlay** | `bbport_overlay` | 2,110 | 18% | menu and messages through imgui, 109 of its functions: keep imgui as a library behind C wrappers | 2 |
| **27 the last glue** | `bbgpu.cpp`, `vk_frame_capture` | 830 | 65% | what starts all this; then `bbhost.dll` holds only libraries | 1 |

### Wave 4: optional, 7,270 lines

FSR 4 in four versions, FSR 4.1.1 on DirectX 12, DLSS, three frame generators (`vk_fsr4*`, `fsr411*`, `vk_dlss`,
`vk_frame_generation`, `fg401_dx12`). All off in the scripted game, all drivers of foreign SDKs, most useless without a
certain graphics card. All are Blood now, see `gpu/fsr4*.blood`, `gpu/dlss.blood` and `gpu/frame_gen*.blood` above; what
needs a card or a DLL that is not here was only tested with made-up DLLs.

### Who can start now

Twelve in wave 1 plus 13, 14, 15, 17, 18, 24. With fewer hands: 1, 2, 5 and 13 first (they are the ones others call), then
6, 14, 17. Do not start 20 before the recompiler's data structures are settled, nor 22 before 13 to 19 are mostly there,
because its loops cross into all of them. All games on this PC are one queue: test with `gpu_tests`, play once per commit.

## Not to be ported

*Never built*: `common/assert.cpp`, `common/logging/log.cpp` (`shim/` has its own), `common/ntapi`, `discord_rpc_handler`,
`key_manager`, `memory_patcher`, `stb`, `aes.h`, `sha1.h`, `video_core/renderdoc.cpp` (stubs in `bbgpu.cpp`).

*Built, never called*: `common/native_clock`, `common/rdtsc`, `uint128.h`; in `io_file` everything but open, read, write,
size and close; in `equeue` the timers, user events and `kevent` (the game imports create, delete and wait; gnm and video
out add their own events); vblank events, `GetVblankStatus`, `ColorSettings`, `WaitVblank` in `video_out`.

*Not importable by this game*: 204 of gnmdriver's 254 functions, 22 of video out's 30, 14 of equeue's 17, 11 of the
player's 27. The import table is fixed, so these are dead whatever the player does. Of gnmdriver 50 functions with
820 lines and the tables of `gnmdriver_init.h` they use remain.

*Built, not seen in the scripted game, which only walks and fights in the clinic*. Port these, late, and say in the commit
that they are untested, or leave them `CUT`-free in C++:

- memory pressure: `BufferCache::ReleaseChunk`, `ReleaseIdleChunks`, `PutBackReleased`, `KeepFaultedRange`,
  `TextureCache::ReclaimMemory`, `DownloadImageMemory`, `UnmapMemory`, `Image::RetryAllocation`, `Scheduler::RetireChunk`
- multisampled copies: `BlitHelper` nearly whole, `Runtime::ResolveImage`, `CopyDepthStencil`, `Rasterizer::Resolve`
- shaders that read memory by address: `FaultManager`, `SynchronizeDmaBuffers`, `GetBdaPageTableBuffer`
- building shaders and pipelines anew: the scripted game had them in its cache
- losing the device, resizing the window, HDR, checkpoints, the GPU profiler, screenshots, frame capture

GLSL in `host_shaders/` is compiled to SPIR-V at build time and stays as it is.

## How these numbers were made

*Ran*: `bbgpu` built with clang's coverage, one `game.sh` of 40 s from the usual save. Calls a frame: the same counters
against the count of `Presenter::Present`; Vulkan's by counting functions put into Vulkan-Hpp's table. Who calls whom:
symbols of the object files, so code in headers does not show.
