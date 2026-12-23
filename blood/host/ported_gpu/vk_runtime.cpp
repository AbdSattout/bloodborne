// renderer_vulkan/vk_runtime.cpp and texture_cache/blit_helper.cpp are gpu/vk_runtime.blood and gpu/blit_helper.blood
// now. Here: their functions for the C++ that calls them, and what they call in C++ (RuntimeCpp in gpu/vk_runtime.blood),
// most of all the scheduler.
#include <fmt/format.h>
#include "port_gpu.h"
#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_runtime.h"
#include "video_core/renderer_vulkan/vk_scene_resolution.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/texture_cache/blit_helper.h"
#include "video_core/texture_cache/image.h"

#include "video_core/host_shaders/color_to_ms_depth_frag.h"
#include "video_core/host_shaders/fs_tri_vert.h"
#include "video_core/host_shaders/ms_image_blit_frag.h"
#include "video_core/host_shaders/ms_image_blit_msaa_frag.h"

namespace Vulkan {
BLOOD(void, gpu_runtime_open, (void *self))
BLOOD(u32, gpu_runtime_is_accessed, (void *self, const void *buffer, u64 offset, u64 size, u32 written))
BLOOD(void, gpu_runtime_access, (void *self, const void *buffer, u64 offset, u64 size, u64 stage, u64 access))
BLOOD(void, gpu_runtime_flush_barriers, (void *self))
BLOOD(void, gpu_runtime_copy_buffer, (void *self, const void *src, const void *dst, const void *copies, u64 n))
BLOOD(void, gpu_runtime_fill_buffer, (void *self, const void *dst, u64 offset, u64 size, u32 value))
BLOOD(void, gpu_runtime_buffer_image, (u32 how, void *self, void *image, const void *buffer, const void *copies, u64 n))
BLOOD(void, gpu_runtime_copy_image, (u32 how, void *self, void *src, void *dst, u64 a, u64 b))
BLOOD(void, gpu_runtime_clear, (void *self, void *dst, const void *range, const void *color))
BLOOD(void, gpu_runtime_set_samples, (void *self, void *image, u32 samples, u32 copy))
BLOOD(void, gpu_blit_open, (void *self))
BLOOD(void, gpu_blit_close, (void *self))

using VideoCore::Buffer;
using VideoCore::Image;
using VideoCore::SubresourceRange;

Runtime::Runtime(const Instance &instance_, Scheduler &scheduler_) : instance{instance_}, scheduler{scheduler_}, staging_pool{instance_, scheduler_} {
    blit_helper = std::make_unique<VideoCore::BlitHelper>(instance, scheduler);
    // Blood reads the vector's address and size as its first two words.
    ASSERT(reinterpret_cast<void **>(&image_barriers)[0] == image_barriers.data() && reinterpret_cast<u64 *>(&image_barriers)[2] == image_barriers.capacity());
    gpu_runtime_open(this);
}
void Runtime::TickFrame() { staging_pool.TickFrame(); }
void Runtime::CopyBuffer(const Buffer *src, const Buffer *dst, std::span<const vk::BufferCopy> copies) {
    gpu_runtime_copy_buffer(this, src, dst, copies.data(), copies.size());
}
void Runtime::FillBuffer(const Buffer *dst, u64 offset, u64 size, u32 value) { gpu_runtime_fill_buffer(this, dst, offset, size, value); }
// Runs for every image of every draw and mostly has nothing to do: GetBarriers knows that without a call into Blood.
bool Runtime::Transit(Image *image, vk::ImageLayout layout, vk::PipelineStageFlags2 stage, vk::AccessFlags2 access, std::optional<SubresourceRange> range) {
    BeforeImageAccess();
    if (scene_targets) scene_targets->NativeAccess(*image, access);
    const size_t n = image_barriers.size();
    image->GetBarriers(image_barriers, layout, access, stage, range);
    return image_barriers.size() != n;
}
void Runtime::UploadImage(Image *dst, const Buffer *src, std::span<const vk::BufferImageCopy> copies) {
    gpu_runtime_buffer_image(0, this, dst, src, copies.data(), copies.size());
}
void Runtime::UploadImageFront(Image *dst, const Buffer *src, std::span<const vk::BufferImageCopy> copies) {
    gpu_runtime_buffer_image(1, this, dst, src, copies.data(), copies.size());
}
void Runtime::DownloadImage(Image *src, const Buffer *dst, std::span<const vk::BufferImageCopy> copies) {
    gpu_runtime_buffer_image(2, this, src, dst, copies.data(), copies.size());
}
void Runtime::CopyImage(Image *src, Image *dst) { gpu_runtime_copy_image(0, this, src, dst, 0, 0); }
void Runtime::CopyImageWithBuffer(Image *src, Image *dst, const Buffer *buffer, u64 offset) { gpu_runtime_copy_image(1, this, src, dst, u64(buffer), offset); }
void Runtime::CopyMip(Image *src, Image *dst, u32 mip, u32 slice) { gpu_runtime_copy_image(2, this, src, dst, mip, slice); }
void Runtime::CopyColorAndDepth(Image *src, Image *dst) { gpu_runtime_copy_image(3, this, src, dst, 0, 0); }
void Runtime::CopyDepthStencil(Image *src, Image *dst, const SubresourceRange &range) { gpu_runtime_copy_image(4, this, src, dst, u64(&range), 0); }
void Runtime::ResolveImage(Image *src, Image *dst, const SubresourceRange &from, const SubresourceRange &to) {
    gpu_runtime_copy_image(5, this, src, dst, u64(&from), u64(&to));
}
void Runtime::ClearImage(Image *dst, const SubresourceRange &range, const vk::ClearValue &value) { gpu_runtime_clear(this, dst, &range, &value.color); }
void Runtime::SetBackingSamples(Image *image, u32 num_samples, bool copy_backing) {
    BeforeImageAccess();
    if (image->backing && image->backing->num_samples != num_samples) gpu_runtime_set_samples(this, image, num_samples, copy_backing);
}
void Runtime::AccessBuffer(const Buffer *buffer, u64 offset, u64 size, vk::PipelineStageFlags2 stage, vk::AccessFlags2 access) {
    gpu_runtime_access(this, buffer, offset, size, VkPipelineStageFlags2(stage), VkAccessFlags2(access));
}
bool Runtime::IsBufferAccessed(const Buffer *buffer, u64 offset, u64 size, bool check_read_access) {
    return gpu_runtime_is_accessed(this, buffer, offset, size, check_read_access);
}
void Runtime::FlushBarriers() { gpu_runtime_flush_barriers(this); }

// What to resume afterwards, 0 for nothing. `what` is a constant: its address is part of the label.
static u64 Mark(Runtime &runtime, const char *what, const Image &image) {
    auto *profiler = GpuProfiler::Get();
    if (!profiler || !profiler->Records(&runtime.GetScheduler())) return 0;
    const u64 resume = profiler->Current();
    const auto &info = image.info;
    const u64 key = u64(what) << 20 ^ u64(info.pixel_format) << 40 ^ u64(info.size.width) << 16 ^ info.size.height ^ 0x7A5Full;
    profiler->Mark(key, [&] { return fmt::format("{} {} {}x{}", what, vk::to_string(info.pixel_format), info.size.width, info.size.height); });
    return resume;
}
// Its users in C++: the scene's proxies.
Runtime::TransferMark::TransferMark(Runtime &runtime, const char *what, const Image &image) : profiler{GpuProfiler::Get()}, resume{Mark(runtime, what, image)} {}
Runtime::TransferMark::~TransferMark() { if (resume) profiler->Resume(resume); }
} // namespace Vulkan

