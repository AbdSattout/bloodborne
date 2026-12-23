// vk_camera_motion.cpp, vk_object_motion.cpp and vk_scene_resolution.cpp are Blood (gpu/camera_motion.blood,
// gpu/object_motion.blood, gpu/scene_targets.blood). Their objects' fields stay where the classes have them, as the
// rasterizer reads some through inline functions. Below: the functions the C++ calls, then the scheduler, the runtime
// and the texture cache for Blood.
#include <bit>
#include <cstring>
#include <memory>
#include <new>
#include <source_location>
#include "bbport_motion_ui.h"
#include "bbport_settings.h"
#include "port_gpu.h"
#include "shader_recompiler/runtime_info.h"
#include "video_core/host_shaders/camera_motion_comp.h"
#include "video_core/host_shaders/camera_motion_debug_comp.h"
#include "video_core/host_shaders/depth_resample_frag.h"
#include "video_core/host_shaders/depth_stencil_bits_frag.h"
#include "video_core/host_shaders/depth_stencil_resample_frag.h"
#include "video_core/host_shaders/fs_tri_vert.h"
#include "video_core/renderer_vulkan/vk_camera_motion.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_object_motion.h"
#include "video_core/renderer_vulkan/vk_runtime.h"
#include "video_core/renderer_vulkan/vk_scene_resolution.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/texture_cache/texture_cache.h"

