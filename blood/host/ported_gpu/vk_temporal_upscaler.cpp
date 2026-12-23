// renderer_vulkan/vk_temporal_upscaler.cpp is gpu/upscaler*.blood now. Blood works in the C++ object, whose header
// others still read.
#include "port_gpu.h"
#include "upscaler_sdks.h"
namespace Vulkan {
BLOOD(void, gpu_upscaler_new, (TemporalUpscaler * self, const void *const *around, const u64 *doors))
BLOOD(void, gpu_upscaler_free, (TemporalUpscaler * self))

TemporalUpscaler::TemporalUpscaler(const Instance &instance_, Scheduler &scheduler_, VideoCore::TextureCache &texture_cache_,
                                   Runtime &runtime_, CameraMotion &camera_motion_, SceneTargets &scene_targets_)
    : instance{instance_}, scheduler{scheduler_}, texture_cache{texture_cache_}, runtime{runtime_},
      camera_motion{camera_motion_}, scene_targets{scene_targets_} {
    const void *const around[] = {&instance_, &scheduler_, &texture_cache_, &runtime_, &camera_motion_, &scene_targets_};
    static u64 doors[75];
    UpscalerDoors::Sdks(doors);
    gpu_upscaler_new(this, around, doors);
}
// Leaves nothing for the members' destructors.
TemporalUpscaler::~TemporalUpscaler() { gpu_upscaler_free(this); }
} // namespace Vulkan
