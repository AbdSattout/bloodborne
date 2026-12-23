// amdgpu/pixel_format.cpp and renderer_vulkan/liverpool_to_vk.cpp are gpu/formats.blood now, common/number_utils.cpp
// too, which only the second one called.
#include <bit>
#include "port_gpu.h"
#include "video_core/renderer_vulkan/liverpool_to_vk.h"

BLOOD(u32, gpu_formats_map, (u32 what, u32 value))
BLOOD(const char *, gpu_formats_name, (u32 number, u32 format))

namespace AmdGpu {
std::string_view NameOf(DataFormat format) { return gpu_formats_name(0, u32(format)); }
std::string_view NameOf(NumberFormat format) { return gpu_formats_name(1, u32(format)); }
u32 NumComponents(DataFormat format) { return gpu_formats_map(18, u32(format)); }
u32 NumBitsPerBlock(DataFormat format) { return gpu_formats_map(19, u32(format)); }
u32 NumBitsPerElement(DataFormat format) { return gpu_formats_map(20, u32(format)); }
} // namespace AmdGpu

namespace Vulkan::LiverpoolToVK {
#define ONE(number, result, name, type) result name(type a) { return result(gpu_formats_map(number, u32(a))); }
ONE(0, vk::StencilOp, StencilOp, AmdGpu::StencilFunc)
ONE(1, vk::CompareOp, CompareOp, AmdGpu::CompareFunc)
ONE(2, bool, IsPrimitiveCulled, AmdGpu::PrimitiveType)
ONE(3, vk::PrimitiveTopology, PrimitiveType, AmdGpu::PrimitiveType)
ONE(4, vk::PolygonMode, PolygonMode, AmdGpu::PolygonMode)
ONE(5, vk::CullModeFlags, CullMode, AmdGpu::CullMode)
ONE(6, vk::FrontFace, FrontFace, AmdGpu::FrontFace)
ONE(7, vk::BlendFactor, BlendFactor, AmdGpu::BlendControl::BlendFactor)
ONE(8, bool, IsDualSourceBlendFactor, AmdGpu::BlendControl::BlendFactor)
ONE(9, vk::BlendOp, BlendOp, AmdGpu::BlendControl::BlendFunc)
ONE(10, vk::LogicOp, LogicOp, AmdGpu::ColorControl::LogicOp)
ONE(11, vk::SamplerAddressMode, ClampMode, AmdGpu::ClampMode)
ONE(12, vk::CompareOp, DepthCompare, AmdGpu::DepthCompare)
ONE(13, vk::Filter, Filter, AmdGpu::Filter)
ONE(14, vk::SamplerReductionMode, FilterMode, AmdGpu::FilterMode)
ONE(15, vk::SamplerMipmapMode, MipFilter, AmdGpu::MipFilter)
ONE(16, vk::BorderColor, BorderColor, AmdGpu::BorderColor)
ONE(17, vk::ComponentSwizzle, ComponentSwizzle, AmdGpu::CompSwizzle)
vk::ComponentMapping ComponentMapping(AmdGpu::CompMapping m) {
    return {ComponentSwizzle(m.r), ComponentSwizzle(m.g), ComponentSwizzle(m.b), ComponentSwizzle(m.a)};
}

BLOOD(u32, gpu_formats_surface, (u32 data, u32 number))
BLOOD(u32, gpu_formats_try_surface, (u32 data, u32 number))
BLOOD(u32, gpu_formats_vertex, (const AmdGpu::Buffer *buffer))
BLOOD(u32, gpu_formats_stride, (const AmdGpu::Buffer *buffer))
BLOOD(u32, gpu_formats_depth, (u32 z, u32 stencil))
BLOOD(u32, gpu_formats_samples, (u32 samples, u32 supported))
BLOOD(void, gpu_formats_clear, (const AmdGpu::ColorBuffer *buffer, VkClearValue *out))
BLOOD(const void *, gpu_formats_list, (u32 depth))

vk::Format SurfaceFormat(AmdGpu::DataFormat data, AmdGpu::NumberFormat number) { return vk::Format(gpu_formats_surface(u32(data), u32(number))); }
vk::Format TrySurfaceFormat(AmdGpu::DataFormat data, AmdGpu::NumberFormat number) { return vk::Format(gpu_formats_try_surface(u32(data), u32(number))); }
vk::Format VertexInputFormat(const AmdGpu::Buffer &buffer) { return vk::Format(gpu_formats_vertex(&buffer)); }
u32 VertexInputStride(const AmdGpu::Buffer &buffer) { return gpu_formats_stride(&buffer); }
vk::Format DepthFormat(AmdGpu::DepthBuffer::ZFormat z, AmdGpu::DepthBuffer::StencilFormat stencil) { return vk::Format(gpu_formats_depth(u32(z), u32(stencil))); }
vk::SampleCountFlagBits NumSamples(u32 samples, vk::SampleCountFlags supported) {
    return vk::SampleCountFlagBits(gpu_formats_samples(samples, u32(supported)));
}
static_assert(offsetof(AmdGpu::ColorBuffer, info) == 16 && offsetof(AmdGpu::ColorBuffer, clear_word0) == 44 && sizeof(vk::ClearValue) == 16);
vk::ClearValue ColorBufferClearValue(const AmdGpu::ColorBuffer &buffer) {
    VkClearValue out;
    gpu_formats_clear(&buffer, &out);
    return std::bit_cast<vk::ClearValue>(out);
}
static_assert(sizeof(SurfaceFormatInfo) == 24 && offsetof(SurfaceFormatInfo, flags) == 16 && sizeof(DepthFormatInfo) == 24);
std::span<const SurfaceFormatInfo> SurfaceFormats() { return {static_cast<const SurfaceFormatInfo *>(gpu_formats_list(0)), 80}; }
std::span<const DepthFormatInfo> DepthFormats() { return {static_cast<const DepthFormatInfo *>(gpu_formats_list(1)), 6}; }
} // namespace Vulkan::LiverpoolToVK
