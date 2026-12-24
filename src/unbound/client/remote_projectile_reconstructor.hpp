/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/unbound/client/catch_up_clock.hpp"
#include "src/unbound/client/round_contact.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/remote_round.hpp"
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

/// \brief How long an end or attach event whose k_fire has not arrived is remembered, and how long
///   a round no longer tracked is known to be over (adoptListing). (Reason: 5 s until the host
///   releases a joiner that acks nothing, plus 1 s for the last copy's way.)
inline constexpr NanosecondI64 k_remote_unmatched_event_retention = 6'000'000'000 * ns;

/// \brief How many ticks of contact targets the reconstructor keeps (step()): a catch-up tick
///   older than that is not tested for agent contact.
inline constexpr int k_contact_history_ticks = 64;
/// \brief How long past the round trip a round hidden on a predicted agent contact waits for the
///   server's end event before it is shown again.
inline constexpr NanosecondI64 k_hidden_round_grace = 120'000'000 * ns;
/// \brief The round trip the reconstructor assumes until setRoundTrip is called.
inline constexpr NanosecondI64 k_default_round_trip = 200'000'000 * ns;

/// \brief The least distance between a remote round's true path and the local agent's body for
///   it to be drawn late (warped); see threatExemptRadius.
inline constexpr MilliMeterF64 k_threat_exempt_radius = 8'000.0 * mm;
/// \brief What a round's blast radius is grown by for the threat test (threatExemptRadius).
inline constexpr MilliMeterF64 k_threat_blast_margin = 2'000.0 * mm;

/// \brief The threat radius of a round of weapon `w`: max(k_threat_exempt_radius, its
///   weapon::Explosion radius + k_threat_blast_margin), or k_threat_exempt_radius when `w` has no
///   weapon::Explosion. Pure.
[[nodiscard]] MilliMeterF64 threatExemptRadius(weapon::WeaponType w);

/// \brief True iff a client prediction can hold `round` as a remote agent's round: its id is
///   agent-minted (isAgentMintedProjectileId), its body is not a beam kind
///   (isBeamProjectile(projectileBody(round))) and its impact behaviour is not
///   weapon::ImpactBehavior::k_hover (a hover mine, in flight or settled). Pure; the owner is not
///   tested.
/// \pre round.spawn.weapon != k_none (projectileBody's; violated: asserts in debug).
[[nodiscard]] bool isPredictableRemoteRound(ProjectileState const& round);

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
/// \detail A round listing (adoptListing) adds the rounds whose fire events the client never got
///   and ends those whose end events it never got.
/// \detail Gives full-rate, sub-tick-correct remote projectiles for presentation/effect-timing
///   ONLY -- damage/death stay server-authoritative. A round is hidden where it meets an agent as
///   the client predicts that agent, or where the client's prediction ended it on an agent
///   (notePredictedContact), so it never flies on through its target (step()).
/// \detail The rounds the client's prediction can hold are handed to it once each (newRounds());
///   from then on the prediction judges their agent contacts, not this class.
/// \detail Two lists: projectiles() is the truth (what the recording keeps), and
///   presentedProjectiles() is what is drawn: a round first seen late that cannot reach the local
///   agent is drawn from its muzzle and catches up with its truth on its CatchUpClock.
class RemoteProjectileReconstructor {
   public:
    /// \brief Creates a reconstructor with no tracked rounds that ignores the shots of
    ///   `local_agent_id` (those are predicted by GameClient).
    explicit RemoteProjectileReconstructor(std::uint64_t local_agent_id);

