// Online play is Blood now: net/. What is still C++: the router (net_upnp.cpp, see pc.cpp here), and what bbnet_glue.cpp
// knows of the game, with the ids from its npbind.dat. Here: what net/handler.blood asks of the two, and what is left of
// the functions with which the original's files made themselves known.
#include "port_net.h"
#include "common/elf_info.h"
#include "core/libraries/libs.h"
#include "core/libraries/net/net_upnp.h"
#include <cstring>
#include <string>

extern "C" s32 host_handler_game(u32 what, u32 index, char *to, u64 room) {
    const auto &info = Common::ElfInfo::Instance();
    const auto &ids = info.GetNpCommIds();
    if (what == 3) return s32(ids.size());
    if (what == 2 && index >= ids.size()) return -1;
    const std::string s(what == 0 ? info.GameSerial() : what == 1 ? info.Title() : std::string_view(ids[index]));
    if (s.size() <= room) std::memcpy(to, s.data(), s.size());
    return s32(s.size());
}
extern "C" void host_handler_router(u32 rooms, u32 start) {
    auto &upnp = Libraries::Net::UPnPClient::Instance();
    upnp.SetP2PFeaturesEnabled(rooms != 0);
    if (start) upnp.Start();
}

// The game gets its functions from net.imports(), and has none of the libraries that are not in net/. Blood's loader calls
// `start` in net/all.blood.
#define NONE(space) namespace space { void RegisterLib(Core::Loader::SymbolsResolver *) {} }
namespace Libraries {
NONE(Net)
NONE(NetCtl)
NONE(Http)
NONE(Http2)
NONE(Ssl2)
namespace Net { void InstallSystemHooks() {} }
namespace Np {
NONE(NpAuth)
NONE(NpCommon)
NONE(NpManager)
NONE(NpMatching2)
NONE(NpPartner)
NONE(NpParty)
NONE(NpScore)
NONE(NpSignaling)
NONE(NpTus)
NONE(NpUtility)
NONE(NpWebApi)
NONE(NpWebApi2)
namespace NpManager { void InitializeRuntime() {} }
} // namespace Np
} // namespace Libraries
