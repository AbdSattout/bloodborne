// core/net/p2p_transport.cpp, p2p_codec.cpp, p2p_crypto.cpp, p2p_tcp.cpp, libraries/net/net_p2p.cpp and net_p2p_ioctl.cpp
// are net/codec.blood, stream.blood, transport.blood and transport_p2p.blood now. For guest_net.cpp its sockets stay
// classes whose objects hold the address of Blood's; the keys live in Blood, so the ring of keys here is empty.
#include "port_net.h"
#include <cstring>
#include <memory>
#include "core/libraries/net/net.h"
#include "core/libraries/net/net_log.h"
#include "core/libraries/net/net_p2p.h"
#include "core/libraries/net/net_p2p_ioctl.h"
#include "core/net/guest_net.h"
#include "core/net/p2p_codec.h"
#include "core/net/p2p_transport.h"
namespace {
struct From { u64 player, port; };
BLOOD(void, net_transport_hold, (void *transport, u32 more))
BLOOD(void *, net_transport_socket, (void *at, u32 stream, u32 end))
BLOOD(Core::Net::P2P::Readiness *, net_transport_ready, (void *socket, u32 stream))
BLOOD(u32, net_transport_ask, (void *socket, u32 stream, u32 what))
BLOOD(s32, net_transport_do, (void *socket, u32 stream, u32 what, u64 player, s32 value))
BLOOD(u64, net_transport_send, (void *socket, u32 stream, const u8 *at, u64 n, u64 player, u32 to))
BLOOD(u64, net_transport_take, (void *socket, u32 stream, u8 *to, u64 room, u32 peek, From *from))
BLOOD(void *, net_transport_accept, (void *socket, From *from))
BLOOD(u32, net_transport_peer, (void *socket, u32 stream, From *from))
BLOOD(u32, net_p2p_ask, (u32 what))
BLOOD(void, net_p2p_relay, (u64 player, u32 one))
BLOOD(s32, net_p2p_send, (const void *at, u32 n, u64 player))
BLOOD(s32, net_p2p_take, (u32 channel, void *to, u32 room, u32 *address, u16 *port))
BLOOD(s32, net_p2p_keys, (u16 port, u64 command, void *record))

enum { OwnPort, Protected, What, UdpPort, Connected };
enum { TakePort, Join, Wait, End, Protect, Shut };
u64 Player(u32 address, u16 port) { return address | u64(port) << 32; }
} // namespace