    /// \brief Sets the round trip used to un-hide a round (step()). Kept by reset().
    /// \detail A negative `round_trip` counts as 0.
    void setRoundTrip(NanosecondI64 round_trip);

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
    /// \detail A `k_despawn`/`k_explosion` for a hidden round (step()) that a step already output
    ///   at its contact removes it at once, as a published round; one for a hidden round never
    ///   output is recorded as for any unpublished round.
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
    ///   it from the muzzle onto the agent. A `k_attach` for a tracked round whose weapon does
    ///   not stick (only a malformed peer sends that) is ignored; one for an untracked id is
    ///   remembered (below).
    ///   A `k_attach` that attaches a hidden round (step()) also shows it again: it then rides the
    ///   agent as every attached round, and a held round is caught up from its contact tick; a
    ///   warped round shown again this way gets the identity clock (step()).
    /// \detail A `k_despawn`/`k_explosion` for a warped round (step()) also makes the event's tick
    ///   an end tick of its drawing (only ever moving its end earlier), also when its truth already
    ///   ended and it is no longer in projectiles(); a `k_attach` for such a round is ignored.
    /// \detail Order: events of one round may arrive in any order, over several calls. A k_attach,
    ///   k_despawn or k_explosion for an id that is not tracked, and whose owner is not the local
    ///   agent, is remembered (every end tick, the first attach). A later k_fire that starts
    ///   tracking that id applies the remembered events whose tick is at or after the fire's own
    ///   tick, attach first, exactly as if they followed the k_fire in its batch; of several such
    ///   ends the earliest tick counts. Older events are dropped (an id may repeat after a match
    ///   reset). Each is used once. A round that adoptListing starts tracking uses them by the rule
    ///   given there instead.
    /// \detail When a step() ran between the first ingested of the applied end events and the
    ///   k_fire, the round's blast may already be drawn. The round then gets no clock (clocks())
    ///   and is in neither detonations() nor leadableDetonations(). It still leaves its trail
    ///   through unseenEnded(), or, a beam kind, shows with its linger in projectiles().
    /// \detail The remembered events of a round are dropped together by the first step() whose
    ///   now_tick is k_remote_unmatched_event_retention or more after the now_tick of the latest
    ///   step() before the first of them was ingested (after the next step()'s when there was
    ///   none). A step() with a now_tick below that one, of a client rebuilt at an earlier tick,
    ///   takes its place.
    /// \detail SPAWN-TICK CONVENTION: the `k_fire` case
    ///   seeds the tracked round's own state directly off the wire event (`prev_position ==
    ///   position == e.position`, the muzzle, zero steps taken) but records its `stepped_to` as ONE
    ///   TICK BEFORE `e.tick`, not `e.tick` itself -- so `step`'s own catch-up loop's first
    ///   iteration for this round always lands exactly `stepProjectile(state, map, e.tick, ...)`,
    ///   matching `physics/world_step.cpp`'s own sequencing for a LOCAL round (a freshly fired
    ///   round takes its own first `stepProjectile` call in its own spawn tick, `now ==
    ///   spawn_timestamp`, before that tick's state is ever published). This is what makes a
    ///   reconstructed remote round's published state at any tick obey the exact same "one step
    ///   already taken by age 0" convention a local round's own snapshot does, so a reconstructed
    ///   round's published state matches a local round's at the same age. Do not seed
    ///   `stepped_to = e.tick` directly: that skips the round's own spawn-tick step and desyncs
    ///   the two conventions by exactly one tick.
    /// \detail A `k_bounce` event (record-only, never sent by a well-formed peer) and a
    ///   `k_melee_swing` event are ignored.
    void ingest(std::vector<NetGameEvent> const& events, MovementConstraint const& constraint);

