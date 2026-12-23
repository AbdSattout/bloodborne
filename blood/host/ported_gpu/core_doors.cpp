// What the core of the renderer, which is Blood, still has of C++ in common with the pieces around it.
#include "port_gpu.h"
#include "bbport_guest_memory.h"
#include "bbport_toggles.h"
#include "common/signal_context.h"
#include "video_core/host_shaders/color_to_ms_depth_frag.h"
#include "video_core/host_shaders/fs_tri_vert.h"
#include "video_core/host_shaders/indirect_dispatch_guard_comp.h"
#include "video_core/host_shaders/ms_image_blit_frag.h"
#include "video_core/host_shaders/ms_image_blit_msaa_frag.h"
#include "video_core/host_shaders/tiling_macro_128_comp.h"
#include "video_core/host_shaders/tiling_macro_16_comp.h"
#include "video_core/host_shaders/tiling_macro_32_comp.h"
#include "video_core/host_shaders/tiling_macro_64_comp.h"
#include "video_core/host_shaders/tiling_macro_8_comp.h"
#include "video_core/host_shaders/tiling_macro_96_comp.h"
#include "video_core/host_shaders/tiling_micro_128_comp.h"
#include "video_core/host_shaders/tiling_micro_16_comp.h"
#include "video_core/host_shaders/tiling_micro_32_comp.h"
#include "video_core/host_shaders/tiling_micro_64_comp.h"
#include "video_core/host_shaders/tiling_micro_8_comp.h"
#include "video_core/host_shaders/tiling_micro_96_comp.h"
#include "video_core/renderer_vulkan/vk_draw_prep.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include <xxhash.h>

namespace Vulkan {
extern std::atomic<u64> g_bb_compile_ns;
extern std::atomic<u32> g_bb_compiles;
} // namespace Vulkan

// For the recompiler's walk of a shader's tables, which leaves out what faults.
namespace Common {
BLOOD(u64, gpu_fault_context, (void *info, u32 what, u64 value))
void *GetRip(void *info) { return reinterpret_cast<void *>(gpu_fault_context(info, 0, 0)); }
void IncrementRip(void *info, u64 length) { gpu_fault_context(info, 1, length); }
void SetGpr(void *info, Gpr reg, u64 value) { gpu_fault_context(info, reg == Gpr::Rdi ? 2 : 3, value); }
bool IsWriteError(void *info) { return gpu_fault_context(info, 4, 0) != 0; }
} // namespace Common

extern "C" {
// N_ in gpu/counters.blood.
void bb_gpu_counters(const void **out) noexcept {
    using namespace BbStats;
    const void *const all[] = {
        reinterpret_cast<const void *>(u64{enabled}), &runtime_disabled_optimizations, &Vulkan::Scheduler::submit_mutex,
        &pm4_packets, &submissions, &gpu_idle_ns, &gpu_commands, &draws, &dispatches, &reduced_draws, &scene_draws, &gpu_frames, &t_fault_buffer,
        &sync_recording_ns, &host_copies_wait_ns, &tick_wait_ns, &copy_threads_wait_ns, &host_copy_waits, &host_copies_helped,
        &Vulkan::Scheduler::direct_recordings, &tracker_faults, &hot_pages, &t_fault_region_wait, &t_gpu_region_wait, &t_upload_lock_held,
        &t_resident, &buffer_upload_bytes, &images_registered, &image_upload_bytes, &fault_tex_skips, &t_fault_tex_wait, &t_fault_tex, &t_refresh,
        &gpu_signal_faults, &write_faults, &t_write_faults, &read_faults, &t_read_faults, &t_protect, &protect_calls, &protect_pages,
        &protect_revoke_calls, &protect_revoke_pages, wait_sites, &Vulkan::g_bb_compiles, &Vulkan::g_bb_compile_ns,
        &t_image_create,
    };
    std::memcpy(out, all, sizeof(all));
}
// SHADER_ there.
const u32 *bb_gpu_shader_code(u32 which, u64 *bytes) noexcept {
    const std::span<const u32> all[] = {
        FS_TRI_VERT, COLOR_TO_MS_DEPTH_FRAG, MS_IMAGE_BLIT_MSAA_FRAG, MS_IMAGE_BLIT_FRAG,
        TILING_MICRO_8_COMP, TILING_MICRO_16_COMP, TILING_MICRO_32_COMP, TILING_MICRO_64_COMP, TILING_MICRO_96_COMP, TILING_MICRO_128_COMP,
        TILING_MACRO_8_COMP, TILING_MACRO_16_COMP, TILING_MACRO_32_COMP, TILING_MACRO_64_COMP, TILING_MACRO_96_COMP, TILING_MACRO_128_COMP,
        INDIRECT_DISPATCH_GUARD_COMP};
    *bytes = all[which].size_bytes();
    return all[which].data();
}
// Memory of the game that may not be there: 0 then, and `to` is empty.
u32 bb_gpu_guest_read(void *to, u64 from, u64 bytes) noexcept { return BbGuest::Read(to, from, bytes); }
u64 bb_gpu_hash(const void *at, u64 bytes, u64 seed) noexcept { return XXH3_64bits_withSeed(at, bytes, seed); }
}

// ---- the pipeline cache, for a thread that prepares draws (gpu/draw_prep.blood)
namespace {
struct Worker {
    // HAND_ there.
    struct Hand {
        const void *key, *stages, *vertex, *attributes, *attributes_end;
        const void *infos[6];
    } hand{};
    Vulkan::PipelineCache *cache{};
    Vulkan::PipelineSelection sel{};
    Vulkan::PrepWorker found{};
};
} // namespace
extern "C" {
Worker *bb_gpu_prep_worker(Vulkan::PipelineCache *cache, const AmdGpu::Regs *regs) noexcept {
    auto *w = new Worker{.cache = cache};
    w->sel.regs = regs;
    w->sel.worker = &w->found;
    return w;
}
u64 bb_gpu_prep_draw(Worker *w) noexcept {
    auto &[hand, cache, sel, found] = *w;
    found.stages.clear();
    found.failed = false;
    sel.draw_indirect_params = {};
    if (!cache->PrepareGraphicsPipeline(sel)) return ~0ull;
    hand.key = &sel.graphics_key;
    hand.stages = found.stages.data();
    for (size_t i = 0; i < found.stages.size(); ++i) hand.infos[i] = &found.infos.at(found.stages[i].program);
    hand.vertex = sel.fetch_shader ? sel.infos[u32(Shader::SwStage::Vertex)] : nullptr;
    if (hand.vertex) {
        const auto &attributes = sel.fetch_shader->attributes;
        hand.attributes = attributes.data();
        hand.attributes_end = attributes.data() + attributes.size();
    }
    return found.stages.size();
}
}
