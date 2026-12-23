// texture_cache/image.cpp, image_info.cpp, image_view.cpp, sampler.cpp, host_compatibility.cpp and tile_manager.cpp
// are gpu/image*.blood and gpu/tile_manager.blood now. Here: their functions for the C++ that calls them, and what
// they call in C++ (ImageCpp in gpu/image_info.blood).
#include "bbport_toggles.h"
#include "common/assert.h"
#include "core/libraries/kernel/process.h"
#include "core/libraries/videoout/buffer.h"
#include "port_gpu.h"
#include "shader_recompiler/resource.h"
#include "video_core/renderer_vulkan/liverpool_to_vk.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_runtime.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/texture_cache/blit_helper.h"
#include "video_core/texture_cache/host_compatibility.h"
#include "video_core/texture_cache/image.h"
#include "video_core/texture_cache/sampler.h"
#include "video_core/texture_cache/tile_manager.h"

#include "video_core/host_shaders/tiling_macro_128_comp.h"
#include "video_core/host_shaders/tiling_macro_16_comp.h"
#include "video_core/host_shaders/tiling_macro_32_comp.h"
#include "video_core/host_shaders/tiling_macro_64_comp.h"
#include "video_core/host_shaders/tiling_macro_8_comp.h"
#include "video_core/host_shaders/tiling_macro_96_comp.h"
#include "video_core/host_shaders/tiling_micro_128_comp.h"
#include "video_core/host_shaders/tiling_micro_16_comp.h"
#include "video_core/host_shaders/tiling_micro_32_comp.h"
#include "video_core/host_shaders/tiling_micro_64_comp.h"
#include "video_core/host_shaders/tiling_micro_8_comp.h"
#include "video_core/host_shaders/tiling_micro_96_comp.h"

BLOOD(void, gpu_image_info_shown, (void *info, const void *group, u64 address))
BLOOD(void, gpu_image_info_color, (void *info, const void *cb, u32 hint, u32 neo))
BLOOD(void, gpu_image_info_depth, (void *info, const void *db, u32 layers, u64 htile, u32 hint, u32 write))
BLOOD(void, gpu_image_info_texture, (void *info, const void *sharp, u32 used, u32 neo))
BLOOD(void, gpu_image_update_size, (void *info))
BLOOD(u32, gpu_image_compare, (u32 what, u64 a, u64 b, u32 mip))
BLOOD(void, gpu_image_view_texture, (void *view, const void *sharp, u32 used))
BLOOD(void, gpu_image_view_color, (void *view, const void *cb))
BLOOD(void, gpu_image_view_depth, (void *view, const void *db, u32 slices, u32 written))
BLOOD(VkImageView, gpu_image_view_make, (const void *instance, const void *view, const void *image, u32 min_lod))
BLOOD(VkSampler, gpu_image_sampler, (const void *sharp, u64 borders, u32 compare, float extra_bias, const void *can))
BLOOD(void, gpu_image_destroy, (void *own))
BLOOD(u32, gpu_image_try, (void *own, const void *from, u32 must))
BLOOD(void, gpu_image_make, (void *image, const void *instance, u32 can))
BLOOD(u32, gpu_image_retry, (void *image))
BLOOD(u32, gpu_image_find_view, (void *image, const void *view, u32 own_samples, const void *views, u64 n, const void *numbers))
BLOOD(void, gpu_image_barriers, (void *image, void *barriers, u32 layout, u64 access, u64 stage, const void *range))
BLOOD(void, gpu_tile_open, (void *out))
BLOOD(void, gpu_tile_close, ())
BLOOD(void, gpu_tile_detile, (void *manager, VkBuffer from, u64 offset, const void *info, u32 front, u64 *out))
BLOOD(void, gpu_tile_tile, (void *manager, void *image, void *copies, u64 n, const void *to, VkBuffer handle, u64 offset))

