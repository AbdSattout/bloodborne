// What Blood's ground (gpu/semaphore.blood, GROUND_...) needs of the C++ around it. gpu_tests/ref/ground.cpp gives it
// the original's.
#pragma once
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
namespace Vulkan {
namespace GroundDoors {
// The offset of a private member: naming one is allowed where a template is instantiated.
template <auto member> struct Find { friend auto SemaphoreOf() { return member; } };
auto SemaphoreOf();
template struct Find<&Scheduler::work_semaphore>;
inline u64 SemaphoreAt() {
    alignas(Scheduler) static char room[sizeof(Scheduler)];
    auto *scheduler = reinterpret_cast<Scheduler *>(room); // only its address counts
    return u64(&(scheduler->*SemaphoreOf())) - u64(room);
}
inline void Wait(Scheduler *scheduler, u64 tick) { scheduler->Wait(tick); }
inline void Lost(const Instance *instance, const char *where) { instance->ReportDeviceLost(where); }
inline const void *All() {
    static const void *const doors[] = {(void *)SemaphoreAt(), (void *)&Wait, (void *)&Lost, (void *)&NoteOverBudget};
    return doors;
}
} // namespace GroundDoors
} // namespace Vulkan
