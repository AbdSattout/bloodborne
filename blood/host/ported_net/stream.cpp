// core/net/p2p_tcp.cpp is net/stream.blood now. TcpConnection stays a class whose object holds the address of Blood's
// connection, and copies of what its header's functions read.
#include "port_net.h"
#include <cstring>
#include <memory>
#include "core/net/p2p_tcp.h"
namespace Core::Net::P2P {
struct Words { u32 from, to, seq, ack, flags, window, mss, n; const u8 *at; };
BLOOD(u64, net_stream_new, (u64 addresses, u16 local_port, u16 remote_port, u32 first, u64 emit, void *owner))
BLOOD(void, net_stream_free, (u64 at))
BLOOD(void, net_stream_do, (u64 at, u32 what, s64 now))
BLOOD(u32, net_stream_read, (const u8 *at, u64 n, Words *to))
BLOOD(void, net_stream_segment, (u64 at, const Words *segment, u32 accept, s64 now))
BLOOD(u64, net_stream_move, (u64 at, u32 what, const u8 *bytes, u64 n, s64 now))
BLOOD(u64, net_stream_ask, (u64 at, u32 what))
BLOOD(u32, net_stream_refuse, (const Words *segment, u64 addresses, u8 *to))

static u64 Addresses(const PseudoHeader &p) {
    u64 both;
    std::memcpy(&both, p.local.data(), 4);
    std::memcpy(reinterpret_cast<u8 *>(&both) + 4, p.remote.data(), 4);
    return both;
}
static Words Of(const TcpSegment &s) {
    return {s.src_port, s.dst_port, s.seq, s.ack, s.flags, s.window, s.mss ? *s.mss : ~0u, u32(s.payload.size()), s.payload.data()};
}
static s64 Ns(Clock::time_point t) { return t.time_since_epoch().count(); }

std::optional<TcpSegment> ParseTcpSegment(std::span<const u8> bytes, const PseudoHeader *) {
    Words w;
    if (!net_stream_read(bytes.data(), bytes.size(), &w)) return std::nullopt;
    return TcpSegment{u16(w.from), u16(w.to), w.seq, w.ack, u8(w.flags), u16(w.window),
                      w.mss == ~0u ? std::nullopt : std::optional{u16(w.mss)}, {w.at, w.n}};
}
std::optional<std::vector<u8>> BuildResetFor(const PseudoHeader &pseudo, const TcpSegment &seg) {
    std::vector<u8> out(20);
    const Words w = Of(seg);
    return net_stream_refuse(&w, Addresses(pseudo), out.data()) ? std::optional{out} : std::nullopt;
}

// `rcv_offset_` is the address. The connection is freed with `emit_`, since the destructor is the compiler's.
static void Call(void *owner, const u8 *at, u64 n) { (*static_cast<TcpConnection::Emit *>(owner))({at, n}); }
#define AT rcv_offset_
#define AFTER()                                                                                                      \
    do {                                                                                                             \
        const u64 r = net_stream_ask(AT, 1);                                                                         \
        state_ = TcpState(u16(r)); error_ = Error(s32(r >> 32)); fin_received_ = (r >> 16 & 4) != 0;                 \
    } while (0)
TcpConnection::TcpConnection(const TcpConfig &config, const PseudoHeader &pseudo, u16 local_port, u16 remote_port, u32 iss, Emit emit)
    : config_(config), pseudo_(pseudo), local_port_(local_port), remote_port_(remote_port) {
    auto held = std::make_shared<Emit>(std::move(emit));
    AT = net_stream_new(Addresses(pseudo), local_port, remote_port, iss, u64(&Call), held.get());
    emit_ = [held, stream = std::shared_ptr<void>(reinterpret_cast<void *>(AT), [](void *at) { net_stream_free(u64(at)); })](std::span<const u8>) {};
}
void TcpConnection::Connect(Clock::time_point now) { net_stream_do(AT, 0, Ns(now)); AFTER(); }
void TcpConnection::OnTimer(Clock::time_point now) { net_stream_do(AT, 1, Ns(now)); AFTER(); }
void TcpConnection::Shutdown(Clock::time_point now) { net_stream_do(AT, 2, Ns(now)); AFTER(); }
void TcpConnection::Close(Clock::time_point now) { net_stream_do(AT, 3, Ns(now)); AFTER(); }
void TcpConnection::Abort() { net_stream_do(AT, 4, 0); AFTER(); }
void TcpConnection::AcceptSyn(const TcpSegment &syn, Clock::time_point now) { const Words w = Of(syn); net_stream_segment(AT, &w, 1, Ns(now)); AFTER(); }
void TcpConnection::OnSegment(const TcpSegment &seg, Clock::time_point now) { const Words w = Of(seg); net_stream_segment(AT, &w, 0, Ns(now)); AFTER(); }
std::optional<Clock::time_point> TcpConnection::NextDeadline() const {
    const s64 at = s64(net_stream_ask(AT, 0));
    return at == INT64_MAX ? std::nullopt : std::optional{Clock::time_point{Clock::duration{at}}};
}
TcpConnection::IoResult TcpConnection::Send(std::span<const u8> data, Clock::time_point now) {
    const u64 r = net_stream_move(AT, 0, data.data(), data.size(), Ns(now));
    AFTER();
    return {u32(r), Error(s32(r >> 32))};
}
TcpConnection::IoResult TcpConnection::Recv(std::span<u8> out, bool peek, Clock::time_point now) {
    const u64 r = net_stream_move(AT, peek ? 2 : 1, out.data(), out.size(), Ns(now));
    AFTER();
    return {u32(r), Error(s32(r >> 32))};
}
bool TcpConnection::Readable() const { return net_stream_ask(AT, 1) >> 16 & 1; }
bool TcpConnection::Writable() const { return net_stream_ask(AT, 1) >> 16 & 2; }
} // namespace Core::Net::P2P
