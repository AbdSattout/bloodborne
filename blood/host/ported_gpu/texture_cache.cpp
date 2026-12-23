// video_core/texture_cache/texture_cache.cpp is gpu/textures.blood, gpu/textures_outside.blood and
// gpu/textures_collect.blood now, with the page table, the lists of use and their pools in gpu/textures_lists.blood. The
// members `page_table`, `lru_cache`, `sampler_lru_cache`, `samplers`, `surface_metas`, `download_images` and
// `image_page_counts` of the object stay empty.
#include "port_gpu.h"
#include "core/emulator_settings.h"
#include "video_core/buffer_cache/buffer_cache.h"
#include "video_core/page_manager.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_runtime.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/texture_cache/texture_cache.h"
#include "video_core/texture_cache/tile_manager.h"

namespace VideoCore {
BLOOD(void, gpu_textures_open, (TextureCache * cache, const void *outside))
BLOOD(void, gpu_textures_close, (TextureCache * cache))

TextureCache::TextureCache(const Vulkan::Instance &instance_, Vulkan::Scheduler &scheduler_, Vulkan::Runtime &runtime_,
                           AmdGpu::Liverpool *liverpool_, BufferCache &buffer_cache_, PageManager &tracker_)
    : instance{instance_}, scheduler{scheduler_}, runtime{runtime_}, liverpool{liverpool_}, buffer_cache{buffer_cache_},
      tracker{tracker_}, blit_helper{instance, scheduler}, tile_manager{instance, scheduler, runtime, buffer_cache.GetStreamBuffer()},
      readback_linear_images{EmulatorSettings.IsReadbackLinearImagesEnabled()} {
    static_assert(sizeof(TextureCache) == 83608 && sizeof(ImageDesc) == 440 && sizeof(Image) == 712 && sizeof(ImageView) == 88);
    gpu_textures_open(this, nullptr);
}
TextureCache::~TextureCache() { gpu_textures_close(this); }
} // namespace VideoCore
