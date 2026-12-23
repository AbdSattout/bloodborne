// SPDX-License-Identifier: GPL-2.0-or-later
// The shader recompiler in Blood in place of the C++ one, for the pipeline cache (blood/SHADER.md).
//   BB_SHADER_BLOOD=0  the C++ only
//                   1  Blood, and the C++ for what Blood has not (the default)
//                   2  both: the C++'s result is used, and a difference is logged with the shader's hash
//   BB_SHADER_CAPTURE=<folder> writes every shader the pipeline cache translates, with all the recompiler read and
//   what the C++ made of it, to one file each: the golden data (1 becomes 2). They come from the game: never share them.
#pragma once
#include <functional>
#include <span>
#include <vector>
#include "common/types.h"
#include "shader_recompiler/backend/bindings.h"
#include "shader_recompiler/info.h"
#include "shader_recompiler/profile.h"
#include "shader_recompiler/runtime_info.h"

namespace BbShader {
using Words = std::vector<u32>;
/// From the game's code to SPIR-V. What a translation changes besides is changed in `info`, `runtime` and `binding`,
/// whoever does it. `original` is the C++ recompiler on the same objects.
Words Translate(std::span<const u32> code, Shader::Info& info, Shader::RuntimeInfo& runtime,
                const Shader::Profile& profile, Shader::Backend::Bindings& binding, size_t perm_idx,
                const std::function<Words()>& original);
/// One of the small shaders the pipelines add: `kind` 0..2 is AuxShaderType, 3 the discard shader. `runtime` has the
/// output or input map it is made from.
Words Auxiliary(u32 kind, const Shader::RuntimeInfo& runtime, const std::function<Words()>& original);
} // namespace BbShader
