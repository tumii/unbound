/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/messages.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/wire_time.hpp"
#include "src/unbound/sync/actions_batch.hpp"
#include "src/unbound/sync/controls_batch.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/suit_cap.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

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

/// \brief `mm` itself; throws std::runtime_error when its magnitude exceeds
///   `k_max_wire_coordinate_mm`.
std::int64_t checkedWireMm(std::int64_t const mm) {
    if (mm > k_max_wire_coordinate_mm || mm < -k_max_wire_coordinate_mm) {
        throw std::runtime_error("net message: coordinate out of range");
    }
    return mm;
}

/// \brief Appends `version` as u8 year, u8 week, u8 letter.
void putGameVersion(std::vector<std::byte>& out, GameVersion const version) {
    out.push_back(static_cast<std::byte>(version.year));
    out.push_back(static_cast<std::byte>(version.week));
    out.push_back(static_cast<std::byte>(version.letter));
}

/// \brief The GameVersion in bytes `pos..pos+2`, or nullopt when they do not form a valid one.
/// \pre `pos + 3 <= datagram.size()`.
std::optional<GameVersion> gameVersionAt(std::vector<std::byte> const& datagram,
                                         std::size_t const pos) {
    GameVersion const v{static_cast<std::uint8_t>(datagram[pos]),
                        static_cast<std::uint8_t>(datagram[pos + 1]),
                        static_cast<char>(datagram[pos + 2])};
    if (!isValidGameVersion(v)) return std::nullopt;
    return v;
}

void putU32le(std::vector<std::byte>& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFFU));
}
std::uint32_t getU32le(std::vector<std::byte> const& b, std::size_t* pos) {
    if (*pos + 4 > b.size()) throw std::runtime_error("net message: truncated overview");
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        v |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(b[(*pos)++])) << (8 * i);
    }
    return v;
}

// Length-prefixed short string (map, server and player names, chat texts).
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

std::vector<std::byte> encodeHello(GameVersion const version, std::uint32_t const nonce) {
    std::vector<std::byte> out{static_cast<std::byte>(MessageType::k_hello)};
    putGameVersion(out, version);
    putU32le(out, nonce);
    return out;
}

std::optional<GameVersion> decodeHelloVersion(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_hello);
    if (datagram.size() < 4) return std::nullopt;
    return gameVersionAt(datagram, 1);
}

std::optional<std::uint32_t> decodeHelloNonce(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_hello);
    if (datagram.size() < 8) return std::nullopt;
    std::size_t pos = 4;
    return getU32le(datagram, &pos);
}

std::vector<std::byte> encodeWelcome(std::uint64_t agent_id, WorldState const& world,
                                     std::uint32_t map_generation, std::uint32_t stream_epoch,
                                     std::uint64_t action_seq_floor, std::string const& map_name) {
    std::vector<std::byte> payload(8);
    for (int i = 0; i < 8; ++i) {
        payload[i] = static_cast<std::byte>((agent_id >> (8 * i)) & 0xFFU);  // little-endian
    }
    putU32le(payload, map_generation);
    putU32le(payload, stream_epoch);
    appendVarint(payload, action_seq_floor);
    putShortString(payload, map_name, k_max_map_name_bytes);
    WorldState reduced;
    reduced.tick = world.tick;
    reduced.next_deployable_id = world.next_deployable_id;
    reduced.rules = world.rules;
    reduced.flags = world.flags;
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id == agent_id) reduced.agents.push_back(agent);
    }
    std::vector<std::byte> const world_bytes =
        serializeWorldState(reduced,
                            SnapshotSections::k_loadouts | SnapshotSections::k_per_viewer |
                                SnapshotSections::k_expiry_ticks,
                            nullptr, agent_id);
    payload.insert(payload.end(), world_bytes.begin(), world_bytes.end());
    return withType(MessageType::k_welcome, std::move(payload));
}

std::vector<std::byte> encodeInputs(std::vector<PlayerControls> const& controls,
                                    std::span<AgentAction const> actions,
                                    std::uint32_t map_generation, UplinkAcks const& acks) {
    std::vector<std::byte> const batch = encodeControlsBatch(controls);
    std::vector<std::byte> out{static_cast<std::byte>(MessageType::k_inputs)};
    appendReliableAck(out, acks.reliable);
    appendVarint(out,
                 acks.snapshot_tick_ns
                     ? static_cast<std::uint64_t>(*acks.snapshot_tick_ns / k_physics_tick_ns) + 1
                     : 0);
    appendVarint(out, batch.size());
    out.insert(out.end(), batch.begin(), batch.end());
    std::vector<std::span<AgentAction const>> const runs = tickRuns(actions);
    std::size_t carried = runs.empty() ? 0 : runs.front().size();
    std::vector<std::byte> action_part = encodeActionsBatch(actions.first(carried), map_generation);
    for (std::size_t i = 1; i < runs.size(); ++i) {
        std::size_t const next = carried + runs[i].size();
        if (next > k_max_actions_per_inputs) break;
        std::vector<std::byte> candidate = encodeActionsBatch(actions.first(next), map_generation);
        if (out.size() + candidate.size() > k_max_whole_payload_bytes) break;
        carried = next;
        action_part = std::move(candidate);
    }
    out.insert(out.end(), action_part.begin(), action_part.end());
    return out;
}

std::vector<std::byte> encodeSnapshot(WorldState const& world, SnapshotSections sections,
                                      std::uint64_t actions_received) {
    return encodeSerializedSnapshot(serializeWorldState(world, sections), actions_received);
}

std::vector<std::byte> encodeSerializedSnapshot(std::vector<std::byte> const& world_bytes,
                                                std::uint64_t actions_received) {
    std::vector<std::byte> payload;
    payload.reserve(8 + world_bytes.size());
    for (int i = 0; i < 8; ++i) {
        payload.push_back(static_cast<std::byte>((actions_received >> (8 * i)) & 0xFFU));
    }
    payload.insert(payload.end(), world_bytes.begin(), world_bytes.end());
    return withType(MessageType::k_snapshot, std::move(payload));
}

std::vector<std::byte> encodeSpawnRequest(SpawnRequestData const& request) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(request.loadout.suit)));
    for (weapon::WeaponType const& weapon : request.loadout.weapons) {
        payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(weapon)));
    }
    auto const put_i64 = [&](std::int64_t v) {
        auto const u = static_cast<std::uint64_t>(v);
        for (int i = 0; i < 8; ++i) {
            payload.push_back(static_cast<std::byte>((u >> (8 * i)) & 0xFFU));  // little-endian
        }
    };
    put_i64(request.x_mm);
    put_i64(request.y_mm);
    auto const put_i32 = [&](std::int32_t v) {
        auto const u = static_cast<std::uint32_t>(v);
        for (int i = 0; i < 4; ++i) {
            payload.push_back(static_cast<std::byte>((u >> (8 * i)) & 0xFFU));  // little-endian
        }
    };
    put_i32(request.dir_x_milli);
    put_i32(request.dir_y_milli);
    payload.push_back(static_cast<std::byte>(request.reserve_only ? 1U : 0U));
    payload.push_back(static_cast<std::byte>(request.hold_until_release ? 1U : 0U));
    return withType(MessageType::k_spawn_request, std::move(payload));
}

MessageType messageType(std::vector<std::byte> const& datagram) {
    if (datagram.empty()) throw std::runtime_error("net message: empty datagram");
    auto const raw = static_cast<std::uint8_t>(datagram[0]);
    if (raw < static_cast<std::uint8_t>(MessageType::k_hello) ||
        raw >= static_cast<std::uint8_t>(MessageType::k_num_messages)) {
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
    if (datagram.size() < 1 + 8 + 4 + 4) throw std::runtime_error("net message: truncated welcome");
    std::size_t pos = 1 + 8 + 4 + 4;
    static_cast<void>(readVarint(datagram, pos));
    static_cast<void>(getShortString(datagram, &pos, k_max_map_name_bytes));
    WorldState world = deserializeWorldState(payloadOf(datagram, pos));
    if (!isWireTime(toNanos(world.tick))) {
        throw std::runtime_error("net message: welcome tick out of range");
    }
    return world;
}

std::uint32_t decodeWelcomeMapGeneration(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_welcome);
    if (datagram.size() < 1 + 8 + 4) throw std::runtime_error("net message: truncated welcome");
    std::size_t pos = 1 + 8;
    return getU32le(datagram, &pos);
}

std::uint32_t decodeWelcomeStreamEpoch(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_welcome);
    if (datagram.size() < 1 + 8 + 4 + 4) throw std::runtime_error("net message: truncated welcome");
    std::size_t pos = 1 + 8 + 4;
    return getU32le(datagram, &pos);
}

std::uint64_t decodeWelcomeActionSeqFloor(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_welcome);
    if (datagram.size() < 1 + 8 + 4 + 4) throw std::runtime_error("net message: truncated welcome");
    std::size_t pos = 1 + 8 + 4 + 4;
    return readVarint(datagram, pos);
}

std::string decodeWelcomeMapName(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_welcome);
    if (datagram.size() < 1 + 8 + 4 + 4) throw std::runtime_error("net message: truncated welcome");
    std::size_t pos = 1 + 8 + 4 + 4;
    static_cast<void>(readVarint(datagram, pos));
    return getShortString(datagram, &pos, k_max_map_name_bytes);
}

InputsMessage decodeInputsMessage(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_inputs);
    std::span<std::byte const> const bytes(datagram);
    std::size_t pos = 1;
    InputsMessage message;
    message.acks.reliable = readReliableAck(bytes, pos);
    if (std::uint64_t const snapshot_field = readVarint(bytes, pos); snapshot_field > 0) {
        constexpr std::int64_t k_max_ticks =
            std::numeric_limits<std::int64_t>::max() / k_physics_tick_ns;
        if (snapshot_field - 1 > static_cast<std::uint64_t>(k_max_ticks)) {
            throw std::runtime_error("net message: acked snapshot tick out of range");
        }
        message.acks.snapshot_tick_ns =
            static_cast<std::int64_t>(snapshot_field - 1) * k_physics_tick_ns;
    }
    std::uint64_t const controls_bytes = readVarint(bytes, pos);
    if (controls_bytes > bytes.size() - pos) {
        throw std::runtime_error("net message: inputs controls length exceeds bytes");
    }
    auto const length = static_cast<std::size_t>(controls_bytes);
    message.controls = decodeControlsBatch(bytes.subspan(pos, length));
    ActionsBatch batch = decodeActionsBatch(bytes.subspan(pos + length));
    message.map_generation = batch.map_generation;
    message.actions = std::move(batch.actions);
    return message;
}

