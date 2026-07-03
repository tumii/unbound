#include "src/fpsz/server/game_host.hpp"

#include <utility>
#include <vector>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/net/messages.hpp"

namespace fpsz {

namespace {
// Cap on the input jitter buffer -- past this the oldest is dropped so a
// sustained backlog (client faster than the server, or a burst) can't add
// unbounded latency. ~8 ticks = 80ms worst case.
constexpr std::size_t k_max_queued_inputs = 8;
}  // namespace

GameHost::GameHost(GameMap map, WorldState initial, Channel* client_link,
                   SpawnFactory spawn_factory, std::size_t history_capacity,
                   int snapshot_period_ticks)
    : m_server(std::move(map), std::move(initial), history_capacity),
      m_link(client_link),
      m_spawn_factory(std::move(spawn_factory)),
      m_snapshot_period_ticks(snapshot_period_ticks < 1 ? 1 : snapshot_period_ticks) {}

void GameHost::setLocalInput(PlayerInputState input) { m_server.setInput(k_ego_agent_id, input); }

void GameHost::respawnLocal(PlayerState spawn) {
    m_server.resetAgent(k_ego_agent_id, std::move(spawn));
}

void GameHost::poll() {
    for (std::vector<std::byte> const& datagram : m_link->receive()) {
        switch (messageType(datagram)) {
            case MessageType::k_hello:
                // Register the connection; do NOT spawn a body -- the client
                // chooses a spawn via the bird's-eye picker and follows up with a
                // SpawnRequest. Report its id (or the unspawned sentinel) + world.
                m_link->send(
                    encodeWelcome(m_client_id.value_or(k_unspawned_agent_id), m_server.state()));
                break;
            case MessageType::k_spawn_request: {
                SpawnRequestData const request = decodeSpawnRequest(datagram);
                PlayerState spawn = m_spawn_factory(request.suit, static_cast<double>(request.x_mm),
                                                    static_cast<double>(request.y_mm));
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
                    // Redundant batch: enqueue only inputs we haven't applied yet
                    // (ts > last applied), keyed by timestamp so duplicates from
                    // the redundancy collapse and everything stays ordered.
                    for (PlayerInputState const& in : decodeInputs(datagram)) {
                        std::int64_t const ns = toNanos(in.timestamp);
                        if (ns > m_last_input_ns) m_input_queue[ns] = in;
                    }
                    while (m_input_queue.size() > k_max_queued_inputs) {
                        m_input_queue.erase(m_input_queue.begin());  // drop oldest past the cap
                    }
                }
                break;
            case MessageType::k_welcome:
            case MessageType::k_snapshot:
                break;  // server-authored messages: a host never receives them
        }
    }
}

void GameHost::tick(WorldStepTiming* timing_out) {
    // Apply the next buffered client input in order (one per tick), so no input
    // edge is skipped; if none is queued, the server reuses the last (coast).
    if (m_client_id && !m_input_queue.empty()) {
        auto const next = m_input_queue.begin();
        m_server.setInput(*m_client_id, next->second);
        m_last_input_ns = next->first;
        m_input_queue.erase(next);
    }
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