    /// \brief Advances every tracked projectile from its stepped-to tick up to `now_tick` via
    ///   `stepProjectile` (catch-up for late-arriving fire events, AND -- see `ingest`'s own SPAWN-
    ///   TICK CONVENTION note -- every freshly ingested round's own spawn-tick step).
    /// \detail A round that hits a solid or outlives its lifetime is removed immediately, EXCEPT a
    ///   beam kind (`isBeamProjectile`): it instead stays in `projectiles()`, frozen at its last
    ///   stepped state (`should_despawn` forced to `false`
    ///   in that frozen copy so a renderer never treats it as a fresh despawn event) until
    ///   `now_tick` is `k_remote_beam_linger` or more past the tick it ended, at which point it is
    ///   removed. A tracked beam-kind round for which `ingest` recorded a despawn/explosion
    ///   continues catching up past `now_tick` if needed (bounded, like every other catch-up, by
    ///   the same runaway cap) until it reaches its own end, rather than stopping at `now_tick`
    ///   while still apparently in flight. Should the cap run out before such a round ends (only a
    ///   beam kind whose lifetime exceeds the cap could; the rail slug's does not), the round stays
    ///   published at its last stepped state, still in flight, and the next step() resumes its
    ///   catch-up. `deployables` is the client's current best knowledge of
    ///   them (`GameClient::state()`'s own `WorldState::deployables`) -- a reconstructed round
    ///   collides with whatever the client currently knows; a deployable destroyed on the
    ///   server may stop a reconstructed round until a snapshot without it is applied.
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
    /// \detail A beam-kind round (`isBeamProjectile`) that hits or outlives its lifetime stays in
    ///   `projectiles()` frozen at its last stepped state, `should_despawn` false, until `now_tick`
    ///   is `k_remote_beam_linger` or more past its end. Every published round, beam or not, is
    ///   its stepped state; its `spawn.origin` is its `k_fire` position.
    /// \detail A round whose fire tick is after `now_tick` is in `projectiles()` unstepped at its
    ///   fire position (`position == prev_position ==` the `k_fire` position).
    /// \detail A round's `spawn.owner_team` is set when it is first published: the `spawn.team_id`
    ///   of the agent in `agents` whose `spawn.agent_id` equals its `spawn.owner`, else 0; it is
    ///   kept after. A round that ends unseen in the step call that would first publish it gets
    ///   its team the same way, and its `unseenEnded()` entry carries it. A round added by
    ///   adoptListing() counts as published and keeps its listed team.
    /// \detail Contact targets: the call first stores contactTargetOf(a, now_tick) of every `a` in
    ///   `agents` as the targets of `now_tick` (replacing an earlier call's for that tick) and
    ///   forgets every stored tick t with t <= now_tick - k_contact_history_ticks ticks or
    ///   t > now_tick.
    /// \detail Hiding: after each catch-up stepProjectile at tick `next`, a round that is not
    ///   hidden, was never hidden by this test, is not judged by the prediction (below), and for
    ///   which targets of `next` are stored is tested with firstAgentContact. On a
    ///   contact the round is hidden from `next`: that tick's bounce and detonation are not
    ///   reported, and the round keeps being stepped (catch-up, carry, settle, end tests) without
    ///   reports or contact tests while hidden. The first step() output after the contact lists it
    ///   once at its contact state (its stepped state at `next` with position = the contact point
    ///   and should_despawn true); later outputs omit it. A beam-kind round (isBeamProjectile) is
    ///   never hidden: a contact finishes it at that tick at its contact state, frozen for
    ///   k_remote_beam_linger as after a solid hit, with no detonation reported.
    /// \detail A round whose contact `attaches` (RoundContact::attaches) is held: it is not
    ///   stepped while hidden (it stays at its state of tick `next`), and once a k_attach or the
    ///   timeout below shows it again, the next call catches it up from `next` like any round
    ///   stepped behind `now_tick` (riding its agent after a k_attach). A held round with a
    ///   despawn/explosion recorded while unpublished is removed by the next call.
    /// \detail Showing again: at the start of a call, before any catch-up, a hidden round with
    ///   now_tick - its contact tick >= the round trip (setRoundTrip) + k_hidden_round_grace is
    ///   no longer hidden: it is output at its stepped state and reports again from its next
    ///   catch-up tick. A round is hidden by its own contact test at most once: once shown again
    ///   after such a hide it is never contact-tested.
    /// \detail Judged by the prediction: a round that newRounds() listed (since construction,
    ///   reset() or the last relist()) and that was never hidden takes no contact test of its own:
    ///   the client's prediction judges it, and it hides only on a contact noted with
    ///   notePredictedContact. When its catch-up steps it to the noted tick, it is hidden from
    ///   that tick as on its own contact above, with the noted point as its contact point, also
    ///   when that tick's stepProjectile ended it on a solid or by expiry; that tick's bounce and
    ///   detonation are not reported. A noted contact of a round that attaches (the rule of
    ///   RoundContact::attaches: contactRule(round, tick).sticks and its weapon's
    ///   weapon::Fuse::fuse_after_impact > 0, judged on its stepped state at the noted tick) holds
    ///   it as an attaching contact above: it stays at its stepped state of that tick, that tick's
    ///   carry, settle and end tests are skipped, and it waits for a k_attach, an end event or the
    ///   timeout. A note made with `untouched` (notePredictedContact) is dropped instead when that
    ///   tick's stepProjectile ends the round (a solid, its fuse or its lifetime, which the kernel
    ///   judges before a proximity detonation): the round then ends at its truth as an unhidden
    ///   round, its detonation reported (and leadable). Every other round is tested as described
    ///   above, an
    ///   un-hidden listed round included (shown again after a noted contact, it is tested from
    ///   its next catch-up tick on).
    /// \detail Listing: at the end of the call, every round output at its stepped state (not its
    ///   contact state) that is a predictable remote round (isPredictableRemoteRound), was never
    ///   hidden, has spawn.spawn_timestamp <= now_tick, has been stepped to exactly now_tick (so
    ///   its output is its truth at now_tick) and is not listed yet is listed: it enters
    ///   newRounds() as output, in output order. A round stepped past now_tick (an earlier call had
    ///   a later now_tick; step() never steps back) is not listed and stays under the own contact
    ///   test until a call's now_tick reaches its stepped tick.
    /// \detail A hidden round whose stepped state ends (solid, lifetime, settled-mine linger) is
    ///   removed without a report; if no output ever listed it, unseenEnded() lists it with
    ///   end_position = its contact point and end_tick = its contact tick. The same holds for an
    ///   unpublished round with a recorded despawn/explosion that hid during its stepping. A round
    ///   an earlier output listed whose truth ends in the call that hid it (its own contact or a
    ///   noted one) is still output once at its contact state in that call, then removed; it is
    ///   not listed in unseenEnded().
    /// \detail A round whose end event came before its k_fire with a step() between (ingest)
    ///   reports no detonation and gets no clock; everything else here holds for it.
    /// \detail Warp: in the first step() after its k_fire, after its catch-up, a round gets the
    ///   clock {its fire tick, now_tick} unless its end event came before its k_fire with a step()
    ///   between, its body is a bullet (weapon::isBullet) or a beam
    ///   (isBeamProjectile), now_tick - fire tick is not in (0, k_catch_up_max_lag], or it is a
    ///   threat: some known true position p(t), t in [fire tick, now_tick + W] with W =
    ///   catchUpWindow(now_tick - fire tick) (its catch-up states and a stepProjectile look-ahead
    ///   of a copy to now_tick + W while the copy has not ended; no look-ahead when its truth
    ///   ended or it is held), lies within threatExemptRadius(weapon) of the local agent's capsule
    ///   centre at t: from the contact targets stored for t when t <= now_tick and stored, else
    ///   the centre of the local agent in `agents` moved by its body velocity times
    ///   max(t - now_tick, 0). No local agent in `agents`, or one with no armor left: no threat.
    ///   While now_tick - first_shown < W, each later call that steps its truth, the call in which
    ///   its truth ends included (none after it), repeats the test for its current true position
    ///   and its look-ahead positions after now_tick (centre extrapolated from the present body); a
    ///   threat makes its clock the identity {first_shown, first_shown}. A round added by
    ///   adoptListing() never gets a clock.
    /// \detail Drawing: presentedProjectiles() lists every tracked round that is still drawn. A
    ///   round without a clock, or with the identity clock, is listed exactly as in projectiles()
    ///   (and only while it is there). A warped round is listed at its true state at S, the
    ///   largest whole tick <= presentedTick(clock, now_tick) and >= its fire tick, with
    ///   prev_position the position it was listed at by the latest earlier call with a smaller
    ///   now_tick (its state's own prev_position on its first listing), spawn.spawn_timestamp =
    ///   now_tick - (S - fire tick), and, when k_attached, carried with `agents`.
    /// \detail End of drawing: E is the earliest of its contact tick (while hidden), the tick of
    ///   its last true state once its truth ended (solid, lifetime, settled-mine linger, deferred
    ///   end), and the tick of a received k_despawn or k_explosion. The first call with S >= E
    ///   lists it once at its end state with should_despawn true (its contact state for a
    ///   contact, else its true state at E or its last true state when E is later); later calls
    ///   do not list it. While hidden, it also ends where its drawn path meets a target of
    ///   now_tick: firstAgentContact(q, S, targets of now_tick) with q its true state at S whose
    ///   prev_position is the drawn prev_position (spawn, spawn_timestamp included, unchanged);
    ///   listed once there with should_despawn true. A warped round that is not hidden is never
    ///   tested against the drawn agents. Shown again (timeout or k_attach): its clock becomes the
    ///   identity and it is listed at its true state again.
    /// \detail A warped round whose truth ended leaves projectiles() as before but stays tracked
    ///   (no stepping, no reports) until its drawing ended. A warped round is never listed in
    ///   unseenEnded(). bounces(), detonations() and leadableDetonations() are reported at the
    ///   true tick, whatever is drawn.
    void step(TickPoint now_tick, GameMap const& map, MovementConstraint const& constraint,
              std::vector<DeployableState> const& deployables,
              std::vector<PlayerState> const& agents,
              std::span<RubberPatch const> rubber_patches = {});