std::vector<PlayerControls> decodeInputs(std::vector<std::byte> const& datagram) {
    return decodeInputsMessage(datagram).controls;
}

WorldState decodeSnapshot(std::vector<std::byte> const& datagram, SnapshotSections* sections_out,
                          std::optional<std::uint64_t>* owner_out) {
    requireType(datagram, MessageType::k_snapshot);
    return deserializeWorldState(payloadOf(datagram, 1 + 8), sections_out, nullptr, owner_out);
}

namespace {

/// \brief The little-endian u64 at byte `offset` of `datagram`; throws when it is cut short.
std::uint64_t u64At(std::vector<std::byte> const& datagram, std::size_t offset) {
    if (datagram.size() < offset + 8) throw std::runtime_error("net message: truncated");
    std::uint64_t u = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        u |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(datagram[offset + i])) << (8 * i);
    }
    return u;
}

}  // namespace

std::uint64_t decodeSnapshotActionsReceived(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_snapshot);
    return u64At(datagram, 1);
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
    std::int64_t const stamp = decodeStamped(datagram, MessageType::k_pong);
    if (!isWireTime(stamp)) throw std::runtime_error("net message: pong stamp out of range");
    return stamp;
}

namespace {

/// \brief The bytes of a k_snapshot_part header before index and count: type, flags, tick,
///   optional base difference, actions_received + 1.
void appendSnapshotPartHead(std::vector<std::byte>& out, SnapshotPartHeader const& header) {
    out.push_back(static_cast<std::byte>(MessageType::k_snapshot_part));
    out.push_back(static_cast<std::byte>((header.base_tick_ns.has_value() ? 1U : 0U) |
                                         (header.uplink_slack_ticks.has_value() ? 4U : 0U)));
    appendZigzagVarint(out, header.tick_ns);
    if (header.base_tick_ns.has_value()) {
        appendZigzagVarint(
            out, static_cast<std::int64_t>(static_cast<std::uint64_t>(header.tick_ns) -
                                           static_cast<std::uint64_t>(*header.base_tick_ns)));
    }
    appendVarint(out, header.actions_received + 1);
}

/// \brief The bytes of a k_snapshot_part header after index and count: map_generation, then
///   the optional uplink slack.
void appendSnapshotPartTail(std::vector<std::byte>& out, SnapshotPartHeader const& header) {
    appendVarint(out, header.map_generation);
    if (header.uplink_slack_ticks.has_value()) appendZigzagVarint(out, *header.uplink_slack_ticks);
}

}  // namespace

std::vector<std::byte> encodeSnapshotPart(SnapshotPartHeader const& header,
                                          std::vector<std::byte> const& delta) {
    std::vector<std::byte> out;
    out.reserve(k_snapshot_part_header_max_bytes + delta.size());
    appendSnapshotPartHead(out, header);
    out.push_back(static_cast<std::byte>(header.index));
    out.push_back(static_cast<std::byte>(header.count));
    appendSnapshotPartTail(out, header);
    out.insert(out.end(), delta.begin(), delta.end());
    return out;
}

std::size_t snapshotPartHeaderBytes(SnapshotPartHeader const& header) {
    std::vector<std::byte> out;
    appendSnapshotPartHead(out, header);
    appendSnapshotPartTail(out, header);
    return out.size() + 2;
}

namespace {

/// \brief Decodes a k_snapshot_part header and returns where its delta starts.
std::pair<SnapshotPartHeader, std::size_t> readSnapshotPartHeader(
    std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_snapshot_part);
    std::span<std::byte const> const bytes{datagram};
    std::size_t pos = 1;
    if (pos >= datagram.size()) throw std::runtime_error("net message: truncated snapshot part");
    std::uint8_t const flags = static_cast<std::uint8_t>(datagram[pos++]);
    if ((flags & ~std::uint8_t{5}) != 0)
        throw std::runtime_error("net message: snapshot part flags name an unknown field");
    SnapshotPartHeader header;
    header.tick_ns = readZigzagVarint(bytes, pos);
    if (!isWireTime(header.tick_ns))
        throw std::runtime_error("net message: snapshot part tick out of range");
    if ((flags & 1U) != 0) {
        std::uint64_t const back = static_cast<std::uint64_t>(readZigzagVarint(bytes, pos));
        header.base_tick_ns =
            static_cast<std::int64_t>(static_cast<std::uint64_t>(header.tick_ns) - back);
        if (!isWireTime(*header.base_tick_ns))
            throw std::runtime_error("net message: snapshot part base tick out of range");
    }
    header.actions_received = readVarint(bytes, pos) - 1;
    if (pos + 2 > datagram.size()) throw std::runtime_error("net message: truncated snapshot part");
    header.index = static_cast<std::uint8_t>(datagram[pos++]);
    header.count = static_cast<std::uint8_t>(datagram[pos++]);
    std::uint64_t const generation = readVarint(bytes, pos);
    if (generation > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("net message: snapshot part map generation above u32");
    header.map_generation = static_cast<std::uint32_t>(generation);
    if ((flags & 4U) != 0) {
        std::int64_t const slack = readZigzagVarint(bytes, pos);
        if (slack < -127 || slack > 127)
            throw std::runtime_error("net message: snapshot part uplink slack outside +-127");
        header.uplink_slack_ticks = static_cast<std::int8_t>(slack);
    }
    if (header.count == 0) throw std::runtime_error("net message: snapshot part count 0");
    if (header.index >= header.count)
        throw std::runtime_error("net message: snapshot part index not below count");
    return {header, pos};
}

}  // namespace

SnapshotPartHeader decodeSnapshotPartHeader(std::vector<std::byte> const& datagram) {
    return readSnapshotPartHeader(datagram).first;
}

std::vector<std::byte> decodeSnapshotPartDelta(std::vector<std::byte> const& datagram) {
    return payloadOf(datagram, readSnapshotPartHeader(datagram).second);
}

namespace {

// {r,g,b, effect_r,effect_g,effect_b, u8 name_len, name bytes, u64 uid,
// u8 gender} -- the shared body of player-info and roster entries. Name capped
// on encode; over-long lengths rejected on decode. uid is a fixed 8 bytes (any
// bit pattern is wire-legal -- see AgentIdentity::uid), so only truncation can
// make it malformed. A gender byte >= k_gender_count is rejected.
void putPlayerInfo(std::vector<std::byte>& out, AgentIdentity const& info) {
    out.push_back(static_cast<std::byte>(info.body_color.r));
    out.push_back(static_cast<std::byte>(info.body_color.g));
    out.push_back(static_cast<std::byte>(info.body_color.b));
    out.push_back(static_cast<std::byte>(info.effect_color.r));
    out.push_back(static_cast<std::byte>(info.effect_color.g));
    out.push_back(static_cast<std::byte>(info.effect_color.b));
    std::size_t const len = std::min(info.name.size(), k_max_player_name_bytes);
    out.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(len)));
    for (std::size_t i = 0; i < len; ++i) {
        out.push_back(static_cast<std::byte>(info.name[i]));
    }
    for (int i = 0; i < 8; ++i) {
        out.push_back(static_cast<std::byte>((info.uid >> (8 * i)) & 0xFFU));  // little-endian
    }
    out.push_back(static_cast<std::byte>(toUnderlying(info.gender)));
}

AgentIdentity getPlayerInfo(std::vector<std::byte> const& bytes, std::size_t* pos) {
    auto const u8 = [&]() -> std::uint8_t {
        if (*pos >= bytes.size()) throw std::runtime_error("net message: truncated player info");
        return static_cast<std::uint8_t>(bytes[(*pos)++]);
    };
    AgentIdentity info;
    info.body_color.r = u8();
    info.body_color.g = u8();
    info.body_color.b = u8();
    info.effect_color.r = u8();
    info.effect_color.g = u8();
    info.effect_color.b = u8();
    std::uint8_t const len = u8();
    if (len > k_max_player_name_bytes) throw std::runtime_error("net message: name too long");
    for (std::uint8_t i = 0; i < len; ++i) {
        info.name.push_back(static_cast<char>(u8()));
    }
    for (int i = 0; i < 8; ++i) {
        info.uid |= static_cast<std::uint64_t>(u8()) << (8 * i);
    }
    std::uint8_t const gender = u8();
    if (gender >= k_gender_count) throw std::runtime_error("net message: bad gender byte");
    info.gender = static_cast<Gender>(gender);
    return info;
}

}  // namespace

std::vector<std::byte> encodePlayerInfo(AgentIdentity const& info) {
    std::vector<std::byte> payload;
    putPlayerInfo(payload, info);
    return withType(MessageType::k_player_info, std::move(payload));
}

AgentIdentity decodePlayerInfo(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_player_info);
    std::size_t pos = 1;
    return getPlayerInfo(datagram, &pos);
}

std::vector<std::byte> encodeRoster(std::vector<AgentIdentity> const& entries) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(
        static_cast<std::uint8_t>(std::min<std::size_t>(entries.size(), 255))));
    std::size_t count = 0;
    for (AgentIdentity const& entry : entries) {
        if (count++ == 255) break;
        auto const id = entry.agent_id;
        for (int i = 0; i < 8; ++i) {
            payload.push_back(static_cast<std::byte>((id >> (8 * i)) & 0xFFU));
        }
        putPlayerInfo(payload, entry);
    }
    return withType(MessageType::k_roster, std::move(payload));
}

std::vector<AgentIdentity> decodeRoster(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_roster);
    std::size_t pos = 1;
    auto const u8 = [&]() -> std::uint8_t {
        if (pos >= datagram.size()) throw std::runtime_error("net message: truncated roster");
        return static_cast<std::uint8_t>(datagram[pos++]);
    };
    std::uint8_t const count = u8();
    std::vector<AgentIdentity> entries;
    entries.reserve(count);
    for (std::uint8_t e = 0; e < count; ++e) {
        std::uint64_t agent_id = 0;
        for (int i = 0; i < 8; ++i) {
            agent_id |= static_cast<std::uint64_t>(u8()) << (8 * i);
        }
        AgentIdentity entry = getPlayerInfo(datagram, &pos);
        entry.agent_id = agent_id;
        entries.push_back(std::move(entry));
    }
    return entries;
}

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

