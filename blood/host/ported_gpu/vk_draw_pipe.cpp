// What gpu/draw_pipe.blood asks of C++ (PipeCpp): its atomics' sleep and wake, and the staging memory's flush.
#include "port_gpu.h"
#include <atomic>
#include <stop_token>
#include "video_core/buffer_cache/buffer.h"
extern "C" {
void bb_pipe_wait32(std::atomic<u32> *at, u32 seen) { at->wait(seen, std::memory_order_seq_cst); }
void bb_pipe_wait64(std::atomic<u64> *at, u64 seen) { at->wait(seen, std::memory_order_seq_cst); }
void bb_pipe_wake32(std::atomic<u32> *at) { at->notify_one(); }
void bb_pipe_wake64(std::atomic<u64> *at) { at->notify_one(); }
u32 bb_pipe_stopping(const std::stop_token *stop) { return stop->stop_requested(); }
void bb_ring_flush(VideoCore::Buffer *buffer, u64 offset, u64 size) { buffer->Flush(offset, size); }
}
