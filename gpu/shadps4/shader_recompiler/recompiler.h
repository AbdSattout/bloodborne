// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/object_pool.h"
#include "shader_recompiler/ir/passes/resource_pass.h"
#include "shader_recompiler/ir/basic_block.h"
#include "shader_recompiler/ir/program.h"

namespace Shader {

struct Profile;
struct RuntimeInfo;

namespace Gcn {
class CFG;
}

/// bbport: when set, called after every stage of a translation, by its number (blood/shader/ref/
/// replay.cpp, which makes the golden data for the recompiler in Blood). Stages that do not run for
/// a shader are left out.
enum class Stage : u32 {
    Translate,
    ClipDistance,
    Fp64,
    Ssa,
    ConstProp,
    Tessellation,
    Ring,
    ReadLane,
    Discover,
    Flatten,
    Patch,
    BufferFormat,
    SharedSimplify,
    SharedStorage,
    ClipPlanes,
    PhiSimplify,
    InverseBallot,
    Intrinsics,
    LowerPhis,
    Structure,
    SsaRepair,
    SsaAgain,
    SharedBarrier,
    DeadCode,
    Wave64,
    ConstPropAgain,
    DeadCodeAgain,
    InterpInteger,
    Collect,
};
struct StageView {
    Stage stage;
    const IR::Program& program;
    const RuntimeInfo& runtime_info;
    Gcn::CFG& cfg;
    const Optimization::ResourceDiscoveryList* resources;
};
extern void (*stage_hook)(const StageView& view);

struct Pools {
    static constexpr u32 InstPoolSize = 8192;
    static constexpr u32 BlockPoolSize = 32;

    Common::ObjectPool<IR::Inst> inst_pool;
    Common::ObjectPool<IR::Block> block_pool;

    explicit Pools() : inst_pool{InstPoolSize}, block_pool{BlockPoolSize} {}

    void ReleaseContents() {
        block_pool.ReleaseContents();
        inst_pool.ReleaseContents();
    }
};

[[nodiscard]] IR::Program TranslateProgram(const std::span<const u32>& code, Pools& pools,
                                           Info& info, RuntimeInfo& runtime_info,
                                           const Profile& profile);

} // namespace Shader
