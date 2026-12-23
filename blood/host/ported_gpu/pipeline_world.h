// What Blood's pipeline cache (gpu/pipeline_cache.blood) needs of the C++ around it. Comes before vk_pipeline_cache.h.
#pragma once
#include "common/types.h"
// PipelineCache has a member of this type for the C++ recompiler: here it is only its room, so that nothing of that is linked.
#define Pools OriginalPools
#include "shader_recompiler/recompiler.h"
#undef Pools
namespace Shader {
struct Pools { alignas(OriginalPools) char room[sizeof(OriginalPools)]; };
} // namespace Shader

/// A pipeline to make, PLM_… in Blood. The fetch shader is `FetchShaderData` in one piece, FETB_…
struct PipelineMake {
    const void *key;
    const void *infos, *runtimes, *modules;
    const void *fetch;
    void *sdata;
    void *cache;
    u32 preloading, deferred;
};

/// PLX_… in Blood, where each is explained.
struct PipelineWorld {
    const void *instance, *liverpool;
    void *profile, *used_prepared;
    const void *motion_storage, *motion_positions, *stats;
    void *compile_ns, *compiles;
    const char *build;
    u64 sparse_shift, flags;
    void *owner;
    void *(*make_graphics)(void *owner, const PipelineMake *make);
    void *(*make_compute)(void *owner, const PipelineMake *make);
    u64 (*build_later)(void *pipeline);
    u64 (*drop)(void *pipeline, u64 compute);
    u64 (*hash)(const void *data, u64 bytes);
    u64 (*read)(void *to, u64 from, u64 bytes);
    u64 (*walk)(u64 walker, const u32 *user_data, u32 *flat);
    u64 (*on_fault)(u32 (*handler)(void *context, void *address));
    u64 (*open_files)(u64);
    const void *toggles;
};
static_assert(sizeof(PipelineWorld) == 23 * 8);

enum : u64 { PipelineWorldDump = 1, PipelineWorldDma = 2, PipelineWorldFiles = 4 };
