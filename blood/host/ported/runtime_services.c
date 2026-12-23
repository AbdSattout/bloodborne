#include "port.h"
/* Not PORT_RESOLVE: in co-op, Blood is asked again for the calls that the online libraries may have. */
PORT(uintptr_t, runtime_services_resolve, (const char *nid), (nid))
PORT(void, runtime_quit_on_open, (const char *guest), (guest))
PORT(void, runtime_quit_on_save_done, (void), ())