namespace Core::Net::P2P {
static_assert(sizeof(Readiness) == 48 && sizeof(ReadinessFlag) == 24);

static u64 Player(const Endpoint &e) {
    const auto *in = reinterpret_cast<const sockaddr_in *>(&e.addr);
    return ::Player(in->sin_addr.s_addr, in->sin_port);
}
static void Tell(const From &from, Endpoint *peer, u16 *port) {
    if (peer) {
        sockaddr_in in{};
        in.sin_family = AF_INET;
        in.sin_addr.s_addr = u32(from.player);
        in.sin_port = u16(from.player >> 32);
        *peer = Endpoint::FromSockaddr(reinterpret_cast<const sockaddr *>(&in), sizeof(in));
    }
    if (port) *port = u16(from.port);
}
static IoResult Result(u64 r) { return {size_t(u32(r)), Error(s32(r >> 32))}; }
static u32 Bits(Protection p) { return (p.crypto ? 1 : 0) | (p.signature ? 2 : 0); }
static Protection Of(u32 bits) { return {(bits & 1) != 0, (bits & 2) != 0}; }
// An owner whose pointer is Blood's address.
template <typename T> static std::shared_ptr<T> Owner(void *at, void (*end)(void *)) {
    return {std::shared_ptr<void>(at, end), static_cast<T *>(at)};
}
template <typename T> static std::shared_ptr<T> Borrowed(void *at) { return {std::shared_ptr<void>(), static_cast<T *>(at)}; }

Endpoint Endpoint::FromSockaddr(const sockaddr *sa, socklen_t len) {
    Endpoint e;
    std::memcpy(&e.addr, sa, std::min<size_t>(size_t(len), sizeof(e.addr)));
    return e;
}
Endpoint Endpoint::IPv4(const char *dotted, u16 port) {
    Endpoint e;
    auto *in = reinterpret_cast<sockaddr_in *>(&e.addr);
    in->sin_family = AF_INET;
    in->sin_port = htons(port);
    inet_pton(AF_INET, dotted, &in->sin_addr);
    return e;
}
socklen_t Endpoint::Length() const { return sizeof(sockaddr_in); }
u16 Endpoint::Port() const { return ntohs(reinterpret_cast<const sockaddr_in *>(&addr)->sin_port); }
bool Endpoint::operator<(const Endpoint &other) const { return Player(*this) < Player(other); }
bool Endpoint::operator==(const Endpoint &other) const { return Player(*this) == Player(other); }

void ReadinessFlag::Set(bool ready) {
    if (ready == ready_) return;
    ready_ = ready;
    if (ready) wake_.Signal();
    else wake_.Drain();
}

std::shared_ptr<DatagramSocket> Transport::CreateDatagram() {
    return std::shared_ptr<DatagramSocket>(new DatagramSocket(Borrowed<Transport>(this)));
}
std::shared_ptr<StreamSocket> Transport::CreateStream() {
    return std::shared_ptr<StreamSocket>(new StreamSocket(Borrowed<Transport>(this), nullptr));
}

// Blood's socket keeps its transport itself.
DatagramSocket::DatagramSocket(std::shared_ptr<Transport> transport) {
    void *at = net_transport_socket(transport.get(), 0, 0);
    binding_ = Owner<DatagramBinding>(at, [](void *s) { net_transport_socket(s, 0, 1); });
    readiness_ = Borrowed<Readiness>(net_transport_ready(at, 0));
}
DatagramSocket::~DatagramSocket() = default;
Error DatagramSocket::Bind(u16 port) { return Error(net_transport_do(binding_.get(), 0, TakePort, 0, port)); }
Error DatagramSocket::SetPeer(const Endpoint &peer, u16 port) { return Error(net_transport_do(binding_.get(), 0, Join, Player(peer), port)); }
void DatagramSocket::SetProtection(Protection p) { net_transport_do(binding_.get(), 0, Protect, 0, Bits(p)); }
IoResult DatagramSocket::SendTo(std::span<const u8> data, const Endpoint *to, u16 port, Protection extra) {
    return Result(net_transport_send(binding_.get(), 0, data.data(), data.size(), to ? Player(*to) : ~0ull, port | Bits(extra) << 16));
}
IoResult DatagramSocket::RecvFrom(std::span<u8> out, bool peek, Endpoint *from, u16 *port) {
    From f{};
    const auto r = Result(net_transport_take(binding_.get(), 0, out.data(), out.size(), peek, &f));
    if (r.error == Error::Ok) Tell(f, from, port);
    return r;
}
u32 DatagramSocket::Events() const { return net_transport_ask(binding_.get(), 0, What); }
u16 DatagramSocket::BoundVport() const { return u16(net_transport_ask(binding_.get(), 0, OwnPort)); }
u16 DatagramSocket::TransportPort() const { return u16(net_transport_ask(binding_.get(), 0, UdpPort)); }
bool DatagramSocket::GetPeer(Endpoint *peer, u16 *port) const {
    From f{};
    if (!net_transport_peer(binding_.get(), 0, &f)) return false;
    Tell(f, peer, port);
    return true;
}
Protection DatagramSocket::GetProtection() const { return Of(net_transport_ask(binding_.get(), 0, Protected)); }
void DatagramSocket::Close() { net_transport_do(binding_.get(), 0, Shut, 0, 0); }

// With `readiness` the first argument is a socket of Blood's that was accepted, else a transport.
StreamSocket::StreamSocket(std::shared_ptr<Transport> transport, std::shared_ptr<Readiness> readiness) {
    void *at = readiness ? static_cast<void *>(transport.get()) : net_transport_socket(transport.get(), 1, 0);
    connection_ = Owner<Connection>(at, [](void *s) { net_transport_socket(s, 1, 1); });
    readiness_ = Borrowed<Readiness>(net_transport_ready(at, 1));
}
StreamSocket::~StreamSocket() = default;
void StreamSocket::SetProtection(Protection p) { net_transport_do(connection_.get(), 1, Protect, 0, Bits(p)); }
Error StreamSocket::Bind(u16 port) { return Error(net_transport_do(connection_.get(), 1, TakePort, 0, port)); }
Error StreamSocket::Listen(int backlog) { return Error(net_transport_do(connection_.get(), 1, Wait, 0, backlog)); }
Error StreamSocket::Connect(const Endpoint &peer, u16 port) { return Error(net_transport_do(connection_.get(), 1, Join, Player(peer), port)); }
Error StreamSocket::ConnectResult() const { return Error(net_transport_ask(connection_.get(), 1, Connected)); }
std::shared_ptr<StreamSocket> StreamSocket::Accept(Endpoint *peer, u16 *port, Error *error) {
    From f{};
    void *at = net_transport_accept(connection_.get(), &f);
    *error = at ? Error::Ok : Error(s32(f.player));
    if (!at) return nullptr;
    Tell(f, peer, port);
    return std::shared_ptr<StreamSocket>(new StreamSocket(Borrowed<Transport>(at), Borrowed<Readiness>(net_transport_ready(at, 1))));
}
IoResult StreamSocket::Send(std::span<const u8> data) { return Result(net_transport_send(connection_.get(), 1, data.data(), data.size(), 0, 0)); }
IoResult StreamSocket::Recv(std::span<u8> out, bool peek) {
    return Result(net_transport_take(connection_.get(), 1, out.data(), out.size(), peek, nullptr));
}
Error StreamSocket::Shutdown(int how) { return Error(net_transport_do(connection_.get(), 1, End, 0, how)); }
void StreamSocket::Close() { net_transport_do(connection_.get(), 1, Shut, 0, 0); }
u32 StreamSocket::Events() const { return net_transport_ask(connection_.get(), 1, What); }
bool StreamSocket::GetPeer(Endpoint *peer, u16 *port) const {
    From f{};
    if (!net_transport_peer(connection_.get(), 1, &f)) return false;
    Tell(f, peer, port);
    return true;
}
u16 StreamSocket::BoundVport() const { return u16(net_transport_ask(connection_.get(), 1, OwnPort)); }
u16 StreamSocket::TransportPort() const { return u16(net_transport_ask(connection_.get(), 1, UdpPort)); }
Protection StreamSocket::GetProtection() const { return Of(net_transport_ask(connection_.get(), 1, Protected)); }
} // namespace Core::Net::P2P

