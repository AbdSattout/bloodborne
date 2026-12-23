// videoout/driver.cpp, videoout/video_out.cpp and shim/bbport_frame_rate.cpp are gpu/video_out.blood,
// gpu/flip_stats.blood and gpu/frame_rate.blood now.
#include "port_gpu.h"
#include "video_out_world.h"
#include "bbport_hang.h"
#include "bbport_settings.h"
#include "bbport_toggles.h"
#include "common/thread.h"
#include "core/libraries/kernel/time.h"
#include "core/libraries/libs.h"
#include "core/libraries/videoout/driver.h"
#include "core/platform.h"
#include "video_core/amdgpu/liverpool.h"
#include "video_core/renderer_vulkan/vk_frame_capture.h"
#include "video_core/renderer_vulkan/vk_low_latency.h"
#include "video_core/renderer_vulkan/vk_presenter.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"

extern std::unique_ptr<Vulkan::Presenter> presenter;
extern AmdGpu::Liverpool *liverpool;
namespace Vulkan {
extern std::atomic<u64> g_bb_compile_ns;
extern std::atomic<u32> g_bb_compiles;
} // namespace Vulkan

BLOOD(void, gpu_frame_rate_patch, (void *image, u64 size))
extern "C" void bbgpu_frame_rate_patch(unsigned char *image, uint64_t size) { gpu_frame_rate_patch(image, size); }

