// The glue of the pipeline cache (host/ported_gpu/vk_pipeline_cache.cpp) under another name, beside the original.
#include <array>
#include <atomic>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include "video_core/renderer_vulkan/vk_common.h"
#include "bbport_guest_memory.h"
#include "bbport_toggles.h"
#include "core/emulator_settings.h"
#include "core/signals.h"
#include "port_gpu.h"
#include "../glue/command_world.h"
#include "video_core/amdgpu/liverpool.h"
#include "video_core/cache_storage.h"
#include "video_core/renderer_vulkan/vk_compute_pipeline.h"
#include "video_core/renderer_vulkan/vk_graphics_pipeline.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/shader_build.h"
#define PipelineCache BloodPipelineCache
#define NoteStaleVertexInputs BloodNoteStaleVertexInputs
#define g_bb_compile_ns blood_compile_ns
#define g_bb_compiles blood_compiles
#include "pipeline_world.h"
#include "pipeline_cache.h"
#define REF extern "C" __declspec(dllexport)
BLOOD(void, gpu_cache_open, (const char *serial, u64 n))
BLOOD(void, gpu_cache_close, ())
// Blood has its own files and its own faults here.
namespace Storage {
struct BloodDataBase {
    static BloodDataBase &Instance() { static BloodDataBase one; return one; }
    void Open() { gpu_cache_open("CUSA00900", 9); }
    void Close() { gpu_cache_close(); }
};
} // namespace Storage
namespace Core {
struct BloodDispatch : SignalDispatch {};
using BloodSignals = Common::Singleton<BloodDispatch>;
} // namespace Core
#define DataBase BloodDataBase
#define Signals BloodSignals
#include "../../host/ported_gpu/vk_pipeline_cache.cpp"
namespace Vulkan {
BLOOD(PrepHand *, gpu_pcache_worker, (AmdGpu::Regs * regs, PrepHand *old))
BLOOD(u64, gpu_pcache_prepare, (PrepHand * hand))
BLOOD(void, gpu_pcache_auxiliary, (u32 kind, const Shader::RuntimeInfo *runtime, std::vector<u32> *out))
} // namespace Vulkan
using namespace Vulkan;
void BloodCacheFilesClose() { gpu_cache_close(); }
bool BloodCacheFault(void *context, void *address) { return Core::BloodSignals::Instance()->DispatchAccessViolation(context, address); }
void BloodCacheAuxiliary(u32 kind, const Shader::RuntimeInfo &runtime, std::vector<u32> &out) { gpu_pcache_auxiliary(kind, &runtime, &out); }

using Attribute = Shader::Gcn::VertexAttribute;
static BloodPipelineCache &Of(void *p) { return *static_cast<BloodPipelineCache *>(p); }
static AmdGpu::Regs *hand_of;
static PrepHand *hand;
static void Hand(AmdGpu::Regs *regs) {
    if (hand_of == regs) return;
    if (hand) gpu_pcache_worker(nullptr, hand);
    hand = regs ? gpu_pcache_worker(regs, nullptr) : nullptr;
    hand_of = regs;
}
extern const CacheSide blood_cache{
    .make = [](const Instance &i, Scheduler &s, AmdGpu::Liverpool *l, u32 shift) -> void * { return new BloodPipelineCache(i, s, l, shift); },
    .drop = [](void *p) { Hand(nullptr); delete &Of(p); },
    .graphics = [](void *p, DrawIndirectParams params, const PreparedDraw *prepared) { return Of(p).GetGraphicsPipeline(params, prepared); },
    .compute = [](void *p) { return Of(p).GetComputePipeline(); },
    .warm_up_motion = [](void *p) { Of(p).WarmUpMotion(); },
    .profile = [](void *p) -> const Shader::Profile & { return Of(p).GetProfile(); },
    .used = [](void *p) { return Of(p).UsedPrepared(); },
    .prepare = [](void *, AmdGpu::Regs &regs, PreparedDraw &d) {
        Hand(&regs);
        const u64 n = gpu_pcache_prepare(hand);
        if (n > MaxShaderStages) return false;
        std::memcpy(&d.key, hand->key, sizeof d.key);
        d.num_stages = u32(n);
        for (u64 i = 0; i < n; ++i) {
            const auto &s = static_cast<const PrepWorker::Stage *>(hand->stages)[i];
            d.stages[i] = {.program = s.program, .hash = s.hash, .hw_stage = s.hw_stage, .pgm_base = s.pgm_base, .flat = s.flat->data(), .flat_size = u32(s.flat->size())};
        }
        const auto *first = static_cast<const Attribute *>(hand->attributes), *last = static_cast<const Attribute *>(hand->attributes_end);
        PreparedVertex(d, static_cast<const Shader::Info *>(hand->vertex), hand->vertex ? std::span{first, last} : std::span<const Attribute>{});
        return true;
    },
};
