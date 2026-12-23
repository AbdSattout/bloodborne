// What Blood's upscaler (gpu/upscaler_doors.blood has the same list) needs of C++: the SDKs behind FSR, the shaders, what
// the device can, and the scheduler's operations on its own thread.
#pragma once
#include <memory>
#include <string>
// First: it sets how the SDKs' headers get vulkan.h.
#include "video_core/renderer_vulkan/vk_common.h"
#include "bbport_toggles.h"
#include "ffx_vk_portable.h"
#include "video_core/host_shaders/taa_comp.h"
#include "video_core/host_shaders/taa_sharpen_comp.h"
#include "video_core/host_shaders/taa_sharpen_direct_comp.h"
#include "video_core/host_shaders/taa_sharpen_fused_comp.h"
#include "video_core/host_shaders/taa_sharpen_ldr_comp.h"
#include "video_core/host_shaders/upscale_merge_comp.h"
#include "video_core/host_shaders/upscale_motion_debug_comp.h"
#include "video_core/host_shaders/upscale_reactive_comp.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/renderer_vulkan/vk_temporal_upscaler.h"

namespace Vulkan {
namespace UpscalerDoors {
// Blood's own structures for these (gpu/upscaler_doors.blood, gpu/layouts/*.txt).
static_assert(sizeof(Fsr4Upscaler::Image) == 32 && sizeof(Fsr4Upscaler::Frame) == 184);
static_assert(offsetof(Fsr4Upscaler::Image, format) == 24 && offsetof(Fsr4Upscaler::Frame, jitter) == 148);
static_assert(offsetof(Fsr4Upscaler::Frame, sharpness) == 172 && offsetof(Fsr4Upscaler::Frame, hdr) == 179);
static_assert(sizeof(FfxVkPortableDeviceInfo) == 104 && sizeof(FfxVkPortableUpscaleCreateInfo) == 24);
static_assert(sizeof(FfxVkPortableImage) == 48 && sizeof(FfxVkPortableUpscaleDispatchInfo) == 432);

// ---- instance
inline u32 Int8(const Instance *i) { return i->IsFsr4Int8Supported(); }
inline u32 Fsr411Method(const Instance *i) { return i->IsFsr411Supported(); }
inline const char *Fsr411Why(const Instance *i) { return i->Fsr411Problem(); }
inline u32 WritesWithoutFormat(const Instance *i) { return i->IsStorageImageWriteWithoutFormatEnabled(); }
// What FfxVkPortableDeviceInfo wants to know.
inline void Facts(const Instance *i, u64 *out) {
    out[0] = u64(VULKAN_HPP_DEFAULT_DISPATCHER.vkGetDeviceProcAddr);
    out[1] = u64(VkQueue(i->GetGraphicsQueue()));
    out[2] = i->GetGraphicsQueueFamilyIndex();
    out[3] = i->IsShaderFloat16Enabled();
    out[4] = i->IsSubgroupSizeControlEnabled();
}

// ---- FSR 4
inline Fsr4Upscaler *Fsr4New(const Instance *i, Scheduler *s, u32 refresh) { return new Fsr4Upscaler(*i, *s, refresh != 0); }
inline void Fsr4Free(Fsr4Upscaler *f) { delete f; }
inline u32 Fsr4Record(Fsr4Upscaler *f, Fsr4Upscaler::Frame *frame) { return f->Record(*frame); }
inline void Fsr4Release(Fsr4Upscaler *f, VkCommandBuffer cmdbuf) { f->ReleaseOutput(cmdbuf); }
inline const char *Fsr4Problem(const Fsr4Upscaler *f) { return f->Problem(); }
inline u32 Fsr4Fatal(const Fsr4Upscaler *f) { return f->Fatal(); }

/// The table; 0 where the game's upscaler calls Blood's own.
inline void Sdks(u64 (&doors)[75]) {
#define SHADER(code) u64(std::data(code)), u64(std::size(code) * sizeof(u32))
    doors[0] = u64(&runtime_disabled_optimizations);
    u64 *at = doors + 14;
    for (u64 door : {u64(&Int8), u64(&Fsr411Method), u64(&Fsr411Why), u64(&WritesWithoutFormat), u64(&Facts)}) *at++ = door;
    at = doors + 34;
    for (u64 door : std::initializer_list<u64>{
        u64(&Fsr4New), u64(&Fsr4Free), u64(&Fsr4Record), u64(&Fsr4Release), u64(&Fsr4Problem), u64(&Fsr4Fatal),
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // DLSS and frame generation: gpu/dlss.blood, gpu/frame_gen.blood
        u64(&ffxVkPortableValidateUpscaleCreateInfo), u64(&ffxVkPortableUpscaleContextCreate), u64(&ffxVkPortableUpscaleContextGetMemoryUsage),
        u64(&ffxVkPortableValidateUpscaleDispatchInfo), u64(&ffxVkPortableUpscaleContextRecordDispatch), u64(&ffxVkPortableUpscaleContextDestroy),
        u64(&ffxVkPortableValidationIssueName),
        SHADER(UPSCALE_MERGE_COMP), SHADER(UPSCALE_REACTIVE_COMP), SHADER(UPSCALE_MOTION_DEBUG_COMP), SHADER(TAA_COMP),
        SHADER(TAA_SHARPEN_COMP), SHADER(TAA_SHARPEN_LDR_COMP), SHADER(TAA_SHARPEN_DIRECT_COMP), SHADER(TAA_SHARPEN_FUSED_COMP),
    }) *at++ = door;
#undef SHADER
}
} // namespace UpscalerDoors
} // namespace Vulkan
