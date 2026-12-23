// SPDX-License-Identifier: GPL-2.0-or-later
#include "bb_shader_capture.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include "bb_shader_words.h"
#include "bbport_guest_memory.h"
#include "common/hash.h"
#include "core/emulator_settings.h"
#include "shader_recompiler/frontend/fetch_shader.h"

namespace BbShader {

static const std::string& Folder() {
    static const std::string folder = [] {
        const char* value = std::getenv("BB_SHADER_CAPTURE");
        std::string path = value ? value : "";
        if (!path.empty()) {
            std::error_code error;
            std::filesystem::create_directories(path, error);
            std::printf("Shaders: captured to %s\n", path.c_str());
        }
        return path;
    }();
    return folder;
}

static void Save(const std::string& name, const std::vector<u32>& words) {
    const std::string path = Folder() + "/" + name;
    if (std::FILE* file = std::fopen(path.c_str(), "wb")) {
        std::fwrite(words.data(), 4, words.size(), file);
        std::fclose(file);
    }
}

/// Guest memory the recompiler reads through the user data: address (two words), count, words.
static void AddRegion(std::vector<u32>& regions, u64 address, u32 bytes) {
    if (address < 0x10000) {
        return;
    }
    std::vector<u32> data((bytes + 3) / 4);
    if (!BbGuest::Read(data.data(), address, data.size() * 4)) {
        return;
    }
    WordWriter w{regions};
    w(address), w(u32(data.size()));
    regions.insert(regions.end(), data.begin(), data.end());
    ++regions[0];
}

static u64 UserPointer(const Shader::Info& info, u32 reg) {
    u64 pointer;
    std::memcpy(&pointer, &info.UserData()[reg], 8);
    return pointer & 0xFFFFFFFFFFFFULL;
}

static std::vector<u32> RuntimeWords(const Shader::RuntimeInfo& runtime) {
    std::vector<u32> words;
    WordWriter w{words};
    auto copy = runtime;
    std::vector<u32> vs_copy;
    if (runtime.hw_stage == Shader::HwStage::Geometry) {
        vs_copy.assign(runtime.hw.gs.vs_copy.begin(), runtime.hw.gs.vs_copy.end());
    }
    Fields(w, copy, vs_copy);
    return words;
}

Capture::Capture(const Shader::Info& info, const Shader::RuntimeInfo& runtime,
                 const Shader::Profile& profile, std::span<const u32> code,
                 const Shader::Backend::Bindings& binding, size_t perm_idx_)
    : on{!Folder().empty()}, perm_idx{perm_idx_} {
    if (!on) {
        return;
    }
    Sections out;
    std::vector<u32> words;
    WordWriter w{words};
    w(info.hw_stage), w(info.sw_stage), w(info.pgm_hash), w(u32(perm_idx)), w(info.pgm_base);
    // The process-wide settings the recompiler looks at.
    w(u32(EmulatorSettings.IsDirectMemoryAccessEnabled()));
    w(u32(Shader::MotionVectors::storage_buffers));
    w(u32(Shader::MotionVectors::positions_address != 0));
    out.Add("meta", words);
    out.Add("code", code);
    words.clear();
    auto profile_copy = profile;
    Fields(w, profile_copy);
    out.Add("profile", words);
    out.Add("runtime", RuntimeWords(runtime));
    words.clear();
    auto binding_copy = binding;
    Fields(w, binding_copy);
    out.Add("binding", words);
    out.Add("userdata", info.user_data);
    before = std::move(out.words);
}

void Capture::Finish(const Shader::Info& info, const Shader::RuntimeInfo& runtime,
                     const Shader::Backend::Bindings& binding, std::span<const u32> spv) {
    if (!on) {
        return;
    }
    Sections out;
    out.words = std::move(before);
    std::vector<u32> words{0};
    if (info.has_fetch_shader) {
        if (const auto fetch = Shader::Gcn::ParseFetchShader(info)) {
            AddRegion(words, UserPointer(info, info.fetch_shader_sgpr_base), fetch->size);
            for (const auto& attrib : fetch->attributes) {
                AddRegion(words, UserPointer(info, attrib.sgpr_base) + attrib.dword_offset * 4, 16);
            }
        }
    }
    if (info.tess_consts_dword_offset >= 0) {
        const auto reg = static_cast<u32>(info.tess_consts_ptr_base);
        if (reg < Shader::IR::NumScalarRegs) {
            AddRegion(words, UserPointer(info, reg) + info.tess_consts_dword_offset * 4, 16);
        }
        const auto buf = info.ReadUdReg<AmdGpu::Buffer>(reg, u32(info.tess_consts_dword_offset));
        AddRegion(words, buf.base_address, sizeof(Shader::TessellationDataConstantBuffer));
    }
    out.Add("memory", words);
    out.Add("flat", info.flattened_ud_buf);
    words.clear();
    WordWriter w{words};
    auto info_copy = info;
    Fields(w, info_copy);
    out.Add("out.info", words);
    // The walker's machine code: its size in bytes, then the bytes.
    words.assign(1, u32(info.srt_info.walker_func_size));
    words.resize(1 + (info.srt_info.walker_func_size + 3) / 4);
    if (info.srt_info.walker_func_size) {
        std::memcpy(&words[1], reinterpret_cast<const void*>(info.srt_info.walker_func),
                    info.srt_info.walker_func_size);
    }
    out.Add("out.walker", words);
    out.Add("out.runtime", RuntimeWords(runtime));
    words.clear();
    auto binding_copy = binding;
    Fields(w, binding_copy);
    out.Add("out.binding", words);
    out.Add("out.spirv", spv);
    char name[64];
    std::snprintf(name, sizeof(name), "%016llx_%zu.shader",
                  static_cast<unsigned long long>(info.pgm_hash), perm_idx);
    Save(name, out.words);
}

void CaptureAux(u32 kind, const Shader::RuntimeInfo& runtime, std::span<const u32> spv) {
    if (Folder().empty()) {
        return;
    }
    Sections out;
    const u32 kinds[]{kind};
    out.Add("aux", kinds);
    const auto words = RuntimeWords(runtime);
    out.Add("runtime", words);
    out.Add("out.spirv", spv);
    u64 hash = kind;
    for (const u32 word : words) {
        hash = HashCombine(hash, u64(word));
    }
    char name[64];
    std::snprintf(name, sizeof(name), "aux%u_%016llx.shader", kind,
                  static_cast<unsigned long long>(hash));
    Save(name, out.words);
}

} // namespace BbShader
