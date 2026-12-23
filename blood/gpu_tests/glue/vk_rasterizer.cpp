// The rasterizer as C++'s class for the tests: gpu/world.blood makes it, and the pipeline cache.
#include "port_gpu.h"
#include <cmath>
#include <optional>
#include <xxhash.h>
#include "bbport_toggles.h"
#include "core/emulator_settings.h"
#include "core/libraries/kernel/process.h"
#include "core/memory.h"
#define private public
#include "video_core/amdgpu/liverpool.h"
#include "video_core/buffer_cache/buffer_cache.h"
#include "video_core/page_manager.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"
#undef private
#include "video_core/renderer_vulkan/vk_compute_pipeline.h"
#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#include "video_core/renderer_vulkan/vk_graphics_pipeline.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_runtime.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"

namespace VideoCore {
struct PageManager::Impl {};
PageManager::~PageManager() = default;
} // namespace VideoCore

namespace Vulkan {
DrawPreparation::~DrawPreparation() = default;
BLOOD(void, gpu_pcache_new, (PipelineCache * self, const Instance *instance, Scheduler *scheduler, AmdGpu::Liverpool *liverpool, u32 sparse_shift))
BLOOD(void, gpu_pcache_close, ())
BLOOD(void, gpu_rasterizer_new, (Rasterizer * self, const Instance *instance, Scheduler *scheduler, Runtime *runtime, AmdGpu::Liverpool *liverpool))
// The constructor and the destructor of the pipeline cache by their names, so that C++ makes no members: Blood fills
// all of it.
extern "C" void PipelineCacheMake(PipelineCache *self, const Instance &instance, Scheduler &scheduler, AmdGpu::Liverpool *liverpool,
                                  u32 sparse_shift) asm("_ZN6Vulkan13PipelineCacheC1ERKNS_8InstanceERNS_9SchedulerEPN6AmdGpu9LiverpoolEj");
extern "C" void PipelineCacheMake(PipelineCache *self, const Instance &instance, Scheduler &scheduler, AmdGpu::Liverpool *liverpool, u32 sparse_shift) {
    gpu_pcache_new(self, &instance, &scheduler, liverpool, sparse_shift);
}
extern "C" void PipelineCacheDrop(PipelineCache *self) asm("_ZN6Vulkan13PipelineCacheD1Ev");
extern "C" void PipelineCacheDrop(PipelineCache *self) { gpu_pcache_close(); }

extern "C" void RasterizerMake(Rasterizer *self, const Instance &instance, Scheduler &scheduler, Runtime &runtime, AmdGpu::Liverpool *liverpool)
    asm("_ZN6Vulkan10RasterizerC1ERKNS_8InstanceERNS_9SchedulerERNS_7RuntimeEPN6AmdGpu9LiverpoolE");
extern "C" void RasterizerMake(Rasterizer *self, const Instance &instance, Scheduler &scheduler, Runtime &runtime, AmdGpu::Liverpool *liverpool) {
    gpu_rasterizer_new(self, &instance, &scheduler, &runtime, liverpool);
}
Rasterizer::~Rasterizer() = default; // no test ends one
} // namespace Vulkan
