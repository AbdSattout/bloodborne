// vk_presenter.cpp, vk_swapchain.cpp and their passes are gpu/presenter.blood, present_draw.blood, swapchain.blood and
// passes.blood now. This makes the objects of the renderer and gives them to Blood, with frame generation, which stays C++.
// The swapchain's, the passes' and the frames' members of the classes stay empty.
#include "port_gpu.h"
#include "present_world.h"
#include "core/emulator_settings.h"
#include "video_core/host_shaders/fs_tri_vert.h"
#include "video_core/host_shaders/fsr_easu_comp.h"
#include "video_core/host_shaders/fsr_rcas_comp.h"
#include "video_core/host_shaders/post_process_frag.h"
#include "video_core/renderer_vulkan/vk_frame_capture.h"
#include "video_core/renderer_vulkan/vk_platform.h"
#include "video_core/renderer_vulkan/vk_presenter.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"
#include "video_core/renderer_vulkan/vk_temporal_upscaler.h"

namespace Vulkan {
namespace {
BLOOD(void, gpu_swapchain_open, (const PresentWorld *world))
BLOOD(void, gpu_swapchain_close, ()) // the passes too
BLOOD(void, gpu_present_open, ())    // the menu too
BLOOD(void, gpu_present_ready, ())
BLOOD(void, gpu_present_close, ())

// What Blood has by its constants.
static_assert(sizeof(SubmitInfo) == 144 && offsetof(SubmitInfo, fence) == 128 && offsetof(SubmitInfo, num_wait_semas) == 136);
static_assert(offsetof(Libraries::VideoOut::BufferAttributeGroup, attrib) == 8);
static_assert(sizeof(Frame) == 152 && sizeof(FrameGenerator::Output) == 16 && FrameGenerator::MaxGenerated == 3);
static_assert(sizeof(std::mutex) == 8 && offsetof(TemporalUpscaler::Display, width) == 12);

PresentWorld world;
FrameGenerator *generator;
template <typename T> void Shader(T &out, const auto &code) { out = {std::data(code), std::size(code) * sizeof(code[0])}; }
} // namespace

Swapchain::Swapchain(const Instance &instance_, const Frontend::WindowSDL &window_)
    : instance{instance_}, window{window_}, surface{CreateSurface(instance.GetInstance(), window)} {
    world.surface = surface;
    world.instance = &instance;
    world.window_object = &window;
    gpu_swapchain_open(&world);
}
Swapchain::~Swapchain() { gpu_swapchain_close(); }

Presenter::Presenter(Frontend::WindowSDL &window_, AmdGpu::Liverpool *liverpool_)
    : window{window_}, liverpool{liverpool_},
      instance{window, EmulatorSettings.GetGpuId(), EmulatorSettings.IsVkValidationEnabled(),
               EmulatorSettings.IsVkCrashDiagnosticEnabled()},
      draw_scheduler{instance, true}, present_scheduler{instance}, flip_scheduler{instance},
      swapchain{instance, window}, runtime{instance, draw_scheduler},
      rasterizer{std::make_unique<Rasterizer>(instance, draw_scheduler, runtime, liverpool)},
      texture_cache{rasterizer->GetTextureCache()} {
    Shader(world.triangle, FS_TRI_VERT);
    Shader(world.post_process, POST_PROCESS_FRAG);
    Shader(world.easu, FSR_EASU_COMP);
    Shader(world.rcas, FSR_RCAS_COMP);
    world.draw = &draw_scheduler;
    world.present = &present_scheduler;
    world.flip = &flip_scheduler;
    world.submit_lock = &Scheduler::submit_mutex;
    world.rasterizer = rasterizer.get();
    world.later_at_once = [](void *scheduler, void (*function)(const u64 *), const u64 *words) noexcept {
        static_cast<Scheduler *>(scheduler)->DeferPriorityOperation([function, copy = std::array{words[0], words[1], words[2], words[3]}] { function(copy.data()); });
    };

    world.wanted = []() noexcept -> u64 { return generator->Wanted(); };
    world.wanted_count = []() noexcept -> u64 { return generator->WantedCount(); };
    world.overlaps = []() noexcept -> u64 { return FrameGenerator::OverlapWanted(); };
    world.hudless = [](u64 format, u64 *size) noexcept -> VkImageView {
        vk::Extent2D its{};
        const auto view = generator->Hudless(vk::Format(format), its);
        *size = its.width | u64(its.height) << 32;
        return view;
    };
    world.generate = [](PresentGenerate *w, const void *outputs) noexcept -> u64 {
        vk::CommandBuffer commands{w->commands};
        const u32 made = generator->Generate(commands, w->color, w->color_view, vk::ImageUsageFlags{w->color_usage},
            w->hudless, w->hudless_view, w->width, w->height,
            std::span{static_cast<const FrameGenerator::Output *>(outputs), w->count});
        w->commands = commands;
        return made;
    };
    world.skip = []() noexcept { generator->Skip(); };
    world.release = []() noexcept { generator->Release(); };
    world.ticket = [](u64 *out) noexcept {
        const auto ticket = generator->CompletionTicket();
        out[0] = u64(VkSemaphore(ticket.semaphore));
        out[1] = ticket.tick;
    };
    world.drain = []() noexcept { generator->DrainOverlap(); };

    gpu_present_open();
    frame_generator = std::make_unique<FrameGenerator>(instance, draw_scheduler);
    generator = frame_generator.get();
    gpu_present_ready();
    rasterizer->GetUpscaler().SetFrameGenerator(generator);
}
Presenter::~Presenter() {
    // Video out's threads end here first: they use what follows.
    gpu_present_close();
    rasterizer->GetUpscaler().SetFrameGenerator(nullptr);
}
} // namespace Vulkan

extern "C" {
/// The renderer, which lives until the program ends. `processor` is Blood's (gpu/queues.blood).
void bb_gpu_presenter_new(Frontend::WindowSDL *window, AmdGpu::Liverpool *processor) {
    static std::unique_ptr<Vulkan::Presenter> presenter;
    presenter = std::make_unique<Vulkan::Presenter>(*window, processor);
}
// The rasterizer still tells the frame capture in C++.
void bb_gpu_capture_display(u64 address) { Vulkan::FrameCapture::AddDisplayBuffer(address); }
void bb_gpu_capture_flip(u64 address) { Vulkan::FrameCapture::OnFlip(address); }
}
