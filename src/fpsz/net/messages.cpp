#include "src/fpsz/net/messages.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "src/fpsz/sync/serialization.hpp"

namespace fpsz {

namespace {

std::vector<std::byte> withType(MessageType type, std::vector<std::byte> payload) {
    std::vector<std::byte> out;
    out.reserve(payload.size() + 1);
    out.push_back(static_cast<std::byte>(type));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

// The payload (everything after the leading type byte) as its own buffer, so the
// existing whole-buffer deserializers can decode it.
std::vector<std::byte> payloadOf(std::vector<std::byte> const& datagram, std::size_t header_bytes) {
    if (datagram.size() < header_bytes) throw std::runtime_error("net message: truncated");
    return std::vector<std::byte>(datagram.begin() + static_cast<std::ptrdiff_t>(header_bytes),
                                  datagram.end());
}

void requireType(std::vector<std::byte> const& datagram, MessageType want) {
    if (messageType(datagram) != want) throw std::runtime_error("net message: unexpected type");
}

}  // namespace

std::vector<std::byte> encodeHello() { return {static_cast<std::byte>(MessageType::k_hello)}; }

std::vector<std::byte> encodeWelcome(std::uint64_t agent_id, WorldState const& world) {
    std::vector<std::byte> payload(8);
    for (int i = 0; i < 8; ++i) {
        payload[i] = static_cast<std::byte>((agent_id >> (8 * i)) & 0xFFU);  // little-endian
    }
    std::vector<std::byte> const world_bytes = serializeWorldState(world);
    payload.insert(payload.end(), world_bytes.begin(), world_bytes.end());
    return withType(MessageType::k_welcome, std::move(payload));
}

std::vector<std::byte> encodeInputs(std::vector<PlayerInputState> const& inputs) {
    return withType(MessageType::k_inputs, serializePlayerInputs(inputs));
}

std::vector<std::byte> encodeSnapshot(WorldState const& world, SnapshotSections sections) {
    return withType(MessageType::k_snapshot, serializeWorldState(world, sections));
}

std::vector<std::byte> encodeSpawnRequest(SpawnRequestData const& request) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(request.suit)));
    auto const put_i64 = [&](std::int64_t v) {
        auto const u = static_cast<std::uint64_t>(v);
        for (int i = 0; i < 8; ++i) {
            payload.push_back(static_cast<std::byte>((u >> (8 * i)) & 0xFFU));  // little-endian
        }
    };
    put_i64(request.x_mm);
    put_i64(request.y_mm);
    return withType(MessageType::k_spawn_request, std::move(payload));
}

MessageType messageType(std::vector<std::byte> const& datagram) {
    if (datagram.empty()) throw std::runtime_error("net message: empty datagram");
    auto const raw = static_cast<std::uint8_t>(datagram[0]);
    if (raw < static_cast<std::uint8_t>(MessageType::k_hello) ||
        raw > static_cast<std::uint8_t>(MessageType::k_event_ack)) {
        throw std::runtime_error("net message: unknown type");
    }
    return static_cast<MessageType>(raw);
}

std::uint64_t decodeWelcomeAgentId(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_welcome);
    if (datagram.size() < 1 + 8) throw std::runtime_error("net message: truncated welcome");
    std::uint64_t id = 0;
    for (int i = 0; i < 8; ++i) {
        id |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(datagram[1 + i])) << (8 * i);
    }
    return id;
}

WorldState decodeWelcomeWorld(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_welcome);
    return deserializeWorldState(payloadOf(datagram, 1 + 8));
}

std::vector<PlayerInputState> decodeInputs(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_inputs);
    return deserializePlayerInputs(payloadOf(datagram, 1));
}

WorldState decodeSnapshot(std::vector<std::byte> const& datagram, SnapshotSections* sections_out) {
    requireType(datagram, MessageType::k_snapshot);
    return deserializeWorldState(payloadOf(datagram, 1), sections_out);
}

