// net/net_resolver.cpp is net/resolver.blood now.
#include "port_net.h"
#include "core/libraries/net/net_resolver.h"
#include "core/net/guest_net.h"

BLOOD(s32, net_resolver_new, ())
BLOOD(s32, net_resolver_destroy, (s32 id))
BLOOD(s32, net_resolver_abort, (s32 id, u32 flags))
BLOOD(s32, net_resolver_ntoa, (s32 id, const char *name, void *to, void *list, u32 flags))
BLOOD(s32, net_resolver_aton, (s32 id, const void *address, char *to, s32 room, u32 wait))
BLOOD(s32, net_resolver_status, (s32 id, s32 *to))

namespace Libraries::Net {
// The name was only kept.
s32 CreateResolver(std::string) { return net_resolver_new(); }
int DestroyResolver(s32 id) { return net_resolver_destroy(id); }
int AbortResolver(s32 id, u32 flags) { return net_resolver_abort(id, flags); }
s32 ResolverStartNtoa(s32 id, const char *name, ResolverOutput to, bool async, bool no_literal) {
    return net_resolver_ntoa(id, name, to.addr, to.info, (async ? 1 : 0) | (no_literal ? 2 : 0));
}
s32 ResolverStartAton(s32 id, const OrbisNetInAddr *address, char *to, s32 room, bool async) {
    return net_resolver_aton(id, address, to, room, async ? 0 : 1);
}
int ResolverGetError(s32 id, s32 *status) { return net_resolver_status(id, status); }
// It is the same setting for all: Blood reads it itself.
void SetResolverOnlineCheck(std::function<bool()>) {}
} // namespace Libraries::Net

// The numbers of all net objects are given out in core/net/guest_net.cpp.
extern "C" s32 host_resolver_number() {
    const auto r = Core::Net::ReserveExternalId();
    return r.error == Core::Net::Host::Error::Ok ? s32(r.value) : -s32(r.error);
}
extern "C" void host_resolver_number_free(s32 id) { Core::Net::ReleaseExternalId(id); }
extern "C" void host_resolver_number_done(s32 id, u32 hangup) { Core::Net::SignalExternal(id, hangup != 0); }
