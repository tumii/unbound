#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/world_state.hpp"

namespace fpsz {

// A Welcome carrying this agent id means "connected but not spawned yet": the
// client has the world (to render) but no body -- it must send a SpawnRequest
// (from the bird's-eye picker) to get one. Also what a client reports as its
// local id while dead/unspawned, so the app shows the respawn screen.
inline constexpr std::uint64_t k_unspawned_agent_id = 0xFFFFFFFFFFFFFFFFULL;

// The tiny wire protocol layered on the datagram Channel: every datagram is one
// message, tagged by a leading type byte, with a serialized payload (from
// sync/serialization) after it. Just enough for a single joiner to connect to a
// listen-server host, choose a spawn, and exchange inputs/snapshots.
enum class MessageType : std::uint8_t {
    k_hello = 1,          // client -> server: request to join (no body yet)
    k_welcome = 2,        // server -> client: assigned agent id + WorldState
    k_inputs = 3,         // client -> server: a redundant batch of recent inputs
    k_snapshot = 4,       // server -> client: authoritative WorldState
    k_spawn_request = 5,  // client -> server: spawn/respawn me here (server owns spawn)
    k_ping = 6,           // client -> server: latency probe (opaque i64 stamp)
    k_pong = 7,           // server -> client: the ping's stamp echoed verbatim
};

// A client's requested spawn: which suit, and where on the (shared, uniform)
// plane. The server owns the actual spawn -- it resolves the ground height and
// assigns the agent id -- so this only carries intent.
struct SpawnRequestData {
    SuitType suit = SuitType::k_light;
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
};

std::vector<std::byte> encodeHello();
std::vector<std::byte> encodeWelcome(std::uint64_t agent_id, WorldState const& world);
std::vector<std::byte> encodeInputs(std::vector<PlayerInputState> const& inputs);
std::vector<std::byte> encodeSnapshot(WorldState const& world);
std::vector<std::byte> encodeSpawnRequest(SpawnRequestData const& request);
// The stamp is opaque to the server (the client uses its own monotonic clock
// and measures RTT when the echo returns) -- the server just echoes it.
std::vector<std::byte> encodePing(std::int64_t stamp);
std::vector<std::byte> encodePong(std::int64_t stamp);

// The datagram's message type. Throws std::runtime_error on an empty datagram or
// an unrecognized type byte.
MessageType messageType(std::vector<std::byte> const& datagram);

// Decoders. Each throws std::runtime_error if the datagram's type doesn't match
// or its payload is truncated.
std::uint64_t decodeWelcomeAgentId(std::vector<std::byte> const& datagram);
WorldState decodeWelcomeWorld(std::vector<std::byte> const& datagram);
std::vector<PlayerInputState> decodeInputs(std::vector<std::byte> const& datagram);
WorldState decodeSnapshot(std::vector<std::byte> const& datagram);
SpawnRequestData decodeSpawnRequest(std::vector<std::byte> const& datagram);
std::int64_t decodePing(std::vector<std::byte> const& datagram);
std::int64_t decodePong(std::vector<std::byte> const& datagram);

}  // namespace fpsz
