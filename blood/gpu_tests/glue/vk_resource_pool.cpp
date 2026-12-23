// The pools of descriptor sets for the tests; the command pools are in host/ported_gpu/vk_resource_pool.cpp.
#include "port_gpu.h"
#include "video_core/renderer_vulkan/vk_resource_pool.h"
namespace Vulkan {
BLOOD(void, gpu_descriptor_heap_new, (DescriptorHeap * self, Semaphore *semaphore, const void *sizes, u32 count, u32 sets))
BLOOD(void, gpu_descriptor_heap_free, (DescriptorHeap * self))
BLOOD(VkDescriptorSet, gpu_descriptor_heap_commit, (DescriptorHeap * self, VkDescriptorSetLayout layout))
// `device` holds the address of Blood's part from here on; both containers stay empty.
DescriptorHeap::DescriptorHeap(const Instance &, Semaphore *semaphore, std::span<const vk::DescriptorPoolSize> sizes, u32 sets) {
    gpu_descriptor_heap_new(this, semaphore, sizes.data(), u32(sizes.size()), sets);
}
DescriptorHeap::~DescriptorHeap() { gpu_descriptor_heap_free(this); }
vk::DescriptorSet DescriptorHeap::Commit(vk::DescriptorSetLayout layout) { return gpu_descriptor_heap_commit(this, layout); }
} // namespace Vulkan
