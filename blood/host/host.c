/* What the C and C++ side needs from the Blood loader, and small accessors Blood cannot express
 * (thread-local variables of this DLL). */
#include "port.h"
#include <string.h>
static void (*restart)(void);
void host_set_restart(void (*f)(void)) { restart = f; }
void runtime_restart(void) { restart(); }
/* The calling thread's recovery point for speculative guest reads (runtime_memory.c). */
void *host_fault_recover(void) { return (void *)&runtime_fault_recover; }
/* The other modules' part of runtime_report. */
void host_report(void) {
    runtime_mutex_report();
    runtime_rwlock_report();
    runtime_sema_report();
    runtime_content_report();
    runtime_memory_report();
    runtime_ajm_report();
    runtime_audio_report();
    runtime_pad_report();
    runtime_savedata_report();
    runtime_file_report();
}
static PortSlot *ports;
void host_port_add(PortSlot *slot) { slot->next = ports; ports = slot; }
/* 0 when no C code wants a function of this name. */
int host_set_port(const char *name, void *function) {
    int found = 0; /* several files may want the same one */
    for (PortSlot *p = ports; p; p = p->next) if (!strcmp(p->name, name)) { *p->at = function; found = 1; }
    return found;
}
/* The first function without an address, or NULL. */
const char *host_port_missing(void) {
    for (PortSlot *p = ports; p; p = p->next) if (!*p->at) return p->name;
    return 0;
}
