#include "port.h"
PORT_RESOLVE(runtime_sema_resolve)
PORT(void, runtime_sema_report, (void), ())
PORT(unsigned, runtime_sema_waiters, (uint32_t id), (id))
