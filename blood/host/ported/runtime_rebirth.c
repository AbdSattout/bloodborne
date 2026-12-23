#include "port.h"
PORT(void, runtime_rebirth_set_image, (unsigned char *base), (base))
PORT(int, runtime_rebirth, (void), ())
PORT(void, runtime_rebirth_closed, (void), ())
PORT(int, runtime_rebirth_free_level, (int level), (level))
