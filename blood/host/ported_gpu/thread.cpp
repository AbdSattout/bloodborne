// common/thread.cpp is gpu/files.blood now.
#include "port_gpu.h"
#include <string>
#include "common/thread.h"
namespace Common {
BLOOD(void, gpu_thread_name, (const char *name))
BLOOD(void, gpu_thread_priority, (u32 priority))
BLOOD(void, gpu_sleep_until, (s64 deadline))
BLOOD(void, gpu_sleep_ns, (s64 ns))
BLOOD(void, gpu_timer_start, (AccurateTimer *timer))
BLOOD(void, gpu_timer_end, (AccurateTimer *timer))
void SetCurrentThreadName(const char *name) { gpu_thread_name(name); }
void SetCurrentThreadPriority(ThreadPriority priority) { gpu_thread_priority(u32(priority)); }
void SetCurrentThreadRealtime(std::chrono::nanoseconds) {}
void PreciseSleepUntil(std::chrono::steady_clock::time_point deadline) { gpu_sleep_until(deadline.time_since_epoch().count()); }
// For video_out.cpp, the only one that calls it.
bool AccurateSleep(std::chrono::nanoseconds ns, std::chrono::nanoseconds *, bool) { gpu_sleep_ns(ns.count()); return true; }
AccurateTimer::AccurateTimer(std::chrono::nanoseconds interval) : target_interval(interval) {}
void AccurateTimer::Start() { gpu_timer_start(this); }
void AccurateTimer::End() { gpu_timer_end(this); }
static_assert(sizeof(AccurateTimer) == 24);
} // namespace Common