    /// \brief The true remote rounds of the last step(): what the recording keeps. The drawn ones
    ///   are presentedProjectiles().
    [[nodiscard]] std::vector<ProjectileState> const& projectiles() const;

    /// \brief The rounds as drawn at the last step()'s now_tick (see step()): at the muzzle and
    ///   behind their true state while warped, at truth otherwise. Order: the tracked rounds in
    ///   tracked order (a hidden warped round already listed at its contact in projectiles() is
    ///   still drawn here), then the warped rounds whose truth ended, in tracked order. Empty
    ///   before the first step() and after reset().
    [[nodiscard]] std::vector<ProjectileState> const& presentedProjectiles() const;

    /// \brief The clock of every tracked round that got one (warped, or snapped to the identity),
    ///   in tracked order, as of the last step(); for RemoteExplosionFeed::presented. A warped
    ///   round stays listed through the step() that lists it with should_despawn. Empty before
    ///   the first step() and after reset(). A round exempt at its first step() (bullet, beam, lag
    ///   outside (0, k_catch_up_max_lag], threat, or an end event that came before its k_fire with
    ///   a step() between) and one added by adoptListing() never get a clock and never appear.
    [[nodiscard]] std::vector<RoundClock> const& clocks() const;

    /// \brief The bounces of the last step() call: one BounceEvent (tick = the stepped tick, the
    ///   round's owner, id, weapon, position and velocity after that stepProjectile call) per
    ///   stepProjectile call in that step() whose result had bounced_this_tick, catch-up ticks
    ///   included, in tracked order then tick order. Empty before the first step(), after reset(),
    ///   and after a step() without bounces. ingest() does not change it. Ticks at which the
    ///   round was hidden (step()) are not reported.
    [[nodiscard]] std::vector<BounceEvent> const& bounces() const;

