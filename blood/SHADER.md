# The shader recompiler in Blood

`shader/` turns the game's GCN shaders into SPIR-V, as `gpu/shadps4/shader_recompiler` does in C++ (38,500
lines), and is measured by one thing: the same bytes come out. Read PORTING.md first; then this, `shader/ir.blood`,
`shader/unit.blood`, `shader/emit.blood`, and one finished stage (`shader/phi.blood` for a pass, `shader/t_basic.blood`
for the translator, `shader/spv_image.blood` for SPIR-V).

## State

All 402 golden shaders go the whole way from the game's code to byte-identical SPIR-V with nothing from the C++
except what their tables pointed to (`test.sh --chain`; the smallest is `000000007cde8e5f_0`). Every stage is also tested alone, on what the C++ made
until then:

| Stage | Equal of 402 | Missing |
| --- | --- | --- |
| decode, cfg | 402 | |
| translate | 402 | |
| ssa, const_prop, shared_*, clip_*, phi_simplify, inverse_ballot, intrinsics, lower_phis, structure, ssa_repair, dead_code, wave64, collect, and those that run twice | 402 | |
| tessellation, ring | 402 | |
| read_lane, buffer_format | 402 | |
| discover, flatten, patch | 402 | |
| spirv | 402 | |
| aux, the pipelines' own shaders | all 6 | |

Nothing differs anywhere: what is not there says so.

## Golden data

`S:\dev\blood-borne\.local\golden` (never into git: it comes from the game):

- `shaders/<hash>_<permutation>.shader`: 402 shaders and 6 auxiliary ones (`aux*`), captured while playing. All the
  recompiler read (`meta code profile runtime binding userdata memory flat`) and made (`out.info out.walker
  out.runtime out.binding out.spirv`).
- `stages/<name>.stages`: what the C++ recompiler left after each of its 29 stages: the program, Info and
  RuntimeInfo, besides `decode`, `cfg`, `lengths`, `resources`, `resources.9` and `spirv`.

Files are named sections of 32-bit words. The structures are written field by field in the order of
`host/ported_gpu/bb_shader_words.h`, which `shader/gen_record.blood` reads and writes; the program's form is described in
`shader/image.blood`.

More shaders: `BB_SHADER_CAPTURE=<folder>` (off by default) makes the game write each shader it translates, with what the
C++ made of it. The pipeline cache must be empty, since cached shaders are not translated. Then make the stages:

    # in the MSYS2 shell (.local/toolchain/sh.sh "..."), from the checkout
    BB_BUILT=S:/dev/blood-borne/blood bash blood/shader/ref/build.sh
    blood/out/bin/bb-shader-ref.exe <golden>/shaders --stages <golden>/stages [--only TEXT] [--dump]

`--dump` prints the C++'s program after each stage. Two shaders (`2da7fe60_0`, `42f2a521_0`) come out in another order
than in the game: there the order depended on addresses. The stages have the order Blood keeps.

## Testing

    bash shader/test.sh [--stage NAME] [--only TEXT] [--diff] [--chain] [--time N]    # Git Bash, 10 seconds

Prints how many shaders are equal for each stage, then what is missing, most frequent first. `--diff` shows the
first difference as text. A translator with opcodes missing is tested all the same: the C++'s translation stands in
for those (`Lender` in `translate.blood`), every missing opcode is listed, and `differs` means that something ported
is wrong. `--chain` uses nothing from the C++ except the flattened tables. `--time` measures the chain.

`shader/ref/coverage.py <golden> gcn|ir|small` (Python in the MSYS2 shell) lists the opcodes the shaders use, with
the number of shaders.

## Design

- **`Unit`** is one translation: inputs, what stages leave for each other, each stage's own state, outputs. It is kept
  and used again: a warm translation allocates nothing (`--time` counts). It must stay so: working
  lists are `Vec` fields of the stage's state struct, cleared and not made anew; text is built only for a failure.
- **`Ir`** is one arena. Instructions, blocks and arguments are `u32` indices; `NIL` is none. Instructions of a block
  are a linked list, so are the uses of an instruction, newest first as in the C++: several passes depend on that order.
  An index stays valid when its instruction is unlinked. Stages get `mut u: Unit`.
- **`Value`** is a type bit and 64 bits: an instruction, a constant or a register. `imm`, `immf`, `val`, ...
- **Emitting**: `u.ir.at(block, before)`, then `u.ir.fadd(a, b)` and so on, or `u.ir.emit(op.X, [...])` for an
  instruction with no choice of type. Nested calls evaluate left to right, as clang does; where C++ gives arguments
  names first, do the same, since the order of instructions is compared.
- **Tables** (`gen_*.blood`: opcodes of both kinds, SPIR-V numbers, enums, records) are written by `shader/ref/gen.py`
  from the C++ `.inc` and header files. Never edit them.
- **Errors**: `fails { Missing }` with a text that names the piece. Where C++ asserts, and where something is not
  ported, fail; never guess. Emitters use `ir.miss("...")` instead, which the driver turns into the failure after the stage,
  so that they need no `?`. In the game a `Missing` hands the shader to the C++.