namespace Libraries::VideoOut {
namespace {
BLOOD(void, gpu_vo_open, (VideoOutWorld *world, u32 threads))
BLOOD(void, gpu_vo_stop, ())
BLOOD(void, gpu_commands_send, (void *queues, void (*run)(u64, u64, u64, u64), u64 a, u64 b, u64 c, u64 d, u32 wait))
BLOOD(void, gpu_vo_submit_now, (void *port, s32 index, s64 arg, u32 eop))
BLOOD(void, gpu_vo_irq, (void *port, u32 buffer, s64 arg))
BLOOD(void, gpu_vo_attribute, (void *attribute, u32 format, u32 tiling, u32 aspect, u32 width, u32 height, u32 pitch))
BLOOD(s32, gpu_vo_add_flip_event, (s64 queue, s32 handle, void *udata))
BLOOD(s32, gpu_vo_register, (s32 handle, s32 first, const void *addresses, s32 count, const void *attribute))
BLOOD(s32, gpu_vo_flip_rate, (s32 handle, s32 rate))
BLOOD(s32, gpu_vo_submit, (s32 handle, s32 index, s32 mode, s64 arg))
BLOOD(s32, gpu_vo_status, (s32 handle, void *status))
BLOOD(s32, gpu_vo_open_port, (s32 bus, s32 index))
BLOOD(s32, gpu_vo_close, (s32 handle))
BLOOD(s32, gpu_vo_labels, (s32 handle, uintptr_t *labels))
BLOOD(s32, gpu_vo_submit_eop, (s32 handle, u32 buffer, s64 arg))

using Clock = std::chrono::steady_clock;
Clock::time_point At(u64 ns) { return Clock::time_point{Clock::duration{ns}}; }
constexpr u64 FlipEvent = u64(OrbisVideoOutInternalEventId::Flip);

u64 Counters() {
    using namespace BbStats;
    static const void *at[] = {&Vulkan::g_bb_compiles, &Vulkan::g_bb_compile_ns, &Vulkan::Scheduler::direct_recordings,
        &tracker_faults, &hot_pages, &draws, &gpu_user_us, &gpu_sys_us, &gpu_idle_ns, &sync_recording_ns, &host_copies_wait_ns,
        &host_copy_waits, &host_copies_helped, &copy_threads_wait_ns, &tick_wait_ns, &reduced_draws, &scene_draws, wait_sites};
    return u64(at);
}

// An exception of C++ must not reach Blood. Nobody caught those of the presenter: they end the program here too.
VideoOutWorld world = {
    .vblank_hz = []() noexcept { return u64(EmulatorSettings.GetVblankFrequency()); },
    .frame_limit = []() noexcept { return u64(EmulatorSettings.GetFrameLimit()); },
    .flip_limit = []() noexcept { return u64(&BbSettings::Get().frame_gen_flip_limit); },
    .set_port = [](void *port) noexcept { liverpool->SetVoPort(static_cast<VideoOutPort *>(port)); },
    .send_flip = [](void *port, s64 index, s64 arg) noexcept {
        gpu_commands_send(liverpool, [](u64 port, u64 index, u64 arg, u64) { gpu_vo_submit_now(reinterpret_cast<void *>(port), s32(index), arg, 0); }, u64(port), index, arg, 0, 0);
    },
    .on_flip_irq = [](void *port, u64 buffer, s64 arg) noexcept {
        Platform::IrqC::Instance()->RegisterOnce(Platform::InterruptId::GfxFlip,
                                                 [=](Platform::InterruptId) { gpu_vo_irq(port, u32(buffer), arg); });
    },
    .present = [](void *frame, u64 hdr) noexcept {
        presenter->SetHDR(hdr != 0);
        presenter->Present(static_cast<Vulkan::Frame *>(frame));
    },
    .present_blank = []() noexcept { presenter->Present(presenter->PrepareBlankFrame(true), false, false); },
    .prepare = [](void *group, u64 address) noexcept -> void * {
        return presenter->PrepareFrame(*static_cast<BufferAttributeGroup *>(group), address);
    },
    .prepare_blank = []() noexcept -> void * { return presenter->PrepareBlankFrame(false); },
    .surface = [](void *group, u64 address) noexcept -> u64 {
        // The only one that the game's own thread waits for: the original gave the game an error (libs.h).
        try {
            presenter->RegisterVideoOutSurface(*static_cast<BufferAttributeGroup *>(group), address);
            return 1;
        } catch (const std::exception &e) {
            std::fprintf(stderr, "HLE: C++ exception in sceVideoOutRegisterBuffers: %s\n", e.what());
        } catch (...) {
            std::fprintf(stderr, "HLE: C++ exception in sceVideoOutRegisterBuffers\n");
        }
        return 0;
    },
    .capture_buffer = [](u64 address) noexcept { Vulkan::FrameCapture::AddDisplayBuffer(address); },
    .capture_flip = [](u64 address) noexcept { Vulkan::FrameCapture::OnFlip(address); },
    .hang_flip = []() noexcept { BbHang::OnFlip(); },
    .submit_end = []() noexcept { return Vulkan::LowLatency::RenderSubmitEnd(); },
    .gpu_work = [](void *frame) noexcept {
        const auto *f = static_cast<Vulkan::Frame *>(frame);
        Vulkan::LowLatency::FrameGpuWork(f->latency_id, f->ready_semaphore, f->ready_tick);
    },
    .pacing = []() noexcept {
        using namespace Vulkan::LowLatency;
        return u64(PacesFrames()) | u64(Initialized()) << 1 | u64(LimitsVblankPresets()) << 2;
    },
    .present_target = [](u64 id) noexcept { return u64(Vulkan::LowLatency::PresentTarget(id).time_since_epoch().count()); },
    .present_shown = [](u64 target) noexcept { Vulkan::LowLatency::PresentShown(At(target)); },
    .vblanks_per_flip = [](u64 n) noexcept { Vulkan::LowLatency::VblanksPerFlip(u32(n)); },
    .event_add = [](s64 queue, void *udata, void *port) noexcept -> u64 {
        auto *equeue = Kernel::GetEqueue(queue);
        if (!equeue) return 0;
        Kernel::EqueueEvent event{};
        event.event.ident = FlipEvent;
        event.event.filter = Kernel::OrbisKernelEvent::Filter::VideoOut;
        event.event.flags = Kernel::OrbisKernelEvent::Flags::Add;
        event.event.udata = udata;
        event.data = port;
        equeue->AddEvent(event);
        return 1;
    },
    .event_trigger = [](s64 queue, u64 data) noexcept {
        if (auto *equeue = Kernel::GetEqueue(queue)) {
            equeue->TriggerEvent(FlipEvent, Kernel::OrbisKernelEvent::Filter::VideoOut, reinterpret_cast<void *>(data));
        }
    },
    .event_remove = [](s64 queue) noexcept {
        if (auto *equeue = Kernel::GetEqueue(queue)) equeue->RemoveEvent(FlipEvent, Kernel::OrbisKernelEvent::Filter::VideoOut);
    },
    .process_time = []() noexcept { return u64(Kernel::sceKernelGetProcessTime()); },
    .tsc = []() noexcept { return u64(Kernel::sceKernelReadTsc()); },
    .logs = [](u64 level) noexcept { return u64(Common::Log::ShouldLog(Common::Log::Level(level))); },
    .log = [](u64 level, const char *file, u64 line, const char *function, const char *text) noexcept {
        Common::Log::Write(Common::Log::Class::Lib_VideoOut, Common::Log::Level(level), file, int(line), function, text);
    },
    .sleep_accurate = [](u64 ns) noexcept { Common::AccurateSleep(std::chrono::nanoseconds(ns), nullptr, false); },
    .sleep_precise = [](u64 until) noexcept { Common::PreciseSleepUntil(At(until)); },
    .counters = Counters,
};

// What the game imports. The original's other 22 functions are not among its imports.
void PS4_SYSV_ABI SetBufferAttribute(void *attribute, u32 format, u32 tiling, u32 aspect, u32 width, u32 height, u32 pitch) {
    gpu_vo_attribute(attribute, format, tiling, aspect, width, height, pitch);
}
s32 PS4_SYSV_ABI AddFlipEvent(s64 queue, s32 handle, void *udata) { return gpu_vo_add_flip_event(queue, handle, udata); }
s32 PS4_SYSV_ABI RegisterBuffers(s32 handle, s32 first, const void *addresses, s32 count, const void *attribute) {
    return gpu_vo_register(handle, first, addresses, count, attribute);
}
s32 PS4_SYSV_ABI SetFlipRate(s32 handle, s32 rate) { return gpu_vo_flip_rate(handle, rate); }
s32 PS4_SYSV_ABI SubmitFlip(s32 handle, s32 index, s32 mode, s64 arg) { return gpu_vo_submit(handle, index, mode, arg); }
s32 PS4_SYSV_ABI GetFlipStatus(s32 handle, void *status) { return gpu_vo_status(handle, status); }
s32 PS4_SYSV_ABI Open(s32, s32 bus, s32 index, const void *) { return gpu_vo_open_port(bus, index); }
s32 PS4_SYSV_ABI Close(s32 handle) { return gpu_vo_close(handle); }
} // namespace

// For gnmdriver.cpp.
s32 PS4_SYSV_ABI sceVideoOutGetBufferLabelAddress(s32 handle, uintptr_t *labels) { return gpu_vo_labels(handle, labels); }
s32 sceVideoOutSubmitEopFlip(s32 handle, u32 buffer, u32, s64 arg, void **) { return gpu_vo_submit_eop(handle, buffer, arg); }

void RegisterLib(Core::Loader::SymbolsResolver *sym) {
    gpu_vo_open(&world, 1);
    // Before the presenter's destructor: its threads use it.
    std::atexit([] { gpu_vo_stop(); });
    LIB_FUNCTION("SbU3dwp80lQ", "libSceVideoOut", 1, "libSceVideoOut", GetFlipStatus);
    LIB_FUNCTION("U46NwOiJpys", "libSceVideoOut", 1, "libSceVideoOut", SubmitFlip);
    LIB_FUNCTION("w3BY+tAEiQY", "libSceVideoOut", 1, "libSceVideoOut", RegisterBuffers);
    LIB_FUNCTION("HXzjK9yI30k", "libSceVideoOut", 1, "libSceVideoOut", AddFlipEvent);
    LIB_FUNCTION("CBiu4mCE1DA", "libSceVideoOut", 1, "libSceVideoOut", SetFlipRate);
    LIB_FUNCTION("i6-sR91Wt-4", "libSceVideoOut", 1, "libSceVideoOut", SetBufferAttribute);
    LIB_FUNCTION("Up36PTk687E", "libSceVideoOut", 1, "libSceVideoOut", Open);
    LIB_FUNCTION("uquVH4-Du78", "libSceVideoOut", 1, "libSceVideoOut", Close);
}
} // namespace Libraries::VideoOut
