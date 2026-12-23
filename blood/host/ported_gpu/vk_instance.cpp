// CUT video_core/renderer_vulkan/vk_instance.cpp: Instance::Instance(Frontend::WindowSDL& window, s32 physical_device_index,
#include "port_gpu.h"
#include "cut/vk_instance.cpp"
namespace Vulkan {
// The device stays C++'s for now; Blood calls Vulkan with the same handles (gpu/device.blood).
BLOOD(void, gpu_device_ready, (PFN_vkGetInstanceProcAddr get, VkInstance instance, VkPhysicalDevice physical, VkDevice device, VmaAllocator allocator))
Instance::Instance(Frontend::WindowSDL &window, s32 index, bool validation, bool crash_diagnostic)
    : Instance(window.GetWindowInfo(), index, validation, crash_diagnostic) {
    gpu_device_ready(VULKAN_HPP_DEFAULT_DISPATCHER.vkGetInstanceProcAddr, GetInstance(), GetPhysicalDevice(), GetDevice(), GetAllocator());
}
} // namespace Vulkan