namespace {

// Shared by ping/pong: one type byte + an opaque little-endian i64 stamp.
std::vector<std::byte> encodeStamped(MessageType type, std::int64_t stamp) {
    std::vector<std::byte> payload(8);
    auto const u = static_cast<std::uint64_t>(stamp);
    for (int i = 0; i < 8; ++i) {
        payload[static_cast<std::size_t>(i)] = static_cast<std::byte>((u >> (8 * i)) & 0xFFU);
    }
    return withType(type, std::move(payload));
}

std::int64_t decodeStamped(std::vector<std::byte> const& datagram, MessageType want) {
    requireType(datagram, want);
    if (datagram.size() < 1 + 8) throw std::runtime_error("net message: truncated ping/pong");
    std::uint64_t u = 0;
    for (int i = 0; i < 8; ++i) {
        u |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(datagram[1 + i])) << (8 * i);
    }
    return static_cast<std::int64_t>(u);
}

}  // namespace

std::vector<std::byte> encodePing(std::int64_t stamp) {
    return encodeStamped(MessageType::k_ping, stamp);
}
std::vector<std::byte> encodePong(std::int64_t stamp) {
    return encodeStamped(MessageType::k_pong, stamp);
}
std::int64_t decodePing(std::vector<std::byte> const& datagram) {
    return decodeStamped(datagram, MessageType::k_ping);
}
std::int64_t decodePong(std::vector<std::byte> const& datagram) {
    return decodeStamped(datagram, MessageType::k_pong);
}

std::vector<std::byte> encodeSnapshotAck(std::int64_t tick_ns) {
    return encodeStamped(MessageType::k_snapshot_ack, tick_ns);
}
std::int64_t decodeSnapshotAck(std::vector<std::byte> const& datagram) {
    return decodeStamped(datagram, MessageType::k_snapshot_ack);
}

std::vector<std::byte> encodeDeltaSnapshot(std::int64_t base_tick_ns,
                                           std::vector<std::byte> const& delta) {
    // Same layout family as Welcome: type byte, an i64 header (the base tick),
    // then the payload (the byte-delta).
    std::vector<std::byte> payload(8);
    auto const u = static_cast<std::uint64_t>(base_tick_ns);
    for (int i = 0; i < 8; ++i) {
        payload[static_cast<std::size_t>(i)] = static_cast<std::byte>((u >> (8 * i)) & 0xFFU);
    }
    payload.insert(payload.end(), delta.begin(), delta.end());
    return withType(MessageType::k_delta_snapshot, std::move(payload));
}

std::int64_t decodeDeltaSnapshotBaseTick(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_delta_snapshot);
    if (datagram.size() < 1 + 8) throw std::runtime_error("net message: truncated delta snapshot");
    std::uint64_t u = 0;
    for (int i = 0; i < 8; ++i) {
        u |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(datagram[1 + i])) << (8 * i);
    }
    return static_cast<std::int64_t>(u);
}

std::vector<std::byte> decodeDeltaSnapshotDelta(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_delta_snapshot);
    return payloadOf(datagram, 1 + 8);
}

namespace {

// {r,g,b, effect_r,effect_g,effect_b, u8 name_len, name bytes} -- the shared
// body of player-info and roster entries. Name capped on encode; over-long
// lengths rejected on decode.
void putPlayerInfo(std::vector<std::byte>& out, PlayerInfoData const& info) {
    out.push_back(static_cast<std::byte>(info.color_r));
    out.push_back(static_cast<std::byte>(info.color_g));
    out.push_back(static_cast<std::byte>(info.color_b));
    out.push_back(static_cast<std::byte>(info.effect_r));
    out.push_back(static_cast<std::byte>(info.effect_g));
    out.push_back(static_cast<std::byte>(info.effect_b));
    std::size_t const len = std::min(info.name.size(), k_max_player_name_bytes);
    out.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(len)));
    for (std::size_t i = 0; i < len; ++i) {
        out.push_back(static_cast<std::byte>(info.name[i]));
    }
}

