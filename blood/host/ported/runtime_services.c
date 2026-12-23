#include "port.h"
PORT_RESOLVE(runtime_services_resolve)
PORT(void, runtime_quit_on_open, (const char *guest), (guest))
PORT(void, runtime_quit_on_save_done, (void), ())
