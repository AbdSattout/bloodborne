// The rasterizer's functions, which are Blood, for the tests that call them as C++ does.
#include "port_gpu.h"
#include <csetjmp>
#include <source_location>
#include "bbport_toggles.h"
#include "common/assert.h"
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
