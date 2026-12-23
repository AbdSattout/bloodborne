// The made-up world of low latency, the swapchain and the presenter: a clock, a driver that answers by chance, and the
// text of all that a side does. The same series of calls runs in the original and in Blood; the texts must be equal.
#pragma once
#include "common/types.h"
#include <random>
#include <string>
#include <windows.h>

namespace PresentSim {
extern s64 now; // nanoseconds
extern std::string text;
extern std::mt19937_64 randoms;
u64 Below(u64 n);
void Note(const char *format, ...);
int Print(const char *format, ...); // the original's printf
void Log(const char *file, int line, const char *function, const std::string &message);
void Env(const char *name, const char *value);
/// Lines that differ; the first are printed. Counts all in `lines`.
u64 Differ(const std::string &original, const std::string &blood, u64 *lines);

/// While it lives, what Blood prints goes into the text, before what is noted next.
struct Capture {
    HANDLE before[2]{}, read{}, write{};
    bool on;
    explicit Capture(bool blood);
    ~Capture();
    void Take();
};
} // namespace PresentSim
