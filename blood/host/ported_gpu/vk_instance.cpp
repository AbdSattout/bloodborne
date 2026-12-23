// CUT video_core/renderer_vulkan/vk_instance.cpp: Instance::~Instance() {
// (That line only asks for this file's compiler flags, the include folder of FSR's SDK 2.4 among them.)
// video_core/renderer_vulkan/vk_instance.cpp is gpu/device.blood and gpu/device_open.blood now. Left here: the
// object's C++ members (made and ended by C++), and what Blood asks of C++ libraries (extern "C", for DeviceCpp).
#include "port_gpu.h"
#include "video_core/renderer_vulkan/vk_common.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fmt/format.h>
#include "common/path_util.h"
#include "core/emulator_settings.h"
#include "fg401_support.h"
#include "fsr411_support.h"
#include "imgui/renderer/imgui_core.h"
#include "native_fg401.h"
#include "native_fsr411.h"
#include "sdk24_upscaling.h"
#include "sdl_window.h"
#include "video_core/renderer_vulkan/liverpool_to_vk.h"
#include "video_core/renderer_vulkan/vk_dlss.h"
#include "video_core/renderer_vulkan/vk_fsr4vk.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_low_latency.h"
#include "video_core/renderer_vulkan/vk_platform.h"

namespace Vulkan {
BLOOD(void, gpu_device_list, (Instance * self))
BLOOD(void, gpu_device_open, (Instance * self, u32 window, s32 index))
BLOOD(void, gpu_device_close, (Instance * self))
BLOOD(void, gpu_device_lost, (const Instance *self, const char *where))
BLOOD(void, gpu_device_memory, (const Instance *self, u64 *usage, u64 *budget))
BLOOD(u32, gpu_device_supports, (const Instance *self, u32 format, u64 flags))
BLOOD(u32, gpu_device_format, (const Instance *self, u32 format, u64 flags))
BLOOD(void, gpu_device_over_budget, (u32 image))
BLOOD(u32, gpu_device_driver_version, (const Instance *self, char *text, u32 size))

void NoteOverBudget(const char *what) { gpu_device_over_budget(what[0] == 'i'); }

Instance::Instance(bool validation, bool crash_diagnostic)
    : instance{CreateInstance(Frontend::WindowSystemType::Headless, validation, crash_diagnostic)} {
    gpu_device_list(this);
}
Instance::Instance(Frontend::WindowSDL &window, s32 index, bool validation, bool crash_diagnostic)
    : Instance(window.GetWindowInfo(), index, validation, crash_diagnostic) {}
Instance::Instance(s32 index, bool validation) : Instance(Frontend::WindowSystemInfo{}, index, validation, false) {}
Instance::Instance(const Frontend::WindowSystemInfo &window, s32 index, bool validation, bool crash_diagnostic)
    : instance{CreateInstance(window.type, validation, crash_diagnostic)} {
    gpu_device_list(this);
    if (validation) debug_callback = CreateDebugCallback(*instance);
    gpu_device_open(this, u32(window.type), index);
}
Instance::~Instance() {
    ImGui::Core::Shutdown(GetDevice());
    gpu_device_close(this);
}
void Instance::ReportDeviceLost(const char *where) const { gpu_device_lost(this, where); }
std::string Instance::GetDriverVersionName() {
    char text[64];
    return {text, gpu_device_driver_version(this, text, sizeof(text))};
}
void Instance::GetDeviceMemoryStats(u64 &usage, u64 &budget) const { gpu_device_memory(this, &usage, &budget); }
u64 Instance::GetDeviceMemoryUsage() const {
    u64 usage, budget;
    gpu_device_memory(this, &usage, &budget);
    return usage;
}
u64 Instance::GetDeviceMemoryBudgetNow() const {
    u64 usage, budget;
    gpu_device_memory(this, &usage, &budget);
    return budget;
}
bool Instance::IsFormatSupported(vk::Format format, vk::FormatFeatureFlags2 flags) const {
    return gpu_device_supports(this, u32(format), u64(VkFormatFeatureFlags2(flags)));
}
vk::Format Instance::GetSupportedFormat(vk::Format format, vk::FormatFeatureFlags2 flags) const {
    return vk::Format(gpu_device_format(this, u32(format), u64(VkFormatFeatureFlags2(flags))));
}
} // namespace Vulkan

