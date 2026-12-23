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
BLOOD(float, gpu_preset_scale, (int preset))
static u64 At(const char *text) { return reinterpret_cast<u64>(text); }
static const char *Text(u64 at) { return reinterpret_cast<const char *>(at); }
Values &Get() { return *gpu_settings_values; }
void Load() { gpu_settings(0, 0, 0, 0); }
void Save() { gpu_settings(1, 0, 0, 0); }
void ConfigureUpscalerSupport(bool fsr4, bool fsr411, const char *problem) { gpu_settings(2, fsr4, fsr411, At(problem)); }
void ConfigureFsr412Replay(bool supported, const char *problem) { gpu_settings(3, supported, At(problem), 0); }
void SelectUpscaler(int provider) { gpu_settings(4, provider, 0, 0); }
void UpscalerFailure(int provider) { gpu_settings(5, provider, 0, 0); }
void ConfigureFg401Support(bool available, const char *problem, int provider) { gpu_settings(6, provider, available, At(problem)); }
void SelectFrameGen(int provider) { gpu_settings(7, provider, 0, 0); }
void FrameGenFailure(int provider, const char *problem) { gpu_settings(8, provider, At(problem), 0); }
void ConfigureDlssSupport(bool available, const char *problem) { gpu_settings(9, available, At(problem), 0); }
bool FixedRenderSession() { return gpu_settings(10, 0, 0, 0); }
int RenderPreset() { return int(gpu_settings(11, 0, 0, 0)); }
bool ResolutionNeedsRestart() { return gpu_settings(12, 0, 0, 0); }
bool FsrSettingsNeedRestart() { return gpu_settings(13, 0, 0, 0); }
const char *PresetName(int i) { return Text(gpu_settings(14, i, 0, 0)); }
const char *UpscalerName(int i) { return Text(gpu_settings(15, i, 0, 0)); }
const char *FrameGenName(int i) { return Text(gpu_settings(16, i, 0, 0)); }
float PresetScale(int i) { return gpu_preset_scale(i); }
} // namespace BbSettings
