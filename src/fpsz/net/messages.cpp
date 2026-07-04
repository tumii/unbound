#include "src/fpsz/net/messages.hpp"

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

std::vector<std::byte> encodeSnapshot(WorldState const& world) {
    return withType(MessageType::k_snapshot, serializeWorldState(world));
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
        raw > static_cast<std::uint8_t>(MessageType::k_pong)) {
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

WorldState decodeSnapshot(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_snapshot);
    return deserializeWorldState(payloadOf(datagram, 1));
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
