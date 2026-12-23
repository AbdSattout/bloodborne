// shim/bbport_hang.cpp and bbport_process_memory.cpp are gpu/hang.blood now, bbport_write_log.cpp is
// gpu/write_log.blood.
#include "port_gpu.h"
#include "bbport_hang.h"
#include "bbport_process_memory.h"
#include "bbport_write_log.h"
#include "common/types.h"
#include "../bbgpu.h"

BLOOD(void, gpu_hang_flip, ())
BLOOD(void, gpu_hang_image, (unsigned char *image, uint64_t size))
BLOOD(void, gpu_process_memory, (BbProcessMemory::Usage * out))
BLOOD(u32, gpu_write_mode, ())
BLOOD(void, gpu_write_note, (u32 mode, u64 address, const void *data, u64 size, u32 source))
BLOOD(void, gpu_write_dump, (void *info))

void BbHang::OnFlip() { gpu_hang_flip(); }
BbProcessMemory::Usage BbProcessMemory::Get() {
    Usage usage;
    gpu_process_memory(&usage);
    return usage;
}
bool BbWriteLog::Enabled() { return gpu_write_mode() == 1; }
void BbWriteLog::Note(u64 address, const void *data, u64 size, Source source) { gpu_write_note(1, address, data, size, source); }
void BbWriteLog::NoteIntent(u64 address, const void *data, u64 size, Source source) { gpu_write_note(2, address, data, size, source); }
extern "C" void bbgpu_hang_set_image(unsigned char *image, uint64_t size) { gpu_hang_image(image, size); }
extern "C" void bbgpu_dump_guest_writes(void *info) { gpu_write_dump(info); }
