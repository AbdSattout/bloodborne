// core/libraries/net/net.cpp is net/net.blood and net_options.blood now; core/net/guest_net.cpp, host_net.cpp and wepoll
// are net/objects*.blood. Here are the few of the game's functions that matching and signaling in C++ call.
#include "port_net.h"
#include <bit>
#include <mutex>
#include "core/libraries/net/net.h"

BLOOD(s32, net_call_socket, (const char *name, s32 family, s32 type, s32 protocol))
BLOOD(s32, net_call_close, (s32 s))
BLOOD(s32, net_call_ioctl, (s32 s, u64 cmd, void *data))
BLOOD(s32, net_call_pton, (s32 af, const char *src, void *dst))

namespace Libraries::Net {
OrbisNetId PS4_SYSV_ABI sceNetSocket(const char *name, s32 family, s32 type, s32 protocol) { return net_call_socket(name, family, type, protocol); }
s32 PS4_SYSV_ABI sceNetSocketClose(OrbisNetId s) { return net_call_close(s); }
s32 PS4_SYSV_ABI sceNetIoctl(OrbisNetId s, u64 cmd, void *data) { return net_call_ioctl(s, cmd, data); }
s32 PS4_SYSV_ABI sceNetInetPton(s32 af, const char *src, void *dst) { return net_call_pton(af, src, dst); }
u16 PS4_SYSV_ABI sceNetHtons(u16 v) { return std::byteswap(v); }
u16 PS4_SYSV_ABI sceNetNtohs(u16 v) { return std::byteswap(v); }
u32 PS4_SYSV_ABI sceNetNtohl(u32 v) { return std::byteswap(v); }
// The game gets its functions from net.imports().
void RegisterLib(Core::Loader::SymbolsResolver *) {}

// What the transport asks about this PC (pc.cpp).
static std::mutex hooks_mutex;
static SystemHooks system_hooks;
SystemHooks GetSystemHooks() {
    std::scoped_lock lock{hooks_mutex};
    return system_hooks;
}
void SetSystemHooks(SystemHooks hooks) {
    std::scoped_lock lock{hooks_mutex};
    system_hooks = std::move(hooks);
}
} // namespace Libraries::Net
