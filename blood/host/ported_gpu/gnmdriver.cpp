// core/libraries/gnmdriver/gnmdriver.cpp is gpu/gnm.blood now. Here: what makes the command processor and the renderer.
#include "port_gpu.h"
#include "common/logging/log.h"
#include "core/libraries/gnmdriver/gnmdriver.h"
#include "core/libraries/kernel/process.h"
#include "video_core/amdgpu/liverpool.h"
#include "video_core/renderer_vulkan/vk_presenter.h"

extern Frontend::WindowSDL *g_window;
std::unique_ptr<Vulkan::Presenter> presenter;
AmdGpu::Liverpool *liverpool; // made in Blood: gpu/queues.blood

namespace Libraries::GnmDriver {
BLOOD(void, gpu_gnm_open, (s32 sdk, const void *doors))
BLOOD(AmdGpu::Liverpool *, gpu_command_processor_new, ())

u32 PS4_SYSV_ABI sceGnmGetGpuCoreClockFrequency() { return 800'000'000; }

void RegisterLib(Core::Loader::SymbolsResolver *) {
    LOG_INFO(Lib_GnmDriver, "Initializing presenter");
    liverpool = gpu_command_processor_new();
    presenter = std::make_unique<Vulkan::Presenter>(*g_window, liverpool);
    s32 sdk = 0;
    if (Kernel::sceKernelGetCompiledSdkVersion(&sdk) != 0) sdk = 0;
    gpu_gnm_open(sdk, nullptr);
}
} // namespace Libraries::GnmDriver