namespace Libraries::Net {
namespace P2P = Core::Net::P2P;
std::shared_ptr<P2P::Keyring> GetP2PKeyring() {
    static const auto empty = std::make_shared<P2P::Keyring>();
    return empty;
}
int P2PKeyIoctl(P2P::Keyring &, u16 np_port, u64 cmd, void *data) { return net_p2p_keys(np_port, cmd, data); }
bool EnsureP2PTransport() { return net_p2p_ask(0) != 0; }
bool P2PTransportIsReady() { return net_p2p_ask(1) != 0; }
u16 GetP2PConfiguredPort() { return u16(net_p2p_ask(2)); }
u16 GetP2PBoundPort() { return u16(net_p2p_ask(3)); }
u16 GetP2PAdvertisedPort() { return u16(net_p2p_ask(4)); }
u32 GetP2PAdvertisedAddr() { return net_p2p_ask(5); }
void StopP2P() { net_p2p_ask(6); }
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
void bb_net_p2p_give(void *transport) {
    using Core::Net::P2P::Transport;
    if (!transport) return Core::Net::SetP2PTransport(AF_INET, nullptr);
    net_transport_hold(transport, 1);
    Core::Net::SetP2PTransport(AF_INET, Core::Net::P2P::Owner<Transport>(transport, [](void *t) { net_transport_hold(t, 0); }));
}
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
