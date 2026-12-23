#include "port.h"
PORT_RESOLVE(runtime_savedata_resolve)
PORT(void, runtime_savedata_configure, (const char *title), (title))
PORT(int, runtime_savedata_mounted, (void), ())
PORT(void, runtime_savedata_report, (void), ())
