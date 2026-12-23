// What the texture cache asks of gpu/hang.blood (shim/bbport_process_memory.cpp), and bbgpu.cpp of gpu/write_log.blood.
#include "port_gpu.h"
#include "bbport_process_memory.h"
#include "bbport_write_log.h"
#include "common/types.h"

BLOOD(void, gpu_process_memory, (BbProcessMemory::Usage * out))
BLOOD(void, gpu_write_note, (u32 mode, u64 address, const void *data, u64 size, u32 source))

BbProcessMemory::Usage BbProcessMemory::Get() {
    Usage usage;
    gpu_process_memory(&usage);
    return usage;
}
void BbWriteLog::Note(u64 address, const void *data, u64 size, Source source) { gpu_write_note(1, address, data, size, source); }