// Fixed-width little-endian helpers for the overview wire (overview/overview.hpp): every field
// there is u8/u16/u32/i64, never u64-only like the rest of this file's own fields.
std::uint8_t getU8(std::vector<std::byte> const& b, std::size_t* pos) {
    if (*pos >= b.size()) throw std::runtime_error("net message: truncated overview");
    return static_cast<std::uint8_t>(b[(*pos)++]);
}
void putU16le(std::vector<std::byte>& out, std::uint16_t v) {
    out.push_back(static_cast<std::byte>(v & 0xFFU));
    out.push_back(static_cast<std::byte>((v >> 8) & 0xFFU));
}
std::uint16_t getU16le(std::vector<std::byte> const& b, std::size_t* pos) {
    if (*pos + 2 > b.size()) throw std::runtime_error("net message: truncated overview");
    std::uint16_t const v = static_cast<std::uint16_t>(static_cast<std::uint8_t>(b[*pos])) |
                            static_cast<std::uint16_t>(static_cast<std::uint8_t>(b[*pos + 1]) << 8);
    *pos += 2;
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
        putU64le(payload, static_cast<std::uint64_t>(s.captures));
        putU64le(payload, static_cast<std::uint64_t>(s.returns));
        putU64le(payload, static_cast<std::uint64_t>(s.score));
        putU64le(payload, static_cast<std::uint64_t>(s.counts.midairs));
        putU64le(payload, static_cast<std::uint64_t>(s.counts.assists));
        putU64le(payload, static_cast<std::uint64_t>(s.counts.capture_assists));
        putU64le(payload, static_cast<std::uint64_t>(s.counts.grabs));
        putU64le(payload, static_cast<std::uint64_t>(s.counts.carrier_kills));
        putU64le(payload, static_cast<std::uint64_t>(s.counts.carrier_assists));
        putU64le(payload, static_cast<std::uint64_t>(s.counts.spotted_carriers));
        payload.push_back(static_cast<std::byte>(s.team_id));
        payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(s.role)));
        payload.push_back(static_cast<std::byte>(s.present ? 1U : 0U));
        putShortString(payload, s.name, k_max_player_name_bytes);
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
        // ISSUE 26-12-31-04 a top speed beyond int32 is cut, not refused
        s.top_speed_mm_s =
            static_cast<std::int32_t>(static_cast<std::uint32_t>(getU64le(datagram, &pos)));
        s.captures = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.returns = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.score = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.counts.midairs = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.counts.assists = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.counts.capture_assists = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.counts.grabs = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.counts.carrier_kills = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.counts.carrier_assists = static_cast<std::int64_t>(getU64le(datagram, &pos));
        s.counts.spotted_carriers = static_cast<std::int64_t>(getU64le(datagram, &pos));
        if (pos >= datagram.size()) throw std::runtime_error("net message: truncated stats");
        s.team_id = static_cast<std::uint8_t>(datagram[pos++]);
        if (pos >= datagram.size()) throw std::runtime_error("net message: truncated stats");
        std::uint8_t const role_raw = static_cast<std::uint8_t>(datagram[pos++]);
        if (role_raw >= k_player_role_count)
            throw std::runtime_error("net message: stats: bad role");
        s.role = static_cast<PlayerRole>(role_raw);
        if (pos >= datagram.size()) throw std::runtime_error("net message: truncated stats");
        std::uint8_t const present_raw = static_cast<std::uint8_t>(datagram[pos++]);
        if (present_raw > 1) throw std::runtime_error("net message: stats: bad present flag");
        s.present = present_raw != 0;
        s.name = getShortString(datagram, &pos, k_max_player_name_bytes);
        scores.push_back(s);
    }
    return scores;
}

namespace {

/// \brief Appends `value`'s `bytes` low bytes little-endian.
void putLe(std::vector<std::byte>& out, std::uint64_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) {
        out.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFFU));
    }
}

/// \brief Appends one byte.
void putByte(std::vector<std::byte>& out, std::uint8_t value) {
    out.push_back(static_cast<std::byte>(value));
}

/// \brief Appends a StatHighlight: u8 set, i64 value, i64 tick ns, u64 other_agent.
void putHighlight(std::vector<std::byte>& out, StatHighlight const& highlight) {
    putByte(out, highlight.set ? 1U : 0U);
    putLe(out, static_cast<std::uint64_t>(highlight.value), 8);
    putLe(out, static_cast<std::uint64_t>(toNanos(highlight.tick)), 8);
    putLe(out, highlight.other_agent, 8);
}

/// \brief A bounds-checked little-endian reader over a k_match_summary datagram.
struct SummaryReader {
    std::vector<std::byte> const& bytes;
    std::size_t pos = 1;

    /// \brief The next `count` bytes as a little-endian integer; throws when truncated.
    std::uint64_t le(int count) {
        if (bytes.size() - pos < static_cast<std::size_t>(count)) {
            throw std::runtime_error("net message: truncated match summary");
        }
        std::uint64_t value = 0;
        for (int i = 0; i < count; ++i) {
            value |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(bytes[pos++])) << (8 * i);
        }
        return value;
    }
    /// \brief The next byte.
    std::uint8_t u8() { return static_cast<std::uint8_t>(le(1)); }
    /// \brief The next eight bytes as a signed value.
    std::int64_t i64() { return static_cast<std::int64_t>(le(8)); }
    /// \brief The next highlight (see putHighlight).
    StatHighlight highlight() {
        StatHighlight h;
        h.set = u8() != 0;
        h.value = i64();
        h.tick = tickFromNanos(i64());
        h.other_agent = le(8);
        return h;
    }
};

/// \brief Throws the bad-summary error unless `ok`.
void requireSummary(bool ok) {
    if (!ok) throw std::runtime_error("net message: bad match summary");
}

/// \brief The ten highlights of a MatchStatsRow, in declaration order.
std::array<StatHighlight*, 10> highlightsOf(MatchStatsRow& row) {
    return {&row.fastest_grab,         &row.slowest_grab,       &row.quickest_conversion,
            &row.longest_conversion,   &row.longest_pass,       &row.longest_midair_hit,
            &row.longest_midair_kill,  &row.best_damage_window, &row.closest_flag_denial,
            &row.closest_clutch_return};
}

/// \brief The thirteen counts of a MatchStatsRow, in declaration order.
std::array<std::int64_t*, 13> countsOf(MatchStatsRow& row) {
    return {&row.assists,
            &row.grabs,
            &row.capture_assists,
            &row.carrier_kills,
            &row.carrier_assists,
            &row.spotted_carriers,
            &row.damage_on_defense,
            &row.damage_on_offense,
            &row.kills_near_enemy_flag,
            &row.kills_near_own_flag,
            &row.kills_after_own_grab,
            &row.kills_after_enemy_grab,
            &row.extra_points_milli};
}

}  // namespace

std::vector<std::byte> encodeMatchSummary(MatchSummary const& summary) {
    std::vector<std::byte> out;
    putByte(out, static_cast<std::uint8_t>(summary.kind));
    putByte(out, static_cast<std::uint8_t>(summary.mode));
    putLe(out, summary.round_index, 4);
    putLe(out, static_cast<std::uint64_t>(toNanos(summary.tick)), 8);
    putByte(out, summary.winner_agent.has_value() ? 1 : 0);
    putLe(out, summary.winner_agent.value_or(0), 8);
    putByte(out, summary.winner_team);
    for (std::int64_t const score : summary.team_scores) {
        putLe(out, static_cast<std::uint64_t>(score), 8);
    }
    putByte(out, static_cast<std::uint8_t>(summary.rows.size()));
    for (SummaryRow const& row : summary.rows) {
        putLe(out, row.agent_id, 8);
        putShortString(out, row.name, k_max_player_name_bytes);
        putByte(out, row.team_id);
        putByte(out, row.present ? 1U : 0U);
        PlayerStats const& base = row.base;
        for (std::int64_t const value :
             {base.kills, base.deaths, base.damage_dealt, base.damage_taken}) {
            putLe(out, static_cast<std::uint64_t>(value), 8);
        }
        putLe(out, static_cast<std::uint32_t>(base.top_speed_mm_s), 4);
        for (std::int64_t const value : {base.captures, base.returns, base.midairs}) {
            putLe(out, static_cast<std::uint64_t>(value), 8);
        }
        MatchStatsRow stats = row.stats;
        for (std::int64_t const* count : countsOf(stats)) {
            putLe(out, static_cast<std::uint64_t>(*count), 8);
        }
        for (StatHighlight const* highlight : highlightsOf(stats)) putHighlight(out, *highlight);
        putByte(out, static_cast<std::uint8_t>(stats.accuracy.size()));
        for (auto const& [weapon, accuracy] : stats.accuracy) {
            putByte(out, static_cast<std::uint8_t>(weapon));
            putLe(out, static_cast<std::uint64_t>(accuracy.fired), 8);
            putLe(out, static_cast<std::uint64_t>(accuracy.hit), 8);
        }
        putByte(out, static_cast<std::uint8_t>(row.role));
        putLe(out, static_cast<std::uint64_t>(row.score), 8);
    }
    putByte(out, static_cast<std::uint8_t>(summary.awards.size()));
    for (Award const& award : summary.awards) {
        putByte(out, static_cast<std::uint8_t>(award.kind));
        putLe(out, award.agent_id, 8);
        putLe(out, static_cast<std::uint64_t>(award.value), 8);
        putHighlight(out, award.moment);
    }
    return withType(MessageType::k_match_summary, std::move(out));
}

