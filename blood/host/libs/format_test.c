#include <stdio.h>
#include <stdint.h>
#include <string.h>

int bb_gpu_format(char *, size_t, const char *, const uint64_t *, size_t);

int main(void) {
    char out[2048];
    const uint64_t text = (uint64_t)"x";
    const uint64_t args[] = {text, text};
    const int result = bb_gpu_format(out, sizeof(out), "%4096s%4096s", args, 2);
    if (result != 8192 || out[sizeof(out) - 1] != 0) {
        fprintf(stderr, "long format overflow: result=%d terminator=%d\n", result, out[sizeof(out) - 1]);
        return 1;
    }
    const uint64_t real = 0x40091eb851eb851full;
    const uint64_t normal[] = {real, 42u, (uint64_t)-7, (uint64_t)"ok"};
    if (bb_gpu_format(out, sizeof(out), "%.2f %08x %d %s", normal, 4) < 0 || strcmp(out, "3.14 0000002a -7 ok") != 0) {
        fprintf(stderr, "ordinary format mismatch: %s\n", out);
        return 1;
    }
    return 0;
}
