// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::EliminateFastClear() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::DrawPipeWanted() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::UseDrawPipe() const {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::OnStageA() const {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::DrainDrawPipe(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::IsGpuSideThread() const {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::IsGpuSideThreadId(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::NotePendingGpuWrite(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::PendingWriteOverlaps(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::RetireSubmission() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::RunInOrder(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::RunDrawPacket(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::PrintPipeStats() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::FilterDrawPasses() const {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::MaybeSubmitEarly() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: u64 Rasterizer::Flush() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::Finish() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::OnSubmit() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::IsComputeMetaClear(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::IsComputeImageCopy(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::IsComputeImageClear(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::Resolve() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::DepthStencilCopy(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::FillBuffer(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::CopyBuffer(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: u32 Rasterizer::ReadDataFromGds(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::InvalidateMemory(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::OnWriteFault(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::ReadMemory(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::ProcessDownloadImages() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::IsMapped(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::MapMemory(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::RegisterMemory(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::UnmapMemory(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::UpdateViewportScissorState() const {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::UpdateDepthStencilState() const {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::UpdatePrimitiveState(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::UpdateRasterizationState() const {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::UpdateColorBlendingState(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::ScopeMarkerBegin(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::ScopeMarkerEnd(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::ScopedMarkerInsert(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::ScopedMarkerInsertColor(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: std::thread::id Rasterizer::GetGpuCommandProcessorThread() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: u32 Rasterizer::GetGpuCommandProcessorThreadId() {
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: bool Rasterizer::SkipOutputlessDraw(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::MarkPass(
// CUT video_core/renderer_vulkan/vk_rasterizer.cpp: void Rasterizer::NoteFrameStart() {
// The part of the rasterizer that is gpu/rast_state, rast_pipe, rast_memory and rast_clears.blood: its functions for the
// C++ that calls them, and what Blood asks of C++ (RestCpp). The rest of the class is vk_rasterizer.cpp here.
#include "port_gpu.h"
#include <csetjmp>
#include <source_location>
#include "bbport_toggles.h"
#include "common/assert.h"
#include <xxhash.h>
#include "core/emulator_settings.h"
#include "core/libraries/kernel/process.h"
#include "core/memory.h"
#define private public
#include "video_core/amdgpu/liverpool.h"
#include "video_core/buffer_cache/buffer_cache.h"
#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"
#undef private
#include "video_core/renderer_vulkan/vk_frame_capture.h"
#include "video_core/renderer_vulkan/vk_compute_pipeline.h"
#include "video_core/renderer_vulkan/vk_graphics_pipeline.h"
#include "video_core/texture_cache/texture_cache.h"

namespace Vulkan {
BLOOD(void, gpu_rast_drain, (Rasterizer * self, u32 reason, u32 line, const char *function))
BLOOD(u32, gpu_rast_ask, (const Rasterizer *self, u32 what, u32 tid))
BLOOD(void, gpu_rast_note_write, (Rasterizer * self, u64 address, u64 bytes))
BLOOD(u32, gpu_rast_write_overlaps, (Rasterizer * self, u64 address, u64 bytes))
BLOOD(u64, gpu_rast_tick, (Rasterizer * self, u32 what, const void *a))
BLOOD(u32, gpu_rast_in_order, (Rasterizer * self, Rasterizer::OrderedTask task, const void *data, u32 bytes, u64 toggle))
BLOOD(void, gpu_rast_packet, (void *self, const u8 *packet, u32 bytes))
BLOOD(void, gpu_rast_fill, (Rasterizer * self, u64 address, u32 bytes, u32 value, u32 gds))
BLOOD(void, gpu_rast_copy, (Rasterizer * self, u64 dst, u64 src, u32 bytes, u32 dst_gds, u32 src_gds))
BLOOD(u32, gpu_rast_read_gds, (Rasterizer * self, u32 offset))
BLOOD(u32, gpu_rast_invalidate, (Rasterizer * self, u64 address, u64 bytes, u32 held))
BLOOD(u32, gpu_rast_write_fault, (Rasterizer * self, u64 address, u32 held))
BLOOD(u32, gpu_rast_read, (Rasterizer * self, u64 address, u64 bytes, u32 held))
BLOOD(u32, gpu_rast_is_mapped, (u64 address, u64 bytes))
BLOOD(void, gpu_rast_map, (u64 address, u64 bytes))
BLOOD(void, gpu_rast_unmap, (Rasterizer * self, u64 address, u64 bytes))
BLOOD(u32, gpu_rast_pass, (Rasterizer * self, u32 what, const Pipeline *pipeline))
BLOOD(void, gpu_rast_marker, (Rasterizer * self, u32 what, const char *label, u32 color, u32 game))
BLOOD(void, gpu_rast_mark_pass, (Rasterizer * self, const GraphicsPipeline *pipeline, const RenderState *state))

bool Rasterizer::DrawPipeWanted() { return gpu_rast_ask(nullptr, 0, 0); }
bool Rasterizer::UseDrawPipe() const { return gpu_rast_ask(this, 1, 0); }
bool Rasterizer::OnStageA() const { return gpu_rast_ask(this, 2, 0); }
bool Rasterizer::IsGpuSideThread() const { return gpu_rast_ask(this, 3, 0); }
bool Rasterizer::IsGpuSideThreadId(u32 tid) const { return gpu_rast_ask(this, 4, tid); }
bool Rasterizer::FilterDrawPasses() const { return gpu_rast_ask(this, 5, 0); }

void Rasterizer::DrainDrawPipe(u32 reason, u32 line, const char *function) { gpu_rast_drain(this, reason, line, function); }
void Rasterizer::NotePendingGpuWrite(VAddr address, u64 size) { gpu_rast_note_write(this, address, size); }
bool Rasterizer::PendingWriteOverlaps(VAddr address, u64 size) { return gpu_rast_write_overlaps(this, address, size); }
bool Rasterizer::RunInOrder(OrderedTask task, const void *data, u32 size, u64 toggle) {
    return gpu_rast_in_order(this, task, data, size, toggle);
}
void Rasterizer::RunDrawPacket(void *context, const u8 *data, u32 size) { gpu_rast_packet(context, data, size); }

void Rasterizer::RetireSubmission() { gpu_rast_tick(this, 0, nullptr); }
void Rasterizer::PrintPipeStats() { gpu_rast_tick(this, 1, nullptr); }
void Rasterizer::MaybeSubmitEarly() { gpu_rast_tick(this, 2, nullptr); }
u64 Rasterizer::Flush() { return gpu_rast_tick(this, 3, nullptr); }
void Rasterizer::Finish() {
    const auto where = std::source_location::current();
    gpu_rast_tick(this, 4, &where);
}
void Rasterizer::OnSubmit() { gpu_rast_tick(this, 5, nullptr); }
void Rasterizer::ProcessDownloadImages() { gpu_rast_tick(this, 6, nullptr); }
void Rasterizer::NoteFrameStart() { gpu_rast_tick(this, 7, nullptr); }

void Rasterizer::FillBuffer(VAddr address, u32 num_bytes, u32 value, bool is_gds) { gpu_rast_fill(this, address, num_bytes, value, is_gds); }
void Rasterizer::CopyBuffer(VAddr dst, VAddr src, u32 num_bytes, bool dst_gds, bool src_gds) {
    gpu_rast_copy(this, dst, src, num_bytes, dst_gds, src_gds);
}
u32 Rasterizer::ReadDataFromGds(u32 gds_offset) { return gpu_rast_read_gds(this, gds_offset); }
bool Rasterizer::InvalidateMemory(VAddr addr, u64 size, bool assume_locks) { return gpu_rast_invalidate(this, addr, size, assume_locks); }
bool Rasterizer::OnWriteFault(VAddr addr, bool assume_locks) { return gpu_rast_write_fault(this, addr, assume_locks); }
bool Rasterizer::ReadMemory(VAddr addr, u64 size, bool assume_locks) { return gpu_rast_read(this, addr, size, assume_locks); }
bool Rasterizer::IsMapped(VAddr addr, u64 size) { return gpu_rast_is_mapped(addr, size); }
void Rasterizer::MapMemory(VAddr addr, u64 size) { gpu_rast_map(addr, size); }
void Rasterizer::RegisterMemory(VAddr, u64) {} // the page manager has nothing to do for it
void Rasterizer::UnmapMemory(VAddr addr, u64 size) { gpu_rast_unmap(this, addr, size); }

void Rasterizer::EliminateFastClear() { gpu_rast_pass(this, 0, nullptr); }
void Rasterizer::Resolve() { gpu_rast_pass(this, 1, nullptr); }
void Rasterizer::DepthStencilCopy(bool, bool) { gpu_rast_pass(this, 2, nullptr); }
bool Rasterizer::IsComputeMetaClear(const Pipeline *pipeline) { return gpu_rast_pass(this, 3, pipeline); }
bool Rasterizer::IsComputeImageCopy(const Pipeline *pipeline) { return gpu_rast_pass(this, 4, pipeline); }
bool Rasterizer::IsComputeImageClear(const Pipeline *pipeline) { return gpu_rast_pass(this, 5, pipeline); }
bool Rasterizer::SkipOutputlessDraw(const GraphicsPipeline *pipeline) { return gpu_rast_pass(this, 6, pipeline); }
void Rasterizer::MarkPass(const GraphicsPipeline *pipeline, const RenderState &state) { gpu_rast_mark_pass(this, pipeline, &state); }

void Rasterizer::ScopeMarkerBegin(const std::string_view &str, bool from_guest) { gpu_rast_marker(this, 0, str.data(), 0, from_guest); }
void Rasterizer::ScopeMarkerEnd(bool from_guest) { gpu_rast_marker(this, 1, nullptr, 0, from_guest); }
void Rasterizer::ScopedMarkerInsert(const std::string_view &str, bool from_guest) { gpu_rast_marker(this, 2, str.data(), 0, from_guest); }
void Rasterizer::ScopedMarkerInsertColor(const std::string_view &str, const u32 color, bool from_guest) {
    gpu_rast_marker(this, 3, str.data(), color, from_guest);
}
std::thread::id Rasterizer::GetGpuCommandProcessorThread() { return liverpool->GetGpuCommandProcessorThread(); }
u32 Rasterizer::GetGpuCommandProcessorThreadId() { return liverpool->GetGpuCommandProcessorThreadId(); }
} // namespace Vulkan

// ---- What Blood asks. No exception leaves here: Blood's frames cannot be unwound, and the original ended the game too.
using namespace Vulkan;
using VideoCore::BufferCache;
extern "C" {
// Where this thread has the variables of the draw it records.
void bb_gpu_rest_tls(const void **out) noexcept {
    out[0] = &Rasterizer::stage_regs;
    out[1] = &Rasterizer::stage_cs;
    out[2] = &Rasterizer::stage_queue;
    out[3] = &Shader::Info::ud_snapshots;
    out[4] = &Shader::Info::num_ud_snapshots;
}
// Whether times are counted; the frames' counter and the time spent in the buffer cache for faults.
u32 bb_gpu_rest_stats(const void **out) noexcept {
    out[0] = &BbStats::gpu_frames;
    out[1] = &BbStats::t_fault_buffer;
    return BbStats::enabled;
}

// The draw path.
void bb_gpu_rest_special(Rasterizer *self) noexcept {
    FrameCapture::Poll();
    self->scheduler.PopPendingOperations();
    self->FilterDraw();
}
void bb_gpu_rest_draw(Rasterizer *self, const GraphicsPipeline *pipeline, const PreparedDraw *prepared, u32 indexed, u32 first) noexcept {
    self->DrawRecord(pipeline, prepared, indexed != 0, first);
}
void bb_gpu_rest_draw_indirect(Rasterizer *self, const GraphicsPipeline *pipeline, u32 indexed, const Rasterizer::IndirectDraw *indirect) noexcept {
    self->DrawIndirectRecord(pipeline, indexed != 0, *indirect);
}
void bb_gpu_rest_dispatch(Rasterizer *self, const ComputePipeline *pipeline) noexcept { self->DispatchRecord(pipeline); }
void bb_gpu_rest_dispatch_indirect(Rasterizer *self, const ComputePipeline *pipeline, u64 args, u32 size) noexcept {
    self->DispatchIndirectRecord(pipeline, args, size);
}
// Reads a shader's tables again; 0 after a fault, which comes back here (BB_PIPE_VERIFY).
u32 bb_gpu_rest_walk(Shader::PFN_SrtWalker walker, const u32 *user, u32 *flat) noexcept {
    sigjmp_buf recover;
    if (sigsetjmp(recover, 0)) {
        runtime_fault_recover = nullptr;
        return 0;
    }
    runtime_fault_recover = &recover;
    walker(user, flat);
    runtime_fault_recover = nullptr;
    return 1;
}

// The texture cache's list of surfaces that describe others, a C++ map.
u32 bb_gpu_rest_meta(VideoCore::TextureCache *cache, u32 what, u64 address, u32 slice) noexcept {
    switch (what) {
    case 0: return cache->IsMeta(address).has_value();
    case 1: return cache->IsMetaCleared(address, slice);
    case 2: return cache->ClearMeta(address);
    default: return cache->TouchMeta(address, slice, false);
    }
}
// An empty ImageDesc; whether the emulator is a PS4 Pro.
u32 bb_gpu_rest_description(void *out) noexcept {
    static_assert(std::is_trivially_copyable_v<VideoCore::TextureCache::ImageDesc>);
    std::memset(out, 0, sizeof(VideoCore::TextureCache::ImageDesc));
    new (out) VideoCore::TextureCache::ImageDesc{};
    return Libraries::Kernel::sceKernelIsNeoMode() != 0;
}

// The buffer cache.
u32 bb_gpu_rest_buf_written(BufferCache *cache, u64 address, u64 bytes) noexcept { return cache->IsRegionGpuModified(address, bytes); }
const VideoCore::Buffer *bb_gpu_rest_buf_gds(BufferCache *cache) noexcept { return cache->GetGdsBuffer(); }
const VideoCore::Buffer *bb_gpu_rest_buf_obtain(BufferCache *cache, u64 address, u32 bytes, u32 written, u32 texel, u64 *offset) noexcept {
    const auto [buffer, at] = cache->ObtainBuffer(address, bytes, written != 0, texel != 0);
    *offset = at;
    return buffer;
}
void bb_gpu_rest_buf_close(BufferCache *cache) noexcept { cache->CloseGpuWrites(); }
u32 bb_gpu_rest_buf_changed(BufferCache *cache, u64 address, u64 bytes, u32 how, u32 held) noexcept {
    switch (how) {
    case 0: cache->InvalidateMemory(address, bytes, held != 0); break;
    case 1: cache->InvalidateWriteFault(address, bytes, held != 0); break;
    case 2: cache->ExtendWriteFault(address); break;
    default: cache->ReadMemory(address, bytes, false, held != 0);
    }
    return 0;
}
void bb_gpu_rest_buf_pass(BufferCache *cache, u32 what) noexcept { what ? cache->RunArenaCollector() : cache->ProcessFaultBuffer(); }

u64 bb_gpu_rest_hash(const void *at, u64 bytes) noexcept { return XXH3_64bits(at, bytes); }
// Whether the profile knows a label; with a text it does from then on.
u32 bb_gpu_rest_label(GpuProfiler *profiler, u64 key, const char *text, u64 bytes) noexcept {
    if (bytes) profiler->described.emplace(key, std::string(text, bytes));
    return profiler->described.contains(key);
}
}
