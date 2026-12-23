// core/libraries/net/net.cpp is net/net.blood and net_options.blood now; core/net/guest_net.cpp, host_net.cpp and wepoll
// are net/objects*.blood. Here is what the C++ that is left calls of them: matching and signaling a few of the game's
// functions, the transport between players Windows' sockets.
#include "port_net.h"
#include <bit>
#include <mutex>
#include "core/libraries/net/net.h"
#include "core/net/host_net.h"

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

BLOOD(s64, net_host_socket, (s32 family, s32 type, s32 protocol))
BLOOD(void, net_host_close, (u64 s))
BLOOD(u32, net_host_prepare_bind, (u64 s, u32 reuse))
BLOOD(u32, net_host_bind, (u64 s, const sockaddr *addr, s32 len))
BLOOD(u32, net_host_connect, (u64 s, const sockaddr *addr, s32 len))
BLOOD(s64, net_host_send, (u64 s, const void *buf, u64 len, u32 flags, const sockaddr *addr, s32 addr_len))
BLOOD(s64, net_host_recv, (u64 s, void *buf, u64 len, u32 flags, sockaddr *addr, socklen_t *addr_len))
BLOOD(u32, net_host_wait, (u64 s, u32 events, u64 bell, s64 deadline))
BLOOD(void, net_host_bell, (u64 *out))
BLOOD(void, net_host_ring, (u64 s))
BLOOD(void, net_host_quiet, (u64 s))

namespace Core::Net::Host {
static IoResult Result(s64 r) { return r < 0 ? IoResult{-1, Error(-r)} : IoResult{r, Error::Ok}; }
bool Initialize() {
    static const bool ready = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return ready;
}
NativeSocket CreateSocket(int family, int type, int protocol, Error *error) {
    const auto r = Result(net_host_socket(family, type, protocol));
    *error = r.error;
    return r.error == Error::Ok ? NativeSocket(r.value) : InvalidSocket;
}
void CloseSocket(NativeSocket s) { net_host_close(s); }
Error PrepareBind(NativeSocket s, bool reuse_addr, bool reuse_port) { return Error(net_host_prepare_bind(s, reuse_addr || reuse_port)); }
Error Bind(NativeSocket s, const sockaddr *addr, socklen_t len) { return Error(net_host_bind(s, addr, len)); }
Error Connect(NativeSocket s, const sockaddr *addr, socklen_t len) { return Error(net_host_connect(s, addr, len)); }
IoResult SendTo(NativeSocket s, const void *buf, size_t len, int flags, const sockaddr *addr, socklen_t addr_len) {
    return Result(net_host_send(s, buf, len, flags, addr, addr_len));
}
IoResult RecvFrom(NativeSocket s, void *buf, size_t len, int flags, sockaddr *addr, socklen_t *addr_len) {
    return Result(net_host_recv(s, buf, len, flags, addr, addr_len));
}
WakeHandle::WakeHandle() {
    u64 pair[2];
    net_host_bell(pair);
    read_ = pair[0];
    write_ = pair[1];
}
WakeHandle::~WakeHandle() {
    CloseSocket(read_);
    CloseSocket(write_);
}
void WakeHandle::Signal() const { net_host_ring(write_); }
void WakeHandle::Drain() const { net_host_quiet(read_); }
WaitResult WaitOne(NativeSocket s, u32 interest, const WakeHandle &wake, Deadline deadline) {
    const u32 events = ((interest & Readable) ? POLLRDNORM : 0) | ((interest & Writable) ? POLLWRNORM : 0);
    // Both sides' clock is Windows' counter.
    const s64 until = deadline ? std::chrono::ceil<std::chrono::microseconds>(deadline->time_since_epoch()).count() : -1;
    return WaitResult(net_host_wait(s, events, wake.PollHandle(), until));
}
} // namespace Core::Net::Host