MatchSummary decodeMatchSummary(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_match_summary);
    SummaryReader in{datagram};
    MatchSummary summary;
    std::uint8_t const kind = in.u8();
    requireSummary(kind < 2);
    summary.kind = static_cast<MatchSummaryKind>(kind);
    std::uint8_t const mode = in.u8();
    requireSummary(mode < k_all_mode_kinds.size());
    summary.mode = static_cast<ModeKind>(mode);
    summary.round_index = static_cast<std::uint32_t>(in.le(4));
    summary.tick = tickFromNanos(in.i64());
    std::uint8_t const has_winner_agent = in.u8();
    requireSummary(has_winner_agent < 2);
    std::uint64_t const winner_agent = in.le(8);
    if (has_winner_agent == 1) summary.winner_agent = winner_agent;
    summary.winner_team = in.u8();
    for (std::int64_t& score : summary.team_scores) score = in.i64();
    std::uint8_t const row_count = in.u8();
    requireSummary(row_count <= k_max_summary_rows);
    summary.rows.reserve(row_count);
    for (std::uint8_t r = 0; r < row_count; ++r) {
        SummaryRow row;
        row.agent_id = in.le(8);
        std::uint8_t const name_length = in.u8();
        requireSummary(name_length <= k_max_player_name_bytes);
        for (std::uint8_t c = 0; c < name_length; ++c)
            row.name.push_back(static_cast<char>(in.u8()));
        row.team_id = in.u8();
        row.present = in.u8() != 0;
        row.base.kills = in.i64();
        row.base.deaths = in.i64();
        row.base.damage_dealt = in.i64();
        row.base.damage_taken = in.i64();
        row.base.top_speed_mm_s = static_cast<std::int32_t>(static_cast<std::uint32_t>(in.le(4)));
        row.base.captures = in.i64();
        row.base.returns = in.i64();
        row.base.midairs = in.i64();
        for (std::int64_t* count : countsOf(row.stats)) *count = in.i64();
        for (StatHighlight* highlight : highlightsOf(row.stats)) *highlight = in.highlight();
        std::uint8_t const entries = in.u8();
        for (std::uint8_t e = 0; e < entries; ++e) {
            std::uint8_t const weapon = in.u8();
            requireSummary(weapon < static_cast<std::uint8_t>(weapon::WeaponType::k_count));
            WeaponAccuracy accuracy;
            accuracy.fired = in.i64();
            accuracy.hit = in.i64();
            requireSummary(accuracy.hit <= accuracy.fired);
            row.stats.accuracy[static_cast<weapon::WeaponType>(weapon)] = accuracy;
        }
        std::uint8_t const role = in.u8();
        requireSummary(role < k_player_role_count);
        row.role = static_cast<PlayerRole>(role);
        row.score = in.i64();
        summary.rows.push_back(std::move(row));
    }
    std::uint8_t const award_count = in.u8();
    summary.awards.reserve(award_count);
    for (std::uint8_t a = 0; a < award_count; ++a) {
        Award award;
        std::uint8_t const award_kind = in.u8();
        requireSummary(award_kind < k_award_kind_count);
        award.kind = static_cast<AwardKind>(award_kind);
        award.agent_id = in.le(8);
        award.value = in.i64();
        award.moment = in.highlight();
        summary.awards.push_back(award);
    }
    return summary;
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
    if (info.version) {
        putGameVersion(payload, *info.version);
        payload.push_back(static_cast<std::byte>(info.spectator_count));
        payload.push_back(static_cast<std::byte>(info.max_spectators));
    }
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
    pos += 2;
    info.version = pos + 3 <= datagram.size() ? gameVersionAt(datagram, pos) : std::nullopt;
    pos += 3;
    if (pos + 2 <= datagram.size()) {
        info.spectator_count = static_cast<std::uint8_t>(datagram[pos]);
        info.max_spectators = static_cast<std::uint8_t>(datagram[pos + 1]);
    }
    return info;
}

std::vector<std::byte> encodeSessionInfo(SessionInfoData const& info) {
    // map_name (length-prefixed) and the two fixed 8-byte doubles first, so
    // the variable-length constraint bytes can follow without a length prefix --
    // deserializeMovementConstraint reads only what it needs from wherever it
    // starts.
    std::vector<std::byte> payload;
    putShortString(payload, info.map_name, k_max_map_name_bytes);
    payload.push_back(static_cast<std::byte>(info.slice_view_allowed ? 1U : 0U));
    putU64le(payload, std::bit_cast<std::uint64_t>(info.respawn_delay_s));
    putU64le(payload, std::bit_cast<std::uint64_t>(info.spawn_reservation_distance_m));
    std::vector<std::byte> const constraint_bytes = serializeMovementConstraint(info.constraint);
    payload.insert(payload.end(), constraint_bytes.begin(), constraint_bytes.end());
    return withType(MessageType::k_session_info, std::move(payload));
}

SessionInfoData decodeSessionInfo(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_session_info);
    std::size_t pos = 1;
    SessionInfoData info;
    info.map_name = getShortString(datagram, &pos, k_max_map_name_bytes);
    if (pos >= datagram.size()) throw std::runtime_error("net message: session info: truncated");
    std::uint8_t const slice_raw = static_cast<std::uint8_t>(datagram[pos++]);
    if (slice_raw > 1) throw std::runtime_error("net message: session info: bad slice flag");
    info.slice_view_allowed = slice_raw == 1;
    info.respawn_delay_s = std::bit_cast<double>(getU64le(datagram, &pos));
    info.spawn_reservation_distance_m = std::bit_cast<double>(getU64le(datagram, &pos));
    info.constraint = deserializeMovementConstraint(payloadOf(datagram, pos));
    return info;
}

std::vector<std::byte> encodeHitConfirm(HitConfirmData const& data) {
    std::vector<std::byte> payload;
    payload.reserve(9);
    putU64le(payload, data.target_agent);
    payload.push_back(static_cast<std::byte>(data.midair ? 1 : 0));
    return withType(MessageType::k_hit_confirm, std::move(payload));
}

HitConfirmData decodeHitConfirm(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_hit_confirm);
    if (datagram.size() < 1 + 8 + 1)
        throw std::runtime_error("net message: hit confirm: truncated");
    std::size_t pos = 1;
    HitConfirmData data;
    data.target_agent = getU64le(datagram, &pos);
    auto const midair_raw = static_cast<std::uint8_t>(datagram[pos]);
    if (midair_raw > 1) throw std::runtime_error("net message: hit confirm: bad midair flag");
    data.midair = midair_raw == 1;
    return data;
}

std::vector<std::byte> encodeDamageTaken(DamageTakenData const& data) {
    std::vector<std::byte> payload;
    payload.reserve(9);
    auto const put_i32 = [&](std::int32_t v) {
        auto const u = static_cast<std::uint32_t>(v);
        for (int i = 0; i < 4; ++i)
            payload.push_back(static_cast<std::byte>((u >> (8 * i)) & 0xFFU));
    };
    put_i32(data.amount);
    put_i32(data.pool_after);
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(data.source)));
    return withType(MessageType::k_damage_taken, std::move(payload));
}

DamageTakenData decodeDamageTaken(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_damage_taken);
    constexpr std::size_t k_size = 1 + 4 + 4 + 1;
    if (datagram.size() < k_size) throw std::runtime_error("net message: damage taken: truncated");
    auto const get_i32 = [&](std::size_t at) {
        std::uint32_t u = 0;
        for (std::size_t i = 0; i < 4; ++i) {
            u |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(datagram[at + i])) << (8 * i);
        }
        return static_cast<std::int32_t>(u);
    };
    auto const source_raw = static_cast<std::uint8_t>(datagram[9]);
    if (source_raw > static_cast<std::uint8_t>(DamageSource::k_collision)) {
        throw std::runtime_error("net message: damage taken: bad source");
    }
    return DamageTakenData{get_i32(1), get_i32(5), static_cast<DamageSource>(source_raw)};
}

namespace {

/// \brief Appends a call's line, audience, placement, direction, direction2 and time_step bytes.
void putVoiceCall(std::vector<std::byte>& out, VoiceCall const& call) {
    out.push_back(static_cast<std::byte>(call.line));
    out.push_back(static_cast<std::byte>(call.audience));
    out.push_back(static_cast<std::byte>(call.placement));
    out.push_back(static_cast<std::byte>(call.direction));
    out.push_back(static_cast<std::byte>(call.direction2));
    out.push_back(static_cast<std::byte>(call.time_step));
}

/// \brief The call in the six bytes at `at`; throws on an enum byte >= its enum's k_count or a
///   time_step byte > k_voice_time_steps. The shape is not checked.
/// \pre at + 6 <= datagram.size().
VoiceCall getVoiceCall(std::vector<std::byte> const& datagram, std::size_t at) {
    auto const line = static_cast<std::uint8_t>(datagram[at]);
    auto const audience = static_cast<std::uint8_t>(datagram[at + 1]);
    auto const placement = static_cast<std::uint8_t>(datagram[at + 2]);
    auto const direction = static_cast<std::uint8_t>(datagram[at + 3]);
    auto const direction2 = static_cast<std::uint8_t>(datagram[at + 4]);
    auto const time_step = static_cast<std::uint8_t>(datagram[at + 5]);
    if (line >= static_cast<std::uint8_t>(VoiceLineId::k_count) ||
        audience >= static_cast<std::uint8_t>(VoiceAudience::k_count) ||
        placement >= static_cast<std::uint8_t>(VoicePlacement::k_count) ||
        direction >= static_cast<std::uint8_t>(VoiceDirection::k_count) ||
        direction2 >= static_cast<std::uint8_t>(VoiceDirection::k_count)) {
        throw std::runtime_error("net message: voice: bad enum byte");
    }
    if (time_step > k_voice_time_steps)
        throw std::runtime_error("net message: voice: bad time step");
    return VoiceCall{
        static_cast<VoiceLineId>(line),          static_cast<VoiceAudience>(audience),
        static_cast<VoicePlacement>(placement),  static_cast<VoiceDirection>(direction),
        static_cast<VoiceDirection>(direction2), time_step};
}

constexpr std::size_t k_voice_call_bytes = 6;
constexpr std::size_t k_voice_speaker_bytes = 8;

}  // namespace

std::vector<std::byte> encodeVoiceCall(VoiceCall const& call) {
    std::vector<std::byte> payload;
    putVoiceCall(payload, call);
    return withType(MessageType::k_voice_call, std::move(payload));
}

std::vector<std::byte> encodeVoiceLine(VoiceDelivery const& delivery) {
    std::vector<std::byte> payload;
    for (std::size_t i = 0; i < k_voice_speaker_bytes; ++i) {
        payload.push_back(static_cast<std::byte>((delivery.speaker >> (8 * i)) & 0xFFU));
    }
    putVoiceCall(payload, delivery.call);
    return withType(MessageType::k_voice_line, std::move(payload));
}

VoiceCall decodeVoiceCall(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_voice_call);
    if (datagram.size() < 1 + k_voice_call_bytes) {
        throw std::runtime_error("net message: voice call: truncated");
    }
    return getVoiceCall(datagram, 1);
}

VoiceDelivery decodeVoiceLine(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_voice_line);
    if (datagram.size() < 1 + k_voice_speaker_bytes + k_voice_call_bytes) {
        throw std::runtime_error("net message: voice line: truncated");
    }
    VoiceDelivery delivery;
    for (std::size_t i = 0; i < k_voice_speaker_bytes; ++i) {
        delivery.speaker |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(datagram[1 + i]))
                            << (8 * i);
    }
    delivery.call = getVoiceCall(datagram, 1 + k_voice_speaker_bytes);
    return delivery;
}