PlayerInfoData getPlayerInfo(std::vector<std::byte> const& bytes, std::size_t* pos) {
    auto const u8 = [&]() -> std::uint8_t {
        if (*pos >= bytes.size()) throw std::runtime_error("net message: truncated player info");
        return static_cast<std::uint8_t>(bytes[(*pos)++]);
    };
    PlayerInfoData info;
    info.color_r = u8();
    info.color_g = u8();
    info.color_b = u8();
    info.effect_r = u8();
    info.effect_g = u8();
    info.effect_b = u8();
    std::uint8_t const len = u8();
    if (len > k_max_player_name_bytes) throw std::runtime_error("net message: name too long");
    for (std::uint8_t i = 0; i < len; ++i) {
        info.name.push_back(static_cast<char>(u8()));
    }
    return info;
}

}  // namespace

std::vector<std::byte> encodePlayerInfo(PlayerInfoData const& info) {
    std::vector<std::byte> payload;
    putPlayerInfo(payload, info);
    return withType(MessageType::k_player_info, std::move(payload));
}

PlayerInfoData decodePlayerInfo(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_player_info);
    std::size_t pos = 1;
    return getPlayerInfo(datagram, &pos);
}

std::vector<std::byte> encodeRoster(std::vector<RosterEntryData> const& entries) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(
        static_cast<std::uint8_t>(std::min<std::size_t>(entries.size(), 255))));
    std::size_t count = 0;
    for (RosterEntryData const& entry : entries) {
        if (count++ == 255) break;
        auto const id = entry.agent_id;
        for (int i = 0; i < 8; ++i) {
            payload.push_back(static_cast<std::byte>((id >> (8 * i)) & 0xFFU));
        }
        putPlayerInfo(payload, entry.info);
    }
    return withType(MessageType::k_roster, std::move(payload));
}

std::vector<RosterEntryData> decodeRoster(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_roster);
    std::size_t pos = 1;
    auto const u8 = [&]() -> std::uint8_t {
        if (pos >= datagram.size()) throw std::runtime_error("net message: truncated roster");
        return static_cast<std::uint8_t>(datagram[pos++]);
    };
    std::uint8_t const count = u8();
    std::vector<RosterEntryData> entries;
    entries.reserve(count);
    for (std::uint8_t e = 0; e < count; ++e) {
        RosterEntryData entry;
        for (int i = 0; i < 8; ++i) {
            entry.agent_id |= static_cast<std::uint64_t>(u8()) << (8 * i);
        }
        entry.info = getPlayerInfo(datagram, &pos);
        entries.push_back(std::move(entry));
    }
    return entries;
}

namespace {

// Length-prefixed short string (shared by server info fields).
void putShortString(std::vector<std::byte>& out, std::string const& s, std::size_t cap) {
    std::size_t const len = std::min(s.size(), cap);
    out.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(len)));
    for (std::size_t i = 0; i < len; ++i) out.push_back(static_cast<std::byte>(s[i]));
}

std::string getShortString(std::vector<std::byte> const& bytes, std::size_t* pos, std::size_t cap) {
    auto const u8 = [&]() -> std::uint8_t {
        if (*pos >= bytes.size()) throw std::runtime_error("net message: truncated string");
        return static_cast<std::uint8_t>(bytes[(*pos)++]);
    };
    std::uint8_t const len = u8();
    if (len > cap) throw std::runtime_error("net message: string too long");
    std::string s;
    for (std::uint8_t i = 0; i < len; ++i) s.push_back(static_cast<char>(u8()));
    return s;
}

constexpr std::size_t k_max_map_name_bytes = 64;

}  // namespace

namespace {
void putU64le(std::vector<std::byte>& out, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFFU));
}
std::uint64_t getU64le(std::vector<std::byte> const& b, std::size_t* pos) {
    if (*pos + 8 > b.size()) throw std::runtime_error("net message: truncated stats");
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(b[(*pos)++])) << (8 * i);
    }
    return v;
}
}  // namespace

