// renderer_vulkan/vk_resource_pool.cpp is gpu/resource_pool.blood now.
#include "port_gpu.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_resource_pool.h"
namespace Vulkan {
static_assert(sizeof(vk::UniqueCommandPool) == 32); // the handle is its last 8 bytes
BLOOD(void, gpu_command_pool_new, (CommandPool * self, Semaphore *semaphore, u32 family))
BLOOD(void, gpu_command_pool_free, (CommandPool * self))
BLOOD(VkCommandBuffer, gpu_command_pool_commit, (CommandPool * self))
CommandPool::CommandPool(const Instance &instance, Semaphore *semaphore) : instance{instance} {
    gpu_command_pool_new(this, semaphore, instance.GetGraphicsQueueFamilyIndex());
}
CommandPool::~CommandPool() { gpu_command_pool_free(this); }
void CommandPool::Allocate(std::size_t, std::size_t) {} // only the original's base class called it
vk::CommandBuffer CommandPool::Commit() { return gpu_command_pool_commit(this); }
} // namespace Vulkan
