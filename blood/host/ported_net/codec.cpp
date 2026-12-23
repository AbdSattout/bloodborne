// core/net/p2p_codec.cpp and core/net/p2p_crypto.cpp are net/codec.blood now. Keyring and FramingCodec stay as empty
// classes: there is one set of keys, and it is Blood's.
#include "port_net.h"
#include "core/net/p2p_codec.h"
namespace Core::Net::P2P {
BLOOD(void, net_codec_key_add, (u64 player, const KeyEntry *entry))
BLOOD(u32, net_codec_key_release, (u64 player, const P2PKey *key, u32 number))
BLOOD(void, net_codec_keys_remove, (u32 number))
BLOOD(void, net_codec_common_set, (u32 wildcard, const P2PKey *key))
BLOOD(u32, net_codec_common_get, (u32 wildcard, P2PKey *to))
BLOOD(void, net_codec_id_set, (const u8 *value))
BLOOD(u64, net_codec_read, (const u8 *at, u64 n, u64 player, u64 *content))
BLOOD(u64, net_codec_write, (u64 what, const u8 *content, u64 n, u64 player, u8 *to))
BLOOD(u64, net_codec_addresses, (u64 player))
static_assert(sizeof(KeyEntry) == 20 && sizeof(P2PKey) == 16);
constexpr size_t Room = 64; // CODEC_ROOM
static u64 Player(const Endpoint &e) {
    const auto *in = reinterpret_cast<const sockaddr_in *>(&e.addr);
    return e.Family() == AF_INET ? in->sin_addr.s_addr | u64(in->sin_port) << 32 : 0;
}

void Keyring::AddPeerKey(const Endpoint &peer, const KeyEntry &entry) { net_codec_key_add(Player(peer), &entry); }
bool Keyring::ReleasePeerKey(const Endpoint &peer, const P2PKey &key, u8 id) { return net_codec_key_release(Player(peer), &key, id); }
void Keyring::RemoveKeysWithId(u8 id) { net_codec_keys_remove(id); }
void Keyring::SetWildcardKey(std::optional<P2PKey> key) { net_codec_common_set(1, key ? &*key : nullptr); }
void Keyring::SetDefaultKey(std::optional<P2PKey> key) { net_codec_common_set(0, key ? &*key : nullptr); }
static std::optional<P2PKey> Common(u32 wildcard) {
    P2PKey key;
    return net_codec_common_get(wildcard, &key) ? std::optional{key} : std::nullopt;
}
std::optional<P2PKey> Keyring::GetWildcardKey() const { return Common(1); }
std::optional<P2PKey> Keyring::GetDefaultKey() const { return Common(0); }
// Only used for the argument of SetCommunicationId: the digest itself is made and kept in Blood.
std::array<u8, 4> DeriveCommunicationId(std::span<const u8, 16> value) {
    net_codec_id_set(value.data());
    return {};
}
void Keyring::SetCommunicationId(std::optional<CommunicationId> id) {
    if (!id) net_codec_id_set(nullptr); // else DeriveCommunicationId has set it
}

FramingCodec::FramingCodec(std::shared_ptr<Keyring> keyring, BroadcastObserver broadcast_observer)
    : keyring(std::move(keyring)), broadcast_observer(std::move(broadcast_observer)) {}
Codec::Decoded FramingCodec::Decode(std::span<const u8> packet, const Endpoint &from) {
    std::vector<u8> copy(packet.size() + Room);
    std::copy(packet.begin(), packet.end(), copy.begin());
    u64 content[2];
    const u64 r = net_codec_read(copy.data(), packet.size(), Player(from), content);
    if (r & 256 && broadcast_observer && reported_broadcasts.fetch_add(1) < MaxReportedBroadcasts) broadcast_observer(packet, from);
    Decoded out;
    out.kind = Kind(u8(r));
    if (out.kind == Kind::Invalid) return out;
    out.src_vport = u16(r >> 32);
    out.dst_vport = u16(r >> 48);
    const auto *at = reinterpret_cast<const u8 *>(content[0]);
    out.payload.assign(at, at + content[1]);
    return out;
}
static std::vector<u8> Write(Codec::Kind kind, u64 ports, std::span<const u8> content, const Endpoint &to, Protection p) {
    std::vector<u8> packet(content.size() + Room);
    packet.resize(net_codec_write(u64(kind) | (p.crypto ? 256 : 0) | (p.signature ? 512 : 0) | ports << 32, content.data(),
                                  content.size(), Player(to), packet.data()));
    return packet;
}
std::vector<u8> FramingCodec::EncodeStream(std::span<const u8> segment, const Endpoint &to, Protection protection) {
    return Write(Kind::Stream, 0, segment, to, protection);
}
std::vector<u8> FramingCodec::EncodeDatagram(u16 src_vport, u16 dst_vport, std::span<const u8> payload, const Endpoint &to,
                                             Protection protection) {
    return Write(Kind::Datagram, src_vport | u64(dst_vport) << 16, payload, to, protection);
}
std::vector<u8> FramingCodec::EncodeSignaling(std::span<const u8> data, const Endpoint &to) { return Write(Kind::Signaling, 0, data, to, {}); }
PseudoHeader FramingCodec::StreamPseudoHeader(const Endpoint &peer) {
    PseudoHeader both;
    const u64 r = net_codec_addresses(Player(peer));
    std::memcpy(both.local.data(), &r, 4);
    std::memcpy(both.remote.data(), reinterpret_cast<const u8 *>(&r) + 4, 4);
    return both;
}
} // namespace Core::Net::P2P
