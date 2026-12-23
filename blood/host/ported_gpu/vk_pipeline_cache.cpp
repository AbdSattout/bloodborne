// renderer_vulkan/vk_pipeline_cache.cpp and vk_pipeline_serialization.cpp are gpu/pipeline_cache.blood now, with the files
// beside it, and so is all that is in the object.
#include "port_gpu.h"
#include <atomic>

// How long compiling took on the GPU's thread, for BB_FRAME_STATS.
namespace Vulkan {
std::atomic<u64> g_bb_compile_ns;
std::atomic<u32> g_bb_compiles;
} // namespace Vulkan
