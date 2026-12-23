#include "port.h"
/* C++ reads both in inline functions (gpu/shim/bbport_toggles.h). */
uint64_t runtime_disabled_optimizations;
/* A guest read by the GPU threads that may fail: the fault handler (loader/fault.blood) goes on here. */
__thread sigjmp_buf *runtime_fault_recover;
uint64_t *host_memory_toggles(void) { return &runtime_disabled_optimizations; }
typedef void (*GpuRange)(uintptr_t address, uint64_t size);
PORT_RESOLVE(runtime_memory_resolve)
PORT(void, runtime_memory_reserve, (void), ())
PORT(void *, runtime_low_map, (size_t size, int prot), (size, prot))
PORT(void, runtime_memory_set_gpu_hooks, (GpuRange map, GpuRange unmap, GpuRange invalidate), (map, unmap, invalidate))
PORT(int, runtime_memory_write_backing, (uintptr_t address, const void *data, uint64_t size), (address, data, size))
PORT(void, runtime_memory_read_backing, (uintptr_t address, void *data, uint64_t size), (address, data, size))
PORT(uint64_t, runtime_memory_clamp, (uintptr_t address, uint64_t size), (address, size))
PORT(int, runtime_memory_region, (uintptr_t address, uintptr_t *start, uintptr_t *end, int *mapped), (address, start, end, mapped))
PORT(int, runtime_memory_is_mapped, (uintptr_t address, uint64_t size), (address, size))
PORT(void, runtime_memory_gpu_protect, (uintptr_t address, uint64_t size, int read, int write), (address, size, read, write))
PORT(void, runtime_memory_report, (void), ())
