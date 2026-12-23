// The router (UPnP), which is C++ still: net/net_upnp.cpp. net/pc.blood asks it.
#include "port_net.h"
#include "core/libraries/net/net_upnp.h"

using Libraries::Net::UPnPClient;
extern "C" void host_pc_upnp_map(u16 port) {
    auto &upnp = UPnPClient::Instance();
    upnp.Start(); // does nothing if the sign-in already did it
    upnp.MapPortAsync(port);
}
extern "C" void host_pc_upnp_unmap(u16 port) { UPnPClient::Instance().UnmapPort(port); }
extern "C" u32 host_pc_upnp_address() { return UPnPClient::Instance().GetExternalIp(); }
