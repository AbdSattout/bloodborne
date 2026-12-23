// SPDX-License-Identifier: GPL-2.0-or-later
// bbport: BB_SHADER_CAPTURE=<folder> writes every shader the pipeline cache translates, with all the
// recompiler read and what it made, to one file each: the golden data the recompiler in Blood is
// tested with (blood/SHADER.md). Off by default. The files come from the game: never share them.
#pragma once

#include <optional>
#include <span>
#include <vector>
#include "common/types.h"
#include "shader_recompiler/backend/bindings.h"
#include "shader_recompiler/info.h"
#include "shader_recompiler/profile.h"
#include "shader_recompiler/runtime_info.h"

namespace BbShader {

/// What was read before the translation changed it.
class Capture {
public:
    Capture(const Shader::Info& info, const Shader::RuntimeInfo& runtime,
            const Shader::Profile& profile, std::span<const u32> code,
            const Shader::Backend::Bindings& binding, size_t perm_idx);
    void Finish(const Shader::Info& info, const Shader::RuntimeInfo& runtime,
                const Shader::Backend::Bindings& binding, std::span<const u32> spv);

private:
    bool on{};
    size_t perm_idx{};
    std::vector<u32> before;
    u32 sections{};
};

/// One of the small shaders the pipelines add: `kind` 0..2 is AuxShaderType, 3 the discard shader.
void CaptureAux(u32 kind, const Shader::RuntimeInfo& runtime, std::span<const u32> spv);

} // namespace BbShader
