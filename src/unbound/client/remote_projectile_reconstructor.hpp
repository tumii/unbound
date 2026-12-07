/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {

/// \brief How long a finished beam-kind round (`isBeamProjectile`) stays in `projectiles()` at its
///   final, frozen state after it ends, so a renderer that only samples the latest reconstructed
///   frame is never left with zero sightings of a shot whose own flight resolved within a single
///   tick (engineering value: more than a few frames at any realistic
///   client frame rate).
inline constexpr NanosecondI64 k_remote_beam_linger = 200'000'000 * ns;

/// \brief How long a reconstructed hover mine round stays in `projectiles()` after it settled
///   (`settledHoverMine`) when no `k_despawn` or `k_explosion` for it arrives (engineering value:
///   above the server's despawn's normal arrival, below anything a player reads as a mine).
inline constexpr NanosecondI64 k_remote_settled_mine_linger = 1'000'000'000 * ns;

/// \brief A remote round the reconstructor removed without ever publishing it in projectiles().
struct UnseenRemoteRound {
    std::uint64_t id = 0;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    /// The k_fire event's position.
    Vec3Point<ExactLength> muzzle;
    /// The k_fire event's tick.
    TickPoint spawn_tick = tickFromNanos(0);
    /// Its last stepped position (the muzzle when it was never stepped).
    Vec3Point<ExactLength> end_position;
    /// The tick of that state (the fire tick when it was never stepped).
    TickPoint end_tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint8_t owner_team = 0;
};

/// \brief Reconstructs REMOTE agents' projectiles on the networked client by re-simulating them
///   from reliable fire events instead of sampling their positions from 20 Hz snapshots.
/// \detail Gives full-rate, sub-tick-correct remote projectiles for presentation/effect-timing
///   ONLY -- damage/death stay server-authoritative.
class RemoteProjectileReconstructor {
   public:
    /// \brief Creates a reconstructor with no tracked rounds that ignores the shots of
    ///   `local_agent_id` (those are predicted by GameClient).
    explicit RemoteProjectileReconstructor(std::uint64_t local_agent_id);

    /// \brief Processes delivered events: spawns a tracked round on `k_fire` from a remote owner
    ///   (a `k_fire` whose `owner == local_agent_id` is ignored -- that shot is predicted by
    ///   GameClient already; so is one whose weapon fires no body, `weapon::projectile(weapon) ==
    ///   k_none`, which only a malformed peer sends -- a projectile's weapon is its identity).
    /// \detail A `k_despawn`/`k_explosion` for a tracked round that is not a beam kind
    ///   (`isBeamProjectile`) and that a step() has published removes it immediately. For a tracked
    ///   BEAM-kind round that has not yet finished (see `step`), the event does not remove it: it
    ///   only records that the round has ended server-side, so the next `step` call finishes
    ///   catching it up to its own end (collision or lifetime) instead of stopping short at
    ///   whatever tick the event itself carries. `constraint` is forwarded to `stepProjectile`.
    /// \detail For a tracked non-beam round that no step() has published yet (it never appeared in
    ///   projectiles()), a k_despawn or k_explosion does not remove it: it records the event's
    ///   tick, and the next step() steps the round on while its stepped tick is below min(event
    ///   tick, now_tick) and it has not hit a solid or outlived its lifetime, then removes it. A
    ///   published non-beam round is removed at once, as before.
    /// \detail A `k_attach` event for a tracked round whose weapon sticks
    ///   (`weapon::behavior(weapon) == k_sticky`) and that has not finished makes it `k_attached`
    ///   to the event's `attached_agent` with the event's `attach_offset` and its weapon's
    ///   `weapon::Fuse::fuse_after_impact` (0 without a `Fuse`) as `armed_remaining_ns`; its
    ///   position and velocity are left for the next `step` to carry. A `k_attach` never rewinds:
    ///   the round keeps its `stepped_to` tick and is not re-stepped from `e.tick`, and its
    ///   countdown is seeded with the full `fuse_after_impact` at ingest time regardless of how
    ///   far `e.tick` lies behind `stepped_to` (the server's `k_explosion`/`k_despawn` still ends
    ///   it on time). A `k_fire` and a `k_attach` for the same round in one batch leave it
    ///   `k_attached` before its first step, so the first catch-up tick of the next `step` carries
    ///   it from the muzzle onto the agent. A `k_attach` for an untracked id, or for a tracked
    ///   round whose weapon does not stick (only a malformed peer sends that), is ignored.
    /// \detail SPAWN-TICK CONVENTION: the `k_fire` case
    ///   seeds the tracked round's own state directly off the wire event (`prev_position ==
    ///   position == e.position`, the muzzle, zero steps taken) but records its `stepped_to` as ONE
    ///   TICK BEFORE `e.tick`, not `e.tick` itself -- so `step`'s own catch-up loop's first
    ///   iteration for this round always lands exactly `stepProjectile(state, map, e.tick, ...)`,
    ///   matching `physics/world_step.cpp`'s own sequencing for a LOCAL round (a freshly fired
    ///   round takes its own first `stepProjectile` call in its own spawn tick, `now ==
    ///   spawn_timestamp`, before that tick's state is ever published). This is what makes a
    ///   reconstructed remote round's published state at any tick obey the exact same "one step
    ///   already taken by age 0" convention a local round's own snapshot does -- the precondition
    ///   `kinematics/beam_origin.hpp`'s `beamFireOrigin` relies on for a REMOTE round specifically
    ///   (its own `\pre` names this class as the guarantor). Do not seed `stepped_to = e.tick`
    ///   directly: that skips the round's own spawn-tick step and desyncs the two conventions by
    ///   exactly one tick. `step` keeps the convention for every published beam round, see its
    ///   `\detail`.
    /// \detail A `k_bounce` event (record-only, never sent by a well-formed peer) and a
    ///   `k_melee_swing` event are ignored.
    void ingest(std::vector<NetGameEvent> const& events, MovementConstraint const& constraint);

    /// \brief Advances every tracked projectile from its stepped-to tick up to `now_tick` via
    ///   `stepProjectile` (catch-up for late-arriving fire events, AND -- see `ingest`'s own SPAWN-
    ///   TICK CONVENTION note -- every freshly ingested round's own spawn-tick step).
    /// \detail A round that hits a solid or outlives its lifetime is removed immediately, EXCEPT a
    ///   beam kind (`isBeamProjectile`): it instead stays in `projectiles()`, frozen at its last
    ///   stepped state except its `prev_position` (see below) (`should_despawn` forced to `false`
    ///   in that frozen copy so a renderer never treats it as a fresh despawn event) until
    ///   `now_tick` is `k_remote_beam_linger` or more past the tick it ended, at which point it is
    ///   removed. A tracked beam-kind round for which `ingest` recorded a despawn/explosion
    ///   continues catching up past `now_tick` if needed (bounded, like every other catch-up, by
    ///   the same runaway cap) until it reaches its own end, rather than stopping at `now_tick`
    ///   while still apparently in flight. `deployables` is the client's current best knowledge of
    ///   them (`GameClient::state()`'s own `WorldState::deployables`) -- a reconstructed round
    ///   collides with whatever the client currently knows; a deployable destroyed between two full
    ///   snapshots may stop a reconstructed round for up to one full-snapshot period.
    /// \detail After every catch-up tick, `carryAttachedProjectiles(agents, ...)` moves an
    ///   attached round with its agent in `agents` (the client's latest known agents,
    ///   `GameClient::state()`'s own `WorldState::agents`) or detaches it into free flight when
    ///   that agent is missing, dead or spawn-held. A step call that takes no catch-up tick moves
    ///   no attached round.
    /// \detail `rubber_patches` is the client's current world's (`GameClient::state()`'s own
    ///   `WorldState::rubber_patches`), forwarded to every `stepProjectile` catch-up call, so a
    ///   reconstructed bouncing round bounces on a patch exactly as `stepProjectile` with those
    ///   patches does; empty (the default) steps as without patches.
    /// \detail A non-beam round with a despawn/explosion recorded while unpublished (see
    ///   `ingest`) is stepped while its stepped tick is below min(event tick, `now_tick`), unless
    ///   it hits a solid or outlives its lifetime first, then removed by this call, even when
    ///   `now_tick` is still below the event's tick. Every round this call leaves in
    ///   `projectiles()` counts as published from then on.
    /// \detail A tracked round that becomes `settledHoverMine` at catch-up tick t stays in
    ///   `projectiles()` at its settled state while `now_tick - t < k_remote_settled_mine_linger`,
    ///   and is removed by the first step() with `now_tick - t >= k_remote_settled_mine_linger`
    ///   (listed in `unseenEnded()` if it was never published; not a detonation). A k_despawn or
    ///   k_explosion for it removes it earlier, as for any published round.
    /// \detail Every beam-kind round (`isBeamProjectile`) in `projectiles()` after a step(now_tick)
    ///   is published on the spawn-tick convention `kinematics/beam_origin.hpp`'s `beamFireOrigin`
    ///   inverts: its `prev_position` is its `k_fire` position plus `beamTravel(velocity, n)`,
    ///   `n = max(0, whole ticks of now_tick - spawn_timestamp)`; so
    ///   `beamFireOrigin(prev_position, velocity, spawn_timestamp, now_tick)` is exactly the fire
    ///   position. This holds while the round flies, while it lingers frozen
    ///   after its end, and after a catch-up stepped it past `now_tick`. Its `position` (the end
    ///   point once it has ended), `velocity` and every other field are the stepped state's.
    ///   Every other round is published exactly as stepped.
    /// \detail A round whose fire tick is after `now_tick` is in `projectiles()` unstepped at its
    ///   fire position (`position == prev_position ==` the `k_fire` position, `n = 0`).
    /// \detail A round's `spawn.owner_team` is set when it is first published: the `spawn.team_id`
    ///   of the agent in `agents` whose `spawn.agent_id` equals its `spawn.owner`, else 0; it is
    ///   kept after. A round that ends unseen in the step call that would first publish it gets
    ///   its team the same way, and its `unseenEnded()` entry carries it.
    void step(TickPoint now_tick, GameMap const& map, MovementConstraint const& constraint,
              std::vector<DeployableState> const& deployables,
              std::vector<PlayerState> const& agents,
              std::span<RubberPatch const> rubber_patches = {});

    /// Current reconstructed remote projectiles for rendering.
    [[nodiscard]] std::vector<ProjectileState> const& projectiles() const;

    /// \brief The bounces of the last step() call: one BounceEvent (tick = the stepped tick, the
    ///   round's owner, id, weapon, position and velocity after that stepProjectile call) per
    ///   stepProjectile call in that step() whose result had bounced_this_tick, catch-up ticks
    ///   included, in tracked order then tick order. Empty before the first step(), after reset(),
    ///   and after a step() without bounces. ingest() does not change it.
    [[nodiscard]] std::vector<BounceEvent> const& bounces() const;

    /// \brief The detonations of the last step() call: one ExplosionEvent (tick = the stepped tick,
    ///   owner, projectile_id, weapon, position after that stepProjectile call) per stepProjectile
    ///   call in that step() whose result set `should_despawn` and whose weapon has
    ///   yieldPropertiesForWeapon(weapon).has_explosion, catch-up ticks included, in tracked order
    ///   then tick order. A round removed by a lifetime expiry or by ingest() (the server's
    ///   k_explosion/k_despawn) is not a detonation. Empty before the first step(), after reset(),
    ///   and after a step() without one. ingest() does not change it.
    [[nodiscard]] std::vector<ExplosionEvent> const& detonations() const;
    /// \brief The rounds removed since the previous step() call (by ingest or by this step) that no
    ///   step() ever published, in removal order; replaced by every step(). Never a beam kind.
    ///   Empty before the first step() and after reset().
    /// \detail Each entry's `id`, `weapon`, `owner` and `owner_team` are the round's spawn's
    ///   (`owner_team` resolved from `agents` as step() documents), `muzzle` and `spawn_tick` the
    ///   `k_fire` event's position and tick, `end_position` and `end_tick` its last stepped state's
    ///   position and tick (including the step in which it hit a solid or outlived its lifetime),
    ///   or the muzzle and the fire tick when it was never stepped.
    [[nodiscard]] std::vector<UnseenRemoteRound> const& unseenEnded() const;
    /// \brief Clears every tracked round, the output, bounces(), detonations() and unseenEnded();
    ///   on rejoin/respawn.
    void reset();

   private:
    struct Tracked {
        ProjectileState state;
        // The tick `state` has been stepped up to -- EXCEPT immediately after `ingest`'s own
        // `k_fire` case, which seeds this one tick BEFORE the round's own fire tick so `step`'s
        // catch-up loop takes the round's own spawn-tick step as its first iteration (see
        // `ingest`'s own SPAWN-TICK CONVENTION doc).
        TickPoint stepped_to;
        bool despawn_requested = false;
        std::optional<TickPoint> finished_at;
        Vec3Point<ExactLength> muzzle;
        bool published = false;
        std::optional<TickPoint> despawn_tick;
        std::optional<TickPoint> settled_at;
    };

    std::uint64_t m_local_agent_id;
    std::vector<Tracked> m_tracked;
    std::vector<ProjectileState> m_output;
    std::vector<BounceEvent> m_bounces;
    std::vector<ExplosionEvent> m_detonations;
    std::vector<UnseenRemoteRound> m_unseen;
};

}  // namespace unbound
