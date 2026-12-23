// video_core/renderer_vulkan/vk_rasterizer.cpp is Blood: gpu/rasterizer*.blood draw, gpu/rast_*.blood do the rest (its
// glue is vk_rasterizer_rest.cpp here). Left in C++: the constructor, which is the original's with other threads in the
// pipe and the helper, and the table of what the draw path asks of C++.
#include "draw_threads.h"
#include <cmath>
#include <optional>
#include <xxhash.h>
#include "bbport_toggles.h"
#include "core/emulator_settings.h"
#include "core/libraries/kernel/process.h"
#include "core/memory.h"
#define private public
#include "video_core/amdgpu/liverpool.h"
#include "video_core/buffer_cache/buffer_cache.h"
#include "video_core/page_manager.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"
#undef private
#include "video_core/renderer_vulkan/vk_compute_pipeline.h"
#include "video_core/renderer_vulkan/vk_frame_capture.h"
#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#include "video_core/renderer_vulkan/vk_graphics_pipeline.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_runtime.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/renderer_vulkan/vk_shader_hle.h"

namespace VideoCore {
BLOOD(void, gpu_pages_open, (Vulkan::Rasterizer *rasterizer, const void *outside))
struct PageManager::Impl {};
PageManager::PageManager(Vulkan::Rasterizer *rasterizer) { gpu_pages_open(rasterizer, nullptr); }
PageManager::~PageManager() = default;
} // namespace VideoCore