- **Order**: where C++ iterates over a hash map or sorts by address, `shader/ref/replay_*.h` gives the reference a fixed
  order. SPIR-V's capability list comes from a `std::unordered_set`; `SpvSet` in `spv.blood` has its order.
- **SPIR-V**: `Spv` has a stream for each section and gives ids in the order of the C++, hence the same bytes.

One flat namespace: private helpers start with their file's name (`phi_fold`). Stages follow in `Unit.run`.

Speed: on 402 shaders the stages take about 350 to 380 ms the first time and 143 ms warm (`--time 5`), the whole C++ 490 to 780 ms. `ssa` is the largest.

## What this game uses

181 vertex, 178 fragment, 34 compute, 4 tessellation evaluation, 3 tessellation control and 2 geometry shaders.

- 154 GCN opcodes of about 900: 83 vector arithmetic, 21 scalar arithmetic, 21 buffer and image, 7 data share,
  8 scalar memory, 11 flow, 3 interpolation, export. Port these, and others only where they come for free (a comparison
  with another sign, say); the rest stays `unknown`.
- 134 IR opcodes after translation, 130 at the end, of 416.
- Stages that never change anything here: clip_distance, fp64, shared_simplify, shared_storage, ssa_repair,
  shared_barrier, wave64, interp_integer. They are ported where short, else fail when they would have work.
- Never used: direct memory access (`uses_dma`), 64-bit atomics, image atomics, float buffer atomics, doubles.

The capture is what was played so far. A shader with something else must fail with `Missing`, not come out wrong.

## The parts

Each part has files nobody else changes. The stubs are there with their final signatures and are called already.
A helper several parts could use goes into your own file; a mistake in a shared file (`ir`, `emit`, `unit`, `t_operand`,
`convert`, `spv*.blood` of the finished backend, `test.blood`) is fixed in a commit of its own. "Done" is: no
`differs`, nothing of the part under missing, `blood check` passes, no allocations of its own in a warm run, not slower than the C++.

C++ sources are in `gpu/shadps4/shader_recompiler/`.

**1. Scalar arithmetic, lanes, formats: done.** `t_scalar.blood`, `lane.blood` (read_lane), `buffer_format.blood`.
From `frontend/translate/scalar_alu.cpp`, `ir/passes/{readlane_elimination_pass,lower_buffer_format_to_raw}.cpp`: 1,100
lines. All opcodes the C++ has, not only the 21 of this game; S_BITCMP on 64 bits is `Missing`, since the C++ stops there.
Beyond the golden shaders, compared with the C++ on golden ones with changed code: 776 scalar instructions, 364 buffer
formats, 299 control flows with lanes written and read.
Test: `--stage translate`, `read_lane`, `buffer_format`.

**2. Vector arithmetic: done.** `t_vector.blood`. From `frontend/translate/vector_alu.cpp`: 2,050 lines. All opcodes the
C++ has, of which this game uses 83; 3,135 instructions compared with the C++ in the same way. Never compared, because
the C++'s decoder does not know them: V_ADD3_U32, V_LSHL_ADD_U32, V_AND_OR_B32 and their like, V_{MIN3,MAX3,MED3}_F16,
shifts of 16 bits. Test: `--stage translate`.

**3. Memory instructions: done.** `t_memory.blood`, `t_share.blood`. From `frontend/translate/{vector_memory,data_share}.cpp`:
1,100 lines, 28 opcodes (buffers, images, LDS, append and consume, quad swizzle). `Unit.scratch_vgpr` is there. About 500
lines. Test: `--stage translate`. Atomics on 64 bits and on floats stay unknown: no golden shader has them.

