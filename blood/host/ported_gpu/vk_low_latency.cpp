// vk_low_latency.cpp is gpu/low_latency.blood now.
#include "port_gpu.h"
#include "core/emulator_settings.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_low_latency.h"

namespace Vulkan::LowLatency {
namespace {
// What Blood reads by its FACT_ constants.
struct LowLatencyFacts {
    VkDevice device;
    PFN_vkCreateSemaphore create_semaphore; // Blood's table of functions is filled later
    u32 vendor, reflex, anti_lag, vrr, limit, vblank_hz;
};
BLOOD(u32, gpu_ll_wanted, (u32 vendor))
BLOOD(void, gpu_ll_init, (const LowLatencyFacts *facts))
BLOOD(const void *, gpu_ll_swapchain_next, ())
BLOOD(void, gpu_ll_swapchain, (VkSwapchainKHR swapchain))
BLOOD(void, gpu_ll_submitting, ())
BLOOD(void, gpu_ll_not_submitted, ())
BLOOD(void, gpu_ll_submitted, ())
BLOOD(u32, gpu_ll_state, ())
BLOOD(void, gpu_ll_flip_vblanks, (u32 vblanks))
BLOOD(s64, gpu_ll_present_target, (u64 id))
BLOOD(void, gpu_ll_present_shown, (s64 target))
BLOOD(u64, gpu_ll_submit_end, ())
BLOOD(void, gpu_ll_gpu_work, (u64 id, VkSemaphore semaphore, u64 value))
BLOOD(void, gpu_ll_present_start, (u64 id))
BLOOD(void, gpu_ll_present_end, (u64 id))
BLOOD(void, gpu_ll_watch, (u64 id, VkSemaphore semaphore, u64 value))
using Clock = std::chrono::steady_clock;
} // namespace

bool Wanted(u32 vendor_id) { return gpu_ll_wanted(vendor_id) != 0; }
void Init(const Instance &instance) {
    const LowLatencyFacts facts{instance.GetDevice(), VULKAN_HPP_DEFAULT_DISPATCHER.vkCreateSemaphore, instance.GetVendorID(),
        instance.IsNvLowLatencyEnabled(), instance.IsAmdAntiLagEnabled(), EmulatorSettings.IsVrr(), EmulatorSettings.GetFrameLimit(),
        EmulatorSettings.GetVblankFrequency()};
    gpu_ll_init(&facts);
}
void OnSwapchain(vk::SwapchainKHR swapchain) { gpu_ll_swapchain(swapchain); }
const void *SwapchainCreateNext() { return gpu_ll_swapchain_next(); }
void FrameSubmitting() { gpu_ll_submitting(); }
void FrameNotSubmitted() { gpu_ll_not_submitted(); }
void FrameSubmitted() { gpu_ll_submitted(); }
bool PacesFrames() { return gpu_ll_state() & 1; }
bool Initialized() { return gpu_ll_state() & 2; }
bool LimitsVblankPresets() { return gpu_ll_state() & 4; }
void VblanksPerFlip(u32 vblanks) { gpu_ll_flip_vblanks(vblanks); }
Clock::time_point PresentTarget(u64 id) { return Clock::time_point{Clock::duration{gpu_ll_present_target(id)}}; }
void PresentShown(Clock::time_point target) { gpu_ll_present_shown(target.time_since_epoch().count()); }
u64 RenderSubmitEnd() { return gpu_ll_submit_end(); }
void FrameGpuWork(u64 id, vk::Semaphore semaphore, u64 value) { gpu_ll_gpu_work(id, semaphore, value); }
void PresentStart(u64 id) { gpu_ll_present_start(id); }
void PresentEnd(u64 id) { gpu_ll_present_end(id); }
void WatchGpu(u64 id, vk::Semaphore semaphore, u64 value) { gpu_ll_watch(id, semaphore, value); }
} // namespace Vulkan::LowLatency
