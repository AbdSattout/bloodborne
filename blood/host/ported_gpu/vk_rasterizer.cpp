// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: Rasterizer::Rasterizer(const Instance& instance_,
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::UpdateDynamicState(const GraphicsPipeline* pipeline
// The rasterizer is C++ but for its threads, which are gpu/draw_pipe.blood, and the commands of the dynamic state,
// gpu/dynamic_state.blood. The constructor is the original's with other threads in the pipe and the helper.
#include "draw_threads.h"
#include "cut/vk_rasterizer.cpp"
namespace Vulkan {
BLOOD(void, gpu_dyn_commit, (Scheduler * scheduler, u32 can))

Rasterizer::Rasterizer(const Instance& instance_, Scheduler& scheduler_, Runtime& runtime_,
                       AmdGpu::Liverpool* liverpool_)
    : instance{instance_}, scheduler{scheduler_}, runtime{runtime_}, page_manager{this}, bind_helper{false},
      buffer_cache{instance, scheduler, runtime, liverpool_, texture_cache, page_manager},
      texture_cache{instance, scheduler, runtime, liverpool_, buffer_cache, page_manager},
      liverpool{liverpool_}, memory{Core::Memory::Instance()},
      pipeline_cache{instance, scheduler, liverpool, buffer_cache.GetSparsePageShift()},
      host_markers_enabled{EmulatorSettings.IsVkHostMarkersEnabled()},
      guest_markers_enabled{EmulatorSettings.IsVkGuestMarkersEnabled()} {
    if (BindHelperWanted()) StartBindHelper(bind_helper);
    // Before the rasterizer is bound: Liverpool enqueues buffers only once it sees it.
    draw_prep = std::make_unique<DrawPreparation>(pipeline_cache);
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

void Rasterizer::UpdateDynamicState(const GraphicsPipeline* pipeline, const bool is_indexed) const {
    UpdateViewportScissorState();
    UpdateDepthStencilState();
    UpdatePrimitiveState(is_indexed);
    UpdateRasterizationState();
    UpdateColorBlendingState(pipeline);
    gpu_dyn_commit(&scheduler, instance.IsDepthBoundsSupported() | instance.IsDynamicColorWriteMaskSupported() << 1 |
                                   instance.IsAttachmentFeedbackLoopLayoutSupported() << 2);
}
} // namespace Vulkan