**4. Resources: done.** `discover.blood`, `patch.blood`. From `ir/passes/{resource_discover_pass,resource_patching_pass}.cpp`,
`resource_pass.h`, `resource.h`. The golden shaders have none of the descriptors' special forms, no images with samples,
FMasks, number conversions, offsets or atomics; those were compared with the C++ on 6,268 golden shaders with changed
instructions and descriptors, up to this stage. `sharp.blood` has V# and T#, `patch.blood` S#.
Test: `--stage discover` (compares the list too), `--stage patch` (gets the C++'s list and flat table).

**5. Tables: done.** `flatten.blood`, `x86.blood`. From `ir/passes/{flatten_extended_userdata_pass.cpp,srt.h}`
and the value numbering it uses: 1,000 lines. Makes the list of pointers to follow, offsets in the instructions, and
`u.walker`, the machine code C++ runs before draws, byte for byte as Xbyak writes it (the test compares it with
`out.walker`). For `memory.live` the pass does the same walk itself and fills `u.flat`; null and bad pointers read as zeros.
Where the C++ sorts by a block's address, the reference has blocks in the order
they were made. Test: `--stage flatten`, and `blood test shader/flatten_tests.blood` for arithmetic on offsets and tables in tables,
which the golden shaders hardly have. Those were also compared with the C++ on golden shaders with changed instructions.
In the game (`BB_SHADER_BLOOD=2`, empty cache) the tables filled from live memory equal the C++'s for every shader. With
`BB_READBACKS=2`, the only setting that locks pages the GPU wrote, `guest_page` (`memory.blood`) read 300 pages and none was
locked: the game keeps no tables there so far. Its way through a locked page ran only in a test by itself, with a page
that a fault handler unlocks and fills.

**6. Tessellation and geometry: done.** `tess.blood`, `lower.blood` (ring of a geometry shader), `copy_shader.blood`,
`spv_stages.blood`. From `ir/passes/{hull_shader_transform,ring_access_elimination}.cpp`, `frontend/copy_shader.cpp`,
`frontend/tessellation.h`, and these stages' cases in `backend/spirv/{spirv_emit_context,emit_spirv,
emit_spirv_context_get_set,emit_spirv_special}.cpp`: 1,500 lines. About 800 lines.
Test: `--stage tessellation`, `ring`, and `spirv` (stages 1 to 4). Only 9 shaders: read the C++ with care.
The golden ones are quads whose hull shader leaves the control points as they are, and points that become triangle strips.
Ported but never compared: hull shaders that write control points, isolines, triangles, other primitives of a geometry shader.

**7. The rest of SPIR-V: done.** `spv_motion.blood`, `spv_atomic.blood`, `spv_lib.blood`, `spv_aux.blood`. From
`motion_{storage,varyings}.h`, the motion parts of `backend/spirv/{spirv_emit_context,emit_spirv_special}.cpp`,
`emit_spirv_{atomic,shared_memory,quad_rect,discard_frag}.cpp`, `DefineFunctions`: 1,400 lines.
Test: `--stage spirv`, `--stage aux`. What no golden shader has was compared with the C++ on about 1,300 golden shaders with
changed instructions, settings and profiles, and 210 auxiliary ones: motion vectors in storage buffers, shared memory, most
atomics, direct memory access, packed floats, AMD's cube instruction, kinds 1 and 3. `Missing`, as in the C++: append,
consume, increment and decrement of images.

**8. The connection: done.** `entry.blood`, `host/ported_gpu/{bb_shader_blood,vk_pipeline_cache,emit_spirv_quad_rect,
emit_spirv_discard_frag}.cpp`. Below. Test: the game, by `game.sh`, with an empty pipeline cache.

1 to 7 do not wait for each other. The order in which they help the chain most: 2, 1, 3, 4, 5.

## The connection

`PipelineCache::CompileModule` is the only place that translates, on the GPU's thread. `host/ported_gpu/vk_pipeline_cache.cpp`
cuts it out of the original and gives its shaders to `BbShader::Translate` (`bb_shader_blood.cpp`):

1. C++ writes the inputs as sections, as in the golden files without `memory` and `flat`, and calls `bb_shader_translate`
   (`shader/entry.blood`). Blood has no globals: C++ keeps the number of the `Unit` that `bb_shader_open` gave it.
2. Blood runs `Unit.load`, sets `memory.live`, then `Unit.translate_all`, and keeps an answer of sections `out.info`,
   `out.flat`, `out.runtime`, `out.binding`, `out.walker`, `out.spirv`, or `missing` with the text. `bb_shader_answer` copies it out.
3. C++ reads them back with the same `Fields`, registers the walker with `RegisterWalkerCode` (the pipeline cache does so
   for cached shaders) and calls `RefreshFlatBuf`. `StageSpecialization` and the cache go on as they are.

The pipelines' own small shaders take the same way, from `emit_spirv_{quad_rect,discard_frag}.cpp` with their one public
function cut out.

`BB_SHADER_BLOOD` chooses: `1` (the default) Blood, and the C++ for what is missing, with one log line for each missing
piece; `0` the C++; `2` both: the C++'s result is used, and a difference in SPIR-V, Info, flat table, runtime, binding or
walker is logged with the shader's hash ("differs in Blood"). From an empty cache `2` names the two shaders whose order
depends on addresses in the C++ (`2da7fe60_0`, `42f2a521_0`, above) and nothing else. `BB_SHADER_CAPTURE` makes `1` a `2`, so that golden files are always the C++'s.

In the game, from an empty cache (title, loading, the clinic; 340 to 396 shaders, the PC busy with other work): Blood 329
and 441 ms, the longest shader 106 and 140 ms; the C++ 732 and 1,045 ms, the longest 184 and 249 ms. All shader and pipeline
work on the GPU's thread: 585 and 750 ms with Blood, 1,049 and 1,379 ms with the C++.

A line "Shaders: ... by Blood in ... ms, ... by C++ in ... ms" says what the translations took. The C++ goes when `missing`
has been quiet for a play through.

`gpu/` is as in the original port, so `BB_SHADER_BUILD` is what it was in 0.1.4 (`7cf37e566be767f8`), and players keep
their pipeline caches: the same bytes come out of both. When Blood's shaders change on purpose, the cache has to be told.
