/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/client/input_lead.hpp"
#include "src/unbound/client/input_uplink.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/net/snapshot_intake.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/session/joiner_link.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tests/stress/link_conditioner.hpp"
#include "tests/stress/traffic_tally.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

/// \brief What one StressClient connects to, how it plays and which link conditions it runs under.
struct StressClientConfig {
    std::string host_address = "127.0.0.1";          ///< the host's address
    std::uint16_t port = 7777;                       ///< the host's port
    std::uint8_t team_id = 1;                        ///< the team the client asks to join
    suit::SuitType suit = suit::SuitType::k_medium;  ///< the suit of every spawn request
    /// \brief Artificial link conditions, applied to both directions of the client's link.
    /// \detail Every message the client receives passes one LinkConditioner and every message it
    ///   sends passes another, each with these conditions: a message is lost with the probability
    ///   messageLossProbability gives for its datagram count, else delayed by ping_ms / 2 plus a
    ///   uniform draw from [0, jitter_ms] ms. The round trip therefore grows by ping_ms plus up to
    ///   2 * jitter_ms. Messages are released only in the client loop, which runs every 10 ms:
    ///   received messages are offered to the conditioner when the loop reads the socket and
    ///   released in the same or a later iteration, sent ones are released at the end of each
    ///   iteration, so every delay resolves to that period. With all three at 0 a received
    ///   message is processed in the loop iteration that read it and a sent one leaves at the end
    ///   of the iteration that queued it. The two directions draw from separate generators seeded
    ///   from `input_seed`.
    LinkConditions link;
    /// \brief Whether the client fills TrafficTally's delta part and agent entry fields.
    /// \detail Costs client CPU (it re-serializes every remembered snapshot into records). When
    ///   false, `StressClientMetrics::traffic.delta_part_bytes` and the four
    ///   `owner_entry_*` / `public_entry_*` fields stay 0; every other traffic field is filled
    ///   either way.
    bool tally = false;
    /// \brief Whether the client predicts its own agent alone, which keeps the cost of its
    ///   prediction independent of the number of agents.
    /// \detail When true, every other agent is taken out of each world its GameClient is built from
    ///   or corrected with, so contacts with other agents are not predicted; the snapshots correct
    ///   them. Everything else is as when false: the client decodes every snapshot, acks, authors
    ///   its actions, fires, respawns and counts the same, and the host sees the same kinds of
    ///   datagrams.
    bool light = false;
    std::uint32_t input_seed = 0;        ///< seeds the movement phase and both link conditioners
    std::string player_name = "stress";  ///< the display name sent in the player info
    int client_index = 0;                ///< spreads the spawn requests around the map
    int duration_ticks = 6000;           ///< the client stops after this many played ticks
    /// From 10 s after run() starts, every datagram this client sends is dropped for this many ms
    /// (0: never).
    int stall_uplink_ms = 0;
    /// The map the host plays: the client predicts its own agent on it (GameClient) to author its
    /// actions. Shared, never copied per client.
    std::shared_ptr<GameMap const> map;
};

/// \brief What one StressClient measured; read after run() returns.
/// \detail Written by the client's own thread only; not synchronized.
struct StressClientMetrics {
    /// Client loop iterations spent in play (one per 10 ms loop).
    int ticks_played = 0;
    /// Snapshot messages (k_snapshot_part) the down conditioner released to the client, counted
    /// before decoding: undecodable ones count too, applied or not. A snapshot tick sent as
    /// several parts counts once per part.
    int snapshots_received = 0;
    int events_received = 0;  ///< game events delivered from the current map generation
    /// Bytes the client's socket sent: only messages its up conditioner released, none it dropped.
    std::int64_t bytes_sent = 0;
    /// Bytes the client's socket received, counted before the down conditioner can drop or delay.
    std::int64_t bytes_received = 0;
    /// \brief Datagrams from the host the client's socket dropped for a missing or wrong host tag
    ///   (UdpChannel::hostTagDrops); 0 against an honest host. Set when run() returns.
    std::uint64_t host_tag_drops = 0;
    /// \brief Mean round trip of the pongs received, in ms; 0 when no pong arrived.
    /// \detail Measured from the clock reading stored in the ping, taken before the ping enters
    ///   the up conditioner, to the loop iteration that processes the pong after the down
    ///   conditioner. It includes the delay of both conditioners, so with link.ping_ms = P it is
    ///   at least 2 * (P / 2) (integer division: P for even P, P - 1 for odd). Set when run()
    ///   returns.
    double avg_rtt_ms = 0.0;
    double max_rtt_ms = 0.0;  ///< the largest single round trip among those avg_rtt_ms averages
    /// ms from run() start to the first time the client entered play; 0 if it never did.
    double connect_time_ms = 0.0;
    int deaths = 0;  ///< times the client lost its agent and went to respawn
    /// \brief The client's traffic, filled by this client alone (merge for a total).
    /// \detail `traffic.snapshot_sizes` holds one entry per snapshot message counted in
    ///   snapshots_received (decodable or not), so the entry counts over all kinds sum to
    ///   snapshots_received. Parts are held in a SnapshotIntake; after each batch of received
    ///   messages the client applies the newest tick above the last applied one whose part 0
    ///   arrived and whose parts decode, whole or partial, and remembers every tick whose parts are
    ///   all held as a baseline. While it plays, every k_inputs acks the newest one, together with
    ///   its reliable stream; before that it acks no snapshot. `traffic.snapshots_applied` counts
    ///   the applied snapshots, so it is at most snapshots_received; `traffic.partial_applied`
    ///   counts the applied ticks that lacked some part; `traffic.parts_per_tick` holds the header
    ///   count of every part 0 received. `traffic.delta_part_bytes` and the owner and public entry
    ///   fields stay 0 unless StressClientConfig::tally is set; with it, they are filled for every
    ///   remembered tick whose parts name a base tick the client still holds the records of.
    TrafficTally traffic;
};