    /// \brief The detonations of the last step() call: one ExplosionEvent (tick = the stepped tick,
    ///   owner, projectile_id, weapon, position after that stepProjectile call) per stepProjectile
    ///   call in that step() whose result set `should_despawn` and whose weapon has
    ///   yieldPropertiesForWeapon(weapon).has_explosion, catch-up ticks included, in tracked order
    ///   then tick order. A round removed by a lifetime expiry or by ingest() (the server's
    ///   k_explosion/k_despawn) is not a detonation. Empty before the first step(), after reset(),
    ///   and after a step() without one. ingest() does not change it. Ticks at which the round
    ///   was hidden (step()) are not reported, nor is a round whose end event came before its
    ///   k_fire with a step() between (ingest()).
    [[nodiscard]] std::vector<ExplosionEvent> const& detonations() const;
    /// \brief The entries of detonations(), in order, whose round was never hidden on an agent
    ///   contact (step()): the detonations the client may show before the server's event. So, as
    ///   there, never one of a round whose end event came before its k_fire with a step() between.
    ///   Replaced by every step(); empty before the first step() and after reset().
    [[nodiscard]] std::vector<ExplosionEvent> const& leadableDetonations() const;
    /// \brief The rounds removed since the previous step() call (by ingest or by this step) that no
    ///   step() ever published, in removal order; replaced by every step(). Never a beam kind and
    ///   never a warped round (step()): that one is drawn from its muzzle instead.
    ///   Empty before the first step() and after reset().
    /// \detail Each entry's `id`, `weapon`, `owner` and `owner_team` are the round's spawn's
    ///   (`owner_team` resolved from `agents` as step() documents), `muzzle` and `spawn_tick` the
    ///   `k_fire` event's position and tick, `end_position` and `end_tick` its last stepped state's
    ///   position and tick (including the step in which it hit a solid or outlived its lifetime),
    ///   or the muzzle and the fire tick when it was never stepped.
    [[nodiscard]] std::vector<UnseenRemoteRound> const& unseenEnded() const;

