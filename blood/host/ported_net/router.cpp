// What is left in C++ of online play: the router (UPnP), net_upnp.cpp with miniupnpc. net/pc.blood asks it.
// CUT core/libraries/net/net_upnp.cpp: UPnPClient& UPnPClient::Instance() {
#include "core/libraries/net/net_upnp.h"
#include <cstdlib>
#include <cstring>

// BB_UPNP_URL is the address of the router's own description. With it nobody has to be looked for: no multicast, so that
// a test can have a router on 127.0.0.1, and a player one that does not answer to a search.
static UPNPDev *router_search(int delay, const char *interface, const char *socket, int port, int ipv6, unsigned char ttl, int *error) {
    const char *url = std::getenv("BB_UPNP_URL");
    if (!url || !url[0]) return upnpDiscover(delay, interface, socket, port, ipv6, ttl, error);
    const size_t n = std::strlen(url);
    auto *d = static_cast<UPNPDev *>(std::calloc(1, sizeof(UPNPDev) + n + 1));
    if (!d) return nullptr;
    std::memcpy(d->buffer, url, n);
    d->descURL = d->buffer;
    d->st = d->usn = d->buffer + n; // empty
    return d;
}
#define upnpDiscover router_search
#include "cut/net_upnp.cpp"

namespace Libraries::Net {
// Never destroyed: its threads may still run when the process ends, and the destructor would wait for them.
UPnPClient &UPnPClient::Instance() {
    static UPnPClient *const instance = new UPnPClient;
    return *instance;
}
} // namespace Libraries::Net

using Libraries::Net::UPnPClient;
/// Whether the server has rooms, without which no port is needed; `start` looks for the router.
extern "C" void host_router_start(u32 rooms, u32 start) {
    auto &upnp = UPnPClient::Instance();
    upnp.SetP2PFeaturesEnabled(rooms != 0);
    if (start) upnp.Start();
}
extern "C" void host_router_map(u16 port) {
    auto &upnp = UPnPClient::Instance();
    upnp.Start(); // does nothing if the sign-in already did it
    upnp.MapPortAsync(port);
}
/// Waits for the search, if it still runs.
extern "C" void host_router_unmap(u16 port) { UPnPClient::Instance().UnmapPort(port); }
extern "C" u32 host_router_address() { return UPnPClient::Instance().GetExternalIp(); }

// The original's files made their functions known here. The game has them from net.imports() now.
extern "C" void bbnet_register() {}
