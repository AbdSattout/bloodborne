// video_core/renderer_vulkan/vk_indirect_guard.cpp is gpu/indirect_guard.blood now. Left here: its class for the rasterizer
// and the shader, which the C++ build makes.
#include "port_gpu.h"
#include "video_core/host_shaders/indirect_dispatch_guard_comp.h"
#define private public
#include "video_core/renderer_vulkan/vk_indirect_guard.h"
#undef private
#include "video_core/renderer_vulkan/vk_instance.h"

namespace Vulkan::IndirectGuard {
BLOOD(void, gpu_rast_guard, (Checker * self, u32 what, const Instance *instance))
BLOOD(u64, gpu_rast_guard_prepare,
      (Checker * self, VkBuffer buffer, u64 offset, u64 hash, u64 address, vk::DescriptorBufferInfo *buffers, Push *push))

Checker::Checker(const Instance &instance) { gpu_rast_guard(this, 0, &instance); }
Checker::~Checker() { gpu_rast_guard(this, 1, nullptr); }
void Checker::Poll() { gpu_rast_guard(this, 2, nullptr); }
Checked Checker::Prepare(vk::Buffer buffer, u64 offset, u64 hash, u64 address, std::array<vk::DescriptorBufferInfo, 3> &buffers, Push &push) {
    const u64 at = gpu_rast_guard_prepare(this, buffer, offset, hash, address, buffers.data(), &push);
    return {slot_buffer, at};
}
} // namespace Vulkan::IndirectGuard

extern "C" const void *bb_gpu_rest_guard_code(u64 *bytes) {
    *bytes = sizeof(INDIRECT_DISPATCH_GUARD_COMP);
    return INDIRECT_DISPATCH_GUARD_COMP;
}
