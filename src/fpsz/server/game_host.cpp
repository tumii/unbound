#include "src/fpsz/server/game_host.hpp"

#include <algorithm>
#include <exception>
#include <utility>
#include <vector>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/net/messages.hpp"

namespace fpsz {

GameHost::GameHost(GameMap map, WorldState initial, Channel* client_link,
                   SpawnFactory spawn_factory, std::size_t history_capacity,
                   int snapshot_period_ticks)
    : m_map_half_width_mm(map.width_m * 1000.0 / 2.0),
      m_map_half_depth_mm(map.depth_m * 1000.0 / 2.0),
      m_server(std::move(map), std::move(initial), history_capacity),
      m_link(client_link),
      m_spawn_factory(std::move(spawn_factory)),
      m_snapshot_period_ticks(snapshot_period_ticks < 1 ? 1 : snapshot_period_ticks) {}

void GameHost::setLocalInput(PlayerInputState input) { m_server.setInput(k_ego_agent_id, input); }

void GameHost::respawnLocal(PlayerState spawn) {
    m_server.resetAgent(k_ego_agent_id, std::move(spawn));
}

void GameHost::poll() {
    for (std::vector<std::byte> const& datagram : m_link->receive()) {
        try {
            switch (messageType(datagram)) {
                case MessageType::k_hello:
                    // Register the connection; do NOT spawn a body -- the client
                    // chooses a spawn via the bird's-eye picker and follows up with
                    // a SpawnRequest. Report its id (or the unspawned sentinel) +
                    // world.
                    m_link->send(encodeWelcome(m_client_id.value_or(k_unspawned_agent_id),
                                               m_server.state()));
                    break;
                case MessageType::k_spawn_request: {
                    SpawnRequestData const request = decodeSpawnRequest(datagram);
                    // The requested spot is client-supplied intent: clamp it to
                    // the map before it reaches the spawn factory, so a hostile
                    // or buggy client can't spawn at absurd coordinates. Map
                    // grids are centered on world (0,0) (see sampleGround), so
                    // the valid range is +-half the extent.
                    double const x_mm = std::clamp(static_cast<double>(request.x_mm),
                                                   -m_map_half_width_mm, m_map_half_width_mm);
                    double const y_mm = std::clamp(static_cast<double>(request.y_mm),
                                                   -m_map_half_depth_mm, m_map_half_depth_mm);
                    PlayerState spawn = m_spawn_factory(request.suit, x_mm, y_mm);
                    if (!m_client_id) {
                        m_client_id = m_server.addAgent(std::move(spawn));  // first spawn: new id
                    } else {
                        m_server.resetAgent(*m_client_id, std::move(spawn));  // respawn: keep id
                    }
                    m_link->send(encodeWelcome(*m_client_id, m_server.state()));
                    break;
                }
                case MessageType::k_inputs:
                    if (m_client_id) {
                        // Tick-tagged redundant batch: the server applies each at
                        // exactly its tagged tick; duplicate tags from the
                        // redundancy collapse inside queueInput.
                        for (PlayerInputState const& in : decodeInputs(datagram)) {
                            m_server.queueInput(*m_client_id, in);
                        }
                    }
                    break;
                case MessageType::k_ping:
                    // Latency probe: echo the opaque stamp straight back. The
                    // client measures RTT on the echo and adapts its
                    // prediction lead from it.
                    m_link->send(encodePong(decodePing(datagram)));
                    break;
                case MessageType::k_welcome:
                case MessageType::k_snapshot:
                case MessageType::k_pong:
                    break;  // server-authored messages: a host never receives them
            }
        } catch (std::exception const&) {
            // Anyone can send UDP to this port: a malformed/stray datagram
            // (unknown type byte, truncated payload) must be dropped, never
            // allowed to unwind the host's thread.
        }
    }
}

void GameHost::tick(WorldStepTiming* timing_out) {
    m_server.tick(timing_out);
    ++m_ticks_since_start;
    // send() is a no-op until a client is latched, so broadcasting
    // unconditionally on cadence is fine -- and it lets a connected-but-unspawned
    // client render the world in its bird's-eye picker.
    if (m_ticks_since_start % static_cast<std::uint64_t>(m_snapshot_period_ticks) == 0) {
        m_link->send(encodeSnapshot(m_server.state()));
    }
}

}  // namespace fpsz
