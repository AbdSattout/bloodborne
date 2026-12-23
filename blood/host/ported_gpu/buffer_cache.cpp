// The buffer cache, its fault manager and the changed pages: gpu/buffers.blood, arena.blood, faults.blood, dirty.blood.
// The C++ objects keep their size for the code that has them, and the few buffers and numbers its inline functions
// return; the rest of them stays empty.
#include "port_gpu.h"
#include "buffers_outside.h"
#include <magic_enum/magic_enum.hpp>
#include "bbport_copy.h"
#include "bbport_toggles.h"
#include "core/emulator_settings.h"
#include "core/memory.h"
#include "video_core/amdgpu/liverpool.h"
#include "video_core/buffer_cache/buffer.h"
#include "video_core/buffer_cache/buffer_cache.h"
#include "video_core/page_manager.h"
#include "video_core/renderer_vulkan/vk_graphics_pipeline.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_platform.h"
#include "video_core/renderer_vulkan/vk_runtime.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/texture_cache/texture_cache.h"
#include "video_core/host_shaders/fault_buffer_process_comp.h"

BLOOD(void, gpu_buffers_outside, (const BuffersOutside *))
BLOOD(void, gpu_buffers_open, (void *cache, void *stream))
BLOOD(u64, gpu_buffers_table_bytes, ())
BLOOD(void, gpu_buffers_ready, (void *table, void *semaphore))
BLOOD(void, gpu_buffers_close, ())
BLOOD(const VideoCore::Buffer *, gpu_buffers_obtain, (u64 address, u32 size, u32 written, u32 texel, u64 *offset))
BLOOD(const VideoCore::Buffer *, gpu_buffers_obtain_for_image, (u64 address, u32 size, u64 *offset))
BLOOD(u32, gpu_buffers_dirty, (u64 address, u64 size, u32 gpu))
BLOOD(void, gpu_buffers_close_writes, ())
BLOOD(void, gpu_buffers_invalidate, (u64 address, u64 size, u32 held))
BLOOD(void, gpu_buffers_write_fault, (u64 address, u64 size, u32 held))
BLOOD(void, gpu_buffers_extend_fault, (u64 address))
BLOOD(void, gpu_buffers_read, (u64 address, u64 size, u32 written, u32 held))
BLOOD(void, gpu_buffers_synchronize_all, ())
BLOOD(void, gpu_buffers_submit, (void *info))
BLOOD(void, gpu_buffers_collect, ())
BLOOD(void, gpu_faults_open, (void *bits, void *lists, const void *code, u64 bytes))
BLOOD(void, gpu_faults_process, ())

