// The images that frame generation and FSR 4 make for themselves (gpu/image.blood), and vulkan.hpp's names for
// gpu/image_info.blood.
#include <cstdio>
#include <string>
#include "port_gpu.h"
#include "video_core/texture_cache/image.h"

BLOOD(void, gpu_image_destroy, (void *own))
BLOOD(u32, gpu_image_try, (void *own, const void *from, u32 must))

namespace VideoCore {
UniqueImage::~UniqueImage() { Destroy(); }
void UniqueImage::Destroy() { if (image) gpu_image_destroy(this); }
void UniqueImage::Create(const vk::ImageCreateInfo &ci) { gpu_image_try(this, &ci, 1); }
bool UniqueImage::TryCreate(const vk::ImageCreateInfo &ci) { return gpu_image_try(this, &ci, 0); }
} // namespace VideoCore

extern "C" {
void bb_image_text(u32 what, u64 value, char *to) {
    const std::string text = what == 0   ? vk::to_string(vk::Format(value))
                             : what == 1 ? vk::to_string(vk::ImageType(value))
                             : what == 2 ? vk::to_string(vk::ImageCreateFlags(u32(value)))
                             : what == 3 ? vk::to_string(vk::ImageUsageFlags(u32(value)))
                                         : vk::to_string(vk::Result(s32(value)));
    std::snprintf(to, 512, "%s", text.c_str());
}
}
