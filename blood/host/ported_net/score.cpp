// np_score/np_score.cpp and np_handler/np_handler_score.cpp are net/score.blood now. Here is what Blood asks NpHandler
// while that is C++, and what NpHandler tells Blood. A request that waits is still in m_pending_score, so that NpHandler
// can fail all of a user's (FailPendingRequests); Blood's own block for it is in `dataOut`.
#include "port_net.h"
#include "common/assert.h"
#include "core/libraries/kernel/process.h"
#include "core/libraries/np/np_handler/np_handler.h"
#include "core/libraries/np/np_score/np_score.h"
#include <cstring>
#include <tuple>
namespace Libraries::Np {
BLOOD(u32, net_score_begin, (const void *table, s32 sdk))
BLOOD(u32, net_score_reply, (u64 asked, s32 user, u64 number, u16 command, u8 error, const u8 *body, u64 size))
BLOOD(u32, net_score_fail, (u64 asked, s32 result))

namespace {
// Its header, which is the original's, keeps these private. An explicit instantiation may name them all the same.
struct Inside {
    friend auto Members(Inside);
};
template <auto... M> struct Open {
    friend auto Members(Inside) { return std::make_tuple(M...); }
};
template struct Open<&NpHandler::m_mutex_clients, &NpHandler::m_clients, &NpHandler::m_mutex_pending_score,
                     &NpHandler::m_pending_score, &NpHandler::GetNpCommId>;

std::shared_ptr<ShadNet::ShadNetClient> Client(s32 user) {
    auto &h = NpHandler::GetInstance();
    const auto [mutex, clients, a, b, c] = Members(Inside{});
    std::lock_guard lock(h.*mutex);
    const auto it = (h.*clients).find(user);
    return it == (h.*clients).end() ? nullptr : it->second;
}
u32 State(s32 user) {
    const auto client = Client(user);
    return !client ? 0 : client->IsAuthenticated() ? 2 : 1;
}
u32 ComId(s32 label, u8 *to) {
    const std::string id = (NpHandler::GetInstance().*std::get<4>(Members(Inside{})))(label);
    if (!IsValidNpCommId(id)) return 0;
    std::memcpy(to, id.data(), 12);
    return 1;
}
s32 UserOf(const OrbisNpOnlineId *name) { return NpHandler::GetInstance().GetUserIdByOnlineId(*name); }
u64 Send(s32 user, u32 command, const u8 *body, u64 size, u64 asked) {
    auto &h = NpHandler::GetInstance();
    const auto [a, b, mutex, waiting, c] = Members(Inside{});
    // Held from before the packet goes until it is on the list: neither its reply nor the end of the connection can
    // miss it. (The original adds it afterwards.)
    std::lock_guard lock(h.*mutex);
    const auto client = Client(user);
    if (!client) return 0;
    const u64 number = client->SubmitRequest(ShadNet::CommandType(command), {body, body + size});
    typename std::remove_reference_t<decltype(h.*waiting)>::mapped_type one;
    one.cmd = ShadNet::CommandType(command);
    one.user_id = user;
    one.dataOut = reinterpret_cast<void *>(asked);
    // FailPendingRequests gives it a result and lets go of it; a reply lets go of it without one.
    one.req = {new NpScore::ScoreRequestCtx, [asked](NpScore::ScoreRequestCtx *r) {
                   if (r->result) net_score_fail(asked, *r->result);
                   delete r;
               }};
    return (h.*waiting).emplace(number, std::move(one)).second ? number : 0;
}
} // namespace

void NpHandler::OnScoreReply(s32 user_id, ShadNet::CommandType cmd, u64 pkt_id, ShadNet::ErrorType error, const std::vector<u8> &body) {
    u64 asked = 0;
    {
        std::lock_guard lock(m_mutex_pending_score);
        if (const auto it = m_pending_score.find(pkt_id); it != m_pending_score.end()) {
            asked = reinterpret_cast<u64>(it->second.dataOut);
            m_pending_score.erase(it);
        }
    }
    net_score_reply(asked, user_id, pkt_id, u16(cmd), u8(error), body.data(), body.size());
}

namespace NpScore {
/// The game's functions are not registered: Blood's loader has them (net.imports()).
void RegisterLib(Core::Loader::SymbolsResolver *) {
    static const void *const table[] = {(void *)State, (void *)ComId, (void *)UserOf, (void *)Send};
    s32 sdk = -1;
    ASSERT_MSG(Libraries::Kernel::sceKernelGetCompiledSdkVersion(&sdk) == 0, "Failed to get compiled SDK version.");
    net_score_begin(table, sdk);
}
} // namespace NpScore
} // namespace Libraries::Np
