// core/net/p2p_transport.cpp, p2p_codec.cpp, p2p_crypto.cpp, p2p_tcp.cpp, libraries/net/net_p2p.cpp and net_p2p_ioctl.cpp
// are net/codec.blood, stream.blood, transport.blood and transport_p2p.blood now. This is what matching and signaling in
// C++ still ask of them.
#include "port_net.h"
#include <cstring>
#include "core/libraries/net/net.h"
#include "core/libraries/net/net_log.h"
#include "core/libraries/net/net_p2p.h"
namespace {
BLOOD(u32, net_p2p_ask, (u32 what))
BLOOD(void, net_p2p_relay, (u64 player, u32 one))
BLOOD(s32, net_p2p_send, (const void *at, u32 n, u64 player))
BLOOD(s32, net_p2p_take, (u32 channel, void *to, u32 room, u32 *address, u16 *port))
u64 Player(u32 address, u16 port) { return address | u64(port) << 32; }
} // namespace

namespace Libraries::Net {
bool EnsureP2PTransport() { return net_p2p_ask(0) != 0; }
bool P2PTransportIsReady() { return net_p2p_ask(1) != 0; }
u16 GetP2PAdvertisedPort() { return u16(net_p2p_ask(2)); }
u32 GetP2PAdvertisedAddr() { return net_p2p_ask(3); }
void StopP2P() { net_p2p_ask(4); }
void SetP2PRelayServer(u32 addr, u16 port) { net_p2p_relay(Player(addr, port), 0); }
void UseP2PRelayFor(u32 peer_addr) { net_p2p_relay(peer_addr, 1); }
int P2PSignalingSendTo(const void *data, u32 len, u32 addr, u16 port) { return net_p2p_send(data, len, Player(addr, port)); }
int P2PControlSendTo(const void *data, u32 len, u32 addr, u16 port) { return net_p2p_send(data, len, Player(addr, port)); }
int P2PMatching2SendTo(const void *data, u32 len, u32 addr, u16 port) { return net_p2p_send(data, len, Player(addr, port)); }
int P2PSignalingRecvFrom(void *buf, u32 len, u32 *addr, u16 *port) { return net_p2p_take(0, buf, len, addr, port); }
int P2PControlRecvFrom(void *buf, u32 len, u32 *addr, u16 *port) { return net_p2p_take(1, buf, len, addr, port); }
int P2PMatching2RecvFrom(void *buf, u32 len, u32 *addr, u16 *port) { return net_p2p_take(2, buf, len, addr, port); }
} // namespace Libraries::Net

// What Blood asks of the C++ that is left.
extern "C" {
u32 bb_net_p2p_port() {
    const auto hooks = Libraries::Net::GetSystemHooks();
    return hooks.p2p_port ? hooks.p2p_port() : 3658;
}
void bb_net_p2p_started(u32 port) {
    const auto hooks = Libraries::Net::GetSystemHooks();
    if (hooks.p2p_started) hooks.p2p_started(u16(port));
}
void bb_net_p2p_stopped(u32 port) {
    const auto hooks = Libraries::Net::GetSystemHooks();
    if (hooks.p2p_stopped) hooks.p2p_stopped(u16(port));
}
u32 bb_net_p2p_public_address() {
    const auto hooks = Libraries::Net::GetSystemHooks();
    return hooks.public_addr ? hooks.public_addr() : 0;
}
u32 bb_net_p2p_error_name(s32 error, char *to, u32 room) {
    const auto name = Libraries::Net::ErrnoName(error);
    const u32 n = std::min(room, u32(name.size()));
    std::memcpy(to, name.data(), n);
    return n;
}
}
