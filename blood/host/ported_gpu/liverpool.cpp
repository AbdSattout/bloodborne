// CUT video_core/amdgpu/liverpool.cpp: void Liverpool::ApplyGraphicsRegisterPacket(
#include "port_gpu.h"
#include "cut/liverpool.cpp"
namespace AmdGpu {
BLOOD(u64, gpu_pm4_apply, (Regs * regs, const PM4Header *packet, u64 checksum, RegDirty *dirty))
void Liverpool::ApplyGraphicsRegisterPacket(Regs &regs, const PM4Header *packet, u64 &checksum, RegDirty *dirty) {
    checksum = gpu_pm4_apply(&regs, packet, checksum, dirty);
}
} // namespace AmdGpu
