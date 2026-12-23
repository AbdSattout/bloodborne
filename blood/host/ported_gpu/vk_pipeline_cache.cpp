// CUT video_core/renderer_vulkan/vk_pipeline_cache.cpp: vk::ShaderModule PipelineCache::CompileModule(
#include "port_gpu.h"
#include "cut/vk_pipeline_cache.cpp"
#include "bb_shader_blood.h"
namespace Vulkan {
// As the original's, with the recompiler that BB_SHADER_BLOOD chooses (bb_shader_blood.h).
vk::ShaderModule PipelineCache::CompileModule(Shader::Info& info, Shader::RuntimeInfo& runtime_info,
                                              const std::span<const u32>& code, size_t perm_idx,
                                              Shader::Backend::Bindings& binding) {
    LOG_INFO(Render_Vulkan, "Compiling {} shader {:#x} {}", info.hw_stage, info.pgm_hash,
             perm_idx != 0 ? "(permutation)" : "");
    DumpShader(code, info.pgm_hash, info.hw_stage, perm_idx, "bin");
    CompileTimer timer;

    auto spv = BbShader::Translate(code, info, runtime_info, profile, binding, perm_idx, [&] {
        const auto ir_program = Shader::TranslateProgram(code, pools, info, runtime_info, profile);
        return Shader::Backend::SPIRV::EmitSPIRV(profile, runtime_info, ir_program, binding);
    });
    DumpShader(spv, info.pgm_hash, info.hw_stage, perm_idx, "spv");

    vk::ShaderModule module;

    auto patch = GetShaderPatch(info.pgm_hash, info.hw_stage, perm_idx, "spv");
    const bool is_patched = patch && EmulatorSettings.IsPatchShaders();
    if (is_patched) {
        LOG_INFO(Loader, "Loaded patch for {} shader {:#x}", info.hw_stage, info.pgm_hash);
        module = CompileSPV(*patch, instance.GetDevice());
    } else {
        module = CompileSPV(spv, instance.GetDevice());
    }

    RegisterShaderBinary(std::move(spv), info.pgm_hash, perm_idx);

    const auto name = GetShaderName(info.hw_stage, info.pgm_hash, perm_idx);
    Vulkan::SetObjectName(instance.GetDevice(), module, name);
    if (EmulatorSettings.IsShaderCollect()) {
        DebugState.CollectShader(name, info.sw_stage, module, spv, code,
                                 patch ? *patch : std::span<const u32>{}, is_patched);
    }
    return module;
}
} // namespace Vulkan