namespace VideoCore {
class MemoryTracker {};
namespace {
template <typename T> T &At(void *p) { return *static_cast<T *>(p); }
auto &Scheduler(void *p) { return At<Vulkan::Scheduler>(p); }
auto &Textures(void *p) { return At<TextureCache>(p); }

void Log(u32 line, u64 a, u64 b) {
    switch (line) {
    case 0: LOG_INFO(Render_Vulkan, "Buffer arenas of {} MiB (driver buffer limit {} MiB)", a, b); break;
    case 1: LOG_WARNING(Render, "Migrating arena"); break;
    case 2: LOG_INFO(Render, "Making range start={}, end={} resident", a, b); break;
    case 3: LOG_WARNING(Render_Vulkan, "Unhandled metadata type {}", magic_enum::enum_name(TextureCache::MetaType(a))); break;
    case 4: LOG_INFO(Render_Vulkan, "Accessed non-GPU cached memory at {:#x}", a); break;
    }
}

const BuffersOutside functions{
    .watch = [](void *pages, u64 base, u64 *mask, u32 track, u32 read) {
        auto &p = At<PageManager>(pages);
        auto &bits = *reinterpret_cast<RegionBits *>(mask);
        if (track) read ? p.UpdatePageWatchersForRegion<true, true>(base, bits) : p.UpdatePageWatchersForRegion<true, false>(base, bits);
        else read ? p.UpdatePageWatchersForRegion<false, true>(base, bits) : p.UpdatePageWatchersForRegion<false, false>(base, bits);
    },
    .tick = [](void *s) -> u64 { return Scheduler(s).CurrentTick(); },
    .is_free = [](void *s, u64 tick) -> u32 { return Scheduler(s).IsFree(tick); },
    .wait = [](void *s, u64 tick, u32 then_run) {
        Scheduler(s).Wait(tick);
        if (then_run) Scheduler(s).PopPendingOperations();
    },
    .finish = [](void *s) { Scheduler(s).Finish(); },
    .commands = [](void *s) -> void * {
        Scheduler(s).EndRendering();
        return static_cast<VkCommandBuffer>(Scheduler(s).CommandBuffer());
    },
    .later = [](void *s, void (*run)(u64), u64 a) { Scheduler(s).DeferOperation([run, a] { run(a); }); },
    .queue_copy = [](void *s, const u64 *words) {
        const auto &item = *reinterpret_cast<const BbCopy::Item *>(words);
        // Small copies run on the recording thread: it spins for work, so they cost no wakeup.
        if (Scheduler(s).IsRecordingDeferred() && !BbToggle::Disabled(BbToggle::PoolSmallCopies)) Scheduler(s).RecordHostCopy(item);
        else BbCopy::QueueCopy(item);
    },
    .start_copy = [](const u64 *words) { BbCopy::Async([item = *reinterpret_cast<const BbCopy::Item *>(words)] { item.run(item); }); },
    .start = [](void (*run)(u64), u64 a) { BbCopy::Async([run, a] { run(a); }); },
    .parallel = [](u64 n, void (*run)(u64, u64), u64 a) { BbCopy::ParallelFor(n, [run, a](std::size_t i) { run(a, i); }); },
    .staging = [](void *pool, u64 *out, u64 size, u32 kind, u64 alignment) {
        static_assert(sizeof(Vulkan::StagingBufferRef) == 40);
        *reinterpret_cast<Vulkan::StagingBufferRef *>(out) = At<Vulkan::StagingBufferPool>(pool).Request(size, MemoryType(kind), alignment);
    },
    .reserve = [](void *stream, u64 size, u64 alignment) -> u64 { return At<StreamBuffer>(stream).Reserve(size, alignment).value_or(~0ull); },
    .map = [](void *stream, u64 size, u64 alignment) -> u64 { return At<StreamBuffer>(stream).Map(size, alignment).second; },
    .commit = [](void *stream) { At<StreamBuffer>(stream).Commit(); },
    .make = [](void *instance, void *at, u64 address, u64 size) { new (at) Buffer(At<const Vulkan::Instance>(instance), address, size, MemoryType::Sparse); },
    .free = [](void *buffer) { At<Buffer>(buffer).~Buffer(); },
    .flush = [](void *buffer, u64 offset, u64 size) { At<Buffer>(buffer).Flush(offset, size); },
    .invalidate = [](void *buffer, u64 offset, u64 size) { At<Buffer>(buffer).Invalidate(offset, size); },
    .copy = [](void *runtime, void *from, void *to, const void *copies, u64 n) {
        At<Vulkan::Runtime>(runtime).CopyBuffer(static_cast<Buffer *>(from), static_cast<Buffer *>(to), {static_cast<const vk::BufferCopy *>(copies), n});
    },
    .fill = [](void *runtime, void *buffer, u64 offset, u64 size, u32 value) { At<Vulkan::Runtime>(runtime).FillBuffer(static_cast<Buffer *>(buffer), offset, size, value); },
    .read_game = [](void *memory, u64 address, void *to, u64 size) { At<Core::MemoryManager>(memory).CopySparseMemory(address, static_cast<u8 *>(to), size); },
    .write_game = [](void *memory, u64 address, const void *from, u64 size) { At<Core::MemoryManager>(memory).TryWriteBacking(reinterpret_cast<u8 *>(address), from, size); },
    .on_gpu_thread = [](void *liverpool, void (*run)(u64, u64, u64), u64 a, u64 b, u64 c) { At<AmdGpu::Liverpool>(liverpool).SendCommand<true>([=] { run(a, b, c); }); },
    .is_meta = [](void *textures, u64 address) -> u32 {
        const auto type = Textures(textures).IsMeta(address);
        return type ? 1 + u32(*type) : 0;
    },
    .images_at = [](void *textures) -> u64 { return Textures(textures).RegistryGeneration(); },
    .find_image = [](void *textures, u64 address, u64 size) -> u32 {
        const ImageId id = Textures(textures).FindImageFromRange(address, size);
        return id ? id.index : ~0u;
    },
    .image = [](void *textures, void *runtime, u32 image) -> void * {
        // What reads images on another thread finishes first.
        At<Vulkan::Runtime>(runtime).BeforeImageAccess();
        return &Textures(textures).GetImage(ImageId{image});
    },
    .tile = [](void *textures, void *image, void *copies, u64 n, void *buffer, u64 offset) {
        Textures(textures).GetTileManager().TileImage(At<Image>(image), {static_cast<vk::BufferImageCopy *>(copies), n}, static_cast<Buffer *>(buffer), offset);
    },
    .over_budget = [] { Vulkan::NoteOverBudget("buffer"); },
    .lost = [](void *instance, const char *where) { At<const Vulkan::Instance>(instance).ReportDeviceLost(where); },
    .memory_use = [](void *p, u64 *out) -> u32 {
        const auto &instance = At<const Vulkan::Instance>(p);
        if (!instance.CanReportMemoryUsage()) return 0;
        out[1] = instance.GetDeviceMemoryBudgetNow();
        out[0] = instance.GetDeviceMemoryUsage();
        return 1;
    },
    .log = Log,
};
} // namespace

BufferCache::BufferCache(const Vulkan::Instance &instance_, Vulkan::Scheduler &scheduler_, Vulkan::Runtime &runtime_,
                         AmdGpu::Liverpool *liverpool_, TextureCache &texture_cache_, PageManager &tracker)
    : instance{instance_}, scheduler{scheduler_}, runtime{runtime_}, staging_pool{runtime_.GetStagingPool()},
      liverpool{liverpool_}, memory{Core::Memory::Instance()}, texture_cache{texture_cache_},
      stream_buffer{instance, scheduler, MemoryType::Stream, 128_MB},
      gds_buffer{instance, 0, 64_KB, MemoryType::Stream, "GDS Buffer"}, memory_semaphore{instance} {
    BuffersOutside table = functions;
    table.pages = &tracker;
    table.scheduler = &scheduler;
    table.runtime = &runtime;
    table.pool = &staging_pool;
    table.liverpool = liverpool;
    table.memory = memory;
    table.textures = &texture_cache;
    table.instance = &instance;
    table.queue = static_cast<VkQueue>(instance.GetGraphicsQueue());
    table.readback_queue = static_cast<VkQueue>(instance.GetReadbackQueue());
    table.queue_family = instance.GetGraphicsQueueFamilyIndex();
    table.timeline = static_cast<VkSemaphore>(scheduler.GetWorkSemaphore()->Handle());
    table.max_bytes = instance.GetMaxBufferSize();
    table.integrated = instance.IsIntegrated();
    table.uniform_step = instance.UniformMinAlignment();
    table.storage_step = instance.StorageMinAlignment();
    table.readbacks = EmulatorSettings.GetReadbacksMode();
    table.off = &runtime_disabled_optimizations;
    table.timed = BbStats::enabled;
    table.tracker_faults = &BbStats::tracker_faults;
    table.hot_pages = &BbStats::hot_pages;
    table.fault_wait = &BbStats::t_fault_region_wait;
    table.gpu_wait = &BbStats::t_gpu_region_wait;
    table.upload_held = &BbStats::t_upload_lock_held;
    table.resident = &BbStats::t_resident;
    table.uploaded = &BbStats::buffer_upload_bytes;
    gpu_buffers_outside(&table);
    gpu_buffers_open(this, static_cast<Buffer *>(&stream_buffer));

    const u64 bytes = gpu_buffers_table_bytes();
    fault_manager = std::make_unique<FaultManager>(instance, scheduler, *this, block_shift, bytes / sizeof(vk::DeviceAddress));
    bda_pagetable_buffer = std::make_unique<Buffer>(instance, 0, bytes, MemoryType::DeviceLocal, "BDA Page Table Buffer");
    gpu_buffers_ready(bda_pagetable_buffer.get(), &memory_semaphore);
    // For draws without indices where the driver cannot bind none.
    if (!instance.IsMaintenance6Supported()) {
        null_index_buffer = std::make_unique<Buffer>(instance, 0, 16, MemoryType::DeviceLocal, "Null Index Buffer");
        runtime.FillBuffer(null_index_buffer.get(), 0u, 16, 0u);
    }
}
BufferCache::~BufferCache() { gpu_buffers_close(); }

std::pair<const Buffer *, u64> BufferCache::ObtainBuffer(VAddr address, u32 size, bool is_written, bool is_texel_buffer) {
    u64 offset;
    const Buffer *buffer = gpu_buffers_obtain(address, size, is_written, is_texel_buffer, &offset);
    return {buffer, offset};
}
std::pair<const Buffer *, u64> BufferCache::ObtainBufferForImage(VAddr address, u32 size) {
    u64 offset;
    const Buffer *buffer = gpu_buffers_obtain_for_image(address, size, &offset);
    return {buffer, offset};
}
void BufferCache::CloseGpuWrites() { gpu_buffers_close_writes(); }
void BufferCache::InvalidateMemory(VAddr address, u64 size, bool assume_locks) { gpu_buffers_invalidate(address, size, assume_locks); }
void BufferCache::InvalidateWriteFault(VAddr address, u64 size, bool assume_locks) { gpu_buffers_write_fault(address, size, assume_locks); }
void BufferCache::ExtendWriteFault(VAddr address) { gpu_buffers_extend_fault(address); }
void BufferCache::ReadMemory(VAddr address, u64 size, bool is_write, bool assume_locks) { gpu_buffers_read(address, size, is_write, assume_locks); }
bool BufferCache::IsRegionCpuModified(VAddr address, size_t size) { return gpu_buffers_dirty(address, size, 0); }
bool BufferCache::IsRegionGpuModified(VAddr address, size_t size) { return gpu_buffers_dirty(address, size, 1); }
void BufferCache::ProcessFaultBuffer() { fault_manager->ProcessFaultBuffer(); }
void BufferCache::SynchronizeDmaBuffers() { gpu_buffers_synchronize_all(); }
void BufferCache::SubmitPendingArenaBinds(Vulkan::SubmitInfo &info) { gpu_buffers_submit(&info); }
void BufferCache::RunArenaCollector() { gpu_buffers_collect(); }

FaultManager::FaultManager(const Vulkan::Instance &instance, Vulkan::Scheduler &scheduler_, BufferCache &buffer_cache_,
                           u32 sparse_pagebits, u64 sparse_num_pages_)
    : scheduler{scheduler_}, buffer_cache{buffer_cache_}, sparse_pagesize{1ULL << sparse_pagebits},
      sparse_num_pages{sparse_num_pages_}, fault_buffer_size{sparse_num_pages_ / 8},
      fault_buffer{instance, 0, fault_buffer_size, MemoryType::DeviceLocal},
      download_buffer{instance, 0, MaxPendingFaults * 1024 * sizeof(u64), MemoryType::HostCached} {
    Vulkan::SetObjectName(instance.GetDevice(), fault_buffer.Handle(), "Fault Buffer");
    const auto &code = FAULT_BUFFER_PROCESS_COMP;
    gpu_faults_open(&fault_buffer, &download_buffer, std::data(code), std::size(code) * sizeof(*std::data(code)));
}
void FaultManager::ProcessFaultBuffer() { gpu_faults_process(); }
} // namespace VideoCore