namespace VideoCore {
using namespace Vulkan;

static u32 Neo() { return Libraries::Kernel::sceKernelIsNeoMode() != 0; }
static u32 Used(const Shader::ImageResource &d) { return u32(d.is_depth) | u32(d.is_array) << 1 | u32(d.is_written) << 2; }

ImageInfo::ImageInfo(const Libraries::VideoOut::BufferAttributeGroup &group, VAddr cpu_address) noexcept {
    gpu_image_info_shown(this, &group, cpu_address);
}
ImageInfo::ImageInfo(const AmdGpu::ColorBuffer &buffer, AmdGpu::CbDbExtent hint) noexcept {
    gpu_image_info_color(this, &buffer, hint.raw, Neo());
}
ImageInfo::ImageInfo(const AmdGpu::DepthBuffer &buffer, u32 num_slices, VAddr htile_address, AmdGpu::CbDbExtent hint,
                     bool write_buffer) noexcept {
    gpu_image_info_depth(this, &buffer, num_slices, htile_address, hint.raw, write_buffer);
}
ImageInfo::ImageInfo(const AmdGpu::Image &image, const Shader::ImageResource &desc) noexcept {
    gpu_image_info_texture(this, &image, Used(desc), Neo());
}
void ImageInfo::UpdateSize() { gpu_image_update_size(this); }
bool ImageInfo::IsCompatible(const ImageInfo &info) const { return gpu_image_compare(0, u64(this), u64(&info), 0); }
s32 ImageInfo::MipOf(const ImageInfo &info) const { return s32(gpu_image_compare(1, u64(this), u64(&info), 0)); }
s32 ImageInfo::SliceOf(const ImageInfo &info, s32 mip) const { return s32(gpu_image_compare(2, u64(this), u64(&info), u32(mip))); }
bool IsVulkanFormatCompatible(vk::Format base, vk::Format view) { return base == view || gpu_image_compare(3, u64(base), u64(view), 0); }

ImageViewInfo::ImageViewInfo(const AmdGpu::Image &image, const Shader::ImageResource &desc) noexcept
    : is_storage{desc.is_written} {
    gpu_image_view_texture(this, &image, Used(desc));
}
ImageViewInfo::ImageViewInfo(const AmdGpu::ColorBuffer &col_buffer) noexcept { gpu_image_view_color(this, &col_buffer); }
ImageViewInfo::ImageViewInfo(const AmdGpu::DepthBuffer &depth_buffer, AmdGpu::DepthView view, AmdGpu::DepthControl ctl) {
    gpu_image_view_depth(this, &depth_buffer, std::bit_cast<u32>(view), ctl.depth_write_enable);
}

template <typename T, typename Raw>
static auto Own(const Instance &instance, Raw raw) {
    return vk::UniqueHandle<T, vk::detail::DispatchLoaderDynamic>(
        T{raw}, vk::detail::ObjectDestroy<vk::Device, vk::detail::DispatchLoaderDynamic>(instance.GetDevice()));
}

ImageView::ImageView(const Instance &instance, const ImageViewInfo &info_, const Image &image)
    : info{info_}, image_view{Own<vk::ImageView>(instance, gpu_image_view_make(&instance, &info, &image,
                                                                              instance.IsImageViewMinLodSupported()))} {}
ImageView::~ImageView() = default;

Sampler::Sampler(const Instance &instance, const AmdGpu::Sampler &sampler, const AmdGpu::BorderColorBuffer borders,
                 bool is_depth, float extra_lod_bias) {
    const struct { u32 anisotropy, custom_border; float max_anisotropy, max_lod_bias; } can{
        instance.IsAnisotropicFilteringSupported(), instance.IsCustomBorderColorSupported(),
        instance.MaxSamplerAnisotropy(), instance.MaxSamplerLodBias()};
    handle = Own<vk::Sampler>(instance, gpu_image_sampler(&sampler, std::bit_cast<u64>(borders), is_depth, extra_lod_bias, &can));
}
Sampler::~Sampler() = default;

UniqueImage::~UniqueImage() { Destroy(); }
void UniqueImage::Destroy() { if (image) gpu_image_destroy(this); }
void UniqueImage::Create(const vk::ImageCreateInfo &ci) { gpu_image_try(this, &ci, 1); }
bool UniqueImage::TryCreate(const vk::ImageCreateInfo &ci) { return gpu_image_try(this, &ci, 0); }

Image::Image(const Instance &instance, Runtime &runtime_, Common::SlotVector<ImageView> &slot_image_views_, const ImageInfo &info_)
    : guest_begin{info_.guest_address}, guest_end{info_.guest_address + info_.guest_size}, info{info_}, runtime{&runtime_},
      slot_image_views{&slot_image_views_} {
    BbStats::Timer timer{BbStats::t_image_create};
    if (info.pixel_format == vk::Format::eUndefined) return;
    mip_hashes.resize(info.resources.levels);
    backing = &backing_images.emplace_back();
    backing->num_samples = info.num_samples;
    backing->image = UniqueImage{instance.GetDevice(), instance.GetAllocator()};
    gpu_image_make(this, &instance, u32(instance.Is2dViewOf3dSupported()) | u32(instance.IsBlockTexelViewSupported()) << 1 |
                                        u32(instance.IsAttachmentFeedbackLoopLayoutSupported()) << 2);
}
Image::~Image() = default;
bool Image::RetryAllocation() { return gpu_image_retry(this); }

static ImageViewId Find(Image &image, const ImageViewInfo &view, bool own_samples) {
    const auto &b = *image.backing;
    return {gpu_image_find_view(&image, &view, own_samples, b.image_view_infos.data(), b.image_view_infos.size(), b.image_view_ids.data())};
}
// The two that run for every image of every draw. A call into Blood has 5 ns of its own, more than their usual work:
// until the texture cache is Blood too, their answer without any work is here, and only that.
ImageView &Image::FindView(const ImageViewInfo &view, bool ensure_guest_samples) {
    const auto &b = *backing;
    if ((!ensure_guest_samples || b.num_samples > 1 == info.num_samples > 1) && b.last_view < b.image_view_infos.size() && b.image_view_infos[b.last_view] == view)
        return (*slot_image_views)[b.image_view_ids[b.last_view]];
    return (*slot_image_views)[Find(*this, view, ensure_guest_samples)];
}
void Image::GetBarriers(Barriers &barriers, vk::ImageLayout layout, vk::AccessFlags2 access, vk::PipelineStageFlags2 stage,
                        std::optional<SubresourceRange> range) {
    using enum vk::AccessFlagBits2;
    const auto &s = backing->state;
    if (s.layout == layout && s.access_mask == access && !(access & (eTransferWrite | eShaderWrite | eMemoryWrite)) &&
        backing->subresource_states.empty() && (!range || range->base == SubresourceBase{} && range->extent == info.resources))
        return;
    gpu_image_barriers(this, &barriers, u32(layout), u64(VkAccessFlags2(access)), u64(VkPipelineStageFlags2(stage)), range ? &*range : nullptr);
}

// The pipelines are Blood's; `tiling_pipelines` stays empty.
TileManager::TileManager(const Instance &instance_, Scheduler &scheduler_, Runtime &runtime_, StreamBuffer &stream_buffer_)
    : instance{instance_}, scheduler{scheduler_}, runtime{runtime_}, stream_buffer{stream_buffer_} {
    struct { VkDescriptorSetLayout sets; VkPipelineLayout layout; } made{};
    gpu_tile_open(&made);
    desc_layout = Own<vk::DescriptorSetLayout>(instance, made.sets);
    pl_layout = Own<vk::PipelineLayout>(instance, made.layout);
}
TileManager::~TileManager() { gpu_tile_close(); }
std::pair<const Buffer *, u64> TileManager::DetileImage(const Buffer *in_buffer, u64 in_offset, const ImageInfo &info, bool front) {
    if (!info.props.is_tiled) return {in_buffer, in_offset};
    u64 out[2];
    gpu_tile_detile(this, in_buffer->Handle(), in_offset, &info, front, out);
    return {reinterpret_cast<const Buffer *>(out[0]), out[1]};
}
void TileManager::TileImage(Image &image, std::span<vk::BufferImageCopy> copies, const Buffer *to, u64 offset) {
    gpu_tile_tile(this, &image, copies.data(), copies.size(), to, to->Handle(), offset);
}
} // namespace VideoCore

