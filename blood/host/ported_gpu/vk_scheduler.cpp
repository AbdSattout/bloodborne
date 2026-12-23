// video_core/renderer_vulkan/vk_scheduler.cpp is gpu/scheduler.blood and gpu/scheduler_submit.blood now. Left here:
// the members' construction, callbacks and lists of C++ types, and what Blood asks of C++ (extern "C", SchedCpp).
// gpu_tests/ref/scheduler_blood.cpp includes this file, too, with the class under another name.
#include "port_gpu.h"
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <source_location>
#include <vector>
#include "bbport_copy.h"
#include "bbport_threads.h"
#include "bbport_toggles.h"
#include "common/types.h"
#include "imgui/renderer/texture_manager.h"
#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"

namespace Vulkan {
BLOOD(void, gpu_sched_open, (Scheduler * self, u32 threaded))
BLOOD(void, gpu_sched_close, (Scheduler * self))
BLOOD(void, gpu_sched_set_queue, (Scheduler * self, VkQueue queue))
BLOOD(void, gpu_sched_begin_rendering, (Scheduler * self, const RenderState *state))
BLOOD(void, gpu_sched_end_rendering, (Scheduler * self))
BLOOD(void, gpu_sched_trace, (void *caller))
BLOOD(RecordChunk *, gpu_sched_chunk, (Scheduler * self))
BLOOD(void, gpu_sched_signal_after, (Scheduler * self, std::function<void()> *signal))
BLOOD(void, gpu_sched_wait_signals, (Scheduler * self))
BLOOD(void, gpu_sched_host_copy, (Scheduler * self, const BbCopy::Item *item))
BLOOD(void, gpu_sched_wait_host_copies, (Scheduler * self))
BLOOD(void, gpu_sched_kick, (Scheduler * self, u32 force))
BLOOD(void, gpu_sched_sync, (Scheduler * self))
BLOOD(void, gpu_sched_flush, (Scheduler * self))
BLOOD(void, gpu_sched_submit, (Scheduler * self, SubmitInfo *info))
BLOOD(void, gpu_sched_finish, (Scheduler * self, const std::source_location *where))
BLOOD(void, gpu_sched_wait_submitted, (Scheduler * self, const std::source_location *where))
BLOOD(void, gpu_sched_wait, (Scheduler * self, u64 tick, const std::source_location *where))
BLOOD(void, gpu_sched_pop, (Scheduler * self))
BLOOD(u32, gpu_sched_front_uploads, (const Scheduler *self))

std::mutex Scheduler::submit_mutex;

Scheduler::Scheduler(const Instance &instance, bool threaded_recording, vk::Queue queue)
    : instance{instance}, execution_queue{queue ? queue : instance.GetGraphicsQueue()}, work_semaphore{instance},
      command_pool{instance, &work_semaphore} {
    gpu_sched_open(this, threaded_recording);
}
Scheduler::~Scheduler() { gpu_sched_close(this); }
void Scheduler::SetExecutionQueue(vk::Queue queue) { gpu_sched_set_queue(this, queue); }
void Scheduler::BeginRendering(const RenderState &state) { gpu_sched_begin_rendering(this, &state); }
// Every draw comes to the next three, mostly for nothing: the way into Blood would cost more than the question.
void Scheduler::EndRendering() {
    if (is_rendering) gpu_sched_end_rendering(this);
}
void Scheduler::TraceDirectRecording(void *caller) { gpu_sched_trace(caller); }
std::unique_ptr<RecordChunk> Scheduler::AcquireChunk() { return std::unique_ptr<RecordChunk>{gpu_sched_chunk(this)}; }
void Scheduler::SignalAfterHostCopies(std::function<void()> signal) { gpu_sched_signal_after(this, &signal); }
void Scheduler::WaitDeferredSignals() { gpu_sched_wait_signals(this); }
void Scheduler::RecordHostCopy(const BbCopy::Item &item) { gpu_sched_host_copy(this, &item); }
void Scheduler::WaitHostCopies() { gpu_sched_wait_host_copies(this); }
void Scheduler::KickRecording(bool force) {
    if (!recording_threaded) return;
    direct_mode = false;
    if (force || !full_chunks.empty() || record_chunk->Size() >= 32 * 1024) gpu_sched_kick(this, force);
}
void Scheduler::SyncRecording() { gpu_sched_sync(this); }
void Scheduler::Flush(SubmitInfo &info) { gpu_sched_submit(this, &info); }
void Scheduler::Flush() { gpu_sched_flush(this); }
void Scheduler::Finish(std::source_location where) { gpu_sched_finish(this, &where); }
void Scheduler::WaitSubmitted(std::source_location where) { gpu_sched_wait_submitted(this, &where); }
void Scheduler::Wait(u64 tick, std::source_location where) { gpu_sched_wait(this, tick, &where); }
void Scheduler::PopPendingOperations() {
    if (num_pending_ops != 0) gpu_sched_pop(this);
}
bool Scheduler::FrontUploads() const { return gpu_sched_front_uploads(this); }

// The first uploads' callbacks wait in C++'s lists; the submission runs them (bb_sched_front_run).
void Scheduler::RecordFrontStaging(std::function<void(vk::CommandBuffer)> &&func) {
    std::scoped_lock lk{front_mutex};
    front_staging.push_back(std::move(func));
}
void Scheduler::RecordFrontCompute(std::function<void(vk::CommandBuffer)> &&func) {
    std::scoped_lock lk{front_mutex};
    front_compute.push_back(std::move(func));
}
void Scheduler::RecordFrontCopy(std::span<const vk::ImageMemoryBarrier2> barriers,
                                std::function<void(vk::CommandBuffer)> &&func) {
    std::scoped_lock lk{front_mutex};
    front_barriers.insert(front_barriers.end(), barriers.begin(), barriers.end());
    front_copies.push_back(std::move(func));
}
} // namespace Vulkan