namespace Vulkan {
BLOOD(DrawPreparation *, gpu_prep_new, (PipelineCache * cache))
DrawPreparation::~DrawPreparation() = default;
BLOOD(void, gpu_ras_open, (const u64 *doors))
BLOOD(void, gpu_ras_draw, (Rasterizer * self, u32 indexed, u32 first, const PreparedDraw *prepared))
BLOOD(void, gpu_ras_draw_indirect, (Rasterizer * self, u32 indexed, u64 args, u64 count, u32 stride, u32 most, u64 sgprs))
BLOOD(void, gpu_ras_dispatch, (Rasterizer * self))
BLOOD(void, gpu_ras_dispatch_indirect, (Rasterizer * self, u64 address, u32 size))
BLOOD(void, gpu_ras_post, (Rasterizer * self, const Pipeline *pipeline, const PreparedDraw *prepared, u32 indexed, u32 first, const void *cs, const void *indirect))
BLOOD(void, gpu_ras_record_draw, (Rasterizer * self, const GraphicsPipeline *pipeline, const PreparedDraw *prepared, u32 indexed, u32 first))
BLOOD(void, gpu_ras_record_indirect, (Rasterizer * self, const GraphicsPipeline *pipeline, u32 indexed, const void *indirect))
BLOOD(void, gpu_ras_record_dispatch, (Rasterizer * self, const ComputePipeline *pipeline))
BLOOD(void, gpu_ras_record_dispatch_indirect, (Rasterizer * self, const ComputePipeline *pipeline, u64 address, u32 size))
BLOOD(void, gpu_rast_update_state, (const Rasterizer *self, const GraphicsPipeline *pipeline, u32 indexed))

// ---- What Blood asks (RASD_ in gpu/rasterizer_outside.blood). No exception leaves a door: Blood's frames cannot be
// unwound, and the original ended the game too.
namespace {
// An explicit instantiation may name a private member.
template <auto *Member> struct OpenCapture {
    friend auto *CaptureState() { return Member; }
};
auto *CaptureState();
template struct OpenCapture<&FrameCapture::state>;

template <typename F> u64 Door(F *f) { return reinterpret_cast<u64>(f); }
template <typename T> u64 At(const T &x) { return reinterpret_cast<u64>(&x); }

enum : u64 { NoteDraw, NoteDispatch, NotePass, NoteSampled, NoteBuffer, NoteConstants, NoteVertices };
// What the frame capture writes down (BB_CAPTURE_TRIGGER).
void Captured(u64 what, u64 a, u64 b, u64 c, u64 d, u64 e) noexcept {
    const auto ptr = [](u64 at) { return reinterpret_cast<const void *>(at); };
    auto &r = *reinterpret_cast<Rasterizer *>(a);
    char note[192];
    switch (what) {
    case NoteDraw: {
        const auto &p = *static_cast<const GraphicsPipeline *>(ptr(b));
        const auto &regs = Rasterizer::stage_regs ? *Rasterizer::stage_regs : r.liverpool->regs;
        const auto *ps = p.GetStages()[u32(Shader::SwStage::Fragment)];
        FrameCapture::Draw(p.GetStage(Shader::SwStage::Vertex).pgm_hash, ps ? ps->pgm_hash : 0, regs.num_indices, regs.num_instances.NumInstances());
        if (const auto &bc = regs.blend_control[0]; bc.enable && regs.color_buffers[0]) {
            std::snprintf(note, 128, "\n  blend ps %08x idx %u: src %u dst %u func %u z %u%u", u32(ps ? ps->pgm_hash : 0), regs.num_indices, u32(bc.color_src_factor),
                          u32(bc.color_dst_factor), u32(bc.color_func), u32(regs.depth_control.depth_enable), u32(regs.depth_control.depth_write_enable));
            FrameCapture::Note(note);
        }
        break;
    }
    case NoteDispatch: FrameCapture::Dispatch(a, u32(b), u32(c), u32(d)); break;
    case NotePass: {
        std::array<const VideoCore::ImageInfo *, AmdGpu::NUM_COLOR_BUFFERS> colors{};
        for (u32 cb = 0; cb < b; ++cb)
            if (const auto id = r.cb_descs[cb].first) colors[cb] = &r.texture_cache.GetImage(id).info;
        FrameCapture::BeginPass(colors.data(), u32(b), r.db_desc.first ? &r.texture_cache.GetImage(r.db_desc.first).info : nullptr);
        break;
    }
    case NoteSampled: FrameCapture::Sampled(*static_cast<const VideoCore::ImageInfo *>(ptr(a)), b != 0); break;
    case NoteBuffer: {
        const auto &stage = *static_cast<const Shader::Info *>(ptr(b));
        const auto &sharp = *static_cast<const AmdGpu::Buffer *>(ptr(d));
        const u64 base = sharp.base_address;
        if (!base || !r.memory->IsValidGpuMapping(base, 0)) break;
        if (r.gbuffer_draw && stage.sw_stage == Shader::SwStage::Vertex) {
            const auto *f = static_cast<const float *>(ptr(base));
            std::snprintf(note, sizeof(note), "\n  gb vs %08x slot %u at %#llx size %u stride %u: %g %g %g %g", u32(stage.pgm_hash), u32(c), (unsigned long long)base,
                          u32(sharp.GetSize()), u32(sharp.GetStride()), f[0], f[1], f[2], f[3]);
            FrameCapture::Note(note);
        }
        if (sharp.GetSize()) FrameCapture::Buffer(stage.pgm_hash, u32(c), base, ptr(base), r.memory->ClampRangeSize(base, sharp.GetSize()));
        break;
    }
    case NoteConstants: FrameCapture::Buffer(static_cast<const Shader::Info *>(ptr(b))->pgm_hash, u32(c), 0, ptr(d), e); break;
    case NoteVertices:
        for (const auto *vb = static_cast<const AmdGpu::Buffer *>(ptr(a)), *end = vb + b; vb != end; ++vb) {
            std::snprintf(note, 128, "\n  gb vb at %#llx size %u stride %u", (unsigned long long)vb->base_address, u32(vb->GetSize()), u32(vb->GetStride()));
            FrameCapture::Note(note);
        }
    }
}

// The vertices that a draw's indices name and a hash of the indices, for the object motion: vertices to `out` + 44,
// hash to `out` + 24. Nothing when they are not all mapped.
void IndexRange(ObjectMotion &objects, u64 address, u64 count_and_size, u64 base_vertex, u64 restart, u8 *out) noexcept {
    const u32 count = u32(count_and_size), size = u32(count_and_size >> 32);
    const u64 bytes = u64(count) * size;
    auto *memory = Core::Memory::Instance();
    if (!address || !memory->IsValidGpuMapping(address, 0) || memory->ClampRangeSize(address, bytes) != bytes) return;
    const auto found = objects.IndexRange({address, count, size, s32(base_vertex), restart != 0}, [&] {
        const auto range = [&]<typename T>(const T *data) { return Motion::IndexedRange(std::span(data, count), s32(base_vertex), restart != 0); };
        return Motion::IndexRangeCache::Result{size == 2 ? range(reinterpret_cast<const u16 *>(address)) : range(reinterpret_cast<const u32 *>(address)),
                                               XXH3_64bits(reinterpret_cast<const void *>(address), bytes)};
    });
    static_assert(sizeof(found.range) == 8);
    std::memcpy(out + 44, &found.range, 8);
    std::memcpy(out + 24, &found.topology, 8);
}

u32 VerifyInterval() {
    const char *env = std::getenv("BB_PIPE_VERIFY");
    return env ? static_cast<u32>(std::strtoul(env, nullptr, 10)) : 0u;
}

void OpenDoors(const Instance &instance) {
    static const char *const whats[] = {"draw vs/ps/indices", "draw indirect vs/ps/count", "dispatch cs/groups", "dispatch indirect cs"};
    static const VideoCore::TextureCache::ImageDesc no_description{};
    alignas(64) static u8 room[128 << 10];
    const u64 doors[] = {
        At(runtime_disabled_optimizations),
        reinterpret_cast<u64>(CaptureState()),
        At(BbStats::draws),
        At(BbStats::dispatches),
        At(BbStats::reduced_draws),
        At(BbStats::scene_draws),
        BbStats::enabled,
        Door(+[](u64 address, u64 size) noexcept -> u64 { return Core::Memory::Instance()->ClampRangeSize(address, size); }),
        Door(+[](void *to, u64 from, u64 size) noexcept -> u64 { return BbGuest::Read(to, from, size); }),
        Door(+[](u64 address, u8 *to, u64 size) noexcept -> u64 { Core::Memory::Instance()->CopySparseMemory(address, to, size); return 0; }),
        Door(+[](const void *at, u64 bytes, u64 seed) noexcept -> u64 { return XXH3_64bits_withSeed(at, bytes, seed); }),
        Door(+[](Rasterizer &r, u64 which) noexcept -> const VideoCore::Buffer * {
            auto &c = r.buffer_cache;
            return which == 0 ? c.GetGdsBuffer() : which == 1 ? c.GetBdaPageTableBuffer() : which == 2 ? c.GetFaultBuffer() : c.GetNullIndexBuffer();
        }),
        Door(+[](PipelineCache &c, const PreparedDraw *prepared, u64 sgprs, const PreparedDraw **used) noexcept {
            const auto *pipeline = c.GetGraphicsPipeline({.vertex_sgpr_offset = u16(sgprs), .instance_sgpr_offset = u32(sgprs >> 32)}, prepared);
            *used = c.UsedPrepared();
            return pipeline;
        }),
        Door(+[](PipelineCache &c) noexcept { return c.GetComputePipeline(); }),
        Door(+[](PipelineCache &c) noexcept -> u64 { c.NoteMotionFrame(); return 0; }),
        Door(+[]() noexcept -> u64 { NoteStaleVertexInputs(); return 0; }),
        Door(+[](u64 address) noexcept -> u64 { return FrameCapture::IsDisplayBuffer(address); }),
        Door(&Captured),
        Door(+[](Rasterizer &r) noexcept -> u64 {
            const char *file = std::getenv("BB_SCENE_DEBUG");
            r.scene_debug_frame = file && std::remove(file) == 0;
            r.scene_targets->debug = r.scene_debug_frame;
            return 0;
        }),
        Door(&IndexRange),
        Door(+[](Rasterizer &r, const Shader::Info &info, const AmdGpu::Regs &regs, const AmdGpu::ComputeProgram &cs) noexcept -> u64 { return ExecuteShaderHLE(info, regs, cs, r); }),
        At(whats),
        instance.StorageMinAlignment(),
        std::max<u64>(instance.StorageMinAlignment(), instance.UniformMinAlignment()),
        instance.GetMaxFramebufferWidth(),
        instance.GetMaxFramebufferHeight(),
        Libraries::Kernel::sceKernelIsNeoMode() != 0,
        At(no_description),
        At(room),
        VerifyInterval(),
    };
    static_assert(std::size(doors) == 30);
    gpu_ras_open(doors);
}
} // namespace

Rasterizer::Rasterizer(const Instance& instance_, Scheduler& scheduler_, Runtime& runtime_,
                       AmdGpu::Liverpool* liverpool_)
    : instance{instance_}, scheduler{scheduler_}, runtime{runtime_}, page_manager{this}, bind_helper{false},
      buffer_cache{instance, scheduler, runtime, liverpool_, texture_cache, page_manager},
      texture_cache{instance, scheduler, runtime, liverpool_, buffer_cache, page_manager},
      liverpool{liverpool_}, memory{Core::Memory::Instance()},
      pipeline_cache{instance, scheduler, liverpool, buffer_cache.GetSparsePageShift()},
      host_markers_enabled{EmulatorSettings.IsVkHostMarkersEnabled()},
      guest_markers_enabled{EmulatorSettings.IsVkGuestMarkersEnabled()} {
    OpenDoors(instance);
    if (BindHelperWanted()) StartBindHelper(bind_helper);
    // Before the rasterizer is bound: Liverpool enqueues buffers only once it sees it.
    draw_prep.reset(gpu_prep_new(&pipeline_cache));
    scene_targets = std::make_unique<SceneTargets>(instance, scheduler, runtime, texture_cache);
    // Object motion first: it fixes the buffer addresses the motion shader variants embed.
    object_motion = std::make_unique<ObjectMotion>(instance, scheduler);
    // bbport: the cached motion pipelines need the motion buffers' addresses (given when they
    // are made), so they are preloaded only now.
    pipeline_cache.WarmUpMotion();
    camera_motion = std::make_unique<CameraMotion>(instance, scheduler, texture_cache, runtime);
    camera_motion->SetObjectMotion(object_motion.get());
    upscaler = std::make_unique<TemporalUpscaler>(instance, scheduler, texture_cache, runtime,
                                                  *camera_motion, *scene_targets);
    if (!EmulatorSettings.IsNullGPU()) {
        liverpool->BindRasterizer(this);
    }
    memory->SetRasterizer(this);

    GpuProfiler::Init(instance, scheduler);
    indirect_guard = std::make_unique<IndirectGuard::Checker>(instance);
    if (DrawPipeWanted()) {
        constant_ring = std::make_unique<ConstantRing>(instance, scheduler);
        draw_pipe = NewDrawPipe(&RunDrawPacket, this);
    }
    // bbport: this thread joins the texture binding helper before it changes image state.
    runtime.SetImageAccessHook(&JoinBindHelper, this);
    scheduler.SetSubmitCallback([this](Vulkan::SubmitInfo& info) {
        runtime.FlushBarriers();
        buffer_cache.SubmitPendingArenaBinds(info);
    });
}
Rasterizer::~Rasterizer() = default;

s32 Rasterizer::CsQueue() const { return stage_cs ? stage_queue : liverpool->CurrentQueue(); }
// Measured neutral on 16 threads (docs/parallel_gpu.md), so only when asked for.
bool Rasterizer::BindHelperWanted() {
    const char *env = std::getenv("BB_TEXTURE_HELPER");
    return env && env[0] == '1';
}
void Rasterizer::JoinBindHelper(void *context) {
    if (!BindHelper::OnHelper()) static_cast<Rasterizer *>(context)->bind_helper.Join();
}

void Rasterizer::Draw(bool is_indexed, u32 index_offset, const PreparedDraw *prepared) { gpu_ras_draw(this, is_indexed, index_offset, prepared); }
void Rasterizer::DrawIndirect(bool is_indexed, VAddr arg_address, u32 offset, u32 stride, u32 max_count, VAddr count_address, u16 vertex_sgpr_offset,
                              u16 instance_sgpr_offset) {
    gpu_ras_draw_indirect(this, is_indexed, arg_address + offset, count_address, stride, max_count, vertex_sgpr_offset | u64(instance_sgpr_offset) << 32);
}
void Rasterizer::DispatchDirect() { gpu_ras_dispatch(this); }
void Rasterizer::DispatchIndirect(VAddr address, u32 offset, u32 size) { gpu_ras_dispatch_indirect(this, address + offset, size); }

// Only gpu_tests/ref/rasterizer.cpp calls these; Blood calls its own.
void Rasterizer::PostDraw(const Pipeline *pipeline, const PreparedDraw *prepared, bool is_indexed, u32 index_offset, const AmdGpu::ComputeProgram *cs, const IndirectDraw *indirect) {
    gpu_ras_post(this, pipeline, prepared, is_indexed, index_offset, cs, indirect);
}
void Rasterizer::DrawRecord(const GraphicsPipeline *pipeline, const PreparedDraw *prepared, bool is_indexed, u32 index_offset) {
    gpu_ras_record_draw(this, pipeline, prepared, is_indexed, index_offset);
}
void Rasterizer::DrawIndirectRecord(const GraphicsPipeline *pipeline, bool is_indexed, const IndirectDraw &indirect) { gpu_ras_record_indirect(this, pipeline, is_indexed, &indirect); }
void Rasterizer::DispatchRecord(const ComputePipeline *pipeline) { gpu_ras_record_dispatch(this, pipeline); }
void Rasterizer::DispatchIndirectRecord(const ComputePipeline *pipeline, VAddr args, u32 size) { gpu_ras_record_dispatch_indirect(this, pipeline, args, size); }
void Rasterizer::UpdateDynamicState(const GraphicsPipeline *pipeline, const bool is_indexed) const { gpu_rast_update_state(this, pipeline, is_indexed); }
} // namespace Vulkan
