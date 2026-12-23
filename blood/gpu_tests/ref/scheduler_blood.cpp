// The same doors as scheduler.cpp's for the scheduler in Blood (blood_sched_...): C++'s header with its inline
// functions and the glue of host/ported_gpu, with other names for the classes, so that both are in this library.
#define Scheduler BloodScheduler
#define GpuProfiler BloodGpuProfiler
#define BB_SCHED_MEMBERS_ONLY
#include <array>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "video_core/renderer_vulkan/vk_common.h"
#include "video_core/renderer_vulkan/vk_resource_pool.h"
#include "video_core/renderer_vulkan/vk_semaphore.h"
#define private public
#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#undef private
#include "../../host/ported_gpu/vk_gpu_profiler.cpp"
#include "../../host/ported_gpu/vk_scheduler.cpp"
#include <cstring>
#define SIDE(name) blood_##name
#define REF extern "C" __declspec(dllexport)
#include "scheduler_script.h"
namespace Vulkan {
BLOOD(void, gpu_dyn_commit, (Scheduler * scheduler, u32 can))
}
static void commit(Scheduler &s, u32 can) { gpu_dyn_commit(&s, can); }

// Blood's functions for the glue in this library.
extern "C" int host_set_port(const char *name, void *function);
extern "C" const char *host_port_missing();
REF u32 ref_port(const char *name, void *at) { return host_set_port(name, at); }
REF const char *ref_port_missing() { return host_port_missing(); }
