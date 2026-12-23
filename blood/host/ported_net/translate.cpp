// core/libraries/net/net_translate.cpp and net_log.cpp are net/translate.blood and translate_log.blood now. The P2P
// transport's C++ still has these two in its log.
#include "port_net.h"
#include "core/libraries/net/net_log.h"
BLOOD(u64, net_errno_name, (int e, char *out, u64 room))
BLOOD(u64, net_sockaddr, (const Libraries::Net::OrbisNetSockaddr *addr, u32 len, char *out, u64 room))
namespace Libraries::Net {
std::string ErrnoName(int e) {
    char out[64];
    return {out, net_errno_name(e, out, sizeof(out))};
}
std::string FormatSockaddr(const OrbisNetSockaddr *addr, u32 len) {
    char out[512];
    return {out, net_sockaddr(addr, len, out, sizeof(out))};
}
} // namespace Libraries::Net