using namespace Vulkan;
static u32 text_out(const std::string &text, char *out, u32 size) {
    const u32 n = u32(std::min<size_t>(text.size(), size));
    std::memcpy(out, text.data(), n);
    return n;
}
extern "C" {
// The members of the C++ library's types that Blood fills: `at` is the member's address.
void bb_device_set_text(std::string *at, const char *text, u64 n) { at->assign(text, n); }
void bb_device_add_text(std::vector<std::string> *at, const char *text, u64 n) { at->emplace_back(text, n); }
void bb_device_set_list(std::vector<u64> *at, const u64 *all, u64 n) { at->assign(all, all + n); }
// stdout as the C runtime buffers it, so that lines keep their order with C++'s.
void bb_device_print(const char *text, u64 n, u32 flush) {
    std::fwrite(text, 1, n, stdout);
    if (flush) std::fflush(stdout);
}
const char *bb_device_env(const char *name) { return std::getenv(name); }
// vulkan.hpp's names. 0 result, 1 format, 2 format features, 3 fault address, 4 pipeline stage.
u32 bb_device_name(u32 kind, u64 value, char *out, u32 size) {
    switch (kind) {
    case 0: return text_out(vk::to_string(vk::Result(s32(value))), out, size);
    case 1: return text_out(vk::to_string(vk::Format(value)), out, size);
    case 2: return text_out(vk::to_string(vk::FormatFeatureFlags2(value)), out, size);
    case 3: return text_out(vk::to_string(vk::DeviceFaultAddressTypeEXT(value)), out, size);
    default: return text_out(vk::to_string(vk::PipelineStageFlagBits(value)), out, size);
    }
}
// The dispatcher that the rest of the C++ calls Vulkan with.
void *bb_device_loader() {
    static vk::detail::DynamicLoader dl;
    VULKAN_HPP_DEFAULT_DISPATCHER.init(dl.getProcAddress<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr"));
    return (void *)VULKAN_HPP_DEFAULT_DISPATCHER.vkGetInstanceProcAddr;
}
void bb_device_cpp_instance(VkInstance instance) { VULKAN_HPP_DEFAULT_DISPATCHER.init(vk::Instance(instance)); }
// The device is new: C++'s functions for it, its owner (the object's member), low latency, and DLSS.
void bb_device_cpp_device(Instance *self, vk::UniqueDevice *owner, VkInstance instance, VkPhysicalDevice physical, VkDevice device) {
    VULKAN_HPP_DEFAULT_DISPATCHER.init(vk::Device(device));
    *owner = vk::UniqueDevice{vk::Device(device), {nullptr, VULKAN_HPP_DEFAULT_DISPATCHER}};
    LowLatency::Init(*self);
    if (Dlss *dlss = Dlss::Get()) dlss->Initialize(instance, physical, device);
}
// NVIDIA's DLSS adds to a list of `n` names with room for `room`: the instance's (no physical device) or the
// device's extensions. Returns the new count.
u32 bb_device_dlss(VkInstance instance, VkPhysicalDevice physical, const char **names, u32 n, u32 room) {
    Dlss *dlss = Dlss::Get();
    if (!dlss) return n;
    std::vector<const char *> all(names, names + n);
    if (physical) dlss->AppendDeviceExtensions(instance, physical, all);
    else dlss->AppendInstanceExtensions(all);
    n = u32(std::min<size_t>(all.size(), room));
    std::copy_n(all.begin(), n, names);
    return n;
}
void bb_device_dlss_off(s32 result) {
    if (Dlss *dlss = Dlss::Get())
        dlss->Disable(fmt::format("the Vulkan device failed with its extensions: {} (update or reinstall the NVIDIA "
                                  "driver)", vk::to_string(vk::Result(result))));
}
// Settings and files: bit 0 HDR, 1..3 validation (core, sync, GPU), 4 reflection shading rate, 5 SDK 2.4's Vulkan
// runtime, 6 fsr4vk's files; 7 frame generation 4.0.1 can run.
u32 bb_device_wanted(u32 bit) {
    switch (bit) {
    case 0: return EmulatorSettings.IsHdrAllowed();
    case 1: return EmulatorSettings.IsVkValidationCoreEnabled();
    case 2: return EmulatorSettings.IsVkValidationSyncEnabled();
    case 3: return EmulatorSettings.IsVkValidationGpuEnabled();
    case 4: return ReflectionShadingRateWanted();
    case 5: return FsrSdk24::VulkanRuntimePresent();
    case 6: return Fsr4Vk::FilesPresent();
    default: return Fg401WindowsSupported() && NativeFg401::Available();
    }
}
u32 bb_device_low_latency(u32 vendor) { return LowLatency::Wanted(vendor); }
// 0 the folder of the logs, 1 fsr4vk's DLL.
u32 bb_device_path(u32 which, char *out, u32 size) {
    return text_out(which ? Fsr4Vk::LibraryPathUtf8() : Common::FS::GetUserPathString(Common::FS::PathType::LogDir), out,
                    size);
}
// AMD's FSR through DX12: whether Vulkan can share with it (`luid` null), or whether 4.1.1 runs on that adapter.
// Bit 0 supported, bits 8-15 the code, 16-23 the kind (1 files, 2 runtime, 0 other).
u32 bb_device_probe_dx12(VkPhysicalDevice physical, const u8 *luid, char *detail, u32 size, u32 *length) {
    const Fsr411Support s = luid ? ProbeFsr411Dx12(luid) : ProbeFsrDx12Interop(physical);
    const std::string_view reason = s.reason ? s.reason : "";
    *length = text_out(s.detail, detail, size);
    return u32(s.supported) | u32(FsrSupportCode(s)) << 8 | (reason == "files" ? 1u : reason == "runtime" ? 2u : 0u) << 16;
}
// The formats the game can use: 24 bytes each (two numbers of the game's, Vulkan's format, the features wanted).
u32 bb_device_formats(u32 depth, u32 *out, u32 room) {
    u32 n = 0;
    const auto add = [&](u32 a, u32 b, vk::Format format, vk::FormatFeatureFlags2 flags) {
        if (n == room) return;
        const u64 bits = VkFormatFeatureFlags2(flags);
        const u32 one[6] = {a, b, u32(format), 0, u32(bits), u32(bits >> 32)};
        std::memcpy(out + 6 * n++, one, sizeof(one));
    };
    if (depth) for (const auto &f : LiverpoolToVK::DepthFormats()) add(u32(f.z_format), u32(f.stencil_format), f.vk_format, f.flags);
    else for (const auto &f : LiverpoolToVK::SurfaceFormats()) add(u32(f.data_format), u32(f.number_format), f.vk_format, f.flags);
    return n;
}
}