namespace {

constexpr std::uint8_t k_poll_flag_vote = 1U;
constexpr std::uint8_t k_poll_flag_ready = 2U;
constexpr std::uint8_t k_poll_flag_map_switch = 4U;
constexpr std::uint32_t k_poll_idle_max_ms =
    static_cast<std::uint32_t>(k_vote_idle_close_ns / 1'000'000);

std::uint8_t pollByte(std::vector<std::byte> const& datagram, std::size_t* pos) {
    if (*pos >= datagram.size()) throw std::runtime_error("net message: poll state: truncated");
    return static_cast<std::uint8_t>(datagram[(*pos)++]);
}

bool pollBool(std::vector<std::byte> const& datagram, std::size_t* pos) {
    std::uint8_t const b = pollByte(datagram, pos);
    if (b > 1) throw std::runtime_error("net message: poll state: bad bool byte");
    return b == 1;
}

}  // namespace

std::vector<std::byte> encodePollState(PollState const& state) {
    std::vector<std::byte> payload;
    std::uint8_t flags = 0;
    if (state.vote.has_value()) flags |= k_poll_flag_vote;
    if (state.ready.has_value()) flags |= k_poll_flag_ready;
    if (state.map_switch.has_value()) flags |= k_poll_flag_map_switch;
    payload.push_back(static_cast<std::byte>(flags));
    if (state.vote.has_value()) {
        VotePoll const& vote = *state.vote;
        putShortString(payload, vote.question, k_max_chat_text_bytes);
        payload.push_back(static_cast<std::byte>(vote.yes));
        payload.push_back(static_cast<std::byte>(vote.no));
        payload.push_back(static_cast<std::byte>(vote.eligible));
        payload.push_back(static_cast<std::byte>(vote.needed));
        payload.push_back(static_cast<std::byte>(vote.own));
        for (int i = 0; i < 4; ++i) {
            payload.push_back(static_cast<std::byte>((vote.idle_remaining_ms >> (8 * i)) & 0xFFU));
        }
    }
    if (state.ready.has_value()) {
        ReadyPoll const& ready = *state.ready;
        payload.push_back(static_cast<std::byte>(ready.own_ready ? 1U : 0U));
        payload.push_back(static_cast<std::byte>(ready.own_counts ? 1U : 0U));
        payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(ready.rows.size())));
        for (ReadyPollRow const& row : ready.rows) {
            payload.push_back(static_cast<std::byte>(row.team_id));
            payload.push_back(static_cast<std::byte>(row.humans));
            payload.push_back(static_cast<std::byte>(row.ready));
        }
    }
    if (state.map_switch.has_value()) {
        MapSwitchPoll const& map_switch = *state.map_switch;
        putShortString(payload, map_switch.map, k_max_chat_text_bytes);
        putShortString(payload, map_switch.mode, k_max_chat_text_bytes);
        for (int i = 0; i < 4; ++i) {
            payload.push_back(static_cast<std::byte>((map_switch.remaining_ms >> (8 * i)) & 0xFFU));
        }
    }
    return withType(MessageType::k_poll_state, std::move(payload));
}

PollState decodePollState(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_poll_state);
    std::size_t pos = 1;
    std::uint8_t const flags = pollByte(datagram, &pos);
    if ((flags & ~(k_poll_flag_vote | k_poll_flag_ready | k_poll_flag_map_switch)) != 0) {
        throw std::runtime_error("net message: poll state: unknown flag bits");
    }
    PollState state;
    if ((flags & k_poll_flag_vote) != 0) {
        VotePoll vote;
        vote.question = getShortString(datagram, &pos, k_max_chat_text_bytes);
        vote.yes = pollByte(datagram, &pos);
        vote.no = pollByte(datagram, &pos);
        vote.eligible = pollByte(datagram, &pos);
        vote.needed = pollByte(datagram, &pos);
        std::uint8_t const own = pollByte(datagram, &pos);
        if (own > static_cast<std::uint8_t>(PollBallot::k_no)) {
            throw std::runtime_error("net message: poll state: bad ballot byte");
        }
        vote.own = static_cast<PollBallot>(own);
        std::uint32_t idle = 0;
        for (int i = 0; i < 4; ++i) {
            idle |= static_cast<std::uint32_t>(pollByte(datagram, &pos)) << (8 * i);
        }
        if (idle > k_poll_idle_max_ms) {
            throw std::runtime_error("net message: poll state: idle time out of range");
        }
        vote.idle_remaining_ms = idle;
        state.vote = std::move(vote);
    }
    if ((flags & k_poll_flag_ready) != 0) {
        ReadyPoll ready;
        ready.own_ready = pollBool(datagram, &pos);
        ready.own_counts = pollBool(datagram, &pos);
        std::uint8_t const count = pollByte(datagram, &pos);
        if (count == 0 || count > k_max_teams + 1) {
            throw std::runtime_error("net message: poll state: bad row count");
        }
        for (std::uint8_t i = 0; i < count; ++i) {
            ReadyPollRow row;
            row.team_id = pollByte(datagram, &pos);
            row.humans = pollByte(datagram, &pos);
            row.ready = pollByte(datagram, &pos);
            if (row.team_id > k_max_teams) {
                throw std::runtime_error("net message: poll state: bad team id");
            }
            if (row.ready > row.humans) {
                throw std::runtime_error("net message: poll state: more ready than humans");
            }
            ready.rows.push_back(row);
        }
        state.ready = std::move(ready);
    }
    if ((flags & k_poll_flag_map_switch) != 0) {
        MapSwitchPoll map_switch;
        map_switch.map = getShortString(datagram, &pos, k_max_chat_text_bytes);
        map_switch.mode = getShortString(datagram, &pos, k_max_chat_text_bytes);
        for (int i = 0; i < 4; ++i) {
            map_switch.remaining_ms |= static_cast<std::uint32_t>(pollByte(datagram, &pos))
                                       << (8 * i);
        }
        state.map_switch = std::move(map_switch);
    }
    return state;
}

std::vector<std::byte> encodePollAction(PollAction action) {
    return withType(MessageType::k_poll_action, {static_cast<std::byte>(action)});
}

PollAction decodePollAction(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_poll_action);
    if (datagram.size() < 2) throw std::runtime_error("net message: poll action: truncated");
    auto const b = static_cast<std::uint8_t>(datagram[1]);
    if (b > static_cast<std::uint8_t>(PollAction::k_toggle_ready)) {
        throw std::runtime_error("net message: poll action: bad action byte");
    }
    return static_cast<PollAction>(b);
}

std::vector<std::byte> encodeLeave(std::uint32_t const stream_epoch) {
    std::vector<std::byte> out{static_cast<std::byte>(MessageType::k_leave)};
    putU32le(out, stream_epoch);
    return out;
}

std::uint32_t decodeLeave(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_leave);
    if (datagram.size() < 5) throw std::runtime_error("net message: truncated leave");
    std::size_t pos = 1;
    return getU32le(datagram, &pos);
}

std::vector<std::byte> encodeSuicideRequest() {
    return {static_cast<std::byte>(MessageType::k_suicide_request)};
}

std::vector<std::byte> encodeSpawnRelease() {
    return {static_cast<std::byte>(MessageType::k_spawn_release)};
}

std::vector<std::byte> encodeJoinRefused(JoinRefusalReason reason,
                                         GameVersion const server_version) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(reason)));
    putGameVersion(payload, server_version);
    return withType(MessageType::k_join_refused, std::move(payload));
}

JoinRefusalReason decodeJoinRefused(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_join_refused);
    if (datagram.size() < 2) throw std::runtime_error("net message: truncated join refusal");
    std::uint8_t const reason = static_cast<std::uint8_t>(datagram[1]);
    if (reason != static_cast<std::uint8_t>(JoinRefusalReason::k_server_full) &&
        reason != static_cast<std::uint8_t>(JoinRefusalReason::k_kicked) &&
        reason != static_cast<std::uint8_t>(JoinRefusalReason::k_version_mismatch)) {
        throw std::runtime_error("net message: unknown join refusal reason");
    }
    return static_cast<JoinRefusalReason>(reason);
}

std::vector<std::byte> encodeRespawnRefused(RespawnRefusalReason const reason) {
    return withType(MessageType::k_respawn_refused,
                    {static_cast<std::byte>(static_cast<std::uint8_t>(reason))});
}

RespawnRefusalReason decodeRespawnRefused(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_respawn_refused);
    if (datagram.size() < 2) throw std::runtime_error("net message: truncated respawn refusal");
    std::uint8_t const reason = static_cast<std::uint8_t>(datagram[1]);
    if (reason > static_cast<std::uint8_t>(RespawnRefusalReason::k_round)) {
        throw std::runtime_error("net message: unknown respawn refusal reason");
    }
    return static_cast<RespawnRefusalReason>(reason);
}

GameVersion decodeJoinRefusedVersion(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_join_refused);
    if (datagram.size() < 5) {
        throw std::runtime_error("net message: truncated join refusal version");
    }
    std::optional<GameVersion> const version = gameVersionAt(datagram, 2);
    if (!version) throw std::runtime_error("net message: invalid join refusal version");
    return *version;
}

namespace {
/// \brief Reads the varint at `pos` of `datagram`, advancing `pos`.
/// \throws std::runtime_error with `truncated` when the datagram ends before the varint's last
///   byte (within k_max_varint_bytes), and as readVarint on a malformed varint.
std::uint64_t readFieldVarint(std::vector<std::byte> const& datagram, std::size_t& pos,
                              char const* truncated) {
    for (std::size_t i = 0; i < k_max_varint_bytes; ++i) {
        if (pos + i >= datagram.size()) throw std::runtime_error(truncated);
        if ((static_cast<std::uint8_t>(datagram[pos + i]) & 0x80U) == 0) break;
    }
    return readVarint(std::span<std::byte const>{datagram}, pos);
}

/// \brief The highest zone index a k_match_event may name: the last of the 255 zone owners a
///   k_match_state carries.
constexpr std::int64_t k_max_event_zone_index = 254;
}  // namespace

