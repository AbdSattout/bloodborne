// The answers for the game's callbacks are net/room_answers.blood now. A Blood answer is one block: the payload holds it
// as the response it starts with, and frees it.
// CUT core/libraries/np/np_matching2/np_matching2_internal.cpp: void* BuildCreateJoinRoomPayload(ContextObject& ctx,
// CUT core/libraries/np/np_matching2/np_matching2_internal.cpp: void* BuildLeaveRoomPayload(
// CUT core/libraries/np/np_matching2/np_matching2_internal.cpp: void* BuildGetWorldInfoListPayload(
// CUT core/libraries/np/np_matching2/np_matching2_internal.cpp: void* BuildSearchRoomPayload(ContextObject& ctx,
#include "port_net.h"
#include "cut/np_matching2_internal.cpp"
namespace Libraries::Np::NpMatching2 {
BLOOD(void *, rooms_answer, (u32 kind, ContextObject *ctx, const char *message, u64 bytes))
template <class T> static void *answer(ContextObject &ctx, CallbackPayload &p, std::unique_ptr<T> CallbackPayload::*in, u32 kind, const auto &resp) {
    p.Reset();
    const auto b = resp.SerializeAsString();
    (p.*in).reset(static_cast<T *>(rooms_answer(kind, &ctx, b.data(), b.size())));
    return p.request_data = (p.*in).get();
}
void *BuildCreateJoinRoomPayload(ContextObject &ctx, CallbackPayload &p, const shadnet::CreateJoinRoomResponse &r) { return answer(ctx, p, &CallbackPayload::create_join_response, 0, r); }
void *BuildLeaveRoomPayload(ContextObject &ctx, CallbackPayload &p, const shadnet::LeaveRoomReply &r) { return answer(ctx, p, &CallbackPayload::leave_room_response, 1, r); }
void *BuildGetWorldInfoListPayload(ContextObject &ctx, CallbackPayload &p, const shadnet::GetWorldInfoListReply &r) { return answer(ctx, p, &CallbackPayload::world_info_response, 2, r); }
void *BuildSearchRoomPayload(ContextObject &ctx, CallbackPayload &p, const shadnet::SearchRoomReply &r) { return answer(ctx, p, &CallbackPayload::search_room_response, 3, r); }
} // namespace Libraries::Np::NpMatching2
