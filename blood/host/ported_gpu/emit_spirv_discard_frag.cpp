// CUT shader_recompiler/backend/spirv/emit_spirv_discard_frag.cpp: std::vector<u32> EmitDiscardFragmentShader(
#include "port_gpu.h"
#include "cut/emit_spirv_discard_frag.cpp"
#include "bb_shader_blood.h"
namespace Shader::Backend::SPIRV {
std::vector<u32> EmitDiscardFragmentShader(std::array<Shader::OutputMap, 3> outputs) {
    alignas(RuntimeInfo) char storage[sizeof(RuntimeInfo)]; // no default constructor
    auto& runtime = *reinterpret_cast<RuntimeInfo*>(storage);
    runtime.Initialize(HwStage::Vertex, SwStage::Vertex);
    runtime.hw.vs.outputs = outputs;
    return BbShader::Auxiliary(3, runtime, [&] {
        DiscardShaderEmitter ctx{outputs};
        ctx.EmitDiscardShader();
        return ctx.Assemble();
    });
}
} // namespace Shader::Backend::SPIRV
