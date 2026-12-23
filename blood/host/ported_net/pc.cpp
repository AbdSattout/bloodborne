// net/net_util.cpp, network/netctl.cpp and network/net_ctl_obj.cpp are net/pc.blood and net/netctl.blood now, and what of
// net/net_kernel.cpp is reached: the sockets' questions about this PC. The router stays in net/net_upnp.cpp.
#include "port_net.h"
#include "common/singleton.h"
#include "core/emulator_settings.h"
#include "core/libraries/net/net.h"
#include "core/libraries/net/net_kernel.h"
#include "core/libraries/net/net_upnp.h"
#include "core/libraries/net/net_util.h"
#include "core/libraries/network/netctl.h"
#include <cstring>

BLOOD(void, net_pc_get, (u32 which, char *to))
BLOOD(u32, net_pc_retrieve, (u32 which))
BLOOD(u32, net_pc_external, (u32 set, u32 address))
BLOOD(u32, net_pc_port, ())
BLOOD(void, net_pc_p2p, (u32 started, u32 port))
BLOOD(u32, net_pc_public, ())
BLOOD(u32, net_ctl_nat, (void *to))

// Of the facts (net/pc.blood) C++ still asks for the MAC and our own address.
enum : u32 { Mac = 0, Ip = 3 };

namespace NetUtil {
// The text of the last question, for each thread: the callers read it at once.
const std::string &NetUtilInternal::GetIp() const {
    static thread_local std::string text;
    char b[16];
    net_pc_get(Ip, b);
    return text = b;
}
bool NetUtilInternal::RetrieveIp() { return net_pc_retrieve(Ip) != 0; }
u32 NetUtilInternal::GetExternalIp() const { return net_pc_external(0, 0); }
void NetUtilInternal::SetExternalIp(u32 address) { net_pc_external(1, address); }
u32 NetUtilInternal::GetNatType() const { return 0; }
} // namespace NetUtil

namespace Libraries::NetCtl {
int PS4_SYSV_ABI sceNetCtlGetNatInfo(OrbisNetCtlNatInfo *info) { return int(net_ctl_nat(info)); }
// The game gets its functions from net.imports().
void RegisterLib(Core::Loader::SymbolsResolver *) {}
} // namespace Libraries::NetCtl

namespace Libraries::Net {
void InstallSystemHooks() {
    SetSystemHooks({
        .is_online = [] { return EmulatorSettings.IsConnectedToNetwork(); },
        .mac_address =
            [](std::array<u8, 6> *mac) {
                if (!net_pc_retrieve(Mac)) return false;
                char b[16];
                net_pc_get(Mac, b);
                std::memcpy(mac->data(), b, 6);
                return true;
            },
        .p2p_port = [] { return u16(net_pc_port()); },
        .p2p_started = [](u16 port) { net_pc_p2p(1, port); },
        .p2p_stopped = [](u16 port) { net_pc_p2p(0, port); },
        .public_addr = [] { return net_pc_public(); },
    });
}
} // namespace Libraries::Net

extern "C" void host_pc_upnp_map(u16 port) {
    auto &upnp = Libraries::Net::UPnPClient::Instance();
    upnp.Start(); // does nothing if the sign-in already did it
    upnp.MapPortAsync(port);
}
extern "C" void host_pc_upnp_unmap(u16 port) { Libraries::Net::UPnPClient::Instance().UnmapPort(port); }
extern "C" u32 host_pc_upnp_address() { return Libraries::Net::UPnPClient::Instance().GetExternalIp(); }