std::vector<std::byte> encodeMatchState(MatchStateData const& state) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(state.mode)));
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(state.phase)));
    appendZigzagVarint(payload, state.phase_ends_ns);
    for (std::int64_t score : state.team_scores) appendZigzagVarint(payload, score);
    appendVarint(payload, state.round_index);
    payload.push_back(static_cast<std::byte>(state.team_count));
    std::size_t const queued = std::min<std::size_t>(state.queue.size(), 255);
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(queued)));
    for (std::size_t i = 0; i < queued; ++i) appendVarint(payload, state.queue[i]);
    std::size_t const zones = std::min<std::size_t>(state.zone_owners.size(), 255);
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(zones)));
    for (std::size_t i = 0; i < zones; ++i) {
        payload.push_back(static_cast<std::byte>(state.zone_owners[i]));
    }
    appendVarint(payload, state.mode_changes);
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(state.overtime)));
    for (std::uint8_t const thirds : state.suit_cap_thirds) {
        payload.push_back(static_cast<std::byte>(thirds));
    }
    for (std::uint8_t const population : state.team_population) {
        payload.push_back(static_cast<std::byte>(population));
    }
    for (std::size_t team = 1; team <= k_max_teams; ++team) {
        std::vector<std::uint64_t> const& line = state.shootout_lines[team];
        std::size_t const shown = std::min<std::size_t>(line.size(), 255);
        payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(shown)));
        for (std::size_t i = 0; i < shown; ++i) appendVarint(payload, line[i]);
    }
    return withType(MessageType::k_match_state, std::move(payload));
}

MatchStateData decodeMatchState(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_match_state);
    char const* const truncated = "net message: truncated match state";
    std::size_t pos = 1;
    auto const u8 = [&]() -> std::uint8_t {
        if (pos >= datagram.size()) throw std::runtime_error(truncated);
        return static_cast<std::uint8_t>(datagram[pos++]);
    };
    auto const varint = [&]() { return readFieldVarint(datagram, pos, truncated); };
    auto const u32 = [&](char const* what) {
        std::uint64_t const v = varint();
        if (v > std::numeric_limits<std::uint32_t>::max()) throw std::runtime_error(what);
        return static_cast<std::uint32_t>(v);
    };
    MatchStateData state;
    state.mode = static_cast<ModeKind>(u8());
    state.phase = static_cast<MatchPhase>(u8());
    state.phase_ends_ns = unzigzag(varint());
    for (std::int64_t& score : state.team_scores) score = unzigzag(varint());
    state.round_index = u32("net message: match state round index above u32");
    state.team_count = u8();
    std::uint8_t const queued = u8();
    state.queue.reserve(queued);
    for (std::uint8_t i = 0; i < queued; ++i) state.queue.push_back(varint());
    std::uint8_t const zone_count = u8();
    state.zone_owners.reserve(zone_count);
    for (std::uint8_t i = 0; i < zone_count; ++i) {
        std::uint8_t const owner = u8();
        if (owner > k_max_teams && owner != k_zone_closed) {
            throw std::runtime_error("net message: invalid zone owner byte");
        }
        state.zone_owners.push_back(owner);
    }
    state.mode_changes = u32("net message: match state mode changes above u32");
    std::uint8_t const overtime = u8();
    if (overtime >= k_overtime_kind_count) {
        throw std::runtime_error("net message: invalid overtime kind");
    }
    state.overtime = static_cast<OvertimeKind>(overtime);
    for (std::uint8_t& thirds : state.suit_cap_thirds) {
        thirds = u8();
        if (thirds > k_suit_cap_unlimited)
            throw std::runtime_error("net message: invalid suit cap");
    }
    for (std::uint8_t& population : state.team_population) population = u8();
    for (std::size_t team = 1; team <= k_max_teams; ++team) {
        std::uint8_t const shown = u8();
        state.shootout_lines[team].reserve(shown);
        for (std::uint8_t i = 0; i < shown; ++i) state.shootout_lines[team].push_back(varint());
    }
    return state;
}

std::vector<std::byte> encodeSimRules(SimRulesData const& rules) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(rules.phase)));
    payload.push_back(static_cast<std::byte>(rules.friendly_fire ? 1U : 0U));
    return withType(MessageType::k_sim_rules, std::move(payload));
}

SimRulesData decodeSimRules(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_sim_rules);
    if (datagram.size() < 1 + 2) throw std::runtime_error("net message: truncated sim rules");
    if (datagram.size() > 1 + 2) throw std::runtime_error("net message: oversized sim rules");
    auto const friendly_fire = static_cast<std::uint8_t>(datagram[2]);
    if (friendly_fire > 1) throw std::runtime_error("net message: invalid friendly fire");
    SimRulesData rules;
    rules.phase = static_cast<MatchPhase>(static_cast<std::uint8_t>(datagram[1]));
    rules.friendly_fire = friendly_fire == 1;
    return rules;
}

std::vector<std::byte> encodeTeamRequest(TeamRequestData const& request) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(request.kind)));
    payload.push_back(static_cast<std::byte>(request.team_id));
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(request.role)));
    return withType(MessageType::k_team_request, std::move(payload));
}

TeamRequestData decodeTeamRequest(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_team_request);
    if (datagram.size() < 1 + 3) throw std::runtime_error("net message: truncated team request");
    auto const kind = static_cast<std::uint8_t>(datagram[1]);
    if (kind > static_cast<std::uint8_t>(TeamRequestKind::k_auto_team))
        throw std::runtime_error("net message: bad team request kind");
    TeamRequestData request;
    request.kind = static_cast<TeamRequestKind>(kind);
    request.team_id = static_cast<std::uint8_t>(datagram[2]);
    // The spectator sentinel is reachable only through k_spectate, never as a
    // team number; anything past the table's bound is corrupt.
    if (request.team_id > k_max_teams) throw std::runtime_error("net message: bad team id");
    auto const role = static_cast<std::uint8_t>(datagram[3]);
    if (role >= k_player_role_count) throw std::runtime_error("net message: bad team request role");
    request.role = static_cast<PlayerRole>(role);
    return request;
}

std::vector<std::byte> encodeTeamAssigned(TeamAssignedData const& data) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(data.team_id));
    payload.push_back(static_cast<std::byte>(data.forced ? 1 : 0));
    return withType(MessageType::k_team_assigned, std::move(payload));
}

TeamAssignedData decodeTeamAssigned(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_team_assigned);
    if (datagram.size() < 1 + 2) throw std::runtime_error("net message: truncated team assignment");
    TeamAssignedData data;
    data.team_id = static_cast<std::uint8_t>(datagram[1]);
    if (data.team_id > k_max_teams && data.team_id != k_spectator_team) {
        throw std::runtime_error("net message: bad team id");
    }
    auto const forced = static_cast<std::uint8_t>(datagram[2]);
    if (forced > 1) throw std::runtime_error("net message: bad forced flag");
    data.forced = forced == 1;
    return data;
}

namespace {

// A scope byte the enum actually has; anything else is a corrupt or hostile
// payload, never a scope to guess at.
ChatScope getChatScope(std::vector<std::byte> const& datagram, std::size_t* pos) {
    if (*pos >= datagram.size()) throw std::runtime_error("net message: truncated chat");
    auto const raw = static_cast<std::uint8_t>(datagram[(*pos)++]);
    if (raw > static_cast<std::uint8_t>(ChatScope::k_team))
        throw std::runtime_error("net message: bad chat scope");
    return static_cast<ChatScope>(raw);
}

}  // namespace

std::vector<std::byte> encodeChat(ChatMessage const& message) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(message.scope)));
    putShortString(payload, message.text, k_max_chat_text_bytes);
    return withType(MessageType::k_chat, std::move(payload));
}

ChatMessage decodeChat(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_chat);
    std::size_t pos = 1;
    ChatMessage message;
    message.scope = getChatScope(datagram, &pos);
    message.text = getShortString(datagram, &pos, k_max_chat_text_bytes);
    return message;
}

std::vector<std::byte> encodeChatLine(ChatLine const& line) {
    std::vector<std::byte> payload;
    putU64le(payload, line.from_agent);
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(line.scope)));
    putShortString(payload, line.text, k_max_chat_text_bytes);
    payload.push_back(static_cast<std::byte>(line.spotted_agent.has_value() ? 1 : 0));
    if (line.spotted_agent.has_value()) putU64le(payload, *line.spotted_agent);
    return withType(MessageType::k_chat_line, std::move(payload));
}

ChatLine decodeChatLine(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_chat_line);
    std::size_t pos = 1;
    ChatLine line;
    line.from_agent = getU64le(datagram, &pos);
    line.scope = getChatScope(datagram, &pos);
    line.text = getShortString(datagram, &pos, k_max_chat_text_bytes);
    std::uint8_t const has_spot = getU8(datagram, &pos);
    if (has_spot > 1) throw std::runtime_error("net message: bad chat spot flag");
    if (has_spot == 1) line.spotted_agent = getU64le(datagram, &pos);
    return line;
}

std::vector<std::byte> encodeMatchEvent(MatchEventData const& event) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(event.kind)));
    appendVarint(payload, event.round_index);
    appendVarint(payload, event.subject_agent);
    appendVarint(payload, event.other_agent);
    payload.push_back(static_cast<std::byte>(event.winner_team));
    payload.push_back(static_cast<std::byte>(event.detail));
    appendZigzagVarint(payload, event.value);
    appendVarint(payload, static_cast<std::uint64_t>(static_cast<std::int64_t>(event.distance_mm)));
    appendZigzagVarint(payload, event.zone_index);
    return withType(MessageType::k_match_event, std::move(payload));
}

MatchEventData decodeMatchEvent(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_match_event);
    char const* const truncated = "net message: truncated match event";
    std::size_t pos = 1;
    auto const u8 = [&]() -> std::uint8_t {
        if (pos >= datagram.size()) throw std::runtime_error(truncated);
        return static_cast<std::uint8_t>(datagram[pos++]);
    };
    auto const varint = [&]() { return readFieldVarint(datagram, pos, truncated); };
    std::uint8_t const kind = u8();
    if (kind > static_cast<std::uint8_t>(MatchEventKind::k_flag_denial))
        throw std::runtime_error("net message: bad match event kind");
    MatchEventData event;
    event.kind = static_cast<MatchEventKind>(kind);
    std::uint64_t const round_index = varint();
    if (round_index > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("net message: match event round index above u32");
    event.round_index = static_cast<std::uint32_t>(round_index);
    event.subject_agent = varint();
    event.other_agent = varint();
    event.winner_team = u8();
    // k_team_joined alone may name the spectator sentinel (spectating is not a numbered team);
    // every other kind's winner_team must be a real team id.
    bool const spectating_ok =
        event.kind == MatchEventKind::k_team_joined && event.winner_team == k_spectator_team;
    if (!spectating_ok && event.winner_team > k_max_teams) {
        throw std::runtime_error("net message: bad team id");
    }
    event.detail = u8();
    std::int64_t const value = unzigzag(varint());
    if (value < std::numeric_limits<std::int32_t>::min() ||
        value > std::numeric_limits<std::int32_t>::max())
        throw std::runtime_error("net message: match event value outside int32");
    event.value = static_cast<std::int32_t>(value);
    if (event.kind == MatchEventKind::k_kill && event.value != 0 &&
        event.value != k_kill_value_midair) {
        throw std::runtime_error("net message: bad kill value");
    }
    if (event.kind == MatchEventKind::k_flag_denial && event.detail > 1) {
        throw std::runtime_error("net message: bad flag denial");
    }
    std::uint64_t const distance = varint();
    if (distance > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) {
        throw std::runtime_error("net message: bad event distance");
    }
    event.distance_mm = static_cast<std::int32_t>(distance);
    std::int64_t const zone_index = unzigzag(varint());
    if (zone_index < k_flag_no_zone || zone_index > k_max_event_zone_index) {
        throw std::runtime_error("net message: bad event zone");
    }
    event.zone_index = static_cast<std::int32_t>(zone_index);
    return event;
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
}

