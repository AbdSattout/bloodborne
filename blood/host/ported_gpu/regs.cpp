// amdgpu/regs.cpp is gpu/regs.blood now.
#include "port_gpu.h"
#include "video_core/amdgpu/regs.h"
namespace AmdGpu {
BLOOD(void, gpu_regs_defaults, (void *regs))
void Regs::SetDefaults() { gpu_regs_defaults(this); }
} // namespace AmdGpu
