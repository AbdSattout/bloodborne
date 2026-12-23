// video_core/renderer_vulkan/vk_checkpoints.cpp is gpu/checkpoints.blood now.
#include "port_gpu.h"
#include "video_core/renderer_vulkan/vk_checkpoints.h"
#include "video_core/renderer_vulkan/vk_instance.h"
namespace Vulkan::Checkpoints {
BLOOD(u32, gpu_checks_wanted, ())
BLOOD(void, gpu_checks_open, (const Instance *instance))
BLOOD(u32, gpu_checks_note, (const char *what, u64 a, u64 b, u64 c))
BLOOD(void, gpu_checks_mark, (VkCommandBuffer cmdbuf, u32 id, u32 after))
BLOOD(void, gpu_checks_frame, ())
BLOOD(void, gpu_checks_dump, (VkQueue queue))
bool Wanted() { return gpu_checks_wanted(); }
void Init(const Instance &instance) { gpu_checks_open(&instance); }
u32 Note(const char *what, u64 a, u64 b, u64 c) { return gpu_checks_note(what, a, b, c); }
void Start(vk::CommandBuffer cmdbuf, u32 id) { if (id) gpu_checks_mark(cmdbuf, id, 0); }
void Finish(vk::CommandBuffer cmdbuf, u32 id) { if (id) gpu_checks_mark(cmdbuf, id, 1); }
void NextFrame() { gpu_checks_frame(); }
void Dump(vk::Queue queue) { gpu_checks_dump(queue); }
} // namespace Vulkan::Checkpoints
