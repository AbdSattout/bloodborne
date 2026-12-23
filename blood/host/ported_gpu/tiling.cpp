// amdgpu/tiling.cpp is gpu/tiling.blood now.
#include "port_gpu.h"
#include "video_core/amdgpu/tiling.h"
#include <magic_enum/magic_enum.hpp>
namespace AmdGpu {
BLOOD(u32, gpu_tiling, (u32 what, u32 a, u32 b, u32 c, u32 d))
std::string_view NameOf(TileMode mode) { return magic_enum::enum_name(mode); }
#define ONE(number, result, name, type) result name(type a) { return result(gpu_tiling(number, u32(a), 0, 0, 0)); }
ONE(0, ArrayMode, GetArrayMode, TileMode)
ONE(1, MicroTileMode, GetMicroTileMode, TileMode)
ONE(2, PipeConfig, GetPipeConfig, TileMode)
ONE(3, PipeConfig, GetAltPipeConfig, TileMode)
ONE(4, u32, GetSampleSplit, TileMode)
ONE(5, u32, GetTileSplitHw, TileMode)
ONE(6, u32, GetBankWidth, MacroTileMode)
ONE(7, u32, GetBankHeight, MacroTileMode)
ONE(8, u32, GetNumBanks, MacroTileMode)
ONE(9, u32, GetMacrotileAspect, MacroTileMode)
ONE(10, u32, GetAltBankHeight, MacroTileMode)
ONE(11, u32, GetAltNumBanks, MacroTileMode)
ONE(12, u32, GetAltMacrotileAspect, MacroTileMode)
ONE(13, bool, IsMacroTiled, ArrayMode)
ONE(14, bool, IsPrt, ArrayMode)
ONE(15, u32, GetMicroTileThickness, ArrayMode)
ONE(16, u32, GetPipeCount, PipeConfig)
u32 CalculateTileSplit(TileMode tile, ArrayMode array, MicroTileMode micro, u32 bpp) {
    return gpu_tiling(17, u32(tile), u32(array), u32(micro), bpp);
}
MacroTileMode CalculateMacrotileMode(TileMode tile, u32 bpp, u32 samples) {
    return MacroTileMode(gpu_tiling(18, u32(tile), bpp, samples, 0));
}
} // namespace AmdGpu
