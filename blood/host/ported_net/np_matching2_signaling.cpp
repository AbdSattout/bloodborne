// CUT core/libraries/np/np_matching2/np_matching2_signaling.cpp: void* BuildSignalingGetPingInfoPayload(
#include "port_net.h"
#include "cut/np_matching2_signaling.cpp"
namespace Libraries::Np::NpMatching2 {
BLOOD(void *, rooms_answer_ping, (ContextObject *ctx, u64 room))
void *BuildSignalingGetPingInfoPayload(ContextObject &ctx, CallbackPayload &p, OrbisNpMatching2RoomId room) {
    p.Reset();
    p.ping_info_response.reset(static_cast<OrbisNpMatching2SignalingGetPingInfoResponse *>(rooms_answer_ping(&ctx, room)));
    return p.request_data = p.ping_info_response.get();
}
} // namespace Libraries::Np::NpMatching2