namespace VideoCore {
// Only the runtime uses its copies.
BlitHelper::BlitHelper(const Vulkan::Instance &instance_, Vulkan::Scheduler &scheduler_) : instance{instance_}, scheduler{scheduler_} { Vulkan::gpu_blit_open(this); }
BlitHelper::~BlitHelper() { Vulkan::gpu_blit_close(this); }
} // namespace VideoCore

using namespace Vulkan;
extern "C" {
using Job = void (*)(u64 *words, VkCommandBuffer);
void bb_gpu_run_end_rendering(Scheduler *s) { s->EndRendering(); }
const void *bb_gpu_run_data(Scheduler *s, const u64 *from, u64 bytes) { return s->RecordData(std::span<const u64>{from, bytes / 8}).data(); }
void *bb_gpu_run_room(Scheduler *s, u64 bytes) {
    // Commands that do not wait run at once, before the next call. Otherwise the copy of this in the chunk is the room.
    static thread_local std::vector<u64> now;
    if (now.size() < (bytes + 7) / 8) now.resize((bytes + 7) / 8 + 512);
    return const_cast<u64 *>(s->RecordData(std::span<const u64>{now.data(), (bytes + 7) / 8}).data());
}
void bb_gpu_run_record(Scheduler *s, Job f, const u64 *words) {
    std::array<u64, 5> job;
    std::copy_n(words, job.size(), job.data());
    s->Record([f, job](vk::CommandBuffer cmdbuf) mutable { f(job.data(), cmdbuf); });
}
void bb_gpu_run_front_copy(Scheduler *s, const vk::ImageMemoryBarrier2 *barriers, u64 n_barriers, Job f, const u64 *words, const vk::BufferImageCopy *regions, u64 n) {
    std::array<u64, 5> job;
    std::copy_n(words, job.size(), job.data());
    s->RecordFrontCopy({barriers, n_barriers}, [f, job, all = std::vector(regions, regions + n)](vk::CommandBuffer cmdbuf) mutable {
        job.back() = u64(all.data());
        f(job.data(), cmdbuf);
    });
}
void bb_gpu_run_defer(Scheduler *s, void (*f)(u64, u64), u64 a, u64 b) { s->DeferOperation([f, a, b] { f(a, b); }); }
void bb_gpu_run_begin(Scheduler *s, VkImageView view, u32 layout, u32 width, u32 height, u32 depth) {
    RenderState state{};
    state.width = u16(width);
    state.height = u16(height);
    state.num_layers = 1;
    state.num_color_attachments = !depth;
    auto &to = depth ? state.depth_stencil_attachment : state.color_attachments[0];
    to.image_view = view;
    to.image_layout = vk::ImageLayout(layout);
    if (depth) to.has_depth = to.depth_clear = true;
    else to.is_clear = true;
    s->BeginRendering(state);
}
VkCommandBuffer bb_gpu_run_commands(Scheduler *s) { return s->CommandBuffer(); }
void bb_gpu_run_invalidate(Scheduler *s) { s->GetDynamicState().Invalidate(); }
void bb_gpu_run_native_access(SceneTargets *targets, VideoCore::Image *image, u64 access) { targets->NativeAccess(*image, vk::AccessFlags2(access)); }
u32 bb_gpu_run_maintenance8(const Instance *instance) { return instance->IsMaintenance8Supported(); }
void *bb_gpu_run_backing(VideoCore::Image *image, u32 samples) {
    for (auto &b : image->backing_images) if (b.num_samples == samples) return &b;
    return nullptr;
}
void *bb_gpu_run_new_backing(const Instance *instance, VideoCore::Image *image, u32 samples) {
    auto &b = image->backing_images.emplace_back();
    b.num_samples = samples;
    b.image = VideoCore::UniqueImage{instance->GetDevice(), instance->GetAllocator()};
    return &b;
}
u64 bb_gpu_run_mark(Runtime *runtime, u32 which, const VideoCore::Image *image) { return Mark(*runtime, which ? "image download" : "image upload", *image); }
void bb_gpu_run_unmark(u64 resume) { GpuProfiler::Get()->Resume(resume); }
const u32 *bb_gpu_run_blit_code(u32 which, u64 *bytes) {
    const std::span<const u32> all[] = {FS_TRI_VERT, COLOR_TO_MS_DEPTH_FRAG, MS_IMAGE_BLIT_MSAA_FRAG, MS_IMAGE_BLIT_FRAG};
    *bytes = all[which].size_bytes();
    return all[which].data();
}
}
