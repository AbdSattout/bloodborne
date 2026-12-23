// renderer_vulkan/vk_shader_hle.cpp is gpu/shader_hle.blood now. What it asks of the renderer is still C++.
#include "bbport_toggles.h"
#include "core/memory.h"
#include "port_gpu.h"
#include "record.h"
#include "shader_hle.h"
#include "video_core/host_shaders/buffer_multi_copy_comp.h"
#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"
#include "video_core/renderer_vulkan/vk_runtime.h"
#include "video_core/renderer_vulkan/vk_shader_hle.h"

namespace Vulkan {
BLOOD(u32, gpu_hle_execute, (const CopyJob *job))
BLOOD(void, gpu_hle_dispatch, (void *at, VkCommandBuffer cmdbuf))
BLOOD(void, gpu_hle_ranges, ())
BLOOD(void, gpu_hle_batch, ())
BLOOD(void, gpu_hle_place, ())
BLOOD(void, gpu_hle_regions, ())

static Rasterizer &R(void *r) { return *static_cast<Rasterizer *>(r); }
static const VideoCore::Buffer *B(u64 buffer) { return reinterpret_cast<const VideoCore::Buffer *>(buffer); }

bool IsShaderHLE(u64 pgm_hash) { return pgm_hash == 0xfefebf9f; }

bool ExecuteShaderHLE(const Shader::Info &info, const AmdGpu::Regs &, const AmdGpu::ComputeProgram &program, Rasterizer &rasterizer) {
    if (!IsShaderHLE(info.pgm_hash)) return false;
    static const CopyDoors doors{
        .mapped = [](u64 address, u64 size) { return Core::Memory::Instance()->ClampRangeSize(address, size); },
        .obtain =
            [](void *r, u64 address, u32 size, u32 written, u64 *offset) {
                const auto [buffer, at] = R(r).GetBufferCache().ObtainBuffer(address, size, written != 0);
                *offset = at;
                return u64(buffer);
            },
        .copy = [](void *r, u64 src, u64 dst, const void *copies, u64 count) { R(r).GetRuntime().CopyBuffer(B(src), B(dst), {static_cast<const vk::BufferCopy *>(copies), count}); },
        .enabled = [] { return u32(!BbToggle::Disabled(BbToggle::MultiCopyShader)); },
        .align = [](void *r) { return u64(R(r).GetRuntime().GetInstance().StorageMinAlignment()); },
        .table =
            [](void *r, const void *data, u64 size, u64 align, u64 *handle) {
                auto &stream = R(r).GetBufferCache().GetStreamBuffer();
                const u64 offset = stream.Copy(data, size, align);
                *handle = u64(static_cast<VkBuffer>(stream.Handle()));
                return offset;
            },
        .mark =
            [](void *) {
                if (auto *profiler = GpuProfiler::Get()) profiler->Mark(0xC0B1ull, [] { return std::string{"copy shader HLE: barrier + dispatch"}; });
            },
        .end_rendering = [](void *r) { R(r).GetRuntime().GetScheduler().EndRendering(); },
        .accessed = [](void *r, u64 buffer, u64 offset, u64 size, u32 reads) { return u32(R(r).GetRuntime().IsBufferAccessed(B(buffer), offset, size, reads != 0)); },
        .flush = [](void *r) { R(r).GetRuntime().FlushBarriers(); },
        .access = [](void *r, u64 buffer, u64 offset, u64 size, u64 stage,
                     u64 access) { R(r).GetRuntime().AccessBuffer(B(buffer), offset, size, vk::PipelineStageFlags2(stage), vk::AccessFlags2(access)); },
        .handle = [](u64 buffer) { return u64(static_cast<VkBuffer>(B(buffer)->Handle())); },
        .queue = [](void *r) { return R(r).CsQueue(); },
        .device = u64(static_cast<VkDevice>(rasterizer.GetRuntime().GetInstance().GetDevice())),
        .code = BUFFER_MULTI_COPY_COMP,
        .code_bytes = sizeof(BUFFER_MULTI_COPY_COMP),
        .scheduler = &rasterizer.GetRuntime().GetScheduler(),
        .record = {RecordRoom, RecordRun, gpu_hle_dispatch},
        .ranges = (void *)gpu_hle_ranges,
        .batch = (void *)gpu_hle_batch,
        .place = (void *)gpu_hle_place,
        .regions = (void *)gpu_hle_regions,
    };
    const CopyJob job = MakeCopyJob(info, program, &rasterizer, &doors);
    return gpu_hle_execute(&job) != 0;
}
} // namespace Vulkan
