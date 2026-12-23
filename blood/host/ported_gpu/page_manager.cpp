// video_core/page_manager.cpp and common/spin_lock.cpp, recursive_lock.cpp and signal_context.cpp are
// gpu/pages.blood now.
#include "port_gpu.h"
#include "bbport_toggles.h"
#include "common/assert.h"
#include "common/recursive_lock.h"
#include "common/signal_context.h"
#include "common/spin_lock.h"
#include "core/signals.h"
#include "video_core/page_manager.h"
#include "video_core/renderer_vulkan/vk_draw_prep.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"

namespace Common {
BLOOD(void, gpu_spin_lock, (SpinLock * lock))
BLOOD(u32, gpu_spin_try, (SpinLock * lock))
BLOOD(u32, gpu_hold, (void *lock, u32 type, u32 more))
BLOOD(u64, gpu_fault_context, (void *info, u32 what, u64 value))
void SpinLock::lock() { gpu_spin_lock(this); }
bool SpinLock::try_lock() { return gpu_spin_try(this) != 0; }
void SpinLock::unlock() { lck.clear(std::memory_order_release); }
namespace Detail {
bool IncrementRecursiveLock(void *mutex, RecursiveLockType type) { return gpu_hold(mutex, u32(type), 1) != 0; }
bool DecrementRecursiveLock(void *mutex, RecursiveLockType type) { return gpu_hold(mutex, u32(type), 0) != 0; }
} // namespace Detail
void *GetRip(void *info) { return reinterpret_cast<void *>(gpu_fault_context(info, 0, 0)); }
void IncrementRip(void *info, u64 length) { gpu_fault_context(info, 1, length); }
void SetGpr(void *info, Gpr reg, u64 value) { gpu_fault_context(info, reg == Gpr::Rdi ? 2 : 3, value); }
bool IsWriteError(void *info) { return gpu_fault_context(info, 4, 0) != 0; }
} // namespace Common

namespace VideoCore {
struct PageManager::Impl {};
namespace {
using Vulkan::Rasterizer;
// What Blood uses of the rest. The order is that of PAGES_OUTSIDE.
struct Outside {
    // 1: the GPU's own threads. 2: a draw preparation worker with a recovery point.
    u32 (*side)(Rasterizer *) = [](Rasterizer *r) -> u32 {
        return r->IsGpuSideThread() ? 1 : runtime_fault_recover && Vulkan::DrawPreparation::OnWorkerThread() ? 2 : 0;
    };
    bool (*on_write)(Rasterizer *, u64, u32) = [](Rasterizer *r, u64 at, u32 gpu) { return r->OnWriteFault(at, gpu != 0); };
    bool (*on_read)(Rasterizer *, u64, u32) = [](Rasterizer *r, u64 at, u32 gpu) { return r->ReadMemory(at, 8, gpu != 0); };
    bool (*is_mapped)(Rasterizer *, u64, u64) = [](Rasterizer *r, u64 at, u64 size) { return r->IsMapped(at, size); };
    void (*not_mapped)(u64, u64) = [](u64 from, u64 to) {
        if (Common::Log::ShouldLog(spdlog::level::warn))
            Common::Log::Write("Render", spdlog::level::warn, "/page_manager.cpp", 189, "UpdatePageWatchers",
                               fmt::format("Tracking memory region {:#x} - {:#x} which is not fully GPU mapped.", from, to));
    };
    void (*stop)(u32) = [](u32 why) {
        const char *text[] = {"Not enough watchers", "Attempted to protect region as write-only which is not a valid permission", ""};
        LOG_CRITICAL(Debug, "Assertion Failed!\n{}", text[why]);
        assert_fail_impl();
    };
    u64 timed = BbStats::enabled;
    std::atomic<u64> *counters[10] = {&BbStats::gpu_signal_faults, &BbStats::write_faults, &BbStats::t_write_faults,
        &BbStats::read_faults, &BbStats::t_read_faults, &BbStats::t_protect, &BbStats::protect_calls,
        &BbStats::protect_pages, &BbStats::protect_revoke_calls, &BbStats::protect_revoke_pages};
};
static_assert(sizeof(Outside) == 136);
} // namespace

BLOOD(void, gpu_pages_open, (Rasterizer * rasterizer, const Outside *outside))
BLOOD(void, gpu_pages_watch, (u64 address, u64 size, u32 track, u32 read))
BLOOD(void, gpu_pages_watch_region, (u64 base, RegionBits *mask, u32 track, u32 read))
BLOOD(u32, gpu_pages_fault, (void *info, void *address))

PageManager::PageManager(Rasterizer *rasterizer) {
    const Outside outside;
    gpu_pages_open(rasterizer, &outside);
    // Before every other handler.
    Core::Signals::Instance()->RegisterAccessViolationHandler(
        [](void *info, void *address) { return gpu_pages_fault(info, address) != 0; }, 0);
}
PageManager::~PageManager() = default;
void PageManager::OnGpuMap(VAddr, size_t) {}
void PageManager::OnGpuUnmap(VAddr, size_t) {}
template <bool track>
void PageManager::UpdatePageWatchers(VAddr address, u64 size) const { gpu_pages_watch(address, size, track, 0); }
template <bool track, bool is_read>
void PageManager::UpdatePageWatchersForRegion(VAddr base, RegionBits &mask) const {
    gpu_pages_watch_region(base, &mask, track, is_read);
}
template void PageManager::UpdatePageWatchers<true>(VAddr, u64) const;
template void PageManager::UpdatePageWatchers<false>(VAddr, u64) const;
template void PageManager::UpdatePageWatchersForRegion<true, true>(VAddr, RegionBits &) const;
template void PageManager::UpdatePageWatchersForRegion<true, false>(VAddr, RegionBits &) const;
template void PageManager::UpdatePageWatchersForRegion<false, true>(VAddr, RegionBits &) const;
template void PageManager::UpdatePageWatchersForRegion<false, false>(VAddr, RegionBits &) const;
} // namespace VideoCore
