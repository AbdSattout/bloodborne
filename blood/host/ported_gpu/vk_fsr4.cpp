// renderer_vulkan/vk_fsr4.cpp is gpu/fsr4*.blood now, and with it vk_fsr4vk.cpp, fsr4vk_post.cpp, vk_fsr411_native.cpp,
// vk_fsr412_driver.cpp, fsr411/fsr411.cpp and fsr411_dx12/. Left here: the C of third_party/fsr-vulkan and a shader, by
// gpu/fsr4_doors.blood, which has the same list.
#include "port_gpu.h"
// First: it sets how the SDKs' headers get vulkan.h.
#include "video_core/renderer_vulkan/vk_common.h"
#include "common/types.h"
#include "ffx_vk_fsr4_v07.h"
#include "ffx_vk_fsr4_v07_assets.h"
#include "video_core/host_shaders/fsr4vk_prepare_comp.h"
#include <xxhash.h>

// Blood's own structures for these.
static_assert(sizeof(FfxInterface) == 192 && sizeof(ffxContext) == 8 && FFX_FSR4_VK_PASS_COUNT == 16);
static_assert(sizeof(FfxFsr4VkCreateInfo) == 456 && offsetof(FfxFsr4VkCreateInfo, shaders) == 24 && offsetof(FfxFsr4VkCreateInfo, scratchBuffer) == 440);
static_assert(sizeof(FfxFsr4VkExternalImageState) == 48 && offsetof(FfxFsr4VkExternalImageState, restoreAccessMask) == 44);
static_assert(offsetof(FfxFsr4V07AssetSet, tier) == 4 && offsetof(FfxFsr4V07AssetSet, pre) == 9 && offsetof(FfxFsr4V07AssetSet, model) == 105);
static_assert(offsetof(FfxFsr4V07AssetSet, post) == 1257 && offsetof(FfxFsr4V07AssetSet, initializer) == 1353 && offsetof(FfxFsr4V07AssetSet, prePassWeights) == 1449);
static_assert(offsetof(FfxFsr4V07AssetSet, rcas) == 1545 && offsetof(FfxFsr4V07AssetSet, spdAutoExposure) == 1641 && sizeof(FfxFsr4V07AssetSet) <= 1744);
static_assert(FFX_FSR4_V07_INITIALIZER_BYTES == 89216 && FFX_FSR4_V07_PRE_PASS_WEIGHTS_BYTES == 1024);
static_assert(sizeof(ffxDispatchDescUpscale) == 432 && offsetof(ffxDispatchDescUpscale, enableAutoExposure) == 393 && offsetof(ffxDispatchDescUpscale, flags) == 428);
static_assert(offsetof(ffxCreateContextDescUpscale, flags) == 16 && offsetof(ffxCreateContextDescUpscale, maxUpscaleSize) == 28);

static void Hash(const void *data, u64 bytes, u64 *out) {
    const XXH128_hash_t hash = XXH3_128bits(data, bytes);
    out[0] = hash.low64;
    out[1] = hash.high64;
}
extern "C" void bb_gpu_fsr4_doors(u64 *out) {
    for (u64 door : {u64(&ffxFsr4V07BuildAssetSet), u64(&ffxFsr4VkGetScratchMemorySize), u64(&ffxFsr4VkCreateContext), u64(&ffxFsr4VkDestroyContext),
             u64(&ffxFsr4V07SetBackendInterface), u64(&ffxFsr4V07CreateContext), u64(&ffxFsr4V07DestroyContext), u64(&ffxFsr4V07Dispatch),
             u64(&ffxFsr4VkBeginFrame), u64(&ffxFsr4VkRetireFrame), u64(&ffxFsr4VkSetExternalImageState), u64(&ffxFsr4ModelPresetName), u64(&Hash),
             u64(std::data(FSR4VK_PREPARE_COMP)), u64(std::size(FSR4VK_PREPARE_COMP) * sizeof(u32))})
        *out++ = door;
}
