// np/np_web_api/ and np/np_handler/np_handler_web_api.cpp are net/web_api.blood now. Here: what it asks of NpHandler, and
// the way of an event from there.
#include "port_net.h"
#include "core/emulator_settings.h"
#include "core/libraries/np/np_handler/np_handler.h"
#include "core/libraries/np/np_manager.h"
#include "core/libraries/np/np_web_api/np_web_api.h"
#include <algorithm>
#include <cstring>
#include <vector>

struct WebApiText { const char *at; u64 bytes; };
BLOOD(void, net_web_api_push, (s32 user, const WebApiText *texts, u64 n, u64 to_account))
BLOOD(void, net_web_api_run, ())

extern "C" u32 host_web_api_online() { return EmulatorSettings.IsShadNetEnabled(); }
extern "C" u64 host_web_api_token(s32 user, char *to, u64 room) {
    const std::string token = Libraries::Np::NpHandler::GetInstance().GetBearerToken(user);
    std::memcpy(to, token.data(), std::min<u64>(token.size(), room));
    return token.size();
}

namespace Libraries::Np {
void NpHandler::OnWebApiPushEvent(s32 user, const ShadNet::NotifyWebApiPushEvent &n) {
    std::vector<WebApiText> texts;
    const auto add = [&](const std::string &s) { texts.push_back({s.data(), s.size()}); };
    for (const auto *s : {&n.npServiceName, &n.dataType, &n.data, &n.fromNpid, &n.toNpid}) add(*s);
    for (const auto &[name, value] : n.extdData) { add(name); add(value); }
    net_web_api_push(user, texts.data(), texts.size(), n.toAccountId);
}
} // namespace Libraries::Np

namespace Libraries::Np::NpWebApi {
// The game gets its functions from net.imports().
void RegisterLib(Core::Loader::SymbolsResolver *) {
    NpManager::RegisterNpCallback("npwebapi_push", [] { net_web_api_run(); });
}
} // namespace Libraries::Np::NpWebApi
