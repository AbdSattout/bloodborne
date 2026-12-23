// What gpu/prompts.blood and gpu/prompt_icons.blood have of C++: the font, whose stb_truetype stays C. And what the
// texture cache tells them.
#include "port_gpu.h"
#include "bbport_prompts.h"
#include "common/types.h"

BLOOD(void, gpu_prompts_upload, (u64 address, u64 size, u32 width, u32 height, u32 levels, u32 bits))
void BbPrompts::OnUpload(uintptr_t address, size_t size, uint32_t width, uint32_t height, uint32_t levels, uint32_t bits) {
    gpu_prompts_upload(address, size, width, height, levels, bits);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "imstb_truetype.h"
#pragma clang diagnostic pop
static stbtt_fontinfo font;

extern "C" {
extern const unsigned char bb_font_ttf[]; // bbport_overlay.cpp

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
}
