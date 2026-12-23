// shadnet/server_probe.cpp is net/probe.blood now.
#include "port_net.h"
#include "shadnet/server_probe.h"
namespace ShadNet {
BLOOD(u64, net_probe, (const char *host, u16 port, u32 ms))
ProbeInfo ProbeServer(const std::string &host, u16 port, u32 timeout_ms) {
    const u64 r = net_probe(host.c_str(), port, timeout_ms);
    return {ProbeResult(u32(r)), u32(r >> 32)};
}
} // namespace ShadNet
