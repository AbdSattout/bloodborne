// video_core/renderer_vulkan/vk_scheduler.cpp is gpu/scheduler.blood and gpu/scheduler_submit.blood now. Left here:
// the members' construction, what C++ still calls, and the lists of C++ callbacks (extern "C", SchedCpp).
// gpu_tests/ref/scheduler_blood.cpp includes this file, too, with the class under another name; gpu_tests/glue/vk_scheduler.cpp
// has the functions that only the tests call.
#include "port_gpu.h"
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <source_location>
#include <vector>
#include "common/types.h"
#include "imgui/renderer/texture_manager.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"

namespace Vulkan {
BLOOD(void, gpu_sched_open, (Scheduler * self, u32 threaded))
BLOOD(void, gpu_sched_close, (Scheduler * self))
BLOOD(void, gpu_sched_set_queue, (Scheduler * self, VkQueue queue))
BLOOD(void, gpu_sched_end_rendering, (Scheduler * self))
BLOOD(void, gpu_sched_trace, (void *caller))
BLOOD(RecordChunk *, gpu_sched_chunk, (Scheduler * self))
BLOOD(void, gpu_sched_sync, (Scheduler * self))
BLOOD(void, gpu_sched_flush, (Scheduler * self))
BLOOD(void, gpu_sched_submit, (Scheduler * self, SubmitInfo *info))
BLOOD(void, gpu_sched_finish, (Scheduler * self, const std::source_location *where))
BLOOD(void, gpu_sched_wait_submitted, (Scheduler * self, const std::source_location *where))
BLOOD(void, gpu_sched_wait, (Scheduler * self, u64 tick, const std::source_location *where))

std::mutex Scheduler::submit_mutex;

Scheduler::Scheduler(const Instance &instance, bool threaded_recording, vk::Queue queue)
    : instance{instance}, execution_queue{queue ? queue : instance.GetGraphicsQueue()}, work_semaphore{instance},
      command_pool{instance, &work_semaphore} {
    gpu_sched_open(this, threaded_recording);
}
Scheduler::~Scheduler() { gpu_sched_close(this); }
void Scheduler::SetExecutionQueue(vk::Queue queue) { gpu_sched_set_queue(this, queue); }
// Most calls have nothing to do: the way into Blood would cost more than the question.
void Scheduler::EndRendering() {
    if (is_rendering) gpu_sched_end_rendering(this);
}
void Scheduler::TraceDirectRecording(void *caller) { gpu_sched_trace(caller); }
std::unique_ptr<RecordChunk> Scheduler::AcquireChunk() { return std::unique_ptr<RecordChunk>{gpu_sched_chunk(this)}; }
void Scheduler::SyncRecording() { gpu_sched_sync(this); }
void Scheduler::Flush(SubmitInfo &info) { gpu_sched_submit(this, &info); }
void Scheduler::Flush() { gpu_sched_flush(this); }
void Scheduler::Finish(std::source_location where) { gpu_sched_finish(this, &where); }
void Scheduler::WaitSubmitted(std::source_location where) { gpu_sched_wait_submitted(this, &where); }
void Scheduler::Wait(u64 tick, std::source_location where) { gpu_sched_wait(this, tick, &where); }
} // namespace Vulkan

#ifndef BB_SCHED_MEMBERS_ONLY
using namespace Vulkan;
namespace {
struct PendingOp { // Scheduler::PendingOp
    Common::UniqueFunction<void> callback;
    u64 gpu_tick;
};
} // namespace
extern "C" {
// Runs the first operation, then takes it away.
void bb_sched_pending_run(std::queue<PendingOp> *ops) {
    ops->front().callback();
    ops->pop();
}
PendingOp *bb_sched_priority_take(std::queue<PendingOp> *ops, u64 *tick) {
    auto *op = new PendingOp{std::move(ops->front())};
    ops->pop();
    *tick = op->gpu_tick;
    return op;
}
void bb_sched_priority_run(PendingOp *op, u32 wanted) {
    if (wanted) op->callback();
    delete op;
}
void bb_sched_textures() { ImGui::Core::TextureManager::Submit(); }
// Blood's function `f` with up to six words, when the GPU has done what is recorded now.
void bb_sched_defer(Scheduler *self, void (*f)(const u64 *), const u64 *words, u64 n) {
    std::array<u64, 6> all{};
    std::copy_n(words, n, all.begin());
    self->DeferOperation([f, all] { f(all.data()); });
}
}
#endif