#ifndef BB_SCHED_MEMBERS_ONLY
#include "video_core/renderer_vulkan/vk_resource_pool.h"
#include "video_core/renderer_vulkan/vk_semaphore.h"
using namespace Vulkan;
using Callbacks = std::vector<std::function<void(vk::CommandBuffer)>>;
namespace {
struct FrontLists { // Scheduler's members from front_staging on
    Callbacks staging, compute;
    std::vector<vk::ImageMemoryBarrier2> barriers;
    Callbacks copies;
};
struct PendingOp { // Scheduler::PendingOp
    Common::UniqueFunction<void> callback;
    u64 gpu_tick;
};
struct Signal {
    std::function<void()> run;
    std::shared_ptr<std::atomic<u64>> done;
};
} // namespace
extern "C" {
u32 bb_sched_cpus() { return BbThreads::Available(); }
// [0] the lock of submissions, [1] the switched off optimizations, from [32] on the counters of SCHED_STATS.
void bb_sched_shared(void **out) {
    out[0] = &Scheduler::submit_mutex;
    out[1] = &runtime_disabled_optimizations;
    out[32] = &BbStats::sync_recording_ns;
    out[33] = &BbStats::host_copies_wait_ns;
    out[34] = &BbStats::tick_wait_ns;
    out[35] = &BbStats::copy_threads_wait_ns;
    out[36] = &BbStats::host_copy_waits;
    out[37] = &BbStats::host_copies_helped;
    out[38] = &Scheduler::direct_recordings;
}
RecordChunk *bb_sched_chunk_new() { return new RecordChunk; }
void bb_sched_chunk_free(RecordChunk *chunk) { delete chunk; }
void bb_sched_retire(Scheduler *self) { self->RetireChunk(); }
VkCommandBuffer bb_sched_commit(CommandPool *pool) { return pool->Commit(); }
void bb_sched_tick_refresh(Semaphore *semaphore) { semaphore->Refresh(); }
void bb_sched_tick_wait(Semaphore *semaphore, u64 tick) { semaphore->Wait(tick); }
void bb_sched_note_wait(const std::source_location *where, u64 ns) {
    BbStats::NoteWaitSite(where->file_name(), where->function_name(), where->line(), u32(gettid()), ns);
}
void bb_sched_on_submit(const SubmitFunc *callback, SubmitInfo *info) { (*callback)(*info); }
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
void bb_sched_signal(const std::function<void()> *signal) { (*signal)(); }
Signal *bb_sched_signal_box(std::function<void()> *signal, const std::shared_ptr<std::atomic<u64>> *done) {
    return new Signal{std::move(*signal), *done};
}
void bb_sched_signal_after(Signal *signal) {
    BbCopy::AfterCopies([signal] {
        signal->run();
        signal->done->fetch_add(1, std::memory_order_release);
        delete signal;
    });
}
void bb_sched_copies_flush() { BbCopy::FlushBatch(); }
void bb_sched_copies_wait() { BbCopy::WaitAsync(); }
void bb_sched_front_run(const Callbacks *all, VkCommandBuffer cmdbuf) {
    for (const auto &func : *all) func(vk::CommandBuffer{cmdbuf});
}
void bb_sched_front_clear(FrontLists *lists) {
    lists->staging.clear();
    lists->compute.clear();
    lists->barriers.clear();
    lists->copies.clear();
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
