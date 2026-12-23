// host/ported_net/score.cpp beside the original in one DLL: the two functions that both define have other names here.
// Blood's ports come through `glue_give` (client_glue.cpp).
#define OnScoreReply OnScoreReplyOfBlood
#define RegisterLib RegisterLibOfBlood
#include "../../host/ported_net/score.cpp"
namespace {
using Libraries::Np::NpHandler;
struct Door {
    friend auto Reply(Door);
};
template <auto M> struct OpenDoor {
    friend auto Reply(Door) { return M; }
};
template struct OpenDoor<&NpHandler::OnScoreReplyOfBlood>;
} // namespace
void GlueScoreReply(s32 user, ShadNet::CommandType command, u64 number, ShadNet::ErrorType error, const std::vector<u8> &body) {
    (NpHandler::GetInstance().*Reply(Door{}))(user, command, number, error, body);
}
void GlueScoreRegister() { Libraries::Np::NpScore::RegisterLibOfBlood(nullptr); }
