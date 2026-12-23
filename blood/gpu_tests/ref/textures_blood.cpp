// The port's texture cache for gpu_tests/textures.blood: its glue, with Blood's functions given by the test.
#define SIDE(name) tex_blood_##name
#include "textures.h"
#define TEXTURES_WATCH \
    [](PageManager *t, u64 at, u64 size, u64 track) { track ? t->UpdatePageWatchers<true>(at, size) : t->UpdatePageWatchers<false>(at, size); }
#define TEXTURES_GPU_MODIFIED [](BufferCache *b, u64 at, u64 size) -> u64 { return b->IsRegionGpuModified(at, size); }
#define host_port_add tex_blood_port_add
#include "../../host/ported_gpu/texture_cache.cpp"
#include "textures_steps.h"

static PortSlot *tex_ports;
extern "C" void tex_blood_port_add(PortSlot *slot) { slot->next = tex_ports; tex_ports = slot; }
REF void tex_blood_give(const char *name, void *at) {
    for (auto *slot = tex_ports; slot; slot = slot->next) if (!std::strcmp(slot->name, name)) *slot->at = at;
}
