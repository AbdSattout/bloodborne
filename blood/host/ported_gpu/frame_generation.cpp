// Frame generation, which stays C++ (vk_frame_generation.cpp): how gpu/world.blood makes it, and its functions for the
// presenter (gpu/present_draw.blood), in the table of present_world.h.
#include "port_gpu.h"
#include "present_world.h"
#include "video_core/renderer_vulkan/vk_frame_generation.h"

using namespace Vulkan;
static_assert(sizeof(FrameGenerator::Output) == 16 && FrameGenerator::MaxGenerated == 3);
static FrameGenerator *generator; // as long as the program

extern "C" {
FrameGenerator *bb_gpu_generation_new(const Instance *instance, Scheduler *scheduler) { return generator = new FrameGenerator(*instance, *scheduler); }
void bb_gpu_generation_doors(PresentWorld *world) {
    world->wanted = []() noexcept -> u64 { return generator->Wanted(); };
    world->wanted_count = []() noexcept -> u64 { return generator->WantedCount(); };
    world->overlaps = []() noexcept -> u64 { return FrameGenerator::OverlapWanted(); };
    world->hudless = [](u64 format, u64 *size) noexcept -> VkImageView {
        vk::Extent2D its{};
        const auto view = generator->Hudless(vk::Format(format), its);
        *size = its.width | u64(its.height) << 32;
        return view;
    };
    world->generate = [](PresentGenerate *w, const void *outputs) noexcept -> u64 {
        vk::CommandBuffer commands{w->commands};
        const u32 made = generator->Generate(commands, w->color, w->color_view, vk::ImageUsageFlags{w->color_usage},
            w->hudless, w->hudless_view, w->width, w->height,
            std::span{static_cast<const FrameGenerator::Output *>(outputs), w->count});
        w->commands = commands;
        return made;
    };
    world->skip = []() noexcept { generator->Skip(); };
    world->release = []() noexcept { generator->Release(); };
    world->ticket = [](u64 *out) noexcept {
        const auto ticket = generator->CompletionTicket();
        out[0] = u64(VkSemaphore(ticket.semaphore));
        out[1] = ticket.tick;
    };
    world->drain = []() noexcept { generator->DrainOverlap(); };
}
}