std::vector<std::byte> encodeStats(std::vector<ScoreEntryData> const& scores) {
    std::vector<std::byte> payload;
    // Cap at 255 rows -- one datagram, and far more than a prototype match has.
    std::uint8_t const count = static_cast<std::uint8_t>(std::min<std::size_t>(scores.size(), 255));
    payload.push_back(static_cast<std::byte>(count));
    for (std::uint8_t i = 0; i < count; ++i) {
        ScoreEntryData const& s = scores[i];
        putU64le(payload, s.agent_id);
        putU64le(payload, static_cast<std::uint64_t>(s.kills));
        putU64le(payload, static_cast<std::uint64_t>(s.deaths));
        putU64le(payload, static_cast<std::uint64_t>(s.damage_dealt));
        putU64le(payload, static_cast<std::uint64_t>(s.damage_taken));
        putU64le(payload, static_cast<std::uint64_t>(static_cast<std::uint32_t>(s.top_speed_mm_s)));
    }
    return withType(MessageType::k_stats, std::move(payload));
}

std::vector<ScoreEntryData> decodeStats(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_stats);
    std::size_t pos = 1;
    if (pos >= datagram.size()) throw std::runtime_error("net message: truncated stats");
    std::uint8_t const count = static_cast<std::uint8_t>(datagram[pos++]);
    std::vector<ScoreEntryData> scores;
    scores.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) {
        ScoreEntryData s;
        s.agent_id = getU64le(datagram, &pos);
        s.kills = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.deaths = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.damage_dealt = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.damage_taken = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.top_speed_mm_s =
            static_cast<std::int32_t>(static_cast<std::uint32_t>(getU64le(datagram, &pos)));
        scores.push_back(s);
    }
    return scores;
}

std::vector<std::byte> encodeServerInfoRequest() {
    return {static_cast<std::byte>(MessageType::k_server_info_request)};
}

std::vector<std::byte> encodeServerInfo(ServerInfoData const& info) {
    std::vector<std::byte> payload;
    putShortString(payload, info.server_name, k_max_player_name_bytes);
    putShortString(payload, info.map_name, k_max_map_name_bytes);
    payload.push_back(static_cast<std::byte>(info.player_count));
    payload.push_back(static_cast<std::byte>(info.max_players));
    return withType(MessageType::k_server_info, std::move(payload));
}

ServerInfoData decodeServerInfo(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_server_info);
    std::size_t pos = 1;
    ServerInfoData info;
    info.server_name = getShortString(datagram, &pos, k_max_player_name_bytes);
    info.map_name = getShortString(datagram, &pos, k_max_map_name_bytes);
    if (pos + 2 > datagram.size()) throw std::runtime_error("net message: truncated server info");
    info.player_count = static_cast<std::uint8_t>(datagram[pos]);
    info.max_players = static_cast<std::uint8_t>(datagram[pos + 1]);
    return info;
}

std::vector<std::byte> encodeSessionInfo(MovementConstraint const& constraint) {
    return withType(MessageType::k_session_info, serializeMovementConstraint(constraint));
}

MovementConstraint decodeSessionInfo(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_session_info);
    return deserializeMovementConstraint(payloadOf(datagram, 1));
}

std::vector<std::byte> encodeHitConfirm(std::uint64_t target_agent) {
    return encodeStamped(MessageType::k_hit_confirm, static_cast<std::int64_t>(target_agent));
}

std::uint64_t decodeHitConfirm(std::vector<std::byte> const& datagram) {
    return static_cast<std::uint64_t>(decodeStamped(datagram, MessageType::k_hit_confirm));
}

