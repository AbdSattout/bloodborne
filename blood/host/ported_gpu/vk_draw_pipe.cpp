// What gpu/draw_pipe.blood asks of C++ (PipeCpp): its atomics' sleep and wake.
#include "port_gpu.h"
#include <atomic>
#include "common/types.h"
extern "C" {
void bb_pipe_wait32(std::atomic<u32> *at, u32 seen) { at->wait(seen, std::memory_order_seq_cst); }
void bb_pipe_wait64(std::atomic<u64> *at, u64 seen) { at->wait(seen, std::memory_order_seq_cst); }
void bb_pipe_wake32(std::atomic<u32> *at) { at->notify_one(); }
void bb_pipe_wake64(std::atomic<u64> *at) { at->notify_one(); }
}
