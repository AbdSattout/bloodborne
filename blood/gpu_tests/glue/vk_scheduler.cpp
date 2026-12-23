// The scheduler's functions in Blood for the C++ of the tests, beside those of host/ported_gpu/vk_scheduler.cpp.
#include "port_gpu.h"
#include <functional>
#include <mutex>
#include <vector>
#include "bbport_copy.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"

namespace Vulkan {
BLOOD(void, gpu_sched_begin_rendering, (Scheduler * self, const RenderState *state))
BLOOD(void, gpu_sched_signal_after, (Scheduler * self, void (*run)(std::function<void()> **), std::function<void()> **kept, u64 bytes))
BLOOD(void, gpu_sched_wait_signals, (Scheduler * self))
BLOOD(void, gpu_sched_host_copy, (Scheduler * self, const BbCopy::Item *item))
BLOOD(void, gpu_sched_wait_host_copies, (Scheduler * self))
BLOOD(void, gpu_sched_kick, (Scheduler * self, u32 force))
BLOOD(void, gpu_sched_pop, (Scheduler * self))
BLOOD(u32, gpu_sched_front_uploads, (const Scheduler *self))
using FrontJob = std::function<void(vk::CommandBuffer)>;
BLOOD(void, gpu_sched_front, (Scheduler * self, u32 list, void (*run)(FrontJob **, VkCommandBuffer), FrontJob *job, const void *barriers, u64 n))

void Scheduler::BeginRendering(const RenderState &state) { gpu_sched_begin_rendering(this, &state); }
void Scheduler::SignalAfterHostCopies(std::function<void()> signal) {
    auto *kept = new std::function<void()>{std::move(signal)};
    gpu_sched_signal_after(this, [](std::function<void()> **kept) {
        (**kept)();
        delete *kept;
    }, &kept, sizeof(kept));
}
void Scheduler::WaitDeferredSignals() { gpu_sched_wait_signals(this); }
void Scheduler::RecordHostCopy(const BbCopy::Item &item) { gpu_sched_host_copy(this, &item); }
void Scheduler::WaitHostCopies() { gpu_sched_wait_host_copies(this); }
void Scheduler::KickRecording(bool force) { gpu_sched_kick(this, force); }
void Scheduler::PopPendingOperations() { gpu_sched_pop(this); }
bool Scheduler::FrontUploads() const { return gpu_sched_front_uploads(this); }

static void RunFront(FrontJob **job, VkCommandBuffer cmdbuf) {
    (**job)(cmdbuf);
    delete *job;
}
void Scheduler::RecordFrontStaging(FrontJob &&func) { gpu_sched_front(this, 0, RunFront, new FrontJob{std::move(func)}, nullptr, 0); }
void Scheduler::RecordFrontCompute(FrontJob &&func) { gpu_sched_front(this, 1, RunFront, new FrontJob{std::move(func)}, nullptr, 0); }
void Scheduler::RecordFrontCopy(std::span<const vk::ImageMemoryBarrier2> barriers, FrontJob &&func) {
    gpu_sched_front(this, 2, RunFront, new FrontJob{std::move(func)}, barriers.data(), barriers.size());
}
} // namespace Vulkan
