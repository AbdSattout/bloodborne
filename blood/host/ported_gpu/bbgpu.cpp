// shim/bbgpu.cpp is gpu/start.blood now. What is here is for the C++ that is left: the list of online's functions, the
// kernel's few functions that online calls, the game's memory by its C++ name, and faults for the shader recompiler.
#include <chrono>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include "port_gpu.h"
#include "bbport_copy.h"
#include "bbport_write_log.h"
#include "common/elf_info.h"
#include "core/emulator_settings.h"
#include "core/libraries/kernel/orbis_error.h"
#include "core/libraries/libs.h"
#include "core/memory.h"
#include "core/signals.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"

extern "C" {
int runtime_memory_is_mapped(uintptr_t address, u64 size);
int runtime_memory_write_backing(uintptr_t address, const void *data, u64 size);
void runtime_memory_read_backing(uintptr_t address, void *data, u64 size);
u64 runtime_memory_clamp(uintptr_t address, u64 size);
int runtime_memory_region(uintptr_t address, uintptr_t *start, uintptr_t *end, int *mapped);
u64 runtime_process_time_us(void);
typedef void (*RuntimeGpuRange)(uintptr_t address, u64 size);
void runtime_memory_set_gpu_hooks(RuntimeGpuRange map, RuntimeGpuRange unmap, RuntimeGpuRange invalidate);
}

namespace {
struct Symbol { std::string nid; u64 address; };
std::vector<Symbol> symbols;
u32 sdk_version;
} // namespace

void Core::Loader::SymbolsResolver::AddSymbol(const char *nid, const char *, const char *, SymbolType, u64 address) { symbols.push_back({nid, address}); }

extern "C" {
/// The address of an online function by its name, up to any '#'; 0 when there is none.
u64 bbgpu_resolve(const char *name) {
    const char *end = std::strchr(name, '#');
    const std::string_view nid{name, end ? size_t(end - name) : std::strlen(name)};
    for (const auto &s : symbols) if (s.nid == nid) return s.address;
    return 0;
}
u32 bbgpu_symbol_count() { return u32(symbols.size()); }
int bbgpu_handle_fault(void *context, void *address) { return Core::Signals::Instance()->DispatchAccessViolation(context, address); }
void bb_gpu_sdk(u32 version) { sdk_version = version; }
}

namespace Libraries::Kernel {
u64 PS4_SYSV_ABI sceKernelGetProcessTime() { return runtime_process_time_us(); }
s32 PS4_SYSV_ABI sceKernelIsNeoMode() { return 0; }
s32 PS4_SYSV_ABI sceKernelGetCompiledSdkVersion(s32 *version) {
    if (!version) return ORBIS_KERNEL_ERROR_EINVAL;
    *version = s32(sdk_version);
    return ORBIS_OK;
}
s32 PS4_SYSV_ABI sceKernelUsleep(u32 us) {
    std::this_thread::sleep_for(std::chrono::microseconds(us));
    return ORBIS_OK;
}
} // namespace Libraries::Kernel

namespace Core {
BLOOD(u32, gpu_rast_invalidate, (Vulkan::Rasterizer * self, u64 address, u64 bytes, u32 held))
BLOOD(void, gpu_rast_map, (u64 address, u64 bytes))
BLOOD(void, gpu_rast_unmap, (Vulkan::Rasterizer * self, u64 address, u64 bytes))
void MemoryManager::SetRasterizer(Vulkan::Rasterizer *value) {
    rasterizer = value;
    // The runtime repeats what the game has mapped so far.
    static Vulkan::Rasterizer *r;
    r = value;
    runtime_memory_set_gpu_hooks([](uintptr_t address, u64 size) { gpu_rast_map(address, size); },
        [](uintptr_t address, u64 size) { gpu_rast_unmap(r, address, size); },
        [](uintptr_t address, u64 size) { gpu_rast_invalidate(r, address, size, 0); });
}
bool MemoryManager::IsValidMapping(VAddr address, u64 size) { return runtime_memory_is_mapped(address, size) != 0; }
u64 MemoryManager::ClampRangeSize(VAddr address, u64 size) { return runtime_memory_clamp(address, size); }
static void CopyPart(VAddr from, u8 *to, u64 size) {
    // With BB_READBACKS=2, pages the GPU wrote cannot be read: a fault would wait for the GPU's thread, which waits for
    // the threads that copy. The backing view can.
    static const bool precise = EmulatorSettings.GetReadbacksMode() == GpuReadbacksMode::Precise;
    if (precise) return runtime_memory_read_backing(from, to, size);
    while (size) {
        uintptr_t start = 0, end = 0;
        int mapped = 0;
        if (!runtime_memory_region(from, &start, &end, &mapped)) end = from + size;
        const u64 n = std::min<u64>(size, end - from);
        if (mapped) std::memcpy(to, reinterpret_cast<const void *>(from), n);
        else std::memset(to, 0, n);
        from += n; to += n; size -= n;
    }
}
void MemoryManager::CopySparseMemory(VAddr from, u8 *to, u64 size) {
    constexpr u64 Chunk = 512 * 1024;
    if (size < 4 * Chunk || !BbCopy::Enabled()) return CopyPart(from, to, size);
    BbCopy::ParallelFor((size + Chunk - 1) / Chunk, [&](size_t i) { CopyPart(from + i * Chunk, to + i * Chunk, std::min(Chunk, size - i * Chunk)); });
}
bool MemoryManager::TryWriteBacking(void *address, const void *data, u64 size) {
    BbWriteLog::Note(reinterpret_cast<uintptr_t>(address), data, size, BbWriteLog::Backing);
    return runtime_memory_write_backing(reinterpret_cast<uintptr_t>(address), data, size) != 0;
}
} // namespace Core
