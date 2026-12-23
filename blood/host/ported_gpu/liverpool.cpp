// CUT video_core/amdgpu/liverpool.cpp: void Liverpool::ApplyGraphicsRegisterPacket(
#include "port_gpu.h"
#include "video_core/amdgpu/liverpool.h"
#include "video_core/amdgpu/pm4_cmds.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"
BLOOD(void, gpu_hang_wait, (u32 queue, const void *packet))
// Every look at a WAIT_REG_MEM is noted, for the snapshots of a hang (gpu/hang.blood): the only calls of a Test there.
#define Test(registers) Test((gpu_hang_wait(u32(curr_qid), wait_reg_mem), registers))
#include "cut/liverpool.cpp"
#undef Test
namespace AmdGpu {
BLOOD(u64, gpu_pm4_apply, (Regs * regs, const PM4Header *packet, u64 checksum, RegDirty *dirty))
void Liverpool::ApplyGraphicsRegisterPacket(Regs &regs, const PM4Header *packet, u64 &checksum, RegDirty *dirty) {
    checksum = gpu_pm4_apply(&regs, packet, checksum, dirty);
}
} // namespace AmdGpu
