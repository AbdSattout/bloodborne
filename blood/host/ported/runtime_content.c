#include "port.h"
PORT_RESOLVE(runtime_content_resolve)
PORT(void, runtime_content_configure, (const uint32_t values[5]), (values))
PORT(void, runtime_content_report, (void), ())