SpawnMarkerData getSpawnMarker(std::vector<std::byte> const& bytes, std::size_t* pos) {
    SpawnMarkerData m;
    m.x_mm = checkedWireMm(static_cast<std::int64_t>(getU64le(bytes, pos)));
    m.y_mm = checkedWireMm(static_cast<std::int64_t>(getU64le(bytes, pos)));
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
    if (*pos + 1 > bytes.size()) throw std::runtime_error("net message: truncated spawn marker");
    std::uint8_t const suit_byte = static_cast<std::uint8_t>(bytes[(*pos)++]);
    if (suit_byte >= toUnderlying(suit::SuitType::k_count))
        throw std::runtime_error("net message: bad suit");
    m.suit = static_cast<suit::SuitType>(suit_byte);
    return m;
}

}  // namespace

std::vector<std::byte> encodeSpawnMarkers(std::vector<SpawnMarkerEntryData> const& entries) {
    std::vector<std::byte> payload;
    std::uint8_t const count =
        static_cast<std::uint8_t>(std::min<std::size_t>(entries.size(), 255));
    payload.push_back(static_cast<std::byte>(count));
    for (std::uint8_t i = 0; i < count; ++i) {
        putU64le(payload, entries[i].agent_id);
        payload.push_back(static_cast<std::byte>(entries[i].team_id));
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
        if (pos >= datagram.size())
            throw std::runtime_error("net message: truncated spawn markers");
        entry.team_id = static_cast<std::uint8_t>(datagram[pos++]);
        entry.marker = getSpawnMarker(datagram, &pos);
        entries.push_back(entry);
    }
    return entries;
}

std::vector<std::byte> encodeAgentLoadouts(std::vector<AgentLoadoutEntryData> const& entries) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(entries.size())));
    for (AgentLoadoutEntryData const& entry : entries) {
        putU64le(payload, entry.agent_id);
        for (weapon::WeaponType const weapon : entry.loadout.weapons) {
            payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(weapon)));
        }
    }
    return withType(MessageType::k_agent_loadouts, std::move(payload));
}

std::vector<AgentLoadoutEntryData> decodeAgentLoadouts(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_agent_loadouts);
    std::size_t pos = 1;
    if (pos >= datagram.size()) throw std::runtime_error("net message: truncated agent loadouts");
    std::uint8_t const count = static_cast<std::uint8_t>(datagram[pos++]);
    std::vector<AgentLoadoutEntryData> entries;
    entries.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) {
        AgentLoadoutEntryData entry;
        entry.agent_id = getU64le(datagram, &pos);
        if (pos + k_inventory_slot_count > datagram.size()) {
            throw std::runtime_error("net message: truncated agent loadouts");
        }
        for (weapon::WeaponType& weapon : entry.loadout.weapons) {
            std::uint8_t const weapon_byte = static_cast<std::uint8_t>(datagram[pos++]);
            if (weapon_byte >= toUnderlying(weapon::WeaponType::k_count)) {
                throw std::runtime_error("net message: bad weapon");
            }
            weapon = static_cast<weapon::WeaponType>(weapon_byte);
        }
        entries.push_back(entry);
    }
    return entries;
}

namespace {

/// \brief Reads one byte at `*pos`, advancing it; throws on truncation.
std::uint8_t getActionByte(std::vector<std::byte> const& b, std::size_t* pos) {
    if (*pos >= b.size()) throw std::runtime_error("net message: truncated actions");
    return static_cast<std::uint8_t>(b[(*pos)++]);
}

void putI64le(std::vector<std::byte>& out, std::int64_t v) {
    putU64le(out, std::bit_cast<std::uint64_t>(v));
}

std::int64_t getI64le(std::vector<std::byte> const& b, std::size_t* pos) {
    return std::bit_cast<std::int64_t>(getU64le(b, pos));
}

void putPointMm(std::vector<std::byte>& out, Vec3Point<ExactLength> const& p) {
    putI64le(out, toMillimeters(p.x));
    putI64le(out, toMillimeters(p.y));
    putI64le(out, toMillimeters(p.z));
}

/// \brief The next point of three i64 mm components.
Vec3Point<ExactLength> getPointMm(std::vector<std::byte> const& b, std::size_t* pos) {
    std::int64_t const x = getI64le(b, pos);
    std::int64_t const y = getI64le(b, pos);
    std::int64_t const z = getI64le(b, pos);
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

}  // namespace

std::vector<std::byte> encodeActions(std::vector<AgentAction> const& actions) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(actions.size())));
    for (AgentAction const& action : actions) {
        payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(action.kind)));
        putI64le(payload, toNanos(action.tick));
        putU64le(payload, action.seq);
        payload.push_back(static_cast<std::byte>(action.slot));
        putU64le(payload, action.first_projectile_id);
        putPointMm(payload, action.basis.origin);
        putPointMm(payload, action.basis.aim_target);
        putI64le(payload, action.basis.shooter_velocity.x.numerical_value_in(mm / s));
        putI64le(payload, action.basis.shooter_velocity.y.numerical_value_in(mm / s));
        putI64le(payload, action.basis.shooter_velocity.z.numerical_value_in(mm / s));
        putU16le(payload, action.basis.yaw);
        putU16le(payload, std::bit_cast<std::uint16_t>(action.basis.pitch));
        for (std::int8_t const component : action.thrust) {
            payload.push_back(static_cast<std::byte>(std::bit_cast<std::uint8_t>(component)));
        }
    }
    return withType(MessageType::k_actions, std::move(payload));
}

std::vector<AgentAction> decodeActions(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_actions);
    std::size_t pos = 1;
    std::uint8_t const count = getActionByte(datagram, &pos);
    if (count == 0 || count > k_max_actions_per_message) {
        throw std::runtime_error("net message: bad action count");
    }
    std::vector<AgentAction> actions;
    actions.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) {
        AgentAction action;
        action.kind = static_cast<ActionKind>(getActionByte(datagram, &pos));
        action.tick = tickFromNanos(getI64le(datagram, &pos));
        action.seq = getU64le(datagram, &pos);
        action.slot = getActionByte(datagram, &pos);
        action.first_projectile_id = getU64le(datagram, &pos);
        action.basis.origin = getPointMm(datagram, &pos);
        action.basis.aim_target = getPointMm(datagram, &pos);
        std::int64_t const vx = getI64le(datagram, &pos);
        std::int64_t const vy = getI64le(datagram, &pos);
        std::int64_t const vz = getI64le(datagram, &pos);
        action.basis.shooter_velocity =
            Vec3<ExactSpeed>{vx * (mm / s), vy * (mm / s), vz * (mm / s)};
        if (pos + 4 > datagram.size()) throw std::runtime_error("net message: truncated actions");
        action.basis.yaw = getU16le(datagram, &pos);
        action.basis.pitch = std::bit_cast<std::int16_t>(getU16le(datagram, &pos));
        for (std::int8_t& component : action.thrust) {
            component = std::bit_cast<std::int8_t>(getActionByte(datagram, &pos));
        }
        if (!wireActionFieldsValid(action)) throw std::runtime_error("net message: bad action");
        actions.push_back(action);
    }
    return actions;
}

std::vector<std::byte> encodeActionVerdicts(std::vector<ActionVerdict> const& verdicts) {
    std::vector<std::byte> payload;
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(verdicts.size())));
    for (ActionVerdict const& verdict : verdicts) {
        putU64le(payload, verdict.seq);
        payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(verdict.kind)));
        putI64le(payload, toNanos(verdict.applied_at));
        payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(verdict.reason)));
    }
    return withType(MessageType::k_action_verdicts, std::move(payload));
}

std::vector<ActionVerdict> decodeActionVerdicts(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_action_verdicts);
    std::size_t pos = 1;
    std::uint8_t const count = getActionByte(datagram, &pos);
    std::vector<ActionVerdict> verdicts;
    verdicts.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) {
        ActionVerdict verdict;
        verdict.seq = getU64le(datagram, &pos);
        std::uint8_t const kind = getActionByte(datagram, &pos);
        if (kind >= k_verdict_kind_count) throw std::runtime_error("net message: bad verdict kind");
        verdict.kind = static_cast<VerdictKind>(kind);
        verdict.applied_at = tickFromNanos(getI64le(datagram, &pos));
        std::uint8_t const reason = getActionByte(datagram, &pos);
        if (reason >= k_action_reject_reason_count) {
            throw std::runtime_error("net message: bad verdict reason");
        }
        verdict.reason = static_cast<ActionRejectReason>(reason);
        verdicts.push_back(verdict);
    }
    return verdicts;
}

