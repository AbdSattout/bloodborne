// renderer_vulkan/vk_pipeline_cache.cpp and vk_pipeline_serialization.cpp are gpu/pipeline_cache.blood now, with the files
// beside it. The pipelines are still C++'s objects: here is where they are made, and what C++ calls.
#include "port_gpu.h"
#include <atomic>
#include <cstring>
#include "bbport_guest_memory.h"
#include "bbport_toggles.h"
#include "core/emulator_settings.h"
#include "core/signals.h"
#include "pipeline_world.h"
#include "shader_recompiler/runtime_info.h"
#include "video_core/amdgpu/liverpool.h"
#include "video_core/cache_storage.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_pipeline_cache.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/shader_build.h"
#include <xxhash.h>

namespace Vulkan {
BLOOD(void, gpu_pcache_open, (const PipelineWorld *world))
BLOOD(void, gpu_pcache_close, ())
BLOOD(const GraphicsPipeline *, gpu_pcache_graphics, (const PreparedDraw *prepared, u32 vertex_sgpr, u32 instance_sgpr))
BLOOD(const ComputePipeline *, gpu_pcache_compute, ())
BLOOD(void, gpu_pcache_warm_up_motion, ())
BLOOD(void, gpu_pcache_note_frame, ())
BLOOD(void, gpu_pcache_note_stale, ())

// How long compiling took on the GPU's thread, for BB_FRAME_STATS.
std::atomic<u64> g_bb_compile_ns;
std::atomic<u32> g_bb_compiles;

struct PipelineCache::PreloadJob {};
struct PipelineCache::BuildWorkers {};

namespace {
constexpr std::array DescriptorHeapSizes = {
    vk::DescriptorPoolSize{vk::DescriptorType::eUniformBuffer, 512},
    vk::DescriptorPoolSize{vk::DescriptorType::eStorageBuffer, 8192},
    vk::DescriptorPoolSize{vk::DescriptorType::eSampledImage, 8192},
    vk::DescriptorPoolSize{vk::DescriptorType::eStorageImage, 1024},
    vk::DescriptorPoolSize{vk::DescriptorType::eSampler, 1024},
};

std::optional<Shader::Gcn::FetchShaderData> FetchShader(const void *from) {
    if (!from) return {};
    const auto *at = static_cast<const u8 *>(from);
    Shader::Gcn::FetchShaderData data;
    std::memcpy(&data.size, at, 4);
    std::memcpy(&data.vertex_offset_sgpr, at + 4, 1);
    std::memcpy(&data.instance_offset_sgpr, at + 5, 1);
    u64 count;
    std::memcpy(&count, at + 8, 8);
    static_assert(sizeof(Shader::Gcn::VertexAttribute) == 9);
    const auto *attributes = reinterpret_cast<const Shader::Gcn::VertexAttribute *>(at + 16);
    data.attributes.assign(attributes, attributes + count);
    return data;
}

/// Runs a walker where what it reads may be gone: a fault comes back here (src/probe.c). A walker keeps nothing that
/// would have to be cleaned up.
[[gnu::noinline]] u64 Walk(u64 walker, const u32 *user_data, u32 *flat) {
    sigjmp_buf recover;
    if (sigsetjmp(recover, 0)) {
        runtime_fault_recover = nullptr;
        return 0;
    }
    runtime_fault_recover = &recover;
    std::atomic_signal_fence(std::memory_order_seq_cst);
    reinterpret_cast<Shader::PFN_SrtWalker>(walker)(user_data, flat);
    std::atomic_signal_fence(std::memory_order_seq_cst);
    runtime_fault_recover = nullptr;
    return 1;
}
u32 (*walker_fault)(void *context, void *address);
} // namespace

PipelineCache::PipelineCache(const Instance &instance_, Scheduler &scheduler_, AmdGpu::Liverpool *liverpool_, u32 sparse_page_shift)
    : instance{instance_}, scheduler{scheduler_}, liverpool{liverpool_}, desc_heap{instance, scheduler.GetWorkSemaphore(), DescriptorHeapSizes} {
    const PipelineWorld world{
        .instance = &instance,
        .liverpool = liverpool,
        .profile = &profile,
        .used_prepared = &used_prepared,
        .motion_storage = &Shader::MotionVectors::storage_buffers,
        .motion_positions = &Shader::MotionVectors::positions_address,
        .stats = &BbStats::enabled,
        .compile_ns = &g_bb_compile_ns,
        .compiles = &g_bb_compiles,
        .build = BB_SHADER_BUILD,
        .sparse_shift = sparse_page_shift,
        .flags = (EmulatorSettings.IsDumpShaders() ? PipelineWorldDump : 0) | (EmulatorSettings.IsDirectMemoryAccessEnabled() ? PipelineWorldDma : 0) |
                 (EmulatorSettings.IsPipelineCacheEnabled() ? PipelineWorldFiles : 0),
        .owner = this,
        .make_graphics = [](void *owner, const PipelineMake *m) -> void * {
            auto &c = *static_cast<PipelineCache *>(owner);
            auto infos = *static_cast<const std::array<const Shader::Info *, MaxShaderStages> *>(m->infos);
            return new GraphicsPipeline(c.instance, c.scheduler, c.desc_heap, c.profile, *static_cast<const GraphicsPipelineKey *>(m->key), static_cast<VkPipelineCache>(m->cache), infos,
                                        std::span<const Shader::RuntimeInfo, MaxShaderStages>{static_cast<const Shader::RuntimeInfo *>(m->runtimes), MaxShaderStages},
                                        FetchShader(m->fetch), std::span{static_cast<const vk::ShaderModule *>(m->modules), MaxShaderStages},
                                        *static_cast<GraphicsPipeline::SerializationSupport *>(m->sdata), m->preloading != 0, m->deferred != 0);
        },
        .make_compute = [](void *owner, const PipelineMake *m) -> void * {
            auto &c = *static_cast<PipelineCache *>(owner);
            ComputePipeline::SerializationSupport sdata{};
            return new ComputePipeline(c.instance, c.scheduler, c.desc_heap, c.profile, static_cast<VkPipelineCache>(m->cache), *static_cast<const ComputePipelineKey *>(m->key),
                                       **static_cast<const Shader::Info *const *>(m->infos), *static_cast<const vk::ShaderModule *>(m->modules), sdata, m->preloading != 0);
        },
        .build_later = [](void *pipeline) { static_cast<GraphicsPipeline *>(pipeline)->BuildDeferred(); return u64{0}; },
        .drop = [](void *pipeline, u64 compute) {
            if (compute) delete static_cast<ComputePipeline *>(pipeline);
            else delete static_cast<GraphicsPipeline *>(pipeline);
            return u64{0};
        },
        .hash = [](const void *data, u64 bytes) { return u64{XXH3_64bits(data, bytes)}; },
        .read = [](void *to, u64 from, u64 bytes) { return u64{BbGuest::Read(to, from, bytes)}; },
        .walk = Walk,
        .on_fault = [](u32 (*handler)(void *, void *)) {
            walker_fault = handler;
            // After the pages' own handler. One with a recovery point goes back to it.
            Core::Signals::Instance()->RegisterAccessViolationHandler([](void *context, void *address) { return !runtime_fault_recover && walker_fault(context, address) != 0; }, 1);
            return u64{0};
        },
        .open_files = [](u64) { Storage::DataBase::Instance().Open(); return u64{0}; },
        .toggles = &runtime_disabled_optimizations,
    };
    gpu_pcache_open(&world);
}
PipelineCache::~PipelineCache() { gpu_pcache_close(); }

void PipelineCache::WarmUpMotion() { gpu_pcache_warm_up_motion(); }
void PipelineCache::NoteMotionFrame() { gpu_pcache_note_frame(); }
void NoteStaleVertexInputs() { gpu_pcache_note_stale(); }
void PipelineCache::Sync() { Storage::DataBase::Instance().Close(); }

const GraphicsPipeline *PipelineCache::GetGraphicsPipeline(const DrawIndirectParams params, const PreparedDraw *prepared) {
    return gpu_pcache_graphics(prepared, params.vertex_sgpr_offset, params.instance_sgpr_offset);
}
const ComputePipeline *PipelineCache::GetComputePipeline() { return gpu_pcache_compute(); }
} // namespace Vulkan
