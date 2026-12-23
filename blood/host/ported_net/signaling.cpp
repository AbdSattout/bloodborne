// signaling_handler.cpp, np_signaling.cpp and their _helpers, _state and _transport are net/signaling.blood and
// signaling_calls.blood now. Here is what the C++ that is left calls of them, and what they need of it.
#include "port_net.h"
#include "signaling_world.h"
#include "core/libraries/np/np_signaling/np_signaling.h"
#include "core/libraries/np/np_signaling/np_signaling_state.h"
#include "core/libraries/np/np_signaling/np_signaling_transport.h"
#include "core/libraries/np/signaling_handler.h"

extern "C" const void* host_net_signaling_world() {
    static const BbSignalingWorld::SignalingWorld world;
    return &world;
}

BLOOD(void, net_signaling_start, ())
BLOOD(void, net_signaling_stop, ())
BLOOD(void, net_signaling_add_user, ())
BLOOD(void, net_signaling_end_user, ())
BLOOD(void, net_signaling_wanted, (const char* name, u64 n, u32 addr, u16 port))
BLOOD(void, net_signaling_meet, (const void* ctx, u32 id, const char* owner))
BLOOD(void, net_signaling_leave, (u32 ctx_id, u64 room, s32 error))
BLOOD(void, net_signaling_leave_peer, (s32 transport))
BLOOD(void, net_signaling_hooks, (const void* hooks))
BLOOD(u64, net_signaling_server, (u32 what, u32 get, u64 value))
BLOOD(s32, net_signaling_send, (const void* data, u32 n, u32 addr, u16 port))
BLOOD(u32, net_signaling_ensure, ())
BLOOD(u32, net_signaling_local, ())
BLOOD(u32, net_signaling_ipv4, (const char* text, u64 n))

namespace Libraries::Np::SignalingHandler {
void Start() { net_signaling_start(); }
void Stop() { net_signaling_stop(); }
void AddContextRef() { net_signaling_add_user(); }
void ReleaseContextRef() { net_signaling_end_user(); }
void HandlePeerConnectRequest(std::string_view peer, u32 addr, u16 port) { net_signaling_wanted(peer.data(), peer.size(), addr, port); }
void StartMatching2(NpMatching2::ContextObject& ctx) {
    if (ctx.signaling_callback) {
        net_signaling_meet(&ctx, ctx.ctx_id, ctx.online_id.data);
    }
}
void StopMatching2(NpMatching2::ContextObject& ctx, NpMatching2::OrbisNpMatching2RoomId room_id, s32 error_code) {
    net_signaling_leave(ctx.ctx_id, room_id, error_code);
}
void StopMatching2(NpMatching2::ContextObject& ctx, s32 error_code) {
    std::vector<NpMatching2::OrbisNpMatching2RoomId> rooms;
    {
        auto cache = NpHandler::GetInstance().LockMatching2Cache(ctx.ctx_id);
        for (const auto& [id, room] : cache->rooms) {
            rooms.push_back(id);
        }
    }
    for (const auto id : rooms) {
        StopMatching2(ctx, id, error_code);
    }
}
void StopMatching2Peer(s32 transport_id) { net_signaling_leave_peer(transport_id); }
} // namespace Libraries::Np::SignalingHandler

namespace Libraries::Np::NpSignaling::Transport {
void SetTransportHooks(const TransportHooks& hooks) { net_signaling_hooks(&hooks); }
void SetPeerResolver(PeerResolver fn) { net_signaling_server(0, 0, reinterpret_cast<u64>(fn)); }
void SetMatching2Enabled(bool enabled) { net_signaling_server(1, 0, enabled); }
void SetMmServerEndpoint(u32 addr, u16 udp_port) { net_signaling_server(2, 0, addr | u64(udp_port) << 32); }
bool Matching2Enabled() { return net_signaling_server(1, 1, 0) != 0; }
u32 MmServerAddr() { return u32(net_signaling_server(2, 1, 0)); }
u16 MmServerUdpPort() { return u16(net_signaling_server(2, 1, 0) >> 32); }
int SignalingSendTo(const void* data, u32 len, u32 dest_addr, u16 dest_port) { return net_signaling_send(data, len, dest_addr, dest_port); }
bool EnsureTransport() { return net_signaling_ensure() != 0; }
u32 LocalAddr() { return net_signaling_local(); }
} // namespace Libraries::Np::NpSignaling::Transport

namespace Libraries::Np::NpSignaling {
u32 ParseIpv4Nbo(const std::string& dotted) { return net_signaling_ipv4(dotted.data(), dotted.size()); }
// The game gets these functions from Blood (net.imports()).
void RegisterLib(Core::Loader::SymbolsResolver*) {}
} // namespace Libraries::Np::NpSignaling
