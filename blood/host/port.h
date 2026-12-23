/* What is left in C of a module Blood has taken over: its functions, for the C and C++ that still
 * calls them. host/ported/<module>.c lists them with PORT; its being there takes src/<module>.c out of
 * the build. The loader fills in every address before anything calls one. */
#ifndef BB_HOST_PORT_H
#define BB_HOST_PORT_H
#include "runtime.h"
typedef struct PortSlot { const char *name; void **at; struct PortSlot *next; } PortSlot;
void host_port_add(PortSlot *slot);
/* PORT(int, runtime_example, (const char *a, int b), (a, b)) */
#define PORT(result, name, parameters, arguments) \
    static result (*name##_at) parameters; \
    result name parameters { return name##_at arguments; } \
    __attribute__((constructor)) static void name##_add(void) { \
        static PortSlot slot={#name,(void **)&name##_at,0}; host_port_add(&slot); }
/* The module's imports are found in Blood before C is asked. */
#define PORT_RESOLVE(name) uintptr_t name(const char *nid) { (void)nid; return 0; }
#endif
