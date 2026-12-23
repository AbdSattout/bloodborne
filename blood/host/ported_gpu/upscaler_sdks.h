// What Blood's upscaler (gpu/upscaler_doors.blood has the same list) needs of C++: the SDKs behind FSR, DLSS and frame
// generation, the shaders, what the device can, and the scheduler's operations on its own thread.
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
#include "video_core/renderer_vulkan/vk_frame_generation.h"
#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/renderer_vulkan/vk_temporal_upscaler.h"

namespace Vulkan {
namespace UpscalerDoors {
// Blood's own structures for these (gpu/upscaler_doors.blood, gpu/layouts/*.txt).
static_assert(sizeof(Fsr4Upscaler::Image) == 32 && sizeof(Fsr4Upscaler::Frame) == 184);
static_assert(offsetof(Fsr4Upscaler::Image, format) == 24 && offsetof(Fsr4Upscaler::Frame, jitter) == 148);
static_assert(offsetof(Fsr4Upscaler::Frame, sharpness) == 172 && offsetof(Fsr4Upscaler::Frame, hdr) == 179);
static_assert(sizeof(Dlss::Resource) == 32 && sizeof(Dlss::Frame) == 152 && sizeof(Dlss::FeatureDesc) == 24);
static_assert(offsetof(Dlss::Resource, format) == 16 && offsetof(Dlss::Frame, sharpness) == 144);
static_assert(sizeof(FrameGenCamera) == 256 && offsetof(FrameGenCamera, view_to_world) == 16);
static_assert(offsetof(FrameGenCamera, view_to_clip) == 64 && offsetof(FrameGenCamera, has_world_camera) == 13);
static_assert(sizeof(FfxVkPortableDeviceInfo) == 104 && sizeof(FfxVkPortableUpscaleCreateInfo) == 24);
static_assert(sizeof(FfxVkPortableImage) == 48 && sizeof(FfxVkPortableUpscaleDispatchInfo) == 432);

// What a command recorded later brings with it.
using Words = std::array<u64, 12>;
inline Words Take(const u64 *words) {
    Words all;
    std::memcpy(all.data(), words, sizeof(all));
    return all;
}

inline void DeferPriority(Scheduler *s, void (*f)(const u64 *), const u64 *words) {
    s->DeferPriorityOperation([f, all = Take(words)] { f(all.data()); });
}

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

// `hashed`: one key for each label.
inline void Mark(u64 key, const char *label, u32 hashed) {
    if (auto *profiler = GpuProfiler::Get()) {
        profiler->Mark(hashed ? key ^ std::hash<std::string_view>{}(label) : key, [label] { return std::string{label}; });
    }
}


// ---- FSR 4, DLSS, frame generation
inline Fsr4Upscaler *Fsr4New(const Instance *i, Scheduler *s, u32 refresh) { return new Fsr4Upscaler(*i, *s, refresh != 0); }
inline void Fsr4Free(Fsr4Upscaler *f) { delete f; }
inline u32 Fsr4Record(Fsr4Upscaler *f, Fsr4Upscaler::Frame *frame) { return f->Record(*frame); }
inline void Fsr4Release(Fsr4Upscaler *f, VkCommandBuffer cmdbuf) { f->ReleaseOutput(cmdbuf); }
inline const char *Fsr4Problem(const Fsr4Upscaler *f) { return f->Problem(); }
inline u32 Fsr4Fatal(const Fsr4Upscaler *f) { return f->Fatal(); }
inline Dlss *DlssGet() { return Dlss::Get(); }
inline u32 DlssAvailable(const Dlss *d) { return d->Available(); }
inline const char *DlssProblem(const Dlss *d) {
    static std::string problem;
    problem = d->Problem();
    return problem.c_str();
}
inline int DlssQuality(float scale) { return Dlss::QualityForScale(scale); }
inline u32 DlssHas(const Dlss *d, const Dlss::FeatureDesc *desc) { return d->HasFeature(*desc); }
inline u32 DlssCreate(Dlss *d, VkCommandBuffer cmdbuf, const Dlss::FeatureDesc *desc) { return d->CreateFeature(cmdbuf, *desc); }
inline u32 DlssEvaluate(Dlss *d, VkCommandBuffer cmdbuf, const Dlss::Frame *frame) { return d->Evaluate(cmdbuf, *frame); }
inline void DlssRelease(Dlss *d) { d->ReleaseFeature(); }
inline u32 GenWanted(const FrameGenerator *g) { return g->Wanted(); }
inline u64 GenBegin(FrameGenerator *g, VkCommandBuffer cmdbuf, VkImageView depth, u32 w, u32 h) {
    return u64(VkImageView(g->BeginCapture(cmdbuf, depth, w, h)));
}
inline void GenEnd(FrameGenerator *g, VkCommandBuffer cmdbuf, const std::array<float, 2> *jitter, u32 valid, const FrameGenCamera *camera) {
    g->EndCapture(cmdbuf, *jitter, valid != 0, *camera);
}
// `picture`: image, format, width, height.
inline void GenHudless(FrameGenerator *g, VkCommandBuffer cmdbuf, const u64 *picture) {
    g->CaptureHudless(cmdbuf, VkImage(picture[0]), vk::Format(picture[1]), u32(picture[2]), u32(picture[3]));
}

/// The table; 0 where the game's upscaler calls Blood's own.
inline void Sdks(u64 (&doors)[75]) {
#define SHADER(code) u64(std::data(code)), u64(std::size(code) * sizeof(u32))
    doors[0] = u64(&runtime_disabled_optimizations);
    doors[7] = u64(&DeferPriority);
    u64 *at = doors + 14;
    for (u64 door : {u64(&Int8), u64(&Fsr411Method), u64(&Fsr411Why), u64(&WritesWithoutFormat), u64(&Facts)}) *at++ = door;
    doors[33] = u64(&Mark);
    at = doors + 34;
    for (u64 door : {
        u64(&Fsr4New), u64(&Fsr4Free), u64(&Fsr4Record), u64(&Fsr4Release), u64(&Fsr4Problem), u64(&Fsr4Fatal),
        u64(&DlssGet), u64(&DlssAvailable), u64(&DlssProblem), u64(&DlssQuality), u64(&DlssHas), u64(&DlssCreate), u64(&DlssEvaluate), u64(&DlssRelease),
        u64(&GenWanted), u64(&GenBegin), u64(&GenEnd), u64(&GenHudless),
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
