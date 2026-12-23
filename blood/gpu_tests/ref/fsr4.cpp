// The table of gpu/fsr4_doors.blood for the tests' worlds, whose scheduler is the original's.
#include "vk_fsr4.cpp"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#define REF extern "C" __declspec(dllexport)
using namespace Vulkan;

static u64 Commands(Scheduler *s) { return u64(VkCommandBuffer(s->CommandBuffer())); }
static void Finish(Scheduler *s) { s->Finish(); }
static void WaitSubmitted(Scheduler *s) { s->WaitSubmitted(); }
static void Wait(Scheduler *s, u64 tick) { s->Wait(tick); }
static u32 IsFree(Scheduler *s, u64 tick) { return s->IsFree(tick); }
static u64 Tick(Scheduler *s) { return s->CurrentTick(); }
static void Flush(Scheduler *s, VkSemaphore semaphore, u64 value) {
    SubmitInfo info{};
    info.AddSignal(vk::Semaphore{semaphore}, value);
    s->Flush(info);
}
static void WaitExternal(Scheduler *s, VkSemaphore semaphore, u64 value) { s->WaitExternal(vk::Semaphore{semaphore}, value); }
REF void ref_fsr4_doors(u64 *out) {
    bb_gpu_fsr4_doors(out);
    out += 15;
    for (u64 door : {u64(&Commands), u64(&Finish), u64(&WaitSubmitted), u64(&Wait), u64(&IsFree), u64(&Tick), u64(&Flush), u64(&WaitExternal)}) *out++ = door;
}
