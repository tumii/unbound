#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <unordered_map>
#include <utility>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/match_phase.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {

/// \brief Client-side simulation: runs the same deterministic stepWorld kernel locally to predict
///   ahead of the authoritative server, then reconciles on each snapshot by rolling back to it and
///   replaying the client's own logged inputs forward.
/// \detail Every other agent is predicted with no input between snapshots. Headless (no SDL) so
///   it's unit-testable and the app can wrap it.
class GameClient {
   public:
    /// \brief Constructs from the server's initial state.
    /// \detail `initial` is the world as of the server's tick-0 snapshot (the client and server
    ///   must start from the same state) -- in practice the Welcome, which carries every agent's
    ///   loadout: the loadout of every agent in `initial` is remembered as if setAgentLoadout had
    ///   been called for it. `local_agent_id` is the server-assigned id of the agent this client
    ///   controls.
    GameClient(GameMap map, std::uint64_t local_agent_id, WorldState initial,
               std::size_t input_log_capacity);

    /// \brief Remembers `loadout` for `agent_id` and writes it into that agent now, if present.
    /// \detail Every later applySnapshot (full or lean) writes the remembered loadout into the
    ///   agent with that id before replaying (a snapshot never carries loadouts); an agent with no
    ///   remembered loadout keeps the snapshot's own value-initialised one. A full snapshot
    ///   without that id forgets it.
    void setAgentLoadout(std::uint64_t agent_id, AgentLoadout const& loadout);

    /// \brief Advances one tick: local agent uses `local_input`, others get no input.
    /// \detail Stamps the input with the tick it produces (the tag GameServer::queueInput applies
    ///   it at) before stepping -- required for reconciliation replay to converge. Logs the
    ///   stamped input and returns it: the caller must transmit the returned value, not the one
    ///   passed in. `debug_out`, if non-null, receives the predicted tick's per-agent debug
    ///   samples (see stepWorld's `debug_out`).
    [[nodiscard]] PlayerInputState predict(PlayerInputState local_input,
                                           std::vector<AgentDebugSample>* debug_out = nullptr);

    /// \brief Server-authoritative correction: adopts `authoritative` (tick <= the client's
    ///   current tick) and replays the logged local inputs after it, so prediction continues from
    ///   corrected ground truth. Log entries at/before the snapshot tick are dropped.
    /// \detail When `full` is true (default), the entire world is adopted including projectiles
    ///   and explosions (server-truth correction). When false (lean snapshot), projectiles and
    ///   explosions are preserved from the client's predicted state so own predicted shots survive
    ///   across lean applies.
    void applySnapshot(WorldState const& authoritative, bool full = true);

    /// \brief Sticky session-constraint override: WorldState::constraint is not serialized, so
    ///   every deserialized snapshot reads CLAMPED -- the override must be re-applied before
    ///   replay, or a predicted client would silently re-clamp.
    /// \detail Applied immediately on set and again at the top of every applySnapshot, before the
    ///   replay steps. Like GameServer::setConstraint, a plane carried by the constraint
    ///   re-points the world's `slice` (the clamped plane's source of truth); the server holds
    ///   the same plane, so the two stay consistent.
    void setConstraintOverride(MovementConstraint const& constraint);

    /// \brief Sticky match-state override, mirroring setConstraintOverride exactly:
    ///   WorldState::phase/friendly_fire are not serialized, so every deserialized snapshot reads
    ///   the defaults (live, no friendly fire) -- the override must be re-applied before replay.
    /// \detail Applied immediately on set and again at the top of every applySnapshot.
    void setMatchOverride(MatchPhase phase, bool friendly_fire);

    /// \brief Whether the local agent's step refused a ski grab in the most recent predict()
    ///   (false before the first predict and when the local agent has no body).
    [[nodiscard]] bool lastAttachRefused() const { return m_last_attach_refused; }

    WorldState const& state() const { return m_world; }
    TickPoint tick() const { return m_world.tick; }
    std::uint64_t localAgentId() const { return m_local_agent_id; }

   private:
    // Order must match m_world.agents (WorldInput is parallel-by-index); every agent but the
    // local one gets a no-input default, EXCEPT desired_slot, seeded from that agent's own
    // current_slot (mirrors GameServer::tick()'s fallback) so predicting a remote never reads
    // as "switch to slot 0" and momentarily equips melee ahead of the correcting snapshot.
    WorldInput buildInput(PlayerInputState const& local_input) const;

    // Applies the sticky constraint override (if set) to m_world -- see
    // setConstraintOverride.
    void applyConstraintOverride();

    // Applies the sticky match override (if set) to m_world -- see
    // setMatchOverride.
    void applyMatchOverride();

    // Writes every remembered loadout into the m_world agent with the same id -- see
    // setAgentLoadout.
    void applyLoadouts();

    GameMap m_map;
    std::uint64_t m_local_agent_id;
    WorldState m_world;
    // Sticky session constraint (nullopt = never overridden: snapshots rule,
    // i.e. today's always-clamped default). See setConstraintOverride.
    std::optional<MovementConstraint> m_constraint_override;
    struct MatchOverride {
        MatchPhase phase = MatchPhase::k_live;
        bool friendly_fire = false;
    };
    // Sticky match state (nullopt = never overridden: snapshot defaults rule).
    // See setMatchOverride.
    std::optional<MatchOverride> m_match_override;
    // (produced tick, the local input used) per predicted tick, for replay on
    // reconcile. Keyed by the local input only (other agents are always
    // no-input predictions), so replay rebuilds the WorldInput against whatever
    // agent set the snapshot has -- robust to agents joining/leaving.
    std::deque<std::pair<TickPoint, PlayerInputState>> m_input_log;
    std::size_t m_log_capacity;
    bool m_last_attach_refused = false;
    // Every agent's loadout as the Welcome and k_agent_loadouts delivered it (agent id ->
    // loadout); see setAgentLoadout.
    std::unordered_map<std::uint64_t, AgentLoadout> m_loadouts;
};

}  // namespace unbound
