// SPDX-License-Identifier: GPL-2.0-or-later
// The C++ recompiler on golden shaders (BB_SHADER_CAPTURE), without the game: checks that
// it makes the recorded SPIR-V again and writes what every stage of the translation left behind, so
// that each stage in Blood can be tested alone. The formats are described in blood/SHADER.md.
//   bb-shader-ref FOLDER [--stages FOLDER] [--only TEXT] [--dump]
// --stages writes <name>.stages for each <name>.shader; --dump prints the program after every stage.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>
#include <unordered_map>
#include <windows.h>
#include "bb_shader_words.h"
#include "core/emulator_settings.h"
#include "shader_recompiler/backend/spirv/emit_spirv.h"
#include "shader_recompiler/frontend/control_flow_graph.h"
#include "shader_recompiler/frontend/translate/translate.h"
#include "shader_recompiler/ir/program.h"
#include "shader_recompiler/motion_varyings.h"
#include "shader_recompiler/recompiler.h"
#include "stages.h"

using namespace Shader;
using namespace BbShader;
using Words = std::vector<u32>;
static constexpr u32 None = ~0U;

/// The flattened user data the game had (flatten_extended_userdata_pass.cpp is compiled to call this
/// instead of running the walker, whose tables are not recorded).
static Words recorded_flat;
void BbReplayFlat(Info& info) {
    info.flattened_ud_buf = recorded_flat;
}

namespace {

struct Out {
    Sections file;
    std::map<std::string, std::pair<Words, u32>> last; // the previous image of each kind, its section
    Words index;                                       // stage, then the section of ir, info, runtime

