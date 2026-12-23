// core/libraries/net/net_translate.cpp and net_log.cpp are net/translate.blood and translate_log.blood now.
#include "port_net.h"
#include "core/libraries/net/net_log.h"
#include "core/libraries/net/net_translate.h"
namespace Libraries::Net {
BLOOD(u64, net_errno_name, (int e, char *out, u64 room))
BLOOD(u64, net_code_name, (s32 code, char *out, u64 room))
BLOOD(u64, net_sockaddr, (const OrbisNetSockaddr *addr, u32 len, char *out, u64 room))
BLOOD(u64, net_type_name, (s32 type, char *out, u64 room))
BLOOD(u64, net_option_name, (s32 level, s32 name, char *out, u64 room))
BLOOD(u64, net_events_name, (u32 events, char *out, u64 room))
BLOOD(void, net_failure, (int e, const char *function, const char *file, u32 line))
BLOOD(void, net_traffic, (s32 s, u32 sent, s64 bytes))
BLOOD(void, net_peer, (s32 s, u32 sent, const OrbisNetSockaddr *addr, u32 len))
BLOOD(void, net_closed, (s32 s))
BLOOD(s32, net_number, (u32 which, s32 v, s32 w))
BLOOD(u32, net_kind, (s32 family, s32 type, s32 protocol, s32 *out))
BLOOD(s32, net_to_host, (const OrbisNetSockaddr *addr, u32 len, sockaddr_storage *out))
BLOOD(void, net_from_host, (const sockaddr *addr, s32 len, OrbisNetSockaddr *out, u32 *addrlen, void *scratch))
BLOOD(u64, net_to_peer, (const OrbisNetSockaddr *addr, u32 len, u32 stream, sockaddr_storage *out))
BLOOD(void, net_from_peer, (const sockaddr_storage *peer, u32 port, u32 stream, OrbisNetSockaddr *out, u32 *addrlen, void *scratch))
BLOOD(u32, net_flags, (u32 flags, u32 *out))
BLOOD(u64, net_option, (s32 level, s32 name))

template <typename F, typename... A>
static std::string Text(F give, A... a) {
    char out[512];
    return {out, give(a..., out, sizeof(out))};
}
std::string ErrnoName(int e) { return Text(net_errno_name, e); }
std::string ErrorCodeName(s32 code) { return Text(net_code_name, code); }
std::string FormatSockaddr(const OrbisNetSockaddr *addr, u32 len) { return Text(net_sockaddr, addr, len); }
std::string OptionName(s32 level, s32 name) { return Text(net_option_name, level, name); }
std::string EpollEventsName(u32 events) { return Text(net_events_name, events); }
std::string_view SocketTypeName(s32 type) {
    thread_local std::string name;
    return name = Text(net_type_name, type);
}
void LogFailure(int e, const std::source_location &at) { net_failure(e, at.function_name(), at.file_name(), at.line()); }
void CountTraffic(OrbisNetId s, bool sent, s64 bytes) { net_traffic(s, sent, bytes); }
void NoteP2PPeer(OrbisNetId s, bool sent, const OrbisNetSockaddr *addr, u32 len) { net_peer(s, sent, addr, len); }
void LogSocketClosed(OrbisNetId s) { net_closed(s); }

std::optional<int> ToHostFamily(int family) {
    const int host = net_number(0, family, 0);
    return host < 0 ? std::nullopt : std::optional(host);
}
int ToOrbisFamily(int host) { return net_number(1, host, 0); }
int ToOrbisSocketType(int host, bool p2p) { return net_number(2, host, p2p); }
bool IsReservedPort(u16 port) { return net_number(3, port, 0); }
bool IsReservedP2PVport(u16 port) { return net_number(4, port, 0); }
s32 DefaultSendBuffer(int host) { return net_number(5, host, 0); }
s32 DefaultReceiveBuffer(int host) { return net_number(6, host, 0); }
u32 ToHostEpollEvents(u32 events) { return net_number(7, events, 0); }
u32 ToOrbisEpollEvents(u32 events) { return net_number(8, events, 0); }
int ToOrbisErrno(Host::Error e) { return net_number(9, s32(e), 0); }
std::optional<HostSocketKind> ToHostSocketKind(int family, int type, int protocol, int *e) {
    s32 k[4];
    if (const u32 failed = net_kind(family, type, protocol, k)) {
        *e = failed;
        return std::nullopt;
    }
    return HostSocketKind{k[0], k[1], k[2], k[3] != 0};
}
int ToHostSockaddr(const OrbisNetSockaddr *addr, u32 len, sockaddr_storage *out, socklen_t *out_len) {
    const s32 r = net_to_host(addr, len, out);
    if (r < 0) return -r;
    *out_len = r;
    return 0;
}
void ToOrbisSockaddr(const sockaddr *addr, socklen_t len, OrbisNetSockaddr *out, u32 *addrlen) {
    sockaddr_storage scratch;
    net_from_host(addr, len, out, addrlen, &scratch);
}
int ToP2PAddress(const OrbisNetSockaddr *addr, u32 len, P2PKind kind, P2P::Endpoint *endpoint, u16 *port) {
    sockaddr_storage host;
    const u64 r = net_to_peer(addr, len, kind == P2PKind::Stream, &host);
    if (r >> 32) return int(r >> 32);
    endpoint->addr = host;
    *port = u16(r);
    return 0;
}
void ToOrbisP2PAddress(const P2P::Endpoint &peer, u16 port, P2PKind kind, OrbisNetSockaddr *out, u32 *addrlen) {
    sockaddr_storage scratch;
    net_from_peer(&peer.addr, port, kind == P2PKind::Stream, out, addrlen, &scratch);
}
HostMsgFlags ToHostMsgFlags(int flags) {
    u32 out[2];
    const u32 bits = net_flags(flags, out);
    return {int(out[0]), (bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0, (bits & 8) != 0, (bits & 16) != 0, (bits & 32) != 0, int(out[1])};
}
std::optional<HostOption> ToHostOption(int level, int name) {
    const u64 r = net_option(level, name);
    if (r == 0) return std::nullopt;
    return HostOption{level, int(r >> 32), OptionValue(u32(r) - 1)};
}
} // namespace Libraries::Net
