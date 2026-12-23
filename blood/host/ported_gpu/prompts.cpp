// shim/bbport_prompts.cpp and bbport_prompt_icons.cpp are gpu/prompts.blood and gpu/prompt_icons.blood now. What
// they need of C++: the font (stb_truetype stays C), the hash, the setting and the game's memory.
#include <xxhash.h>
#include "port_gpu.h"
#include "bbport_prompts.h"
#include "bbport_settings.h"
#include "core/memory.h"

BLOOD(void, gpu_prompts_configure, (const char *const *inputs, int count))
BLOOD(void, gpu_prompts_configure_pad, (const char *const *buttons, int count))
BLOOD(void, gpu_prompts_input, (u32 device))
BLOOD(void, gpu_prompts_connected, (u32 device))
BLOOD(void, gpu_prompts_upload, (u64 address, u64 size, u32 width, u32 height, u32 levels, u32 bits))
BLOOD(void, gpu_prompts_apply, ())

namespace BbPrompts {
void Configure(const char *const *inputs, int count) { gpu_prompts_configure(inputs, count); }
void ConfigurePad(const char *const *buttons, int count) { gpu_prompts_configure_pad(buttons, count); }
void OnInput(Device device) { gpu_prompts_input(u32(device)); }
void OnControllerConnected(Device device) { gpu_prompts_connected(u32(device)); }
void OnUpload(uintptr_t address, size_t size, uint32_t width, uint32_t height, uint32_t levels, uint32_t bits) {
    gpu_prompts_upload(address, size, width, height, levels, bits);
}
void Apply() { gpu_prompts_apply(); }
} // namespace BbPrompts

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "imstb_truetype.h"
#pragma clang diagnostic pop
static stbtt_fontinfo font;

extern "C" {
extern const unsigned char bb_font_ttf[]; // bbport_overlay.cpp

void bbgpu_prompts_configure(const char *const *inputs, int count) { gpu_prompts_configure(inputs, count); }
void bbgpu_prompts_configure_pad(const char *const *buttons, int count) { gpu_prompts_configure_pad(buttons, count); }

int bb_gpu_prompts_font_open() { return stbtt_InitFont(&font, bb_font_ttf, stbtt_GetFontOffsetForIndex(bb_font_ttf, 0)); }
float bb_gpu_prompts_font_scale(float pixels) { return stbtt_ScaleForPixelHeight(&font, pixels); }
int bb_gpu_prompts_font_ascent() {
    int ascent, descent, gap;
    stbtt_GetFontVMetrics(&font, &ascent, &descent, &gap);
    return ascent;
}
int bb_gpu_prompts_font_advance(int point) {
    int advance, bearing;
    stbtt_GetCodepointHMetrics(&font, point, &advance, &bearing);
    return advance;
}
int bb_gpu_prompts_font_kern(int point, int next) { return stbtt_GetCodepointKernAdvance(&font, point, next); }
unsigned char *bb_gpu_prompts_font_bitmap(float scale, float shift, int point, int box[4]) {
    return stbtt_GetCodepointBitmapSubpixel(&font, scale, scale, shift, 0, point, &box[0], &box[1], &box[2], &box[3]);
}
void bb_gpu_prompts_font_free(unsigned char *bitmap) { stbtt_FreeBitmap(bitmap, nullptr); }

u64 bb_gpu_prompts_hash(const void *at, u64 bytes) { return XXH3_64bits(at, bytes); }
const void *bb_gpu_prompts_setting() { return &BbSettings::Get().button_prompts; }
static_assert(sizeof(BbSettings::Get().button_prompts) == 4 && BbSettings::PromptsAuto == 0 && BbSettings::PromptsSwitch == 4);
int bb_gpu_prompts_mapped(u64 at, u64 bytes) { return Core::Memory::Instance()->IsValidMapping(at, bytes); }
void bb_gpu_prompts_invalidate(u64 at, u64 bytes) { Core::Memory::Instance()->InvalidateMemory(at, bytes); }
}
