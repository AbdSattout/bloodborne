// renderer_vulkan/vk_barrier_tracker.cpp is gpu/barrier_tracker.blood now.
#include "port_gpu.h"
#include "video_core/renderer_vulkan/vk_barrier_tracker.h"
namespace Vulkan {
BLOOD(void, gpu_tracker_new, (BarrierTracker * self))
BLOOD(u32, gpu_tracker_find, (const BarrierTracker *self, const AddressRange *range, Access access))
BLOOD(void, gpu_tracker_insert, (BarrierTracker * self, const AddressRange *range, Access access))
BLOOD(void, gpu_tracker_clear, (BarrierTracker * self))
BarrierTracker::BarrierTracker() { gpu_tracker_new(this); }
bool BarrierTracker::FindRange(const AddressRange &range, Access access) const { return gpu_tracker_find(this, &range, access); }
void BarrierTracker::InsertRange(const AddressRange &range, Access access) { gpu_tracker_insert(this, &range, access); }
void BarrierTracker::Clear() { gpu_tracker_clear(this); }
} // namespace Vulkan