    /// \brief The rounds the last step() listed: every round of projectiles() after that call
    ///   that is a predictable remote round (isPredictableRemoteRound), was never hidden on an
    ///   agent contact, has `spawn.spawn_timestamp` at or before that call's `now_tick`, has been
    ///   stepped to exactly that `now_tick`, and was not listed by an earlier step() since
    ///   construction, reset() or its last relist(); as projectiles() holds it (its stepped truth
    ///   state at `now_tick`), in projectiles() order. A round stepped past `now_tick` (after a
    ///   relist() for a client rebuilt at an earlier tick) waits, unlisted, until a step()'s
    ///   `now_tick` reaches its stepped tick.
    /// \detail Between relist() calls each such round is listed by exactly one step(), or by none
    ///   when it is removed or hidden before a step() publishes it at or after its fire tick (it
    ///   ended unseen, the server's k_despawn/k_explosion came first, or step()'s own contact test
    ///   hid it; a hidden round is never listed, also after it is shown again). A round published
    ///   while its fire tick is after `now_tick` is listed by the first later step() whose
    ///   `now_tick` reaches its fire tick. Never lists a round whose output in that step() is its
    ///   contact state. Empty before the first step(), after reset(), and after a step() that lists
    ///   nothing; ingest(), relist() and notePredictedContact() do not change it.
    ///   GameClient::addRemoteRounds takes it.
    [[nodiscard]] std::vector<ProjectileState> const& newRounds() const;

    /// \brief Makes every tracked round listable again: the next step() lists (newRounds()) every
    ///   round its rule admits, also those an earlier step() listed, and drops every noted
    ///   predicted contact. A round stepped past that step()'s `now_tick` is listed only by the
    ///   first step() whose `now_tick` reaches its stepped tick (see newRounds()); until then it is
    ///   unlisted and takes step()'s own contact test. Call it when the prediction that held the
    ///   listed rounds is replaced (a GameClient rebuilt by a Welcome). Changes nothing else;
    ///   newRounds() keeps its content until the next step().
    void relist();

    /// \brief Notes that the client's prediction ended round `projectile_id` on an agent (or
    ///   attached it) at `contact_tick`, at `contact_point` (PredictedTick::fed_round_contacts).
    /// \detail Kept only when a tracked round with that id is listed (newRounds(), since the last
    ///   relist() or reset()), is not hidden, and has been stepped to a tick before `contact_tick`;
    ///   otherwise ignored. A later note for the same round replaces the earlier one. The step()
    ///   whose catch-up steps that round to `contact_tick` hides it there as on its own predicted
    ///   contact (see step()), with `contact_point` as the contact point, even when that tick's
    ///   stepProjectile also ended it on a solid or by expiry; no bounce or detonation of it is
    ///   reported for that tick. A noted contact of a round that attaches holds it, as an
    ///   attaching contact of step()'s own test does (see step()).
    /// \detail `untouched`: the prediction ended the round without touching an agent's capsule
    ///   (a proximity detonation, or a kill-guard removal; FedRoundContactKind::k_near). Such a
    ///   note yields to the round's own end: when the stepProjectile of `contact_tick` ends it (a
    ///   solid, its fuse or its lifetime), the note is dropped and the round ends as an unhidden
    ///   round (see step()).
    void notePredictedContact(std::uint64_t projectile_id, TickPoint contact_tick,
                              Vec3Point<ExactLength> contact_point, bool untouched = false);

    /// \brief Clears every tracked round, the output, bounces(), detonations(),
    ///   leadableDetonations(), unseenEnded(), presentedProjectiles(), clocks() and newRounds();
    ///   on rejoin/respawn. Also forgets every stored contact target and hidden round, every
    ///   listing, every noted contact, every remembered event (ingest), every round known to be
    ///   over and the tick of the latest adoptListing(); the round trip stays.
    void reset();

