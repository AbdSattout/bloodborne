// core/libraries/kernel/equeue.cpp is gpu/equeue.blood now. An EqueueInternal * here is the address of Blood's queue:
// the class's own members mean nothing. What the game does not import (timers, user events, kqueue) is gone.
#include "port_gpu.h"
#include "core/libraries/kernel/equeue.h"
namespace Libraries::Kernel {
BLOOD(EqueueInternal *, gpu_equeue_find, (OrbisKernelEqueue eq))
BLOOD(void, gpu_equeue_add, (EqueueInternal *queue, u64 ident, u32 filter, u32 flags, u32 fflags, void *udata))
BLOOD(u32, gpu_equeue_remove, (EqueueInternal *queue, u64 ident, u32 filter))
BLOOD(u32, gpu_equeue_trigger, (EqueueInternal *queue, u64 ident, u32 filter, void *data))
EqueueInternal *GetEqueue(OrbisKernelEqueue eq) { return gpu_equeue_find(eq); }
bool EqueueInternal::AddEvent(EqueueEvent &e) {
    gpu_equeue_add(this, e.event.ident, u16(e.event.filter), e.event.flags, e.event.fflags, e.event.udata);
    return true;
}
bool EqueueInternal::RemoveEvent(u64 id, s16 filter) { return gpu_equeue_remove(this, id, u16(filter)) != 0; }
bool EqueueInternal::TriggerEvent(u64 id, s16 filter, void *data) {
    return gpu_equeue_trigger(this, id, u16(filter), data) != 0;
}
u64 PS4_SYSV_ABI sceKernelGetEventData(const OrbisKernelEvent *ev) { return ev->data; }
void RegisterEventQueue(Core::Loader::SymbolsResolver *) {}
} // namespace Libraries::Kernel