    u32 Put(const std::string& kind, u32 stage, const Words& words) {
        auto& [old, section] = last[kind];
        if (old.empty() || old != words) {
            section = file.words[2];
            old = words;
            file.Add((kind + "." + std::to_string(stage)).c_str(), words);
        }
        return section;
    }
};
Out* out;
bool dump;

struct Numbers {
    std::unordered_map<const IR::Inst*, u32> insts;
    std::unordered_map<const IR::Block*, u32> blocks;
    u32 Of(const IR::Inst* inst) const {
        const auto it = insts.find(inst);
        return it == insts.end() ? None : it->second;
    }
    u32 Of(const IR::Block* block) const {
        const auto it = blocks.find(block);
        return it == blocks.end() ? None : it->second;
    }
};

/// A value: type bits, then its payload low and high.
void Put(Words& w, const Numbers& n, const IR::Value& value) {
    using IR::Type;
    u64 bits{};
    switch (value.Type()) {
    case Type::Void:
        break;
    case Type::Opaque:
        break;
    default:
        std::memcpy(&bits, reinterpret_cast<const char*>(&value) + 8, 8);
    }
    const auto* inst = value.TryInst();
    // Type() of an instruction's value is what the instruction returns.
    const Type type = inst || value.IsEmpty() ? (inst ? Type::Opaque : Type::Void) : value.Type();
    switch (type) {
    case Type::Void:
        bits = 0;
        break;
    case Type::Opaque:
        bits = n.Of(inst);
        break;
    case Type::U1:
        bits = value.U1();
        break;
    case Type::U8:
        bits = value.U8();
        break;
    case Type::U16:
        bits = value.U16();
        break;
    case Type::VirtualReg: // index, then type
    case Type::U64:
    case Type::F64:
        break;
    case Type::StringLiteral:
        bits = 0;
        break;
    default:
        bits = u32(bits);
    }
    w.insert(w.end(), {u32(type), u32(bits), u32(bits >> 32)});
}

Words Image(const IR::Program& program, Gcn::CFG& cfg) {
    Numbers n;
    u32 count{};
    for (const auto* block : program.blocks) {
        n.blocks.emplace(block, u32(n.blocks.size()));
        for (const auto& inst : *block) {
            n.insts.emplace(&inst, count++);
        }
    }
    std::unordered_map<const Gcn::Block*, u32> cfg_blocks;
    for (const auto& block : cfg) {
        cfg_blocks.emplace(&block, u32(cfg_blocks.size()));
    }
    Words w{count, u32(program.blocks.size()), u32(program.post_order_blocks.size()),
            u32(program.syntax_list.size()), program.next_reg_index};
    for (const auto* block : program.blocks) {
        const auto cfg_block = cfg_blocks.find(block->cfg_block);
        w.insert(w.end(), {cfg_block == cfg_blocks.end() ? None : cfg_block->second,
                           u32(block->size()), u32(block->ImmPredecessors().size()),
                           u32(block->ImmSuccessors().size())});
        Put(w, n, block->branch_cond);
        for (const auto* other : block->ImmPredecessors()) {
            w.push_back(n.Of(other));
        }
        for (const auto* other : block->ImmSuccessors()) {
            w.push_back(n.Of(other));
        }
    }
    for (const auto* block : program.post_order_blocks) {
        w.push_back(n.Of(block));
    }
    for (const auto& [data, type] : program.syntax_list) {
        using T = IR::AbstractSyntaxNode::Type;
        IR::Value cond;
        const IR::Block* blocks[3]{};
        switch (type) {
        case T::Block:
            blocks[0] = data.block;
            break;
        case T::If:
            cond = data.if_node.cond, blocks[0] = data.if_node.body, blocks[1] = data.if_node.merge;
            break;
        case T::EndIf:
            blocks[0] = data.end_if.merge;
            break;
        case T::Loop:
            blocks[0] = data.loop.body, blocks[1] = data.loop.continue_block,
            blocks[2] = data.loop.merge;
            break;
        case T::Repeat:
            cond = data.repeat.cond, blocks[0] = data.repeat.loop_header,
            blocks[1] = data.repeat.merge;
            break;
        case T::Break:
            cond = data.break_node.cond, blocks[0] = data.break_node.merge,
            blocks[1] = data.break_node.skip;
            break;
        default:
            break;
        }
        w.push_back(u32(type));
        Put(w, n, cond);
        for (const auto* block : blocks) {
            w.push_back(n.Of(block));
        }
    }
    for (const auto* block : program.blocks) {
        for (const auto& inst : *block) {
            const auto flags = inst.Flags<u64>();
            const auto tag = inst.GetRegTag();
            const bool phi = IR::IsPhi(inst);
            w.insert(w.end(), {u32(inst.GetOpcode()), u32(flags), u32(flags >> 32), u32(tag.type),
                               tag.index, tag.type == IR::RegType::VirtualReg ? u32(tag.reg.type) : 0,
                               inst.scc_index, u32(inst.NumArgs()),
                               u32(inst.UseCount())});
            for (size_t i = 0; i < inst.NumArgs(); ++i) {
                if (phi) {
                    w.push_back(n.Of(inst.PhiBlock(i)));
                }
                Put(w, n, inst.Arg(i));
            }
            for (const auto& use : inst.Uses()) {
                w.push_back(n.Of(use.user));
                w.push_back(use.operand);
            }
        }
    }
    return w;
}

Words Decoded(const IR::Program& program) {
    Words w{u32(program.ins_list.size())};
    WordWriter put{w};
    const auto operand = [&](const Gcn::InstOperand& o) {
        put(o.field), put(o.type), put(o.code);
        const auto &in = o.input_modifier;
        put(u32(in.neg | in.neg_hi << 1 | in.abs << 2 | in.sext << 3 |
                o.output_modifier.clamp << 4 | o.op_sel.op_sel << 5 | o.op_sel.op_sel_hi << 6 |
                o.dpp.has_value() << 7));
        put(o.output_modifier.multiplier), put(o.sdwa_dst), put(o.sdwa_sel);
        const auto dpp = o.dpp.value_or(Gcn::DppOperation{});
        put(dpp.op), put(dpp.value), put(u32(dpp.bc | dpp.row_mask << 8 | dpp.bank_mask << 16));
    };
    for (const auto& inst : program.ins_list) {
        u64 control{};
        std::memcpy(&control, &inst.control, sizeof(inst.control));
        put(inst.opcode), put(inst.encoding), put(inst.inst_class), put(inst.category);
        put(control), put(inst.length), put(inst.src_count), put(inst.dst_count);
        for (const auto& o : inst.src) {
            operand(o);
        }
        for (const auto& o : inst.dst) {
            operand(o);
        }
    }
    return w;
}

Words Graph(Gcn::CFG& cfg) {
    std::map<const Gcn::Block*, u32> numbers{{nullptr, None}};
    for (const auto& block : cfg) {
        numbers.emplace(&block, u32(numbers.size() - 1));
    }
    Words w{u32(numbers.size() - 1)};
    for (const auto& b : cfg) {
        w.insert(w.end(), {b.begin, b.end, b.begin_index, b.end_index, b.num_predecessors,
                           u32(b.cond), u32(b.end_class), numbers.at(b.branch_true),
                           numbers.at(b.branch_false), u32(b.is_dummy)});
    }
    return w;
}

Words Resources(const IR::Program& program, const Optimization::ResourceDiscoveryList& list) {
    Numbers n;
    for (const auto* block : program.blocks) {
        for (const auto& inst : *block) {
            n.insts.emplace(&inst, u32(n.insts.size()));
        }
    }
    Words w{u32(list.size())};
    for (const auto& resource : list) {
        w.push_back(n.Of(resource.user));
        for (const auto& sharp : resource.sharps) {
            w.insert(w.end(), {sharp.num_dwords, u32(sharp.post_op)});
            for (const auto& value : sharp.dwords) {
                Put(w, n, value);
            }
            // The other half of the union is not initialised.
            if (sharp.post_op == SharpFetchPostOp::BitwiseOrDw1WithImm) {
                w.insert(w.end(), {u32(IR::Type::U32), sharp.post_op_data.dw1_mask, 0});
            } else if (sharp.post_op == SharpFetchPostOp::DisableAnisoIfSingleLod) {
                Put(w, n, sharp.post_op_data.lod_prod);
            } else {
                w.insert(w.end(), {0, 0, 0});
            }
        }
    }
    return w;
}

Words RuntimeWords(const RuntimeInfo& runtime) {
    Words words, vs_copy;
    WordWriter w{words};
    auto copy = runtime;
    if (runtime.hw_stage == HwStage::Geometry) {
        vs_copy.assign(runtime.hw.gs.vs_copy.begin(), runtime.hw.gs.vs_copy.end());
    }
    Fields(w, copy, vs_copy);
    return words;
}
Words InfoWords(const Info& info) {
    Words words;
    WordWriter w{words};
    auto copy = info;
    Fields(w, copy);
    return words;
}

const Profile* current_profile;
/// How many IR instructions the prologue and each GCN instruction became. With it a test puts the
/// C++'s translation in place of an instruction Blood does not have yet, and still compares the rest.
Words Lengths(const StageView& view) {
    static Pools pools;
    pools.ReleaseContents();
    Info info = view.program.info;
    Gcn::Translator translator{info, view.runtime_info, *current_profile};
    const auto fresh = [&] { return pools.block_pool.Create(pools.inst_pool); };
    const auto count = [](const IR::Block* block) {
        return u32(std::distance(block->begin(), block->end()));
    };
    Words w(1 + view.program.ins_list.size());
    for (const auto& block : view.cfg) {
        u32 pc = block.begin;
        for (u32 i = block.begin_index; i <= block.end_index; ++i) {
            const std::span one{&view.program.ins_list[i], 1};
            auto* made = fresh();
            translator.Translate(made, pc, IR::Condition::True, one);
            pc += one[0].length;
            w[1 + i] = count(made);
        }
    }
    auto* prologue = fresh();
    translator.EmitPrologue(prologue);
    w[0] = count(prologue);
    return w;
}

void OnStage(const StageView& view) {
    const u32 stage = u32(view.stage);
    if (view.stage == Stage::Translate) {
        out->file.Add("decode", Decoded(view.program));
        out->file.Add("cfg", Graph(view.cfg));
        out->file.Add("lengths", Lengths(view));
    }
    if (view.stage == Stage::Discover) {
        out->file.Add("resources", Resources(view.program, *view.resources));
    }
    if (view.stage == Stage::Flatten) { // its instructions are numbered anew
        out->file.Add("resources.9", Resources(view.program, *view.resources));
    }
    const u32 ir = out->Put("ir", stage, Image(view.program, view.cfg));
    const u32 info = out->Put("info", stage, InfoWords(view.program.info));
    const u32 runtime = out->Put("runtime", stage, RuntimeWords(view.runtime_info));
    out->index.insert(out->index.end(), {stage, ir, info, runtime});
    if (dump) {
        std::map<const IR::Block*, size_t> blocks;
        std::map<const IR::Inst*, size_t> insts;
        size_t next{};
        for (const auto* block : view.program.blocks) {
            blocks.emplace(block, blocks.size());
        }
        std::printf("== stage %u\n", stage);
        for (const auto* block : view.program.blocks) {
            std::fputs(IR::DumpBlock(*block, blocks, insts, next).c_str(), stdout);
        }
    }
}

struct Golden {
    std::map<std::string, std::span<const u32>> sections;
    Words words;
    bool Load(const std::filesystem::path& path) {
        std::FILE* file = _wfopen(path.c_str(), L"rb");
        if (!file) {
            return false;
        }
        words.resize(std::filesystem::file_size(path) / 4);
        const bool whole = std::fread(words.data(), 4, words.size(), file) == words.size();
        std::fclose(file);
        if (!whole || words.size() < 3 || words[0] != Sections::Magic) {
            return false;
        }
        size_t at = 3;
        for (u32 i = 0; i < words[2] && at + 5 <= words.size(); ++i) {
            char name[17]{};
            std::memcpy(name, &words[at], 16);
            sections[name] = std::span{words}.subspan(at + 5, words[at + 4]);
            at += 5 + words[at + 4];
        }
        return true;
    }
    WordReader Reader(const char* name) {
        const auto s = sections[name];
        return {s.data(), s.data() + s.size()};
    }
};

/// Puts recorded guest memory where it was.
bool Place(std::span<const u32> memory) {
    size_t at = 1;
    for (u32 i = 0; i < memory[0]; ++i) {
        const u64 address = memory[at] | u64(memory[at + 1]) << 32;
        const size_t bytes = size_t(memory[at + 2]) * 4;
        const u64 first = address & ~0xFFFFULL, end = (address + bytes + 0xFFFF) & ~0xFFFFULL;
        for (u64 page = first; page < end; page += 0x10000) {
            MEMORY_BASIC_INFORMATION info;
            VirtualQuery(reinterpret_cast<void*>(page), &info, sizeof(info));
            if (info.State != MEM_COMMIT &&
                !VirtualAlloc(reinterpret_cast<void*>(page), 0x10000, MEM_RESERVE | MEM_COMMIT,
                              PAGE_READWRITE)) {
                return false;
            }
        }
        std::memcpy(reinterpret_cast<void*>(address), &memory[at + 3], bytes);
        at += 3 + memory[at + 2];
    }
    return true;
}

double Now() {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

} // namespace

int main(int argc, char** argv) {
    std::filesystem::path folder, stages;
    std::string only;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--stages" && i + 1 < argc) {
            stages = argv[++i];
        } else if (arg == "--only" && i + 1 < argc) {
            only = argv[++i];
        } else if (arg == "--dump") {
            dump = true;
        } else {
            folder = arg;
        }
    }
    if (folder.empty()) {
        std::fprintf(stderr, "bb-shader-ref FOLDER [--stages FOLDER] [--only TEXT] [--dump]\n");
        return 2;
    }
    if (!stages.empty()) {
        std::filesystem::create_directories(stages);
    }
    u32 same{}, different{}, failed{};
    double spent{};
    Pools pools;
    // One chunk for all blocks: the flatten pass sorts by their addresses, so that a shader of more
    // than 32 blocks comes out in one of several orders in the game. Here, and in Blood, it is always
    // the order they were made in.
    std::destroy_at(&pools.block_pool);
    std::construct_at(&pools.block_pool, 0x4000);
    for (const auto& entry : std::filesystem::directory_iterator{folder}) {
        const auto name = entry.path().stem().string();
        if (entry.path().extension() != ".shader" || name.find(only) == std::string::npos) {
            continue;
        }
        Golden golden;
        if (!golden.Load(entry.path())) {
            std::printf("%s: cannot be read\n", name.c_str());
            ++failed;
            continue;
        }
        if (golden.sections.contains("aux")) {
            continue; // EmitAuxilaryTessShader and EmitDiscardFragmentShader have no stages
        }
        const auto meta = golden.sections["meta"];
        if (meta[7] != u32(EmulatorSettings.IsDirectMemoryAccessEnabled())) {
            std::printf("%s: set BB_DIRECT_MEMORY_ACCESS=%u\n", name.c_str(), meta[7]);
            ++failed;
            continue;
        }
        MotionVectors::storage_buffers = meta[8];
        MotionVectors::positions_address = meta[9];
        const auto code = golden.sections["code"];
        const auto flat = golden.sections["flat"];
        recorded_flat.assign(flat.begin(), flat.end());
        if (!Place(golden.sections["memory"])) {
            std::printf("%s: its memory is taken here\n", name.c_str());
            ++failed;
            continue;
        }
        const auto run = [&](bool observed) {
            Profile profile;
            alignas(RuntimeInfo) char storage[sizeof(RuntimeInfo)]; // no default constructor
            auto& runtime = *reinterpret_cast<RuntimeInfo*>(storage);
            runtime.Initialize(HwStage(meta[0]), SwStage(meta[1]));
            Backend::Bindings binding;
            Words vs_copy;
            auto profile_words = golden.Reader("profile");
            Fields(profile_words, profile);
            auto runtime_words = golden.Reader("runtime");
            Fields(runtime_words, runtime, vs_copy);
            if (runtime.hw_stage == HwStage::Geometry) {
                runtime.hw.gs.vs_copy = vs_copy;
            }
            auto binding_words = golden.Reader("binding");
            Fields(binding_words, binding);
            Info info(HwStage(meta[0]), SwStage(meta[1]),
                      ShaderParams{golden.sections["userdata"].first<16>(), code, meta[2] | u64(meta[3]) << 32});
            info.pgm_base = meta[5] | u64(meta[6]) << 32;
            current_profile = &profile;
            stage_hook = observed ? OnStage : nullptr;
            pools.ReleaseContents();
            const double start = Now();
            const auto program = TranslateProgram(code, pools, info, runtime, profile);
            auto spirv = Backend::SPIRV::EmitSPIRV(profile, runtime, program, binding);
            if (!observed) {
                spent += Now() - start;
            }
            return spirv;
        };
        auto spirv = run(false);
        Out made;
        out = &made;
        if (!stages.empty() || dump) {
            spirv = run(true);
        }
        if (!stages.empty()) {
            made.file.Add("stages", made.index);
            made.file.Add("spirv", spirv);
            std::FILE* file = _wfopen((stages / (name + ".stages")).c_str(), L"wb");
            std::fwrite(made.file.words.data(), 4, made.file.words.size(), file);
            std::fclose(file);
        }
        const auto wanted = golden.sections["out.spirv"];
        if (std::ranges::equal(spirv, wanted)) {
            ++same;
        } else {
            ++different;
            std::printf("%s: other SPIR-V than recorded (%zu words, not %zu)\n", name.c_str(),
                        spirv.size(), wanted.size());
        }
    }
    std::printf("%u equal, %u different, %u not run; %.1f ms in all\n", same, different, failed,
                spent);
    return different || failed ? 1 : 0;
}