namespace {

// {i64 x, i64 y, i32 dir_x_milli, i32 dir_y_milli, u8 suit} -- the shared body
// of a spawn marker, mirroring putPlayerInfo/getPlayerInfo above.
void putSpawnMarker(std::vector<std::byte>& out, SpawnMarkerData const& m) {
    putU64le(out, static_cast<std::uint64_t>(m.x_mm));
    putU64le(out, static_cast<std::uint64_t>(m.y_mm));
    for (int i = 0; i < 4; ++i) {
        out.push_back(
            static_cast<std::byte>((static_cast<std::uint32_t>(m.dir_x_milli) >> (8 * i)) & 0xFFU));
    }
    for (int i = 0; i < 4; ++i) {
        out.push_back(
            static_cast<std::byte>((static_cast<std::uint32_t>(m.dir_y_milli) >> (8 * i)) & 0xFFU));
    }
    out.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(m.suit)));
    out.push_back(static_cast<std::byte>(m.spawning_now ? 1U : 0U));
}

SpawnMarkerData getSpawnMarker(std::vector<std::byte> const& bytes, std::size_t* pos) {
    SpawnMarkerData m;
    m.x_mm = static_cast<std::int64_t>(getU64le(bytes, pos));
    m.y_mm = static_cast<std::int64_t>(getU64le(bytes, pos));
    auto const get_i32 = [&]() -> std::int32_t {
        if (*pos + 4 > bytes.size())
            throw std::runtime_error("net message: truncated spawn marker");
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            v |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[(*pos)++])) << (8 * i);
        }
        return static_cast<std::int32_t>(v);
    };
    m.dir_x_milli = get_i32();
    m.dir_y_milli = get_i32();
    if (*pos + 2 > bytes.size()) throw std::runtime_error("net message: truncated spawn marker");
    m.suit = static_cast<SuitType>(static_cast<std::uint8_t>(bytes[(*pos)++]));
    m.spawning_now = static_cast<std::uint8_t>(bytes[(*pos)++]) != 0;
    return m;
}

}  // namespace

std::vector<std::byte> encodeSpawnMarker(SpawnMarkerData const& marker) {
    std::vector<std::byte> payload;
    putSpawnMarker(payload, marker);
    return withType(MessageType::k_spawn_marker, std::move(payload));
}

SpawnMarkerData decodeSpawnMarker(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_spawn_marker);
    std::size_t pos = 1;
    return getSpawnMarker(datagram, &pos);
}

std::vector<std::byte> encodeSpawnMarkers(std::vector<SpawnMarkerEntryData> const& entries) {
    std::vector<std::byte> payload;
    std::uint8_t const count =
        static_cast<std::uint8_t>(std::min<std::size_t>(entries.size(), 255));
    payload.push_back(static_cast<std::byte>(count));
    for (std::uint8_t i = 0; i < count; ++i) {
        putU64le(payload, entries[i].agent_id);
        putSpawnMarker(payload, entries[i].marker);
    }
    return withType(MessageType::k_spawn_markers, std::move(payload));
}

std::vector<SpawnMarkerEntryData> decodeSpawnMarkers(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_spawn_markers);
    std::size_t pos = 1;
    if (pos >= datagram.size()) throw std::runtime_error("net message: truncated spawn markers");
    std::uint8_t const count = static_cast<std::uint8_t>(datagram[pos++]);
    std::vector<SpawnMarkerEntryData> entries;
    entries.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) {
        SpawnMarkerEntryData entry;
        entry.agent_id = getU64le(datagram, &pos);
        entry.marker = getSpawnMarker(datagram, &pos);
        entries.push_back(entry);
    }
    return entries;
}

SpawnRequestData decodeSpawnRequest(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_spawn_request);
    if (datagram.size() < 1 + 1 + 8 + 8) throw std::runtime_error("net message: truncated spawn");
    SpawnRequestData request;
    request.suit = static_cast<SuitType>(static_cast<std::uint8_t>(datagram[1]));
    auto const get_i64 = [&](std::size_t offset) {
        std::uint64_t u = 0;
        for (int i = 0; i < 8; ++i) {
            u |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(datagram[offset + i]))
                 << (8 * i);
        }
        return static_cast<std::int64_t>(u);
    };
    request.x_mm = get_i64(2);
    request.y_mm = get_i64(2 + 8);
    return request;
}

}  // namespace fpsz
