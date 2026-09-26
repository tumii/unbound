#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_events.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "unbound/common/suit/suit_type.hpp"

namespace unbound {

struct StressClientConfig {
    std::string host_address = "127.0.0.1";
    std::uint16_t port = 7777;
    std::uint8_t team_id = 1;
    suit::SuitType suit = suit::SuitType::k_medium;
    int artificial_ping_ms = 0;
    int artificial_jitter_ms = 0;
    double artificial_loss_pct = 0.0;
    std::uint32_t input_seed = 0;
    std::string player_name = "stress";
    int client_index = 0;
    int duration_ticks = 6000;
};

struct StressClientMetrics {
    int ticks_played = 0;
    int snapshots_received = 0;
    int delta_snapshots_received = 0;
    int events_received = 0;
    std::int64_t bytes_sent = 0;
    std::int64_t bytes_received = 0;
    double avg_rtt_ms = 0.0;
    double max_rtt_ms = 0.0;
    double connect_time_ms = 0.0;
    int deaths = 0;
};

// The weapon defaultLoadout(suit) carries in its small inventory slot -- every suit has one, so
// this is what a StressClient always fires.
weapon::WeaponType weaponForSuit(suit::SuitType suit);
// Read from weapon_table.hpp's own catalogue -- never a duplicated number.
int fireCooldownTicks(weapon::WeaponType weapon);

class StressClient {
   public:
    explicit StressClient(StressClientConfig config);

    void run(std::atomic<bool> const& stop);

    StressClientMetrics const& metrics() const { return m_metrics; }

   private:
    enum class State {
        k_connecting,
        k_joining,
        k_spawning,
        k_playing,
        k_respawning,
        k_done,
    };

    enum class MovePhase {
        k_jet,
        k_ski,
        k_jump,
    };

    PlayerInputState buildInput();
    void sendHello();
    void sendSpawnRequest();
    void processDatagrams();

    StressClientConfig m_config;
    UdpChannel m_link;
    ReliableStream m_reliable;
    ReliableEventReceiver m_event_receiver;
    State m_state = State::k_connecting;
    std::uint64_t m_agent_id = k_unspawned_agent_id;
    int m_tick = 0;
    std::int64_t m_server_tick_ns = 0;
    std::deque<PlayerInputState> m_input_history;
    StressClientMetrics m_metrics;

    std::chrono::steady_clock::time_point m_start_time;
    std::chrono::steady_clock::time_point m_last_hello;
    std::chrono::steady_clock::time_point m_last_ping;
    std::chrono::steady_clock::time_point m_last_spawn_request;

    double m_rtt_sum = 0.0;
    int m_rtt_count = 0;

    int m_tick_at_sync = 0;

    // State-driven input generation: every suit's own defaultLoadout small slot always holds a
    // weapon (light: a disc launcher; medium/heavy: a chaingun), so this one fixed slot is what
    // every stress client fires from -- see weaponForSuit.
    weapon::WeaponType m_weapon = weapon::WeaponType::k_disc_launcher_s;
    MovePhase m_move_phase = MovePhase::k_jet;
    int m_jump_ticks_left = 0;
    std::int32_t m_energy = 0;
    std::int32_t m_energy_max = 1000;
    int m_last_fire_ack_tick = -1000;
    bool m_fire_pending = false;
};

}  // namespace unbound
