#include "port.h"
PORT_RESOLVE(runtime_kernel_resolve)
PORT(void, runtime_thread_keys_cleanup, (void), ())
/* For the graphics library: flip and label timestamps use the guest's clock. */
PORT(uint64_t, runtime_process_time_us, (void), ())
PORT(uint64_t, runtime_process_time_counter, (void), ())
PORT(uint64_t, runtime_tsc_frequency, (void), ())
PORT(int32_t, runtime_guest_errno, (int host_errno), (host_errno))