using namespace VideoCore;
namespace To = Vulkan::LiverpoolToVK;

extern "C" {
u64 bb_image_surface(u32 data, u32 number) {
    const auto format = To::SurfaceFormat(AmdGpu::DataFormat(data), AmdGpu::NumberFormat(number));
    return u64(AmdGpu::NumBitsPerBlock(AmdGpu::DataFormat(data))) << 32 | u32(format);
}
u32 bb_image_format(u32 what, u32 a, u32 b) {
    switch (what) {
    case 0: return u32(To::DepthFormat(AmdGpu::DepthBuffer::ZFormat(a), AmdGpu::DepthBuffer::StencilFormat(b)));
    case 1: return AmdGpu::NumBitsPerElement(AmdGpu::DataFormat(a));
    case 2: return u32(To::NumSamples(a, vk::SampleCountFlags(b)));
    case 3: return u32(To::ClampMode(AmdGpu::ClampMode(a)));
    case 4: return u32(To::DepthCompare(AmdGpu::DepthCompare(a)));
    case 5: return u32(To::Filter(AmdGpu::Filter(a)));
    case 6: return u32(To::MipFilter(AmdGpu::MipFilter(a)));
    case 7: return u32(To::BorderColor(AmdGpu::BorderColor(a)));
    }
    return 0;
}
void bb_image_text(u32 what, u64 value, char *to) {
    const std::string text = what == 0   ? vk::to_string(vk::Format(value))
                             : what == 1 ? vk::to_string(vk::ImageType(value))
                             : what == 2 ? vk::to_string(vk::ImageCreateFlags(u32(value)))
                             : what == 3 ? vk::to_string(vk::ImageUsageFlags(u32(value)))
                                         : vk::to_string(vk::Result(s32(value)));
    std::snprintf(to, 512, "%s", text.c_str());
}
u32 bb_image_supported_format(const Vulkan::Instance *instance, u32 format, u64 features) {
    return u32(instance->GetSupportedFormat(vk::Format(format), vk::FormatFeatureFlags2(features)));
}
void bb_image_over_budget() { Vulkan::NoteOverBudget("image"); }
u32 bb_image_new_view(VideoCore::Image *image, const ImageViewInfo *view) {
    const auto id = image->slot_image_views->insert(image->runtime->GetInstance(), *view, *image);
    image->backing->image_view_infos.emplace_back(*view);
    image->backing->image_view_ids.emplace_back(id);
    return id.index;
}
u32 bb_image_view_with_samples(VideoCore::Image *image, const ImageViewInfo *view) {
    image->runtime->SetBackingSamples(image, image->info.num_samples);
    return VideoCore::Find(*image, *view, false).index;
}
void *bb_image_more_barriers(VideoCore::Image::Barriers *barriers) { return &barriers->emplace_back(); }
void bb_image_split_states(VideoCore::Image *image) {
    image->backing->subresource_states.resize(image->info.resources.levels * image->info.resources.layers);
    std::ranges::fill(image->backing->subresource_states, image->backing->state);
}

const u32 *bb_tile_code(u32 bits, u32 is_macro, u64 *bytes) {
    const auto pick = [&](const auto &macro, const auto &micro) {
        const std::span<const u32> code = is_macro ? std::span<const u32>{macro} : std::span<const u32>{micro};
        *bytes = code.size_bytes();
        return code.data();
    };
    switch (bits) {
    case 8: return pick(TILING_MACRO_8_COMP, TILING_MICRO_8_COMP);
    case 16: return pick(TILING_MACRO_16_COMP, TILING_MICRO_16_COMP);
    case 32: return pick(TILING_MACRO_32_COMP, TILING_MICRO_32_COMP);
    case 64: return pick(TILING_MACRO_64_COMP, TILING_MICRO_64_COMP);
    case 96: return pick(TILING_MACRO_96_COMP, TILING_MICRO_96_COMP);
    default: return pick(TILING_MACRO_128_COMP, TILING_MICRO_128_COMP);
    }
}
// The first members of a TileManager.
struct TileParts { Vulkan::Instance &instance; Vulkan::Scheduler &scheduler; Vulkan::Runtime &runtime; StreamBuffer &stream; };
VkBuffer bb_tile_params(TileParts *t, const void *words, u64 bytes, u64 *offset) {
    *offset = t->stream.Copy(words, bytes, t->instance.UniformMinAlignment());
    return t->stream.Handle();
}
const Buffer *bb_tile_request(TileParts *t, u64 bytes, VkBuffer *handle, u64 *offset) {
    const auto staging = t->runtime.GetStagingPool().Request(bytes, MemoryType::DeviceLocal);
    *handle = staging.buffer->Handle();
    *offset = staging.offset;
    return staging.buffer;
}
void bb_tile_end_rendering(TileParts *t) { t->scheduler.EndRendering(); }
void bb_tile_flush_barriers(TileParts *t) { t->runtime.FlushBarriers(); }
void bb_tile_wrote(TileParts *t, const Buffer *buffer, u64 offset, u64 bytes) {
    t->runtime.AccessBuffer(buffer, offset, bytes, vk::PipelineStageFlagBits2::eComputeShader, vk::AccessFlagBits2::eShaderWrite);
}
void bb_tile_download(TileParts *t, VideoCore::Image *image, const Buffer *buffer, const vk::BufferImageCopy *copies, u64 n) {
    t->runtime.DownloadImage(image, buffer, {copies, size_t(n)});
}
void bb_tile_record(TileParts *t, u32 how, void (*f)(VkCommandBuffer, u64 *), const u64 *words) {
    std::array<u64, 36> job;
    std::copy_n(words, job.size(), job.data());
    auto run = [f, job](vk::CommandBuffer cmdbuf) mutable { f(cmdbuf, job.data()); };
    if (how == 0) t->scheduler.Record(std::move(run));
    else if (how == 1) t->scheduler.RecordFrontCompute(std::move(run));
    else t->scheduler.RecordFrontStaging(std::move(run));
}
}
