// videoout/driver.cpp, videoout/video_out.cpp and shim/bbport_frame_rate.cpp are gpu/video_out.blood,
// gpu/flip_stats.blood and gpu/frame_rate.blood now.
#include "port_gpu.h"
#include "bbport_toggles.h"
#include "core/libraries/videoout/driver.h"
#include "video_core/renderer_vulkan/vk_frame_capture.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"

namespace Vulkan {
extern std::atomic<u64> g_bb_compile_ns;
extern std::atomic<u32> g_bb_compiles;
} // namespace Vulkan

BLOOD(void, gpu_frame_rate_patch, (void *image, u64 size))
extern "C" void bbgpu_frame_rate_patch(unsigned char *image, uint64_t size) { gpu_frame_rate_patch(image, size); }

// The rasterizer still tells the frame capture in C++.
extern "C" void bb_gpu_capture_display(u64 address) { Vulkan::FrameCapture::AddDisplayBuffer(address); }
extern "C" void bb_gpu_capture_flip(u64 address) { Vulkan::FrameCapture::OnFlip(address); }

namespace Libraries::VideoOut {
BLOOD(void, gpu_vo_open, (const void *world, u32 threads, const void *const *counters))
BLOOD(void, gpu_vo_stop, ())

void RegisterLib(Core::Loader::SymbolsResolver *) {
    using namespace BbStats;
    static const void *const counters[] = {&Vulkan::g_bb_compiles, &Vulkan::g_bb_compile_ns, &Vulkan::Scheduler::direct_recordings,
        &tracker_faults, &hot_pages, &draws, &gpu_user_us, &gpu_sys_us, &gpu_idle_ns, &sync_recording_ns, &host_copies_wait_ns,
        &host_copy_waits, &host_copies_helped, &copy_threads_wait_ns, &tick_wait_ns, &reduced_draws, &scene_draws, wait_sites};
    gpu_vo_open(nullptr, 1, counters);
    // Before the presenter's destructor: its threads use it.
    std::atexit([] { gpu_vo_stop(); });
}
} // namespace Libraries::VideoOut
