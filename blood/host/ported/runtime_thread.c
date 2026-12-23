#include "port.h"
PORT_RESOLVE(runtime_thread_resolve)
PORT(int32_t *, runtime_errno, (void), ())
PORT(void, runtime_thread_attach_host, (const char *name), (name))
PORT(int32_t, runtime_thread_spawn, (void **out, void *(ABI *entry)(void *), void *argument, uint64_t stack, const char *name),
    (out, entry, argument, stack, name))
PORT(int32_t, runtime_thread_join_spawned, (void *thread, void **result), (thread, result))
/* Does not return: the thread leaves its frames, C++ ones included. */
PORT(void, runtime_thread_exit, (void *value), (value))
