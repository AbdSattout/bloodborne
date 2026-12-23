// What the core of the renderer, which is Blood, still has of C++ in common with the pieces around it.
#include "port_gpu.h"
#include "bbport_guest_memory.h"
#include "bbport_toggles.h"
#include "common/signal_context.h"
#include <csetjmp>
#include "video_core/host_shaders/buffer_multi_copy_comp.h"
#include "video_core/host_shaders/camera_motion_comp.h"
#include "video_core/host_shaders/camera_motion_debug_comp.h"
#include "video_core/host_shaders/color_to_ms_depth_frag.h"
#include "video_core/host_shaders/depth_resample_frag.h"
#include "video_core/host_shaders/depth_stencil_bits_frag.h"
#include "video_core/host_shaders/depth_stencil_resample_frag.h"
#include "video_core/host_shaders/fault_buffer_process_comp.h"
#include "video_core/host_shaders/fs_tri_vert.h"
#include "video_core/host_shaders/fsr_easu_comp.h"
#include "video_core/host_shaders/fsr_rcas_comp.h"
#include "video_core/host_shaders/frame_gen_fused_ui_comp.h"
#include "video_core/host_shaders/frame_gen_inputs_comp.h"
#include "video_core/host_shaders/frame_gen_ui_comp.h"
#include "video_core/host_shaders/post_process_frag.h"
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
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/shader_build.h"
#include <xxhash.h>

namespace Vulkan {
// How long compiling took on the GPU's thread, for BB_FRAME_STATS.
std::atomic<u64> g_bb_compile_ns;
std::atomic<u32> g_bb_compiles;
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
        INDIRECT_DISPATCH_GUARD_COMP, FAULT_BUFFER_PROCESS_COMP, BUFFER_MULTI_COPY_COMP, CAMERA_MOTION_COMP, CAMERA_MOTION_DEBUG_COMP,
        DEPTH_RESAMPLE_FRAG, DEPTH_STENCIL_RESAMPLE_FRAG, DEPTH_STENCIL_BITS_FRAG, POST_PROCESS_FRAG, FSR_EASU_COMP, FSR_RCAS_COMP,
        FRAME_GEN_INPUTS_COMP, FRAME_GEN_UI_COMP, FRAME_GEN_FUSED_UI_COMP};
    *bytes = all[which].size_bytes();
    return all[which].data();
}
// Memory of the game that may not be there: 0 then, and `to` is empty.
u32 bb_gpu_guest_read(void *to, u64 from, u64 bytes) noexcept { return BbGuest::Read(to, from, bytes); }
// When the program ends by itself, after the other threads: also with _exit, which leaves out the program's own atexit.
void bb_gpu_at_end(void (*f)()) noexcept { std::atexit(f); }
const char *bb_gpu_shader_build() noexcept { return BB_SHADER_BUILD; }
// Lets a shader's walker read its tables where they may be gone: a fault comes back here (src/probe.c), 0 then. A walker
// keeps nothing that would have to be cleaned up. Its arguments are where the PS4 has them, not where Windows does.
[[gnu::noinline]] u32 bb_gpu_walk(void PS4_SYSV_ABI (*walker)(const u32 *user, u32 *flat), const u32 *user, u32 *flat) noexcept {
    sigjmp_buf recover;
    if (sigsetjmp(recover, 0)) {
        runtime_fault_recover = nullptr;
        return 0;
    }
    runtime_fault_recover = &recover;
    std::atomic_signal_fence(std::memory_order_seq_cst);
    walker(user, flat);
    std::atomic_signal_fence(std::memory_order_seq_cst);
    runtime_fault_recover = nullptr;
    return 1;
}
u64 bb_gpu_hash(const void *at, u64 bytes, u64 seed) noexcept { return XXH3_64bits_withSeed(at, bytes, seed); }
}