    /// \brief Takes over the server's rounds of `tick`: adds the unknown ones, ends the missing
    ///   ones. Returns the ids it ended, in tracked order.
    /// \pre Every event the server sent this client for ticks up to `tick` was ingested before (the
    ///   listing is an ordered message). Violated: a round may be tracked twice.
    /// \detail Listed and not tracked: tracked from now on in the listed state, stepped to `tick`.
    ///   It counts as published (an end event removes it at once and it never enters
    ///   unseenEnded()), gets no clock (drawn at its true state) and keeps its listed owner_team;
    ///   the next step() catches it up like any round, and newRounds() lists it by its usual rule.
    ///   A remembered k_attach with a tick after `tick` is applied to it, an older one is dropped.
    ///   Not added: a round for which an end event is remembered (ingest), or that this object
    ///   stopped tracking for any reason, less than k_remote_unmatched_event_retention ago, counted
    ///   as for the remembered events; one for which isReconstructedRound(round, local agent) is
    ///   false.
    /// \detail Listed and tracked: unchanged, except that a round whose weapon sticks, that is
    ///   listed k_attached and is tracked neither attached nor finished, takes the listed attached
    ///   agent, offset and countdown as a k_attach would (a hidden one is shown again).
    /// \detail Tracked, not listed, and actionPastLateWindow(its fire tick, `tick`): ended as by a
    ///   k_despawn at `tick`. A younger one stays: the server may have made it after the listing.
    ///   One whose end event was ingested already, and a finished beam kind, keep their end and are
    ///   not returned.
    /// \detail A `tick` below that of an earlier call changes nothing and returns nothing. reset()
    ///   forgets the earlier tick.
    std::vector<std::uint64_t> adoptListing(std::span<ProjectileState const> rounds,
                                            TickPoint tick);

    /// \brief From now on `local_agent_id` is the local agent: ingest ignores its k_fire events.
    ///   Tracked rounds and remembered events owned by it are dropped; all others, the round trip
    ///   and every output stay.
    /// \detail For a client that learns its agent id while the same event stream and world go on. A
    ///   dropped round leaves the outputs at the next step(), without a report.
    void setLocalAgent(std::uint64_t local_agent_id);

