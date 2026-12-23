// video_core/renderer_vulkan/vk_gpu_profiler.cpp is gpu/gpu_profiler.blood now. Left here: the names of the labels,
// which C++'s callers make (GpuProfiler::Mark), and the lines that print them.
#include "port_gpu.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>
#include "video_core/renderer_vulkan/vk_common.h"
#define private public
#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#undef private
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
namespace Vulkan {
BLOOD(GpuProfiler *, gpu_prof_init, (const Instance *instance, Scheduler *scheduler))
BLOOD(void, gpu_prof_write, (GpuProfiler * self, u64 key))
BLOOD(void, gpu_prof_frame, (GpuProfiler * self))

void GpuProfiler::Init(const Instance &instance, Scheduler &scheduler) { instance_ptr = gpu_prof_init(&instance, &scheduler); }
GpuProfiler::GpuProfiler(const Instance &instance, Scheduler &scheduler_) : device{instance.GetDevice()}, scheduler{scheduler_} {}
void GpuProfiler::WriteTimestamp(u64 key) { gpu_prof_write(this, key); }
void GpuProfiler::BeginFrame() { gpu_prof_frame(this); }
} // namespace Vulkan

using namespace Vulkan;
extern "C" {
GpuProfiler *bb_prof_new(const Instance *instance, Scheduler *scheduler) { return new GpuProfiler(*instance, *scheduler); }
// Between two submissions.
void bb_prof_between(GpuProfiler *self) {
    self->Mark(0x5B317ull, [] { return std::string{"(between submissions: GPU idle)"}; });
}
void bb_prof_head(double period_ns) { std::printf("GPU profile: on (timestamp period %.2f ns)\n", period_ns); }
void bb_prof_sum(double ms, u64 frames, u64 labels) {
    std::printf("GPU profile: %.2f ms/frame over %llu frames, %zu labels\n", ms, (unsigned long long)frames, size_t(labels));
}
void bb_prof_line(GpuProfiler *self, u64 key, double ms, double each) {
    std::printf("  %6.3f ms/frame %5.1f/frame  %s\n", ms, each, self->described[key].c_str());
}
}
