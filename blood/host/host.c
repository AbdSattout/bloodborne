/* What the C and C++ side needs from the Blood loader, and small accessors Blood cannot express
 * (thread-local variables of this DLL). */
#include "runtime.h"
static void (*restart)(void);
void host_set_restart(void (*f)(void)) { restart = f; }
void runtime_restart(void) { restart(); }
/* The calling thread's recovery point for speculative guest reads (runtime_memory.c). */
void *host_fault_recover(void) { return (void *)&runtime_fault_recover; }
