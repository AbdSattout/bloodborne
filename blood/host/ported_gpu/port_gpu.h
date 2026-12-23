// What is left in C++ of a graphics file Blood has taken over: its functions, for the C++ that still calls them.
// A file here defines every function of the original it replaces; the linker then leaves the original's object in
// libbbgpu.a alone. ("duplicate symbol" from the linker means one is missing here.)
#pragma once
extern "C" {
typedef struct PortSlot { const char *name; void **at; struct PortSlot *next; } PortSlot;
void host_port_add(PortSlot *slot);
}
// BLOOD(u32, gpu_example, (u32 a, u64 b)) declares a function that Blood gives by this name (gpu/all.blood).
#define BLOOD(result, name, parameters)                                                                          \
    static result(*name) parameters;                                                                             \
    __attribute__((constructor)) static void name##_add() {                                                      \
        static PortSlot slot = {#name, (void **)&name, nullptr};                                                 \
        host_port_add(&slot);                                                                                    \
    }
