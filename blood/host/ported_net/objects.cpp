// The sockets between players for net/objects_socket.blood (`PeerSock` there says what each function does), as long as
// their transport is C++.
#include "port_net.h"
#include "core/libraries/net/net_p2p.h"
#include "core/libraries/net/net_p2p_ioctl.h"
#include "core/net/guest_net.h"
#include "core/net/p2p_codec.h"
#include "core/net/p2p_transport.h"

using namespace Core::Net;
using Host::Error;

namespace {
struct Peer {
    std::shared_ptr<P2P::DatagramSocket> datagram;
    std::shared_ptr<P2P::StreamSocket> stream;
    const P2P::Readiness &Handles() const { return stream ? stream->Handles() : datagram->Handles(); }
};
std::mutex transports_mutex;
std::shared_ptr<P2P::Transport> transports[2];

Peer *Give(Peer peer, u64 *handles, u32 *error) {
    const auto &h = peer.Handles();
    if (!h.readable.Valid() || !h.writable.Valid()) {
        *error = u32(Error::NoBufs);
        return nullptr;
    }
    handles[0] = h.readable.PollHandle();
    handles[1] = h.writable.PollHandle();
    *error = 0;
    return new Peer(std::move(peer));
}
void Tell(const P2P::Endpoint &from, sockaddr_storage *address) { *address = from.addr; }
s64 Result(const P2P::IoResult &io) { return io.error == Error::Ok ? s64(io.bytes) : -s64(io.error); }
} // namespace

namespace Core::Net {
void SetP2PTransport(int family, std::shared_ptr<P2P::Transport> transport) {
    std::scoped_lock lock{transports_mutex};
    transports[family == AF_INET6].swap(transport);
}
} // namespace Core::Net

extern "C" {
u32 host_p2p_start() { return Libraries::Net::EnsureP2PTransport(); }
u32 host_p2p_ports() { return u32(Libraries::Net::GetP2PBoundPort()) << 16 | Libraries::Net::GetP2PConfiguredPort(); }
u32 host_p2p_keys(u64 command, void *data) {
    using namespace Libraries::Net;
    return P2PKeyIoctl(*GetP2PKeyring(), htons(GetP2PBoundPort()), command, data);
}
Peer *host_p2p_new(s32 family, u32 stream, u64 *handles, u32 *error) {
    std::shared_ptr<P2P::Transport> transport;
    {
        std::scoped_lock lock{transports_mutex};
        transport = transports[family == AF_INET6];
    }
    if (!transport) {
        *error = u32(Error::NetDown);
        return nullptr;
    }
    return Give(stream ? Peer{nullptr, transport->CreateStream()} : Peer{transport->CreateDatagram(), nullptr}, handles, error);
}
void host_p2p_end(Peer *p) {
    p->stream ? p->stream->Close() : p->datagram->Close();
    delete p;
}
u32 host_p2p_events(Peer *p) { return p->stream ? p->stream->Events() : p->datagram->Events(); }
void host_p2p_protect(Peer *p, u32 how) {
    const P2P::Protection protection{(how & 1) != 0, (how & 2) != 0};
    p->stream ? p->stream->SetProtection(protection) : p->datagram->SetProtection(protection);
}
u32 host_p2p_protection(Peer *p) {
    const auto protection = p->stream ? p->stream->GetProtection() : p->datagram->GetProtection();
    return protection.crypto | protection.signature << 1;
}
u32 host_p2p_bind(Peer *p, u32 port) { return u32(p->stream ? p->stream->Bind(u16(port)) : p->datagram->Bind(u16(port))); }
u32 host_p2p_listen(Peer *p, s32 waiting) { return u32(p->stream->Listen(waiting)); }
u32 host_p2p_connect(Peer *p, const sockaddr_storage *address, u32 port) {
    const P2P::Endpoint peer{*address};
    return u32(p->stream ? p->stream->Connect(peer, u16(port)) : p->datagram->SetPeer(peer, u16(port)));
}
u32 host_p2p_connected(Peer *p) { return u32(p->stream->ConnectResult()); }
Peer *host_p2p_accept(Peer *p, sockaddr_storage *address, u32 *port, u64 *handles, u32 *error) {
    P2P::Endpoint from;
    u16 vport = 0;
    Error e = Error::Ok;
    auto child = p->stream->Accept(&from, &vport, &e);
    if (!child) {
        *error = u32(e);
        return nullptr;
    }
    Tell(from, address);
    *port = vport;
    return Give({nullptr, std::move(child)}, handles, error);
}
s64 host_p2p_send(Peer *p, const u8 *at, u64 n, const sockaddr_storage *address, u32 port, u32 how) {
    if (p->stream) return Result(p->stream->Send({at, n}));
    P2P::Endpoint to;
    if (address) to.addr = *address;
    return Result(p->datagram->SendTo({at, n}, address ? &to : nullptr, u16(port), {(how & 1) != 0, (how & 2) != 0}));
}
s64 host_p2p_recv(Peer *p, u8 *at, u64 n, u32 peek, sockaddr_storage *address, u32 *port) {
    P2P::Endpoint from;
    u16 vport = 0;
    const auto io = p->stream ? p->stream->Recv({at, n}, peek != 0) : p->datagram->RecvFrom({at, n}, peek != 0, address ? &from : nullptr, address ? &vport : nullptr);
    if (io.error == Error::Ok && address) {
        if (p->stream) p->stream->GetPeer(&from, &vport);
        Tell(from, address);
        *port = vport;
    }
    return Result(io);
}
u32 host_p2p_name(Peer *p) {
    return p->stream ? u32(p->stream->TransportPort()) << 16 | p->stream->BoundVport() : u32(p->datagram->TransportPort()) << 16 | p->datagram->BoundVport();
}
u32 host_p2p_peer(Peer *p, sockaddr_storage *address, u32 *port) {
    P2P::Endpoint peer;
    u16 vport = 0;
    if (!(p->stream ? p->stream->GetPeer(&peer, &vport) : p->datagram->GetPeer(&peer, &vport))) return 0;
    Tell(peer, address);
    *port = vport;
    return 1;
}
u32 host_p2p_shutdown(Peer *p, s32 how) { return u32(p->stream->Shutdown(how)); }

// For net_tests/: players of this computer only. With `start` 0 it ends. Returns the UDP port.
u32 host_p2p_local(u32 start) {
    std::shared_ptr<P2P::Transport> transport;
    if (start) {
        Error e;
        transport = P2P::Transport::Create(AF_INET, P2P::Endpoint::IPv4("127.0.0.1", 0), std::make_unique<P2P::FramingCodec>(std::make_shared<P2P::Keyring>()), {}, &e);
    }
    const u32 port = transport ? transport->BoundPort() : 0;
    SetP2PTransport(AF_INET, std::move(transport));
    return port;
}
}
