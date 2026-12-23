// shim/bbgpu.cpp is gpu/start.blood now. What is here is for the C++ that is left: the game's memory by its C++ name,
// and faults of the shaders' walkers.
#include <cstring>
#include "port_gpu.h"
#include "bbport_copy.h"
#include "core/emulator_settings.h"
#include "core/libraries/libs.h"
#include "core/memory.h"
#include "core/signals.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"

extern "C" {
void runtime_memory_read_backing(uintptr_t address, void *data, u64 size);
u64 runtime_memory_clamp(uintptr_t address, u64 size);
int runtime_memory_region(uintptr_t address, uintptr_t *start, uintptr_t *end, int *mapped);
typedef void (*RuntimeGpuRange)(uintptr_t address, u64 size);
void runtime_memory_set_gpu_hooks(RuntimeGpuRange map, RuntimeGpuRange unmap, RuntimeGpuRange invalidate);
}

extern "C" int bbgpu_handle_fault(void *context, void *address) { return Core::Signals::Instance()->DispatchAccessViolation(context, address); }

namespace Libraries::Kernel { s32 PS4_SYSV_ABI sceKernelIsNeoMode() { return 0; } }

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
} // namespace Core
