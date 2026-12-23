// video_core/texture_cache/texture_cache.cpp is gpu/textures.blood and gpu/textures_collect.blood now, with the page
// table, the lists of use and their pools in gpu/textures_lists.blood. The members `page_table`, `lru_cache`,
// `sampler_lru_cache`, `samplers`, `download_images` and `image_page_counts` of the object stay empty.
#include "port_gpu.h"
#include <cstdio>
#include <memory>
#include <string>
#include <xxhash.h>
#include "bbport_overlay.h"
#include "bbport_process_memory.h"
#include "bbport_prompts.h"
#include "bbport_toggles.h"
#include "common/assert.h"
#include "core/emulator_settings.h"
#include "core/memory.h"
#include "video_core/buffer_cache/buffer_cache.h"
#include "video_core/page_manager.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_runtime.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/texture_cache/host_compatibility.h"
#include "video_core/texture_cache/texture_cache.h"
#include "video_core/texture_cache/tile_manager.h"
#include <vk_mem_alloc.h>

namespace VideoCore {
BLOOD(void, gpu_textures_open, (TextureCache * cache, const void *outside))
BLOOD(void, gpu_textures_close, (TextureCache * cache))
BLOOD(void, gpu_textures_downloads, (TextureCache * cache))
BLOOD(void, gpu_textures_invalidate, (TextureCache * cache, u64 address, u64 size))
BLOOD(void, gpu_textures_invalidate_gpu, (TextureCache * cache, u64 address, u64 size))
BLOOD(void, gpu_textures_unmap, (TextureCache * cache, u64 address, u64 size))
BLOOD(u32, gpu_textures_find, (TextureCache * cache, TextureCache::ImageDesc *desc, u32 exact))
BLOOD(u32, gpu_textures_find_range, (TextureCache * cache, u64 address, u64 size, u32 valid))
BLOOD(ImageView *, gpu_textures_view, (TextureCache * cache, u32 id, const TextureCache::ImageDesc *desc, TextureCache::ViewMemo *memo, u32 refresh))
BLOOD(ImageView *, gpu_textures_color_target, (TextureCache * cache, u32 id, const TextureCache::ImageDesc *desc))
BLOOD(ImageView *, gpu_textures_depth_target, (TextureCache * cache, u32 id, const TextureCache::ImageDesc *desc))
BLOOD(void, gpu_textures_refresh, (TextureCache * cache, Image *image))
BLOOD(void, gpu_textures_track, (TextureCache * cache, u32 id))
BLOOD(void, gpu_textures_touch, (TextureCache * cache, const Image *image))
BLOOD(u64, gpu_textures_reclaim, (TextureCache * cache, u64 address, u64 size, u64 bytes))
BLOOD(VkSampler, gpu_textures_sampler, (TextureCache * cache, const AmdGpu::Sampler *sampler, u64 border, u32 depth, u32 bias))
BLOOD(void, gpu_textures_collect, (TextureCache * cache))

namespace {
// Its 40 bits are 8 bytes in the interface.
AmdGpu::BorderColorBuffer Border(u64 bits) { return std::bit_cast<AmdGpu::BorderColorBuffer>(bits); }

u64 Card(const Vulkan::Instance *instance, u64 what) {
    switch (what) {
    case 0: return instance->CanReportMemoryUsage();
    case 1: return instance->IsIntegrated();
    case 2: return instance->GetTotalMemoryBudget();
    case 3: return instance->GetDeviceMemoryBudgetNow();
    case 4: return instance->GetDeviceMemoryUsage();
    default: return instance->GetMaxSamplerAllocationCount();
    }
}

void AllocatorDump(const Vulkan::Instance &instance, const char *path) {
    char *stats = nullptr;
    vmaBuildStatsString(instance.GetAllocator(), &stats, VK_TRUE);
    if (FILE *file = std::fopen(path, "wb")) {
        std::fputs(stats, file);
        std::fclose(file);
    }
    vmaFreeStatsString(instance.GetAllocator(), stats);
}
} // namespace

TextureCache::TextureCache(const Vulkan::Instance &instance_, Vulkan::Scheduler &scheduler_, Vulkan::Runtime &runtime_,
                           AmdGpu::Liverpool *liverpool_, BufferCache &buffer_cache_, PageManager &tracker_)
    : instance{instance_}, scheduler{scheduler_}, runtime{runtime_}, liverpool{liverpool_}, buffer_cache{buffer_cache_},
      tracker{tracker_}, blit_helper{instance, scheduler}, tile_manager{instance, scheduler, runtime, buffer_cache.GetStreamBuffer()},
      readback_linear_images{EmulatorSettings.IsReadbackLinearImagesEnabled()} {
    using Vulkan::Instance;
    using Vulkan::Runtime;
    using Vulkan::Scheduler;
    // What Blood uses of the rest. The order is that of the TEXO_ constants in gpu/textures.blood.
    static const struct Outside {
        u64 (*now)() = [] { return u64(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); };
        u64 (*tick)(Scheduler *) = [](Scheduler *s) { return s->CurrentTick(); };
        void (*watch)(PageManager *, u64, u64, u64) = [](PageManager *t, u64 at, u64 size, u64 track) {
            track ? t->UpdatePageWatchers<true>(at, size) : t->UpdatePageWatchers<false>(at, size);
        };
        u64 (*new_image)(TextureCache *, const ImageInfo *) = [](TextureCache *c, const ImageInfo *info) -> u64 {
            return c->slot_images.insert(c->instance, c->runtime, c->slot_image_views, *info).index;
        };
        u64 (*retry)(Image *) = [](Image *image) -> u64 { return image->RetryAllocation(); };
        void (*erase)(TextureCache *, u64, u64) = [](TextureCache *c, u64 id, u64 now) {
            now ? c->EraseImage(u32(id)) : c->scheduler.DeferOperation([c, id = ImageId{u32(id)}] { c->EraseImage(id); });
        };
        ImageView *(*find_view)(Image *, const ImageViewInfo *, u64) = [](Image *image, const ImageViewInfo *info, u64 samples) {
            return &image->FindView(*info, samples != 0);
        };
        u64 (*compatible)(u64, u64) = [](u64 a, u64 b) -> u64 { return IsVulkanFormatCompatible(vk::Format(a), vk::Format(b)); };
        u64 (*mip_of)(const ImageInfo *, const ImageInfo *) = [](const ImageInfo *a, const ImageInfo *b) -> u64 { return u32(a->MipOf(*b)); };
        u64 (*slice_of)(const ImageInfo *, const ImageInfo *, u64) = [](const ImageInfo *a, const ImageInfo *b, u64 mip) -> u64 {
            return u32(a->SliceOf(*b, s32(mip)));
        };
        void (*update_size)(ImageInfo *) = [](ImageInfo *info) { info->UpdateSize(); };
        void (*copy)(TextureCache *, u64, Image *, Image *, u64, u64) = [](TextureCache *c, u64 what, Image *from, Image *to, u64 mip, u64 slice) {
            if (what == 0) c->runtime.CopyColorAndDepth(from, to);
            else if (what == 1) c->runtime.CopyImage(from, to);
            else c->runtime.CopyMip(from, to, u32(mip), u32(slice));
        };
        void (*download)(TextureCache *, Image *, vk::BufferImageCopy *, u64) = [](TextureCache *c, Image *image, vk::BufferImageCopy *copy, u64 size) {
            const auto staging = c->runtime.GetStagingPool().Request(size, MemoryType::HostCached, 16, false);
            copy->bufferOffset = staging.offset;
            c->runtime.DownloadImage(image, staging.buffer, std::span{copy, 1});
            c->scheduler.Finish();
            staging.Invalidate();
            Core::Memory::Instance()->TryWriteBacking(std::bit_cast<u8 *>(image->info.guest_address), staging.mapped, size);
        };
        void (*end_rendering)(Scheduler *) = [](Scheduler *s) { s->EndRendering(); };
        u64 (*front_uploads)(Scheduler *) = [](Scheduler *s) -> u64 { return s->FrontUploads(); };
        void (*wait_submitted)(Scheduler *) = [](Scheduler *s) { s->WaitSubmitted(); };
        u64 (*gpu_modified)(BufferCache *, u64, u64) = [](BufferCache *b, u64 at, u64 size) -> u64 { return b->IsRegionGpuModified(at, size); };
        const Buffer *(*source)(TextureCache *, const ImageInfo *, u64, u64 *) = [](TextureCache *c, const ImageInfo *info, u64 front, u64 *at) {
            const auto [linear, offset] = c->buffer_cache.ObtainBufferForImage(info->guest_address, info->guest_size);
            const auto [buffer, where] = c->tile_manager.DetileImage(linear, offset, *info, front != 0);
            *at = where;
            return buffer;
        };
        void (*upload)(Runtime *, Image *, const Buffer *, const vk::BufferImageCopy *, u64, u64) =
            [](Runtime *r, Image *image, const Buffer *from, const vk::BufferImageCopy *copies, u64 n, u64 front) {
                front ? r->UploadImageFront(image, from, {copies, n}) : r->UploadImage(image, from, {copies, n});
            };
        u64 (*mapped)(u64, u64) = [](u64 at, u64 size) -> u64 { return Core::Memory::Instance()->ClampRangeSize(at, size); };
        u64 (*hash)(const void *, u64) = [](const void *at, u64 size) -> u64 { return XXH3_64bits(at, size); };
        Sampler *(*new_sampler)(TextureCache *, const AmdGpu::Sampler *, u64, u64, u64, VkSampler *) =
            [](TextureCache *c, const AmdGpu::Sampler *sampler, u64 border, u64 depth, u64 bias, VkSampler *handle) {
                auto *made = new Sampler(c->instance, *sampler, Border(border), depth != 0, std::bit_cast<float>(u32(bias)));
                *handle = made->Handle();
                return made;
            };
        void (*drop_sampler)(TextureCache *, Sampler *, u64) = [](TextureCache *c, Sampler *sampler, u64 now) {
            std::unique_ptr<Sampler> dead{sampler};
            if (!now) c->scheduler.DeferOperation([dead = std::move(dead)] {});
        };
        void (*meta)(TextureCache *, u64, u64, u64) = [](TextureCache *c, u64 at, u64 type, u64 cleared) {
            if (type == 3) c->surface_metas.erase(at);
            else c->surface_metas.emplace(at, MetaDataInfo{.type = MetaType(type), .clear_mask = s32(cleared)});
        };
        void (*memory_stats)(const Instance *, u64 *, u64 *) = [](const Instance *i, u64 *used, u64 *budget) { i->GetDeviceMemoryStats(*used, *budget); };
        u64 (*card)(const Instance *, u64) = Card;
        u64 (*arena)(const BufferCache *, u64) = [](const BufferCache *b, u64 what) {
            return what == 0 ? b->ArenaBackedBytes() : what == 1 ? b->ArenaReserveUsedBytes() : b->ArenaReserveBytes();
        };
        void (*prompt)(u64, u64, u32, u32, u32, u32) = [](u64 at, u64 size, u32 width, u32 height, u32 levels, u32 bits) {
            BbPrompts::OnUpload(at, size, width, height, levels, bits);
        };
        void (*vram_usage)(u64, u64, u64, u64, u64) = [](u64 used, u64 limit, u64 pressure, u64 critical, u64 free) {
            BbOverlay::SetVramUsage(used, limit, pressure, critical, free);
        };
        void (*warn)(u64, u64, const char *, const char *) = [](u64 share, u64, const char *headline, const char *detail) {
            BbOverlay::Warn(headline, detail, std::bit_cast<float>(u32(share)));
        };
        void (*process)(u64 *, u64 *) = [](u64 *committed, u64 *in_ram) {
            const auto use = BbProcessMemory::Get();
            *committed = use.private_bytes;
            *in_ram = use.working_set;
        };
        void (*allocator_dump)(TextureCache *, u64, const char *) = [](TextureCache *c, u64, const char *path) { AllocatorDump(c->instance, path); };
        const char *(*format_name)(u64) = [](u64 format) {
            thread_local std::string name;
            name = vk::to_string(vk::Format(format));
            return name.c_str();
        };
        void (*log)(u64, u64, const char *, const char *) = [](u64 level, u64 line, const char *function, const char *text) {
            if (Common::Log::ShouldLog(spdlog::level(level)))
                Common::Log::Write(Common::Log::Class::Render_Vulkan, spdlog::level(level), "/texture_cache.cpp", int(line), function, std::string(text));
        };
        void (*print)(u64, u64, const char *) = [](u64, u64, const char *line) {
            std::printf("%s", line);
            std::fflush(stdout);
        };
        void (*stop)(u64, u64, const char *, const char *) = [](u64 unreachable, u64 line, const char *function, const char *why) {
            const std::string what = unreachable ? "Unreachable code!" : "Assertion Failed!";
            if (Common::Log::ShouldLog(spdlog::level::critical))
                Common::Log::Write(Common::Log::Class::Debug, spdlog::level::critical, "/texture_cache.cpp", int(line), function, *why ? what + "\n" + why : std::string(what));
            unreachable ? unreachable_impl() : assert_fail_impl();
        };
        u64 timed = BbStats::enabled;
        const void *toggles = &runtime_disabled_optimizations;
        std::atomic<u64> *counters[6] = {&BbStats::images_registered, &BbStats::image_upload_bytes, &BbStats::fault_tex_skips,
            &BbStats::t_fault_tex_wait, &BbStats::t_fault_tex, &BbStats::t_refresh};
    } outside;
    static_assert(sizeof(Outside) == 352);
    static_assert(sizeof(TextureCache) == 83608 && sizeof(ImageDesc) == 440 && sizeof(Image) == 712 && sizeof(ImageView) == 88);
    gpu_textures_open(this, &outside);
}

TextureCache::~TextureCache() { gpu_textures_close(this); }

void TextureCache::ProcessDownloadImages() { gpu_textures_downloads(this); }
void TextureCache::InvalidateMemory(VAddr addr, size_t size) { gpu_textures_invalidate(this, addr, size); }
void TextureCache::InvalidateMemoryFromGPU(VAddr address, size_t max_size) { gpu_textures_invalidate_gpu(this, address, max_size); }
void TextureCache::UnmapMemory(VAddr cpu_addr, size_t size) { gpu_textures_unmap(this, cpu_addr, size); }
ImageId TextureCache::FindImage(ImageDesc &desc, bool exact_fmt) { return gpu_textures_find(this, &desc, exact_fmt); }
ImageId TextureCache::FindImageFromRange(VAddr address, size_t size, bool ensure_valid) { return gpu_textures_find_range(this, address, size, ensure_valid); }
ImageView &TextureCache::FindTexture(ImageId image_id, const ImageDesc &desc, ViewMemo *memo, bool refresh) {
    return *gpu_textures_view(this, image_id.index, &desc, memo, refresh);
}
ImageView &TextureCache::FindRenderTarget(ImageId image_id, const ImageDesc &desc) { return *gpu_textures_color_target(this, image_id.index, &desc); }
ImageView &TextureCache::FindDepthTarget(ImageId image_id, const ImageDesc &desc) { return *gpu_textures_depth_target(this, image_id.index, &desc); }
void TextureCache::RefreshImage(Image &image) { gpu_textures_refresh(this, &image); }
void TextureCache::TrackImage(ImageId image_id) { gpu_textures_track(this, image_id.index); }
// Thousands of times a frame, and nearly always there is nothing to do.
void TextureCache::TouchImage(const Image &image) {
    if (image.lru_touched_tick != gc_tick) gpu_textures_touch(this, &image);
}
u64 TextureCache::ReclaimMemoryFor(VAddr addr, size_t size, u64 bytes) { return gpu_textures_reclaim(this, addr, size, bytes); }
void TextureCache::RunGarbageCollector() { gpu_textures_collect(this); }
vk::Sampler TextureCache::GetSampler(const AmdGpu::Sampler &sampler, AmdGpu::BorderColorBuffer border_color_base, const bool is_depth, float extra_lod_bias) {
    return gpu_textures_sampler(this, &sampler, std::bit_cast<u64>(border_color_base), is_depth, std::bit_cast<u32>(extra_lod_bias));
}

// The images and views are C++'s, so C++ destroys them.
void TextureCache::EraseImage(ImageId image_id) {
    for (auto &backing : slot_images[image_id].backing_images)
        for (const ImageViewId view : backing.image_view_ids) slot_image_views.erase(view);
    slot_images.erase(image_id);
}
} // namespace VideoCore
