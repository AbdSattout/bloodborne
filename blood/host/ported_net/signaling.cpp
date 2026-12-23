// What net/signaling.blood needs of the online side that is still C++.
#include "port_net.h"
#include "signaling_world.h"
extern "C" const void* host_net_signaling_world() {
    static const BbSignalingWorld::SignalingWorld world;
    return &world;
}