// The weapon defaultLoadout(suit) carries in its small inventory slot -- every suit has one, so
// this is what a StressClient always fires.
weapon::WeaponType weaponForSuit(suit::SuitType suit);
// Read from weapon_table.hpp's own catalogue -- never a duplicated number.
int fireCooldownTicks(weapon::WeaponType weapon);

/// \brief A headless player on its own UDP link: joins a host, plays from generated input and
///   measures its traffic (StressClientMetrics).
/// \detail It pings from the loop iteration that takes in its first Welcome on, before it has
///   spawned, and goes on in every later state until it is done. While it plays, it predicts up to
///   its input lead over the newest snapshot, but per loop iteration at most as many ticks as the
///   game's client does, so its first few inputs can reach the host late while it builds up that
///   lead.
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

    /// \brief The next tick's controls. Stamped `m_server_tick_ns` (the newest snapshot) plus the
    ///   ticks since that snapshot plus `stampTicksAfterSnapshot(m_round_trip)`.
    PlayerInputState buildInput();
    void sendHello();
    void sendSpawnRequest();
    void processDatagrams();
    void sendUp(std::vector<std::byte> message);
    void flushUp();
    void recordSnapshot(std::vector<std::byte> const& datagram, SnapshotKind snapshot_kind);
    /// \brief Adds the delta bytes of `received` against the base `header` names (the baseline
    ///   of base_tick_ns) to the tally, skipped when it names no tick or one without tally records;
    ///   then keeps `received`'s records.
    void tallyDelta(SnapshotPartHeader const& header, ReceivedSnapshot const& received);
    void applyReceived(ReceivedSnapshot const& received);
    void applySnapshotParts();

    StressClientConfig m_config;
    UdpChannel m_link;
    // Every message m_link receives passes m_down before unwrap; every send passes m_up.
    LinkConditioner m_down;
    LinkConditioner m_up;
    // The game client's stream (joinedClientReliableConfig): carries spawn and team requests,
    // never authored actions. Every k_inputs carries its ack. Reset to the epoch of the first
    // Welcome that answers its Hello (welcomeRestartsStream).
    ReliableStream m_reliable{joinedClientReliableConfig()};
    // The authored actions the host has not acknowledged; every k_inputs carries them.
    ActionOutbox m_outbox;
    // m_reliable's clock: one per run() iteration, never reset (m_tick restarts at every spawn).
    std::int64_t m_reliable_now_ticks = 0;
    // This client's own prediction (from its Welcome on), which authors its actions. It takes the
    // rounds of a snapshot as the game client does (RemoteRoundSource::k_feed) but is never fed
    // other agents' rounds, so it holds none. With config.light its world holds no other agent.
    std::optional<GameClient> m_client;
    // Every agent's loadout learned from k_agent_loadouts rows and Welcome worlds, cleared on a new
    // map generation; put back into every rebuilt m_client for the agents its Welcome lacks.
    // ISSUE 26-11-04-15 Receiver loadout cache untestable, and reconnect loadouts may meet a stale
    // reliable mark
    std::unordered_map<std::uint64_t, AgentLoadout> m_agent_loadouts;
    std::uint64_t m_next_action_seq = 1;
    // The host's announced movement mode and match rules (never part of a snapshot), re-armed on
    // every rebuilt client.
    std::optional<MovementConstraint> m_constraint;
    std::optional<SimRulesData> m_sim_rules;
    // The agent id, map generation, world tick and stream epoch of the last adopted Welcome and
    // the nonce of its one Hello episode (seeded from client_index): a stale Welcome and a
    // k_game_events batch of another generation are dropped.
    JoinerLink m_joiner_link;
    // The held snapshot parts and the delta baselines this client remembered.
    SnapshotIntake m_intake;
    // With config.tally: the part datagrams of every held tick, by tick, decoded once
    // remembered.
    std::map<std::int64_t, std::vector<std::vector<std::byte>>> m_tally_parts;
    // With config.tally: the records of every snapshot remembered (the set m_intake holds), by
    // tick, the base of the next delta.
    std::map<std::int64_t, SnapshotRecords> m_tally_records;
    std::optional<std::chrono::steady_clock::time_point> m_last_applied_at;

    State m_state = State::k_connecting;
    int m_tick = 0;
    std::int64_t m_server_tick_ns = 0;
    std::deque<PlayerControls> m_input_history;
    StressClientMetrics m_metrics;

    std::chrono::steady_clock::time_point m_start_time;
    std::chrono::steady_clock::time_point m_last_hello;
    std::chrono::steady_clock::time_point m_last_ping;
    std::chrono::steady_clock::time_point m_last_spawn_request;

    std::optional<RoundTripNs> m_round_trip;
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
