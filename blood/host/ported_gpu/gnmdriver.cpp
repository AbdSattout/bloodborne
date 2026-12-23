// core/libraries/gnmdriver/gnmdriver.cpp is gpu/gnm.blood now, which has the game's imports itself. Here: what it
// calls in the command processor, the video output and the interrupts, and what makes those.
#include "port_gpu.h"
#include "common/logging/log.h"
#include "core/libraries/gnmdriver/gnmdriver.h"
#include "core/libraries/kernel/equeue.h"
#include "core/libraries/kernel/process.h"
#include "core/libraries/videoout/video_out.h"
#include "core/platform.h"
#include "video_core/amdgpu/liverpool.h"
#include "video_core/renderer_vulkan/vk_low_latency.h"
#include "video_core/renderer_vulkan/vk_presenter.h"

extern Frontend::WindowSDL *g_window;
std::unique_ptr<Vulkan::Presenter> presenter;
AmdGpu::Liverpool *liverpool;

namespace Libraries::GnmDriver {
using Platform::InterruptId, Platform::IrqC, Libraries::Kernel::EqueueInternal, Libraries::Kernel::OrbisKernelEvent;
using Queue = AmdGpu::Liverpool::AscQueueInfo;
static_assert(offsetof(Queue, map_addr) == 0 && offsetof(Queue, read_addr) == 8 && offsetof(Queue, ring_size_dw) == 16);

BLOOD(void, gpu_gnm_open, (s32 sdk, const void *const *doors))
BLOOD(void, gpu_gnm_idle, ())

// The command processor (gpu/queues.blood).
BLOOD(AmdGpu::Liverpool *, gpu_command_processor_new, ())
BLOOD(void, gpu_submit_graphics, (AmdGpu::Liverpool *, const u32 *draw, u64 draw_words, const u32 *constant, u64 constant_words))
BLOOD(void, gpu_submit_compute, (AmdGpu::Liverpool *, u32 ring, const u32 *at, u64 words))
BLOOD(void, gpu_submit_done, (AmdGpu::Liverpool *))
BLOOD(u32, gpu_submit_is_idle, (AmdGpu::Liverpool *))
BLOOD(u32, gpu_compute_queue_new, (AmdGpu::Liverpool *, VAddr ring, u32 *read_ptr, u32 words, u32 pipe))
BLOOD(void, gpu_compute_queue_free, (AmdGpu::Liverpool *, u32 queue))
BLOOD(Queue *, gpu_compute_queue_at, (AmdGpu::Liverpool *, u32 queue))
static void Submit(const u32 *draw, u64 draw_words, const u32 *constant, u64 constant_words) { gpu_submit_graphics(liverpool, draw, draw_words, constant, constant_words); }
static void SubmitRing(u32 ring, const u32 *at, u64 words) { gpu_submit_compute(liverpool, ring, at, words); }
static void SubmitDone() { gpu_submit_done(liverpool); }
static u32 IsIdle() { return gpu_submit_is_idle(liverpool); }
static u32 QueueNew(VAddr ring, u32 *read_ptr, u32 words, u32 pipe) { return gpu_compute_queue_new(liverpool, ring, read_ptr, words, pipe); }
static void QueueFree(u32 queue) { gpu_compute_queue_free(liverpool, queue); }
static Queue *QueueAt(u32 queue) { return gpu_compute_queue_at(liverpool, queue); }
static s32 Flip(s32 handle, u32 buffer, u32 mode, s64 argument) {
    return VideoOut::sceVideoOutSubmitEopFlip(handle, buffer, mode, argument, nullptr);
}
static s32 Labels(s32 handle, uintptr_t *at) { return VideoOut::sceVideoOutGetBufferLabelAddress(handle, at); }
static void Frame(u32 after) {
    if (after) Vulkan::LowLatency::FrameSubmitted(); else Vulkan::LowLatency::FrameSubmitting();
}
static void Interrupt(u64 id, EqueueInternal *queue, u32 on) {
    const auto irq = InterruptId(id);
    if (!on) return IrqC::Instance()->Unregister(irq, queue);
    // The kinds the game's sceGnmGetEqEventType knows: seven compute pipes and the graphics' end of pipe.
    const bool known = u32(irq) <= u32(InterruptId::Compute6RelMem) || irq == InterruptId::GfxEop;
    IrqC::Instance()->Register(irq, [=](InterruptId now) {
        ASSERT_MSG(now == irq, "An unexpected IRQ occured");
        if (known) queue->TriggerEvent(id, OrbisKernelEvent::Filter::GraphicsCore, reinterpret_cast<void *>(id));
    }, queue);
}
// In the order of GnmDoors in gpu/gnm.blood.
static const void *const doors[] = {
    (void *)Submit, (void *)SubmitRing, (void *)SubmitDone, (void *)IsIdle, (void *)QueueNew, (void *)QueueFree,
    (void *)QueueAt, (void *)Flip, (void *)Labels, (void *)Frame, (void *)Interrupt,
};

u32 PS4_SYSV_ABI sceGnmGetGpuCoreClockFrequency() { return 800'000'000; }

void RegisterLib(Core::Loader::SymbolsResolver *) {
    LOG_INFO(Lib_GnmDriver, "Initializing presenter");
    liverpool = gpu_command_processor_new();
    presenter = std::make_unique<Vulkan::Presenter>(*g_window, liverpool);
    s32 sdk = 0;
    if (Kernel::sceKernelGetCompiledSdkVersion(&sdk) != 0) sdk = 0;
    gpu_gnm_open(sdk, doors);
    IrqC::Instance()->Register(InterruptId::GpuIdle, [](InterruptId) { gpu_gnm_idle(); }, nullptr);
}
} // namespace Libraries::GnmDriver
