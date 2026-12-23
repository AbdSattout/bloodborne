// SPDX-License-Identifier: GPL-2.0-or-later
// Hands shaders to the recompiler in Blood (shader/entry.blood) as sections of words, and takes its results.
#include "port_gpu.h"
#include "bb_shader_blood.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <set>
#include <string>
#include "bb_shader_words.h"
#include "bbport_guest_memory.h"
#include "common/assert.h"
#include "common/hash.h"
#include "core/emulator_settings.h"
#include "shader_recompiler/frontend/fetch_shader.h"

BLOOD(u64, bb_shader_open, (u64 read_guest))
/// Translates what the sections in `words` say and returns how many words of sections the answer has.
BLOOD(u64, bb_shader_translate, (u64 unit, const u32 *words, u64 count))
BLOOD(void, bb_shader_answer, (u64 unit, u32 *out, u64 count))

namespace BbShader {
namespace {

const std::string& Folder() {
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

enum class Mode { Original, Blood, Both };
Mode GetMode() {
    static const Mode mode = [] {
        const char* value = std::getenv("BB_SHADER_BLOOD");
        const char which = value && *value ? *value : '0';
        if (which == '0') {
            return Mode::Original;
        }
        return which == '2' || !Folder().empty() ? Mode::Both : Mode::Blood;
    }();
    return mode;
}

/// Tables a descriptor comes from can be gone or null: they read as zeros.
u32 ReadGuest(u32* out, u64 address, u64 bytes) {
    if (address < 0x10000) {
        std::memset(out, 0, bytes);
        return 0;
    }
    return BbGuest::Read(out, address, bytes);
}

Words RuntimeWords(const Shader::RuntimeInfo& runtime) {
    Words words;
    WordWriter w{words};
    auto copy = runtime;
    Words vs_copy;
    if (runtime.hw_stage == Shader::HwStage::Geometry) {
        vs_copy.assign(runtime.hw.gs.vs_copy.begin(), runtime.hw.gs.vs_copy.end());
    }
    Fields(w, copy, vs_copy);
    return words;
}
template <typename T>
Words FieldWords(const T& value) {
    Words words;
    WordWriter w{words};
    auto copy = value;
    Fields(w, copy);
    return words;
}
/// The walker's machine code: its size in bytes, then the bytes.
Words WalkerWords(const Shader::PersistentSrtInfo& srt) {
    Words words(1 + (srt.walker_func_size + 3) / 4);
    words[0] = u32(srt.walker_func_size);
    if (srt.walker_func_size) {
        std::memcpy(&words[1], reinterpret_cast<const void*>(srt.walker_func), srt.walker_func_size);
    }
    return words;
}

/// What both sides start from.
Sections Inputs(std::span<const u32> code, const Shader::Info& info, const Shader::RuntimeInfo& runtime,
                const Shader::Profile& profile, const Shader::Backend::Bindings& binding, size_t perm_idx) {
    Sections out;
    Words words;
    WordWriter w{words};
    w(info.hw_stage), w(info.sw_stage), w(info.pgm_hash), w(u32(perm_idx)), w(info.pgm_base);
    // The process-wide settings the recompiler looks at.
    w(u32(EmulatorSettings.IsDirectMemoryAccessEnabled()));
    w(u32(Shader::MotionVectors::storage_buffers));
    w(u32(Shader::MotionVectors::positions_address != 0));
    out.Add("meta", words);
    out.Add("code", code);
    out.Add("profile", FieldWords(profile));
    out.Add("runtime", RuntimeWords(runtime));
    out.Add("binding", FieldWords(binding));
    out.Add("userdata", info.user_data);
    return out;
}

/// Blood's answer.
struct Answer {
    Words words;
    std::span<const u32> Get(const char* name) const {
        char key[16]{};
        std::strncpy(key, name, 16);
        size_t at = 3;
        for (u32 i = 0; i < words[2]; ++i) {
            const std::span data{&words[at] + 5, words[at + 4]};
            if (!std::memcmp(&words[at], key, 16)) {
                return data;
            }
            at += 5 + data.size();
        }
        return {};
    }
    WordReader Reader(const char* name) const {
        const auto data = Get(name);
        return {data.data(), data.data() + data.size()};
    }
    /// The piece Blood has not; empty when the shader is done.
    std::string Missing() const {
        const auto text = Get("missing");
        return {reinterpret_cast<const char*>(text.data()), text.size() * 4};
    }
};

// Pipelines are made on the GPU's thread, and a few small shaders on the loading one.
std::mutex mutex;

Answer Ask(const Sections& inputs) {
    static u64 unit = bb_shader_open(reinterpret_cast<u64>(&ReadGuest));
    std::scoped_lock lock{mutex};
    Answer answer;
    answer.words.resize(bb_shader_translate(unit, inputs.words.data(), inputs.words.size()));
    bb_shader_answer(unit, answer.words.data(), answer.words.size());
    return answer;
}

using Clock = std::chrono::steady_clock;
double Since(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

/// What the translations took, said after the first and then every few seconds with new ones.
struct Tally {
    u32 blood{}, original{}, different{};
    double blood_ms{}, original_ms{}, blood_worst{}, original_worst{};
    Clock::time_point said{};
    void AddBlood(double ms) {
        ++blood, blood_ms += ms, blood_worst = std::max(blood_worst, ms);
    }
    void AddOriginal(double ms) {
        ++original, original_ms += ms, original_worst = std::max(original_worst, ms);
    }
    void Say() {
        if (Clock::now() - said < std::chrono::seconds{3}) {
            return;
        }
        said = Clock::now();
        std::printf("Shaders: %u by Blood in %.1f ms (worst %.1f), %u by C++ in %.1f ms (worst %.1f)", blood, blood_ms,
                    blood_worst, original, original_ms, original_worst);
        if (GetMode() == Mode::Both) {
            std::printf(", %u different", different);
        }
        std::printf("\n");
    }
};
Tally tally;

/// One line for each piece that is missing.
void SayMissing(const std::string& name, const std::string& what) {
    static std::set<std::string> said;
    std::scoped_lock lock{mutex};
    if (said.insert(what).second) {
        std::printf("Shaders: %s goes to the C++, Blood has not: %s\n", name.c_str(), what.c_str());
    }
}

void Save(const std::string& name, const Words& words) {
    if (std::FILE* file = std::fopen((Folder() + "/" + name + ".shader").c_str(), "wb")) {
        std::fwrite(words.data(), 4, words.size(), file);
        std::fclose(file);
    }
}

/// Guest memory the recompiler reads through the user data: address (two words), count, words.
void AddRegion(Words& regions, u64 address, u32 bytes) {
    if (address < 0x10000) {
        return;
    }
    Words data((bytes + 3) / 4);
    if (!BbGuest::Read(data.data(), address, data.size() * 4)) {
        return;
    }
    WordWriter w{regions};
    w(address), w(u32(data.size()));
    regions.insert(regions.end(), data.begin(), data.end());
    ++regions[0];
}
u64 UserPointer(const Shader::Info& info, u32 reg) {
    u64 pointer;
    std::memcpy(&pointer, &info.UserData()[reg], 8);
    return pointer & 0xFFFFFFFFFFFFULL;
}
/// The places in the guest's memory a test needs.
Words MemoryWords(const Shader::Info& info) {
    Words words{0};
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
    return words;
}

/// The C++'s results beside Blood's.
void Compare(const std::string& name, const Answer& answer, const char* section, std::span<const u32> wanted,
             std::string& differs) {
    const auto made = answer.Get(section);
    if (std::ranges::equal(made, wanted)) {
        return;
    }
    const auto at = std::ranges::mismatch(made, wanted).in1 - made.begin();
    differs += " " + std::string(section) + " (word " + std::to_string(at) + ", " + std::to_string(made.size()) +
               " words, not " + std::to_string(wanted.size()) + ")";
}
void SayDifferent(const std::string& name, const std::string& differs) {
    if (!differs.empty()) {
        ++tally.different;
        std::printf("Shaders: %s differs in Blood:%s\n", name.c_str(), differs.c_str());
    }
}

/// Puts Blood's results where the C++ would have left its own.
Words Take(const Answer& answer, Shader::Info& info, Shader::RuntimeInfo& runtime,
           Shader::Backend::Bindings& binding) {
    auto words = answer.Reader("out.info");
    Fields(words, info);
    bool whole = !words.failed && words.at == words.end;
    words = answer.Reader("out.runtime");
    Words vs_copy; // the runtime keeps the one it has
    Fields(words, runtime, vs_copy);
    whole = whole && !words.failed && words.at == words.end;
    words = answer.Reader("out.binding");
    Fields(words, binding);
    whole = whole && !words.failed && words.at == words.end;
    ASSERT_MSG(whole, "The recompiler in Blood answered with other records than bb_shader_words.h has");
    const auto walker = answer.Get("out.walker");
    info.srt_info.walker_func_size = walker[0];
    info.srt_info.walker_func =
        walker[0] ? Shader::RegisterWalkerCode(reinterpret_cast<const u8*>(&walker[1]), walker[0]) : nullptr;
    info.RefreshFlatBuf();
    const auto spirv = answer.Get("out.spirv");
    return {spirv.begin(), spirv.end()};
}

} // namespace

Words Translate(std::span<const u32> code, Shader::Info& info, Shader::RuntimeInfo& runtime,
                const Shader::Profile& profile, Shader::Backend::Bindings& binding, size_t perm_idx,
                const std::function<Words()>& original) {
    const auto mode = GetMode();
    const auto run_original = [&] {
        const auto start = Clock::now();
        auto spirv = original();
        tally.AddOriginal(Since(start));
        return spirv;
    };
    if (mode == Mode::Original && Folder().empty()) {
        auto spirv = run_original();
        tally.Say();
        return spirv;
    }
    char name[64];
    std::snprintf(name, sizeof(name), "%016llx_%zu", static_cast<unsigned long long>(info.pgm_hash), perm_idx);
    auto start = Clock::now();
    auto inputs = Inputs(code, info, runtime, profile, binding, perm_idx);
    Answer answer;
    std::string missing;
    if (mode != Mode::Original) {
        answer = Ask(inputs);
        missing = answer.Missing();
        if (!missing.empty()) {
            SayMissing(name, missing);
        } else if (mode == Mode::Blood) {
            auto spirv = Take(answer, info, runtime, binding);
            tally.AddBlood(Since(start));
            tally.Say();
            return spirv;
        } else {
            tally.AddBlood(Since(start));
        }
    }
    auto spirv = run_original();
    if (mode == Mode::Both && missing.empty()) {
        std::string differs;
        Compare(name, answer, "out.info", FieldWords(info), differs);
        Compare(name, answer, "out.walker", WalkerWords(info.srt_info), differs);
        Compare(name, answer, "out.runtime", RuntimeWords(runtime), differs);
        Compare(name, answer, "out.binding", FieldWords(binding), differs);
        Compare(name, answer, "out.spirv", spirv, differs);
        SayDifferent(name, differs);
    }
    if (!Folder().empty()) {
        inputs.Add("memory", MemoryWords(info));
        inputs.Add("flat", info.flattened_ud_buf);
        inputs.Add("out.info", FieldWords(info));
        inputs.Add("out.walker", WalkerWords(info.srt_info));
        inputs.Add("out.runtime", RuntimeWords(runtime));
        inputs.Add("out.binding", FieldWords(binding));
        inputs.Add("out.spirv", spirv);
        Save(name, inputs.words);
    }
    tally.Say();
    return spirv;
}

Words Auxiliary(u32 kind, const Shader::RuntimeInfo& runtime, const std::function<Words()>& original) {
    const auto mode = GetMode();
    if (mode == Mode::Original && Folder().empty()) {
        return original();
    }
    Sections inputs;
    const u32 kinds[]{kind};
    const auto words = RuntimeWords(runtime);
    inputs.Add("aux", kinds);
    inputs.Add("runtime", words);
    u64 hash = kind;
    for (const u32 word : words) {
        hash = HashCombine(hash, u64(word));
    }
    char name[64];
    std::snprintf(name, sizeof(name), "aux%u_%016llx", kind, static_cast<unsigned long long>(hash));
    Answer answer;
    std::string missing;
    if (mode != Mode::Original) {
        answer = Ask(inputs);
        missing = answer.Missing();
        if (!missing.empty()) {
            SayMissing(name, missing);
        } else if (mode == Mode::Blood) {
            const auto spirv = answer.Get("out.spirv");
            return {spirv.begin(), spirv.end()};
        }
    }
    auto spirv = original();
    if (mode == Mode::Both && missing.empty()) {
        std::string differs;
        Compare(name, answer, "out.spirv", spirv, differs);
        SayDifferent(name, differs);
    }
    if (!Folder().empty()) {
        inputs.Add("out.spirv", spirv);
        Save(name, inputs.words);
    }
    return spirv;
}

} // namespace BbShader
