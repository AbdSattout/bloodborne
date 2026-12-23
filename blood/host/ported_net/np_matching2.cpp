// np_matching2.cpp, np_matching2_internal.cpp, np_matching2_mm.cpp and np_matching2_signaling.cpp are net/rooms.blood,
// net/room_contexts.blood, net/room_requests.blood and net/room_answers.blood now. What is left is where they meet the
// client, the signaling and the transport in C++.
#include "port_net.h"
#include "core/emulator_settings.h"
#include "core/libraries/net/net.h"
#include "core/libraries/net/net_p2p.h"
#include "core/libraries/net/net_upnp.h"
#include "core/libraries/np/np_common.h"
#include "core/libraries/np/np_handler/np_handler.h"
#include "core/libraries/np/np_matching2/np_matching2_internal.h"
#include "core/libraries/np/np_matching2/np_matching2_mm.h"
#include "core/libraries/np/np_matching2/np_matching2_signaling.h"
#include "core/libraries/np/np_signaling/np_signaling_transport.h"
#include "core/libraries/np/signaling_handler.h"
#include "shadnet.pb.h"
#include "shadnet/client.h"

namespace Libraries::Np::NpMatching2 {
namespace Transport = NpSignaling::Transport;
BLOOD(ContextObject *, rooms_context, (u32 id))
BLOOD(void, rooms_release, (ContextObject *))
BLOOD(void, rooms_signaling, (ContextObject *, u64 room, u32 member, u32 event, u32 error))
BLOOD(void, rooms_server, (u32 on, u32 address, u32 port))
BLOOD(u32, rooms_address, (const char *ip))
BLOOD(void, rooms_reply, (u32 command, u64 number, u32 error, const u8 *body, u64 bytes))
BLOOD(void, rooms_event, (const char *message, u64 bytes))
BLOOD(void, rooms_message, (u32 context, u64 room))
BLOOD(u32, rooms_where_is, (const char *name, u64 bytes, u32 *address, u16 *port))

// Blood has the game's functions.
void RegisterLib(Core::Loader::SymbolsResolver *) {}

std::shared_ptr<ContextObject> ContextManager::Get(OrbisNpMatching2ContextId id) {
    auto *ctx = rooms_context(id);
    return ctx ? std::shared_ptr<ContextObject>(ctx, [](ContextObject *c) { rooms_release(c); }) : nullptr;
}
void QueueMatching2SignalingEvent(ContextObject &ctx, OrbisNpMatching2RoomId room, OrbisNpMatching2RoomMemberId member, OrbisNpMatching2Event event, s32 error) {
    rooms_signaling(&ctx, room, member, u32(event), u32(error));
}
void OnMatchingReply(ShadNet::CommandType command, u64 number, ShadNet::ErrorType error, const std::vector<u8> &body) {
    rooms_reply(u32(command), number, u32(error), body.data(), body.size());
}

static std::mutex client_mutex;
static std::shared_ptr<ShadNet::ShadNetClient> the_client;
static std::shared_ptr<ShadNet::ShadNetClient> client_now() {
    std::lock_guard lock(client_mutex);
    return the_client;
}
// This PC's address in the network through which it reaches the server.
static u32 local_address() {
    const auto c = client_now();
    return c ? c->GetAddrLocal() : 0;
}
static bool where_is(std::string_view name, u32 *address, u16 *port) { return rooms_where_is(name.data(), name.size(), address, port); }

static void room_event(const ShadNet::NotifyRoomEvent &n) {
    shadnet::NotifyRoomEvent m;
    m.set_ctx_id(n.ctx_id); m.set_room_id(n.room_id); m.set_event(n.event); m.set_event_cause(n.event_cause); m.set_error_code(n.error_code);
    m.set_flags(n.flags); m.set_has_passwd_mask(n.has_passwd_mask); m.set_passwd_slot_mask(n.passwd_slot_mask);
    auto &p = *m.mutable_member();
    p.set_npid(n.member_npid); p.set_account_id(n.member_account_id); p.set_platform(n.member_platform); p.set_member_id(n.member_id);
    p.set_team_id(n.member_team_id); p.set_is_owner(n.member_is_owner); p.set_join_date(n.member_join_date); p.set_nat_type(n.member_nat_type);
    p.set_flag_attr(n.member_flag_attr); p.set_group_id(n.member_group_id); p.set_addr(n.member_addr); p.set_port(n.member_port);
    const auto add = [](const ShadNet::MatchingBinAttr &a, shadnet::MatchingBinAttr *to) {
        to->set_attr_id(a.attr_id); to->set_update_date(a.update_date); to->set_update_member_id(a.update_member_id);
        to->set_data(a.data.data(), a.data.size());
    };
    for (const auto &a : n.member_bin_attrs) add(a, p.add_bin_attrs_internal());
    for (const auto &a : n.bin_attrs) add(a, m.add_bin_attrs());
    const auto b = m.SerializeAsString();
    rooms_event(b.data(), b.size());
}

// The user signed in or, with no client, out.
void SetMmShadNetClient(std::shared_ptr<ShadNet::ShadNetClient> client, std::string_view host, u16 tcp_port) {
    {
        std::lock_guard lock(client_mutex);
        the_client = client;
    }
    const bool on = client && client->IsMatching2Enabled();
    u32 address = client ? client->GetAddrServer() : 0;
    if (!address) address = rooms_address(std::string(host).c_str());
    const u16 port = on ? Libraries::Net::sceNetHtons(u16(tcp_port + 1)) : 0;
    rooms_server(on, address, port);
    Net::UPnPClient::Instance().SetP2PFeaturesEnabled(on);
    Transport::SetTransportHooks(!client ? Transport::TransportHooks{} : Transport::TransportHooks{
        .signaling_send = Net::P2PSignalingSendTo,
        .signaling_recv = Net::P2PSignalingRecvFrom,
        .control_send = Net::P2PControlSendTo,
        .control_recv = Net::P2PControlRecvFrom,
        .transport_ready = Net::P2PTransportIsReady,
        .configured_port = Net::GetP2PAdvertisedPort,
        .advertised_addr = Net::GetP2PAdvertisedAddr,
        .ensure_transport = Net::EnsureP2PTransport,
        .local_addr = local_address,
    });
    Transport::SetPeerResolver(on ? where_is : nullptr);
    Transport::SetMatching2Enabled(on);
    Transport::SetMmServerEndpoint(client ? address : 0, port);
    Net::SetP2PRelayServer(client ? address : 0, port);
    if (!on) SignalingHandler::Stop();
    if (!client) return;
    client->onRoomEvent = room_event;
    client->onRoomMessage = [](const ShadNet::NotifyRoomMessage &n) { rooms_message(n.ctx_id, n.room_id); };
    client->onSignalingHelper = [](const ShadNet::NotifySignalingHelper &n) {
        SignalingHandler::HandlePeerConnectRequest(n.npid, rooms_address(n.ip.c_str()), Libraries::Net::sceNetHtons(n.port));
    };
}

// What Blood asks of all this, in the order of the numbers in net/room_contexts.blood. The tests put theirs here.
#define ASK [](u64 a, u64 b, u64 c, u64 d) -> u64
#define CONTEXT (*reinterpret_cast<ContextObject *>(a))
static u64 (*calls[])(u64, u64, u64, u64) = {
    ASK { const auto client = client_now(); return client && client->IsAuthenticated(); },
    ASK { const auto client = client_now(); const auto *at = reinterpret_cast<const u8 *>(b); return client ? client->SubmitRequest(ShadNet::CommandType(a), {at, at + c}) : 0; },
    ASK { return ShadNet::ShadNetClient::OnReaderThread(); },
    ASK { return EmulatorSettings.IsConnectedToNetwork() && EmulatorSettings.IsShadNetEnabled(); },
    ASK { SignalingHandler::StartMatching2(CONTEXT); return 0; },
    ASK { SignalingHandler::StopMatching2(CONTEXT, b, s32(c)); return 0; },
    ASK { SignalingHandler::StopMatching2(CONTEXT, s32(b)); return 0; },
    ASK { SignalingHandler::StopMatching2Peer(s32(a)); return 0; },
    ASK { SignalingHandler::AddContextRef(); return 0; },
    ASK { SignalingHandler::ReleaseContextRef(); return 0; },
    ASK { return Transport::EnsureTransport(); },
    ASK { return Transport::LocalAddr(); },
    ASK { return u64(Transport::SignalingSendTo(reinterpret_cast<const void *>(a), u32(b), u32(c), u16(d))); },
    ASK { return u64(NpCommon::sceNpCreateThread(reinterpret_cast<Kernel::PthreadT *>(a), reinterpret_cast<NpCommon::NpThreadEntry>(b), nullptr, Kernel::ORBIS_KERNEL_PRIO_FIFO_DEFAULT, ORBIS_NP_MATCHING2_THREAD_STACK_SIZE_DEFAULT, 0, "SceNpMatching2Ex")); },
    ASK { return NpCommon::sceNpJoinThread(reinterpret_cast<Kernel::PthreadT>(a), nullptr); },
};
extern "C" __declspec(dllexport) void *host_rooms_calls() { return calls; }
} // namespace Libraries::Np::NpMatching2
