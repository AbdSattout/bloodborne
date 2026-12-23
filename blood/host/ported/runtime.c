#include "port.h"
#include "gpu/bbgpu.h"
PORT(void, runtime_report, (void), ())
PORT(const char *, runtime_symbol, (const char *nid), (nid))
PORT(uintptr_t, runtime_lookup, (const RuntimeExport *table, size_t count, const char *nid), (table, count, nid))
/* The functions the game imports that are not Blood yet. A module that is gives 0 (PORT_RESOLVE): Blood is
 * asked first, and has all the variables. */
uintptr_t runtime_resolve(const char *nid, int is_data) {
    static uintptr_t (*const modules[])(const char *)={
        runtime_mutex_resolve, runtime_thread_resolve, runtime_content_resolve, runtime_time_resolve,
        runtime_sema_resolve, runtime_rwlock_resolve, runtime_memory_resolve, runtime_kernel_resolve,
        runtime_services_resolve, runtime_ajm_resolve, runtime_audio_resolve, runtime_pad_resolve,
        runtime_rtc_resolve, runtime_savedata_resolve, runtime_file_resolve, bbgpu_resolve,
    };
    if (is_data) return 0;
    for (size_t i=0;i<sizeof(modules)/sizeof(*modules);++i) {
        uintptr_t at=modules[i](nid);
        if (at) return at;
    }
    return 0;
}
