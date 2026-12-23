// np/np_handler/ and what of np/ is not named in another file here are Blood now: net/handler.blood and its neighbours.
// Here: what Blood still asks of C++, and what the web API, which is C++, asks of the player who is signed in.
#include "port_net.h"
#include "common/elf_info.h"
#include "common/logging/log.h"
#include "core/emulator_settings.h"
#include "core/libraries/libs.h"
#include "core/libraries/net/net.h"
#include "core/libraries/net/net_upnp.h"
#include "core/libraries/np/np_handler/np_handler.h"
#include "shadnet/client.h"
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <new>
#include <string>
#include <tuple>

BLOOD(u64, net_handler_account, (s32 user))
BLOOD(void, net_handler_id, (s32 user, void *to))
BLOOD(u64, net_handler_bearer, (s32 user, char *to, u64 room))

extern "C" s32 host_handler_game(u32 what, u32 index, char *to, u64 room) {
    const auto &info = Common::ElfInfo::Instance();
    const auto &ids = info.GetNpCommIds();
    if (what == 3) return s32(ids.size());
    if (what == 2 && index >= ids.size()) return -1;
    const std::string s(what == 0 ? info.GameSerial() : what == 1 ? info.Title() : std::string_view(ids[index]));
    if (s.size() <= room) std::memcpy(to, s.data(), s.size());
    return s32(s.size());
}
extern "C" void host_handler_off() { EmulatorSettings.SetShadNetSessionDisabled(true); }
extern "C" void host_handler_router(u32 rooms, u32 start) {
    auto &upnp = Libraries::Net::UPnPClient::Instance();
    upnp.SetP2PFeaturesEnabled(rooms != 0);
    if (start) upnp.Start();
}
extern "C" u64 host_handler_echo() {
    using namespace Libraries::Net;
    const auto s = sceNetSocket("SceNpSignalingIoctl", ORBIS_NET_AF_INET, ORBIS_NET_SOCK_DGRAM_P2P, 0);
    if (s < 0) return u32(s) | 1ull << 32;
    u8 data[36]{};
    const u32 result = sceNetIoctl(s, 0xc02450ca, data);
    sceNetSocketClose(s);
    return result;
}
// Its header, which is the original's, keeps these private. An explicit instantiation may name them all the same.
struct Inside {
    friend auto Members(Inside);
};
template <auto... M> struct Open {
    friend auto Members(Inside) { return std::make_tuple(M...); }
};
using Libraries::Np::NpHandler;
template struct Open<&NpHandler::OnWebApiPushEvent, &NpHandler::m_mutex_clients, &NpHandler::m_np_ids,
                     &NpHandler::m_mutex_pending_invites, &NpHandler::m_pending_invites>;
template <class T> static void Make(T &t) { new (&t) T; }
// The fields are those of `client_web_api_event` in net/client.blood.
extern "C" void host_handler_push(const u8 *at, u64) {
    const auto number = [&] {
        u64 v;
        std::memcpy(&v, at, 8);
        at += 8;
        return v;
    };
    const auto text = [&] {
        const u64 n = number();
        const std::string s(reinterpret_cast<const char *>(at), n);
        at += n;
        return s;
    };
    ShadNet::NotifyWebApiPushEvent n;
    n.npServiceName = text();
    n.npServiceLabel = u32(number());
    n.dataType = text();
    n.data = text();
    n.fromNpid = text();
    n.toNpid = text();
    n.extdData.resize(number());
    for (auto &[key, value] : n.extdData) {
        key = text();
        value = text();
    }
    n.fromAccountId = number();
    n.toAccountId = number();
    // Of the class that is not there any more, what this function uses. The player's name does not change.
    auto &h = NpHandler::GetInstance();
    const auto [push, mutex, ids, invites_mutex, invites] = Members(Inside{});
    static const bool made = [&, mutex = mutex, ids = ids, invites_mutex = invites_mutex, invites = invites] {
        Make(h.*mutex);
        Make(h.*ids);
        Make(h.*invites_mutex);
        Make(h.*invites);
        net_handler_id(1, &(h.*ids)[1]);
        return true;
    }();
    (h.*push)(1, n);
}

namespace Libraries::Np {
// What is left of the class are the functions here, so it is never constructed.
NpHandler &NpHandler::GetInstance() {
    alignas(NpHandler) static u8 none[sizeof(NpHandler)];
    return *reinterpret_cast<NpHandler *>(none);
}
OrbisNpAccountId NpHandler::GetAccountId(s32 user) const { return net_handler_account(user); }
std::string NpHandler::GetBearerToken(s32 user) const {
    std::string s(net_handler_bearer(user, nullptr, 0), '\0');
    const u64 n = net_handler_bearer(user, s.data(), s.size());
    s.resize(n <= s.size() ? n : 0); // longer now: another session's
    return s;
}

namespace NpManager {
static std::map<std::string, std::function<void()>> g_callbacks;
static std::mutex g_callbacks_mutex;

void RegisterNpCallback(std::string key, std::function<void()> cb) {
    std::scoped_lock lk{g_callbacks_mutex};
#line 1201 "np_manager.cpp"
    LOG_DEBUG(Lib_NpManager, "registering callback processing for {}", key);
    g_callbacks.emplace(key, cb);
}
extern "C" void host_handler_run_callbacks() {
    std::scoped_lock lk{g_callbacks_mutex};
    for (auto &[key, cb] : g_callbacks) cb();
}
} // namespace NpManager

// The game gets its functions from net.imports(), and has none of those of the last four.
#define NONE(space) namespace space { void RegisterLib(Core::Loader::SymbolsResolver *) {} }
NONE(NpManager)
NONE(NpAuth)
NONE(NpCommon)
NONE(NpMatching2)
NONE(NpScore)
NONE(NpSignaling)
NONE(NpUtility)
NONE(NpPartner)
NONE(NpParty)
NONE(NpTus)
NONE(NpWebApi2)
} // namespace Libraries::Np
namespace Libraries {
NONE(Http2)
NONE(Ssl2)
} // namespace Libraries

namespace Libraries::Np::NpManager {
// Blood's loader calls `start` in net/all.blood instead.
void InitializeRuntime() {}
} // namespace Libraries::Np::NpManager
