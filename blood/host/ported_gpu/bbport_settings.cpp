// shim/bbport_settings.cpp is gpu/settings.blood now. The values lie in Blood's memory; C++ reads them there.
#include "port_gpu.h"
#include "common/types.h"
#include "bbport_settings.h"
namespace BbSettings {
static Values *gpu_settings_values;
__attribute__((constructor)) static void gpu_settings_values_add() {
    static PortSlot slot = {"gpu_settings_values", (void **)&gpu_settings_values, nullptr};
    host_port_add(&slot);
}
static_assert(sizeof(Values) == 408); // gpu/layouts/settings.txt
BLOOD(u64, gpu_settings, (u32 what, int i, u64 a, u64 b))
Values &Get() { return *gpu_settings_values; }
// What FSR 4 and frame generation tell and ask.
void ConfigureFg401Support(bool available, const char *problem, int provider) { gpu_settings(6, provider, available, reinterpret_cast<u64>(problem)); }
void FrameGenFailure(int provider, const char *problem) { gpu_settings(8, provider, reinterpret_cast<u64>(problem), 0); }
const char *UpscalerName(int i) { return reinterpret_cast<const char *>(gpu_settings(15, i, 0, 0)); }
const char *FrameGenName(int i) { return reinterpret_cast<const char *>(gpu_settings(16, i, 0, 0)); }
} // namespace BbSettings