namespace Vulkan {
struct SpirV { const void *code; u64 bytes; };
BLOOD(void, gpu_camera_open, (CameraMotion *, const void *motion, u64 motion_bytes, const void *debug, u64 debug_bytes))
BLOOD(void, gpu_camera_close, (CameraMotion *))
BLOOD(float, gpu_camera_value, (const CameraMotion *, u32 what, float fallback))
BLOOD(u32, gpu_camera_matrices, (const CameraMotion *, u32 what, void *, void *, void *))
BLOOD(void, gpu_camera_record, (CameraMotion *, VkCommandBuffer, VkImageView depth, VkImageView motion, u32 width, u32 height))
BLOOD(u32, gpu_camera_constants, (const CameraMotion *, const float *))
BLOOD(void, gpu_camera_take, (CameraMotion *, const float *))
BLOOD(void, gpu_camera_display, (CameraMotion *, u32 frame))
BLOOD(u32, gpu_object_open, (ObjectMotion *, u32 wanted, u32 ssbo, u64 *addresses))
BLOOD(void, gpu_object_close, (ObjectMotion *))
BLOOD(void, gpu_object_frame, (ObjectMotion *, u32 statistics))
BLOOD(u32, gpu_object_draw, (ObjectMotion *, const Motion::Draw *, u64 tick))
BLOOD(void, gpu_object_report, (ObjectMotion *))
BLOOD(void, gpu_object_bind, (ObjectMotion *, VkPipelineLayout))
BLOOD(void, gpu_object_attach, (ObjectMotion *, void *attachment, u32 width, u32 height))
BLOOD(u32, gpu_object_attached, (ObjectMotion *, void *attachment, u32 width, u32 height))
BLOOD(VkImageView, gpu_object_read, (ObjectMotion *, VkCommandBuffer, u32 width, u32 height, bool *valid))
BLOOD(VkImage, gpu_object_image, (const ObjectMotion *, u32 width, u32 height))
BLOOD(void, gpu_object_collect, (ObjectMotion *))
BLOOD(void, gpu_scene_open, (SceneTargets *, const SpirV *, u32 stencil_export))
BLOOD(void, gpu_scene_close, (SceneTargets *))
BLOOD(u32, gpu_scene_eligible, (const SceneTargets *, const VideoCore::Image *))
BLOOD(u64, gpu_scene_proxy_size, (const SceneTargets *, const VideoCore::Image *, u32 level))
BLOOD(u32, gpu_scene_set_size, (SceneTargets *, u32 width, u32 height))
BLOOD(void, gpu_scene_resolve_all, (SceneTargets *))
BLOOD(void, gpu_scene_native, (SceneTargets *, VideoCore::Image *, u64 access))
BLOOD(void, gpu_scene_attachment, (SceneTargets *, u32 id, VideoCore::Image *, const VideoCore::ImageViewInfo *, SceneTargets::Target *))
BLOOD(u32, gpu_scene_attached, (SceneTargets *, VideoCore::Image *, const VideoCore::ImageViewInfo *, SceneTargets::Target *))
BLOOD(void, gpu_scene_read, (SceneTargets *, u32 id, VideoCore::Image *, const VideoCore::ImageViewInfo *, u64 stages, u64 access, SceneTargets::Target *))
BLOOD(u32, gpu_scene_current, (const SceneTargets *, const VideoCore::Image *, u32 level, u32 levels))
BLOOD(u32, gpu_scene_prepare, (SceneTargets *, const VideoCore::Image *, u32 level))
BLOOD(u32, gpu_scene_sample, (SceneTargets *, const VideoCore::Image *, const VideoCore::ImageViewInfo *, SceneTargets::Target *))
BLOOD(u32, gpu_scene_sampled, (SceneTargets *, const VideoCore::Image *, const VideoCore::ImageViewInfo *, SceneTargets::Target *))
// Calls that run per draw go first to a function that only looks (gpu_object_attached, gpu_scene_attached,
// gpu_scene_sampled, gpu_camera_constants): entering one that may need Blood's own memory costs C++ about 15 ns.

// ---- vk_camera_motion.cpp
CameraMotion::CameraMotion(const Instance &i, Scheduler &s, VideoCore::TextureCache &t, Runtime &r)
    : instance{i}, scheduler{s}, texture_cache{t}, runtime{r} {
    gpu_camera_open(this, CAMERA_MOTION_COMP, sizeof(CAMERA_MOTION_COMP), CAMERA_MOTION_DEBUG_COMP, sizeof(CAMERA_MOTION_DEBUG_COMP));
}
CameraMotion::~CameraMotion() { gpu_camera_close(this); }
bool CameraMotion::WorldCamera(std::array<float, 12> &inverse_view) const noexcept {
    return gpu_camera_matrices(this, 0, inverse_view.data(), nullptr, nullptr);
}
bool CameraMotion::ClipTransforms(std::array<float, 16> &view_to_clip, std::array<float, 16> &forward, std::array<float, 16> &back) const noexcept {
    return gpu_camera_matrices(this, 1, view_to_clip.data(), forward.data(), back.data());
}
std::array<std::array<float, 4>, 3> CameraMotion::TaaDepthParameters() const noexcept {
    std::array<std::array<float, 4>, 3> out;
    gpu_camera_matrices(this, 2, out.data(), nullptr, nullptr);
    return out;
}
float CameraMotion::VerticalFov() const noexcept { return gpu_camera_value(this, 0, 0); }
float CameraMotion::Near() const noexcept { return gpu_camera_value(this, 1, 0); }
float CameraMotion::FarPlane(float fallback) const noexcept { return gpu_camera_value(this, 2, fallback); }
vk::ImageView CameraMotion::ObjectMotionView(u32 width, u32 height) const noexcept {
    return object_motion ? object_motion->CurrentView(width, height) : vk::ImageView{};
}
vk::Image CameraMotion::ObjectMotionImage(u32 width, u32 height) const noexcept {
    return object_motion && object_motion->Enabled() ? object_motion->Image(width, height) : vk::Image{};
}
void CameraMotion::RecordMotion(vk::CommandBuffer cmd, vk::ImageView depth, vk::ImageView motion, u32 width, u32 height) {
    gpu_camera_record(this, cmd, depth, motion, width, height);
}
void CameraMotion::OnConstants(const float *data) {
    if (gpu_camera_constants(this, data)) gpu_camera_take(this, data);
}
void CameraMotion::OnGBufferPass(VideoCore::ImageId depth) { depth_id = depth; }
void CameraMotion::OnDisplayPass(VideoCore::ImageId frame) { gpu_camera_display(this, frame.index); }

// ---- vk_object_motion.cpp
static u32 OpenObjectMotion(ObjectMotion *motion, u32 ssbo) {
    using Shared = Shader::MotionVectors;
    auto &settings = BbSettings::Get();
    Shared::storage_buffers = false;
    settings.object_motion_unavailable = nullptr;
    u64 addresses[2]{};
    const u32 result = gpu_object_open(motion, settings.object_motion && settings.upscaler != BbSettings::UpscalerOff, ssbo, addresses);
    const u32 reason = result & 15;
    if (reason <= MotionUi::Buffers) settings.object_motion_unavailable = MotionUi::Text(MotionUi::TextId(reason));
    if (reason == 8) {
        Shared::storage_buffers = result & 16;
        Shared::params_address = addresses[0];
        Shared::positions_address = addresses[1];
    }
    return result;
}
ObjectMotion::ObjectMotion(const Instance &i, Scheduler &s) : instance{i}, scheduler{s} { OpenObjectMotion(this, 2); }
ObjectMotion::ObjectMotion(const Instance &i, Scheduler &s, bool ssbo) : instance{i}, scheduler{s} { OpenObjectMotion(this, ssbo); }
ObjectMotion::~ObjectMotion() { gpu_object_close(this); }
void ObjectMotion::OnFrameStart() { gpu_object_frame(this, BbStats::enabled); }
void ObjectMotion::BindParameters(vk::PipelineLayout layout) {
    if (params_set) gpu_object_bind(this, layout);
}
u32 ObjectMotion::PrepareDraw(const DrawInfo &draw) {
    if (!enabled) return 0;
    const u32 index = gpu_object_draw(this, &draw, scheduler.CurrentTick());
    if (index >> 31) gpu_object_report(this);
    return index & 0x7fffffff;
}
void ObjectMotion::CollectRetiredImages() { gpu_object_collect(this); }
void ObjectMotion::Attach(RenderState &state, u32 width, u32 height) {
    constexpr u32 slot = Shader::MotionVectors::Output;
    auto *at = &state.color_attachments[slot];
    if (!gpu_object_attached(this, at, width, height)) gpu_object_attach(this, at, width, height);
    state.num_color_attachments = std::max<u16>(state.num_color_attachments, slot + 1);
}
vk::ImageView ObjectMotion::View() const noexcept { return view ? *view : vk::ImageView{}; }
vk::Image ObjectMotion::Image(u32 width, u32 height) const noexcept { return gpu_object_image(this, width, height); }
vk::ImageView ObjectMotion::PrepareRead(vk::CommandBuffer cmd, u32 width, u32 height, bool &valid) {
    return gpu_object_read(this, cmd, width, height, &valid);
}

// ---- vk_scene_resolution.cpp
SceneTargets::SceneTargets(const Instance &i, Scheduler &s, Runtime &r, VideoCore::TextureCache &t)
    : SceneTargets(i, s, r, [&t](VideoCore::ImageId id, u64 uid) { return t.TryGetImage(id, uid); }) {
    reclaim = [&t](u64 bytes) { return t.ReclaimMemory(bytes); };
}
SceneTargets::SceneTargets(const Instance &i, Scheduler &s, Runtime &r, Lookup get)
    : instance{i}, scheduler{s}, runtime{r}, lookup{std::move(get)} {
    runtime.scene_targets = this;
    const SpirV code[] = {{FS_TRI_VERT, sizeof(FS_TRI_VERT)}, {DEPTH_RESAMPLE_FRAG, sizeof(DEPTH_RESAMPLE_FRAG)},
        {DEPTH_STENCIL_RESAMPLE_FRAG, sizeof(DEPTH_STENCIL_RESAMPLE_FRAG)}, {DEPTH_STENCIL_BITS_FRAG, sizeof(DEPTH_STENCIL_BITS_FRAG)}};
    gpu_scene_open(this, code, instance.IsShaderStencilExportSupported());
}
SceneTargets::~SceneTargets() {
    gpu_scene_close(this);
    runtime.scene_targets = nullptr;
}
bool SceneTargets::Eligible(const VideoCore::Image &image) const { return gpu_scene_eligible(this, &image); }
bool SceneTargets::EligibleScene(const VideoCore::Image &image) const {
    return image.info.size.width == 1920 && image.info.size.height == 1080 && Eligible(image);
}
SceneResolution::Size SceneTargets::ProxySize(const VideoCore::Image &image, u32 level) const {
    const u64 size = gpu_scene_proxy_size(this, &image, level);
    return {u32(size), u32(size >> 32)};
}
bool SceneTargets::SetSize(SceneResolution::Size next) { return gpu_scene_set_size(this, next.width, next.height); }
void SceneTargets::ResolveAll() { gpu_scene_resolve_all(this); }
void SceneTargets::NativeAccess(VideoCore::Image &image, vk::AccessFlags2 access) {
    if (copying || !image.scene_proxy) return; // most images never had a proxy
    gpu_scene_native(this, &image, u64(VkAccessFlags2(access)));
}
SceneTargets::Target SceneTargets::Attachment(VideoCore::ImageId id, const VideoCore::ImageViewInfo &info) {
    Target out;
    auto *image = lookup(id, 0);
    if (!gpu_scene_attached(this, image, &info, &out)) gpu_scene_attachment(this, id.index, image, &info, &out);
    return out;
}
SceneTargets::Target SceneTargets::Read(VideoCore::ImageId id, const VideoCore::ImageViewInfo &info, vk::PipelineStageFlags2 stages, vk::AccessFlags2 access) {
    Target out;
    gpu_scene_read(this, id.index, lookup(id, 0), &info, VkPipelineStageFlags2(stages), VkAccessFlags2(access), &out);
    return out;
}
bool SceneTargets::ProxyCurrent(const VideoCore::Image &image, u32 level, u32 levels) const {
    // Before the crossing: most images have none.
    return !copying && image.scene_proxy && gpu_scene_current(this, &image, level, levels);
}
vk::ImageLayout SceneTargets::PrepareSample(const VideoCore::Image &image, u32 level) { return vk::ImageLayout(gpu_scene_prepare(this, &image, level)); }
std::optional<SceneTargets::Target> SceneTargets::SampleProxy(const VideoCore::Image &image, const VideoCore::ImageViewInfo &info) {
    Target out;
    if (copying || !image.scene_proxy) return std::nullopt;
    const u32 ready = gpu_scene_sampled(this, &image, &info, &out);
    if (!ready || ready == 2 && !gpu_scene_sample(this, &image, &info, &out)) return std::nullopt;
    return out;
}

// ---- For Blood
// Members that only the classes themselves may name.
template <auto lookup, auto reclaim, auto tracked> struct OpenScene {
    friend VideoCore::Image *SceneLookup(SceneTargets &s, u32 id, u64 uid) { return (s.*lookup)(id, uid); }
    friend u64 SceneReclaim(SceneTargets &s, u64 bytes) { return s.*reclaim ? (s.*reclaim)(bytes) : 0; }
    friend void SceneTrack(SceneTargets &s, u64 uid) { uid ? void((s.*tracked).insert(uid)) : (s.*tracked).clear(); }
};
VideoCore::Image *SceneLookup(SceneTargets &, u32, u64);
u64 SceneReclaim(SceneTargets &, u64);
void SceneTrack(SceneTargets &, u64);
template struct OpenScene<&SceneTargets::lookup, &SceneTargets::reclaim, &SceneTargets::tracked>;
template <auto ranges, auto frame> struct OpenObject {
    friend u64 RangesSize(ObjectMotion &o) { return (o.*ranges).Size(); }
    friend void RangesTrim(ObjectMotion &o) { (o.*ranges).Trim(o.*frame); }
};
u64 RangesSize(ObjectMotion &);
void RangesTrim(ObjectMotion &);
template struct OpenObject<&ObjectMotion::index_ranges, &ObjectMotion::frame>;

// Where the original waited, for the wait statistics of BB_FRAME_STATS: they print the file, the function and the line.
struct Place { const char *file, *function; unsigned line, column; };
#define OBJECT_FILE "gpu/shadps4/video_core/renderer_vulkan/vk_object_motion.cpp"
#define SCENE_FILE "gpu/shadps4/video_core/renderer_vulkan/vk_scene_resolution.cpp"
static const Place places[] = {
    {OBJECT_FILE, "Vulkan::ObjectMotion::~ObjectMotion()", 191, 15},
    {OBJECT_FILE, "void Vulkan::ObjectMotion::OnFrameStart()", 230, 19},
    {OBJECT_FILE, "void Vulkan::ObjectMotion::RetireCachedImage(CachedImage &)", 304, 19},
    {OBJECT_FILE, "void Vulkan::ObjectMotion::RetireCachedImage(CachedImage &)", 309, 19},
    {OBJECT_FILE, "void Vulkan::ObjectMotion::EnsureImage(u32, u32)", 379, 19},
    {OBJECT_FILE, "void Vulkan::ObjectMotion::EnsureImage(u32, u32)", 403, 23},
    {SCENE_FILE, "Vulkan::SceneTargets::~SceneTargets()", 32, 15},
    {SCENE_FILE, "bool Vulkan::SceneTargets::SetSize(SceneResolution::Size)", 107, 15},
};
static std::source_location At(u32 site) {
    static_assert(sizeof(std::source_location) == sizeof(const Place *));
    return std::bit_cast<std::source_location>(&places[site]);
}
// A command: Blood's function and a copy of what it needs.
template <u64 room> static void RecordCommand(Scheduler &scheduler, void (*f)(VkCommandBuffer, void *), const void *data, u64 bytes) {
    struct Command {
        void (*f)(VkCommandBuffer, void *);
        alignas(16) mutable std::array<u8, room> data;
        void operator()(vk::CommandBuffer cmd) const { f(cmd, data.data()); }
    } command;
    command.f = f;
    std::memcpy(command.data.data(), data, std::min(bytes, room));
    scheduler.Record(command);
}
static void Name(const std::string &name, char *out, u64 room) { std::snprintf(out, room, "%s", name.c_str()); }
} // namespace Vulkan

