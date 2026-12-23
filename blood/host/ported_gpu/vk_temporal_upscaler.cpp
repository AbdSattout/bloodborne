// renderer_vulkan/vk_temporal_upscaler.cpp is gpu/upscaler*.blood now. Blood works in the C++ object, whose header
// others still read.
#include "port_gpu.h"
#include "upscaler_doors.h"
namespace Vulkan {
BLOOD(void, gpu_upscaler_new, (TemporalUpscaler * self, const void *const *around, const u64 *doors))
BLOOD(void, gpu_upscaler_free, (TemporalUpscaler * self))
BLOOD(void, gpu_upscaler_scene_color, (TemporalUpscaler * self, u32 color))
BLOOD(void, gpu_upscaler_blended_draw, (TemporalUpscaler * self))
BLOOD(void, gpu_upscaler_composite, (TemporalUpscaler * self))
BLOOD(void, gpu_upscaler_dispatch, (TemporalUpscaler * self, u64 cs_hash))
BLOOD(u32, gpu_upscaler_frame_start, (TemporalUpscaler * self))
BLOOD(u32, gpu_upscaler_raster_scaling, (const TemporalUpscaler *self))
BLOOD(float, gpu_upscaler_mip_bias, (const TemporalUpscaler *self))
BLOOD(void, gpu_upscaler_draw, (TemporalUpscaler * self, u64 vs_hash, u32 color, u32 depth, u32 native_viewport))
BLOOD(void, gpu_upscaler_color_target, (TemporalUpscaler * self, u32 color))
BLOOD(u32, gpu_upscaler_redirect_color, (TemporalUpscaler * self, u32 color, u32 format, TemporalUpscaler::Target *target))
BLOOD(u32, gpu_upscaler_redirect_depth, (TemporalUpscaler * self, u32 depth, TemporalUpscaler::Target *target))
BLOOD(u32, gpu_upscaler_redirect_sampled, (TemporalUpscaler * self, u32 image, const VideoCore::ImageViewInfo *info, vk::ImageView *view, vk::ImageLayout *layout))
BLOOD(u32, gpu_upscaler_display, (TemporalUpscaler * self, u64 address, TemporalUpscaler::Display *display))

TemporalUpscaler::TemporalUpscaler(const Instance &instance_, Scheduler &scheduler_, VideoCore::TextureCache &texture_cache_,
                                   Runtime &runtime_, CameraMotion &camera_motion_, SceneTargets &scene_targets_)
    : instance{instance_}, scheduler{scheduler_}, texture_cache{texture_cache_}, runtime{runtime_},
      camera_motion{camera_motion_}, scene_targets{scene_targets_} {
    const void *const around[] = {&instance_, &scheduler_, &texture_cache_, &runtime_, &camera_motion_, &scene_targets_};
    gpu_upscaler_new(this, around, UpscalerDoors::All());
}
// Leaves nothing for the members' destructors.
TemporalUpscaler::~TemporalUpscaler() { gpu_upscaler_free(this); }
void TemporalUpscaler::OnSceneColor(VideoCore::ImageId color) { gpu_upscaler_scene_color(this, color.index); }
void TemporalUpscaler::OnBlendedSceneDraw() { gpu_upscaler_blended_draw(this); }
void TemporalUpscaler::OnSceneComposite() { gpu_upscaler_composite(this); }
void TemporalUpscaler::OnDispatch(u64 cs_hash) { gpu_upscaler_dispatch(this, cs_hash); }
bool TemporalUpscaler::OnFrameStart() { return gpu_upscaler_frame_start(this) != 0; }
bool TemporalUpscaler::RasterScaling() const { return gpu_upscaler_raster_scaling(this) != 0; }
float TemporalUpscaler::SceneMipBias() const { return gpu_upscaler_mip_bias(this); }
void TemporalUpscaler::OnDraw(u64 vs_hash, VideoCore::ImageId color, VideoCore::ImageId depth, bool native_viewport) {
    gpu_upscaler_draw(this, vs_hash, color.index, depth.index, native_viewport);
}
void TemporalUpscaler::OnColorTarget(VideoCore::ImageId color) { gpu_upscaler_color_target(this, color.index); }
bool TemporalUpscaler::RedirectColor(VideoCore::ImageId color, const VideoCore::ImageViewInfo &view, Target &target) {
    return gpu_upscaler_redirect_color(this, color.index, u32(view.format), &target) != 0;
}
bool TemporalUpscaler::RedirectDepth(VideoCore::ImageId depth, Target &target) {
    return gpu_upscaler_redirect_depth(this, depth.index, &target) != 0;
}
bool TemporalUpscaler::RedirectSampled(VideoCore::ImageId image, const VideoCore::ImageViewInfo &info, vk::ImageView &view,
                                       vk::ImageLayout &layout) {
    return gpu_upscaler_redirect_sampled(this, image.index, &info, &view, &layout) != 0;
}
bool TemporalUpscaler::DisplayOverride(VAddr address, Display &display) { return gpu_upscaler_display(this, address, &display) != 0; }
} // namespace Vulkan
