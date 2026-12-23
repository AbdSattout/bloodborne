// CUT shader_recompiler/backend/spirv/emit_spirv_quad_rect.cpp: std::vector<u32> EmitAuxilaryTessShader(
#include "port_gpu.h"
#include "cut/emit_spirv_quad_rect.cpp"
#include "bb_shader_blood.h"
namespace Shader::Backend::SPIRV {
std::vector<u32> EmitAuxilaryTessShader(AuxShaderType type, const HwFragmentRuntimeInfo& fs_info) {
    alignas(RuntimeInfo) char storage[sizeof(RuntimeInfo)]; // no default constructor
    auto& runtime = *reinterpret_cast<RuntimeInfo*>(storage);
    runtime.Initialize(HwStage::Fragment, SwStage::Fragment);
    runtime.hw.fs = fs_info;
    return BbShader::Auxiliary(u32(type), runtime, [&] {
        QuadRectListEmitter ctx{fs_info};
        switch (type) {
        case AuxShaderType::RectListTCS:
            ctx.EmitRectListTCS();
            break;
        case AuxShaderType::QuadListTCS:
            ctx.EmitQuadListTCS();
            break;
        case AuxShaderType::PassthroughTES:
            ctx.EmitPassthroughTES();
            break;
        }
        return ctx.Assemble();
    });
}
} // namespace Shader::Backend::SPIRV