using namespace Vulkan;
extern "C" {
int host_motion_image_create(VideoCore::UniqueImage *image, const VkImageCreateInfo *info, int must) {
    const auto ci = std::bit_cast<vk::ImageCreateInfo>(*info);
    if (!must) return image->TryCreate(ci);
    image->Create(ci);
    return 1;
}
void host_motion_image_destroy(VideoCore::UniqueImage *image) { image->Destroy(); }
void host_motion_end_rendering(Scheduler *s) { s->EndRendering(); }
void host_motion_finish(Scheduler *s, u32 site) { s->Finish(At(site)); }
void host_motion_wait(Scheduler *s, u64 tick, u32 site) { s->Wait(tick, At(site)); }
int host_motion_is_free(Scheduler *s, u64 tick) { return s->IsFree(tick); }
u64 host_motion_tick(Scheduler *s) { return s->CurrentTick(); }
VkCommandBuffer host_motion_command_buffer(Scheduler *s) { return s->CommandBuffer(); }
void host_motion_record(Scheduler *s, void (*f)(VkCommandBuffer, void *), const void *data, u64 bytes) {
    if (bytes <= 32) return RecordCommand<32>(*s, f, data, bytes);
    if (bytes <= 192) return RecordCommand<192>(*s, f, data, bytes);
    ASSERT(bytes <= 1024);
    RecordCommand<1024>(*s, f, data, bytes);
}
void host_motion_defer(Scheduler *s, void (*f)(u64, u64, u64), u64 a, u64 b, u64 c) { s->DeferOperation([=] { f(a, b, c); }); }
void host_motion_dynamic_state_changed(Scheduler *s) { s->GetDynamicState().Invalidate(); }
void host_motion_transit(Runtime *r, VideoCore::Image *image, u32 layout, u64 stages, u64 access, int level) {
    std::optional<VideoCore::SubresourceRange> range;
    if (level >= 0) range = VideoCore::SubresourceRange{.base = {u32(level), 0}, .extent = {1, 1}};
    r->Transit(image, vk::ImageLayout(layout), vk::PipelineStageFlags2(stages), vk::AccessFlags2(access), range);
}
void host_motion_flush_barriers(Runtime *r) { r->FlushBarriers(); }
void host_motion_mark(Runtime *r, void *room, const VideoCore::Image *image, int to_native) {
    static_assert(sizeof(Runtime::TransferMark) <= 16);
    new (room) Runtime::TransferMark(*r, to_native ? "scene proxy resolve" : "scene proxy fill", *image);
}
void host_motion_unmark(Runtime::TransferMark *mark) { mark->~TransferMark(); }
VideoCore::Image *host_motion_image(VideoCore::TextureCache *t, u32 id) { return &t->GetImage(id); }
VideoCore::Image *host_motion_lookup(SceneTargets *s, u32 id, u64 uid) { return SceneLookup(*s, id, uid); }
u64 host_motion_reclaim(SceneTargets *s, u64 bytes) { return SceneReclaim(*s, bytes); }
void host_motion_track(SceneTargets *s, u64 uid) { SceneTrack(*s, uid); }
u64 host_motion_ranges_size(ObjectMotion *o) { return RangesSize(*o); }
void host_motion_ranges_trim(ObjectMotion *o) { RangesTrim(*o); }
void host_motion_format_name(u32 format, char *out, u64 n) { Name(vk::to_string(vk::Format(format)), out, n); }
void host_motion_result_name(int result, char *out, u64 n) { Name(vk::to_string(vk::Result(result)), out, n); }
}