    /// \brief reset(), then ignores the shots of `local_agent_id` instead, but keeps the remembered
    ///   events of rounds whose k_fire has not arrived (ingest).
    /// \detail For a client that starts over while the same world goes on, for example when it
    ///   learns its agent id. Remembered events owned by `local_agent_id` are dropped. A step()
    ///   before restartAs still counts for the retention and for the rule about a step() between an
    ///   end event and its k_fire. The round trip stays, as with reset().
    void restartAs(std::uint64_t local_agent_id);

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
        // The contact tick while the round is hidden on a predicted agent contact.
        std::optional<TickPoint> hidden_since;
        // Its stepped state at the contact tick, moved to the contact point, should_despawn set.
        ProjectileState contact_state;
        bool contact_published = false;
        bool ever_hidden = false;
        // Hidden by this class's own contact test at least once.
        bool self_hidden = false;
        // A contact that attaches: the round is not stepped while hidden.
        bool contact_holds = false;
        // Whether the warp decision (step()) was taken, and whether it gave the round a clock.
        bool warp_decided = false;
        bool warped = false;
        // Its truth ended in this step while its one-time contact output is still due: output,
        // then removed at the end of the step.
        bool ending = false;
        // Its end event was ingested before its k_fire, with a step() between.
        bool ended_before_fire = false;
        // Listed by newRounds() since the last relist() or reset().
        bool listed = false;
        // The contact the client's prediction noted (notePredictedContact): tick and point.
        struct NotedContact {
            TickPoint tick;
            Vec3Point<ExactLength> point;
            bool untouched = false;
        };
        std::optional<NotedContact> predicted_contact;
    };
    struct TrueState {
        TickPoint tick;
        ProjectileState state;
    };
    struct TruePosition {
        TickPoint tick;
        Vec3Point<ExactLength> position;
    };
    // A round with a clock: its drawing, which outlives its truth.
    struct Warp {
        std::uint64_t id = 0;
        CatchUpClock clock;
        TickPoint fire_tick;
        MilliMeterF64 threat_radius = k_threat_exempt_radius;
        std::vector<TrueState> history;
        std::vector<TruePosition> look_ahead;
        bool truth_tracked = true;
        std::optional<TickPoint> truth_end;
        std::optional<TickPoint> event_end;
        std::optional<TickPoint> contact_tick;
        ProjectileState contact_state;
        bool drawn = false;
        Vec3Point<ExactLength> drawn_at;
        TickPoint drawn_now;
        Vec3Point<ExactLength> drawn_from;
        bool done = false;
    };

    // An end event whose k_fire has not arrived; `steps` is m_steps when it was noted.
    struct UnmatchedEnd {
        TickPoint tick;
        std::uint64_t steps = 0;
    };

    // The events of a round whose k_fire has not arrived.
    struct Unmatched {
        std::uint64_t owner = 0;
        std::optional<NetGameEvent> attach;
        // In the order they were noted. More than one tick when the id repeats.
        std::vector<UnmatchedEnd> ends;
        // now_tick of the latest step() before the first event was noted; nullopt until a step().
        std::optional<TickPoint> noted_at;
    };

    /// \brief Attaches `t` to `agent` at `offset` with `remaining` on its countdown and shows it
    ///   again when it is hidden. Does nothing when it is finished or its weapon does not stick.
    void attach(Tracked& t, std::uint64_t agent, Vec3<ExactLength> const& offset,
                NanosecondI64 remaining);
    /// \brief Applies the k_attach `e` to its tracked round, as ingest documents; returns false
    ///   when no round with that id is tracked.
    bool applyAttach(NetGameEvent const& e);
    /// \brief Applies an end event of tick `end_tick` to round `id` and to its warp, as ingest
    ///   documents; returns false when no round with that id is tracked.
    bool applyEnd(std::uint64_t id, TickPoint end_tick);
    /// \brief Remembers the k_attach, k_despawn or k_explosion `e` of an untracked round. One that
    ///   the local agent owns is ignored.
    void noteUnmatched(NetGameEvent const& e);
    /// \brief Removes the remembered events of the just tracked round of `fire` and applies those
    ///   at or after its tick: the attach, then the earliest end.
    void applyUnmatched(NetGameEvent const& fire);
    /// \brief Drops the remembered events and the rounds known to be over whose retention ended by
    ///   `now_tick` (ingest, adoptListing).
    void expireUnmatched(TickPoint now_tick);

    /// \brief The warp of round `id`, or nullptr.
    Warp* findWarp(std::uint64_t id);
    /// \brief Gives the warp of round `id`, if any, the identity clock and resumes its drawing
    ///   at truth (a hidden round shown again).
    void unhideWarp(std::uint64_t id);
    /// \brief The drawn state of `w` at `now_tick` (step()'s drawing and end rules), or nothing
    ///   when its drawing ended; updates its drawn position and drops history before S.
    std::optional<ProjectileState> drawWarp(Warp& w, TickPoint now_tick,
                                            std::vector<PlayerState> const& agents,
                                            std::vector<ContactTarget> const& targets_now);
    struct TickTargets {
        TickPoint tick;
        std::vector<ContactTarget> targets;
    };

    std::uint64_t m_local_agent_id;
    std::vector<Tracked> m_tracked;
    std::vector<ProjectileState> m_output;
    std::vector<BounceEvent> m_bounces;
    std::vector<ExplosionEvent> m_detonations;
    std::vector<ExplosionEvent> m_leadable;
    std::vector<TickTargets> m_contact_targets;
    NanosecondI64 m_round_trip = k_default_round_trip;
    std::vector<UnseenRemoteRound> m_unseen;
    std::vector<Warp> m_warps;
    std::vector<ProjectileState> m_presented;
    std::vector<RoundClock> m_clocks;
    std::vector<ProjectileState> m_new;
    std::unordered_map<std::uint64_t, Unmatched> m_unmatched;
    // The rounds this object stopped tracking, each with the now_tick of the latest step() before
    // (or in) which that happened; nullopt until a step().
    std::unordered_map<std::uint64_t, std::optional<TickPoint>> m_over;
    // The tick of the latest adoptListing().
    std::optional<TickPoint> m_last_listing;
    // step() calls since construction.
    std::uint64_t m_steps = 0;
    // now_tick of the latest step(); nullopt before the first one and after reset().
    std::optional<TickPoint> m_last_step;
};

}  // namespace unbound