SpawnRequestData decodeSpawnRequest(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_spawn_request);
    // type(1) + suit(1) + weapons(k_inventory_slot_count, the arm slot included) + x_mm(8) +
    // y_mm(8) + dir_x_milli(4) + dir_y_milli(4) + reserve_only(1) + hold_until_release(1).
    std::size_t const header_bytes = 1 + 1 + k_inventory_slot_count + 8 + 8 + 4 + 4 + 1 + 1;
    if (datagram.size() < header_bytes) throw std::runtime_error("net message: truncated spawn");
    SpawnRequestData request;
    std::uint8_t const suit_byte = static_cast<std::uint8_t>(datagram[1]);
    if (suit_byte >= toUnderlying(suit::SuitType::k_count))
        throw std::runtime_error("net message: bad suit");
    request.loadout.suit = static_cast<suit::SuitType>(suit_byte);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        std::uint8_t const weapon_byte = static_cast<std::uint8_t>(datagram[2 + i]);
        if (weapon_byte >= toUnderlying(weapon::WeaponType::k_count))
            throw std::runtime_error("net message: bad weapon");
        request.loadout.weapons[i] = static_cast<weapon::WeaponType>(weapon_byte);
    }
    auto const get_i64 = [&](std::size_t offset) {
        std::uint64_t u = 0;
        for (int i = 0; i < 8; ++i) {
            u |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(datagram[offset + i]))
                 << (8 * i);
        }
        return static_cast<std::int64_t>(u);
    };
    std::size_t const x_offset = 2 + k_inventory_slot_count;
    request.x_mm = checkedWireMm(get_i64(x_offset));
    request.y_mm = checkedWireMm(get_i64(x_offset + 8));
    auto const get_i32 = [&](std::size_t offset) {
        std::uint32_t u = 0;
        for (int i = 0; i < 4; ++i) {
            u |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(datagram[offset + i]))
                 << (8 * i);
        }
        return static_cast<std::int32_t>(u);
    };
    std::size_t const dir_offset = x_offset + 16;
    request.dir_x_milli = get_i32(dir_offset);
    request.dir_y_milli = get_i32(dir_offset + 4);
    request.reserve_only = static_cast<std::uint8_t>(datagram[dir_offset + 8]) != 0;
    std::uint8_t const hold_byte = static_cast<std::uint8_t>(datagram[dir_offset + 9]);
    if (hold_byte > 1) throw std::runtime_error("net message: bad hold_until_release");
    request.hold_until_release = hold_byte != 0;
    return request;
}

std::vector<std::byte> encodeOverviewRequest() {
    return {static_cast<std::byte>(MessageType::k_overview_request)};
}

std::vector<std::byte> encodeOverview(OverviewFrame const& frame) {
    std::vector<std::byte> payload;
    putU64le(payload, static_cast<std::uint64_t>(frame.tick_ns));
    putU32le(payload, static_cast<std::uint32_t>(frame.map_width_mm));
    putU32le(payload, static_cast<std::uint32_t>(frame.map_depth_mm));

    std::size_t const agent_count = std::min(frame.agents.size(), k_overview_agent_cap);
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(agent_count)));
    for (std::size_t i = 0; i < agent_count; ++i) {
        OverviewAgent const& agent = frame.agents[i];
        putU64le(payload, agent.agent_id);
        putU32le(payload, static_cast<std::uint32_t>(agent.x_mm));
        putU32le(payload, static_cast<std::uint32_t>(agent.y_mm));
        putU16le(payload, static_cast<std::uint16_t>(agent.heading_milli_x));
        putU16le(payload, static_cast<std::uint16_t>(agent.heading_milli_y));
        payload.push_back(static_cast<std::byte>(agent.team_id));
        payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(agent.suit)));
        payload.push_back(static_cast<std::byte>(agent.is_viewer ? 1 : 0));
    }

    std::size_t const shot_count = std::min(frame.shots.size(), k_overview_shot_cap);
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(shot_count)));
    for (std::size_t i = 0; i < shot_count; ++i) {
        OverviewShot const& shot = frame.shots[i];
        putU32le(payload, static_cast<std::uint32_t>(shot.x_mm));
        putU32le(payload, static_cast<std::uint32_t>(shot.y_mm));
        payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(shot.kind)));
    }

    std::size_t const blast_count = std::min(frame.blasts.size(), k_overview_blast_cap);
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(blast_count)));
    for (std::size_t i = 0; i < blast_count; ++i) {
        OverviewBlast const& blast = frame.blasts[i];
        putU32le(payload, static_cast<std::uint32_t>(blast.x_mm));
        putU32le(payload, static_cast<std::uint32_t>(blast.y_mm));
        putU32le(payload, static_cast<std::uint32_t>(blast.radius_mm));
        putU64le(payload, static_cast<std::uint64_t>(blast.age_ns));
        payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(blast.kind)));
    }

    std::size_t const flag_count = std::min(frame.flags.size(), k_overview_flag_cap);
    payload.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(flag_count)));
    for (std::size_t i = 0; i < flag_count; ++i) {
        OverviewFlag const& flag = frame.flags[i];
        putU32le(payload, static_cast<std::uint32_t>(flag.x_mm));
        putU32le(payload, static_cast<std::uint32_t>(flag.y_mm));
        putU32le(payload, static_cast<std::uint32_t>(flag.stand_x_mm));
        putU32le(payload, static_cast<std::uint32_t>(flag.stand_y_mm));
        payload.push_back(static_cast<std::byte>(flag.team_id));
        payload.push_back(static_cast<std::byte>(flag.at_home ? 1 : 0));
    }

    return withType(MessageType::k_overview, std::move(payload));
}

OverviewFrame decodeOverview(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_overview);
    std::size_t pos = 1;
    OverviewFrame frame;
    frame.tick_ns = static_cast<std::int64_t>(getU64le(datagram, &pos));
    frame.map_width_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
    frame.map_depth_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));

    std::uint8_t const agent_count = getU8(datagram, &pos);
    if (agent_count > k_overview_agent_cap) {
        throw std::runtime_error("net message: overview agent count over cap");
    }
    frame.agents.reserve(agent_count);
    for (std::uint8_t i = 0; i < agent_count; ++i) {
        OverviewAgent agent;
        agent.agent_id = getU64le(datagram, &pos);
        agent.x_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        agent.y_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        agent.heading_milli_x = static_cast<std::int16_t>(getU16le(datagram, &pos));
        agent.heading_milli_y = static_cast<std::int16_t>(getU16le(datagram, &pos));
        agent.team_id = getU8(datagram, &pos);
        if (agent.team_id > k_max_teams) throw std::runtime_error("net message: overview bad team");
        std::uint8_t const suit_byte = getU8(datagram, &pos);
        if (suit_byte >= toUnderlying(suit::SuitType::k_count))
            throw std::runtime_error("net message: overview bad suit");
        agent.suit = static_cast<suit::SuitType>(suit_byte);
        agent.is_viewer = getU8(datagram, &pos) != 0;
        frame.agents.push_back(agent);
    }

    std::uint8_t const shot_count = getU8(datagram, &pos);
    if (shot_count > k_overview_shot_cap) {
        throw std::runtime_error("net message: overview shot count over cap");
    }
    frame.shots.reserve(shot_count);
    for (std::uint8_t i = 0; i < shot_count; ++i) {
        OverviewShot shot;
        shot.x_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        shot.y_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        std::uint8_t const kind_byte = getU8(datagram, &pos);
        if (kind_byte >= toUnderlying(weapon::ProjectileType::k_count)) {
            throw std::runtime_error("net message: overview bad kind");
        }
        shot.kind = static_cast<weapon::ProjectileType>(kind_byte);
        frame.shots.push_back(shot);
    }

    std::uint8_t const blast_count = getU8(datagram, &pos);
    if (blast_count > k_overview_blast_cap) {
        throw std::runtime_error("net message: overview blast count over cap");
    }
    frame.blasts.reserve(blast_count);
    for (std::uint8_t i = 0; i < blast_count; ++i) {
        OverviewBlast blast;
        blast.x_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        blast.y_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        blast.radius_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        blast.age_ns = static_cast<std::int64_t>(getU64le(datagram, &pos));
        std::uint8_t const blast_kind_byte = getU8(datagram, &pos);
        if (blast_kind_byte >= toUnderlying(weapon::ProjectileType::k_count)) {
            throw std::runtime_error("net message: overview bad kind");
        }
        blast.kind = static_cast<weapon::ProjectileType>(blast_kind_byte);
        frame.blasts.push_back(blast);
    }

    std::uint8_t const flag_count = getU8(datagram, &pos);
    if (flag_count > k_overview_flag_cap) {
        throw std::runtime_error("net message: overview flag count over cap");
    }
    frame.flags.reserve(flag_count);
    for (std::uint8_t i = 0; i < flag_count; ++i) {
        OverviewFlag flag;
        flag.x_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        flag.y_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        flag.stand_x_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        flag.stand_y_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
        flag.team_id = getU8(datagram, &pos);
        if (flag.team_id > k_max_teams) throw std::runtime_error("net message: overview bad team");
        std::uint8_t const at_home_byte = getU8(datagram, &pos);
        if (at_home_byte > 1) throw std::runtime_error("net message: overview bad at_home");
        flag.at_home = at_home_byte != 0;
        frame.flags.push_back(flag);
    }

    return frame;
}

std::vector<std::byte> encodeOverviewTerrainRequest() {
    return {static_cast<std::byte>(MessageType::k_overview_terrain_request)};
}

std::vector<std::byte> encodeOverviewTerrain(OverviewTerrain const& terrain) {
    std::vector<std::byte> payload;
    putU32le(payload, static_cast<std::uint32_t>(terrain.map_width_mm));
    putU32le(payload, static_cast<std::uint32_t>(terrain.map_depth_mm));
    putU16le(payload, static_cast<std::uint16_t>(terrain.cols));
    putU16le(payload, static_cast<std::uint16_t>(terrain.rows));
    payload.reserve(payload.size() + terrain.shade.size());
    for (std::uint8_t const shade : terrain.shade) payload.push_back(static_cast<std::byte>(shade));
    return withType(MessageType::k_overview_terrain, std::move(payload));
}

OverviewTerrain decodeOverviewTerrain(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_overview_terrain);
    std::size_t pos = 1;
    OverviewTerrain terrain;
    terrain.map_width_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
    terrain.map_depth_mm = static_cast<std::int32_t>(getU32le(datagram, &pos));
    std::uint16_t const cols = getU16le(datagram, &pos);
    std::uint16_t const rows = getU16le(datagram, &pos);
    if (cols < 1 || cols > 128 || rows < 1 || rows > 128) {
        throw std::runtime_error("net message: overview terrain bad grid size");
    }
    terrain.cols = cols;
    terrain.rows = rows;
    std::size_t const cell_count = static_cast<std::size_t>(cols) * rows;
    if (pos + cell_count != datagram.size()) {
        throw std::runtime_error("net message: overview terrain truncated or oversized");
    }
    terrain.shade.resize(cell_count);
    for (std::size_t i = 0; i < cell_count; ++i) {
        terrain.shade[i] = static_cast<std::uint8_t>(datagram[pos + i]);
    }
    return terrain;
}

}  // namespace unbound
