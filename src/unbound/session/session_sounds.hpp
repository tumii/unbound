/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The session threads' per-tick sound and hit feedback: what a tick's world and events sound
// like, and when the local player's own shot is confirmed.

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <tuple>
#include <unordered_set>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/session/mine_sound_edges.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief How many ticks the look-ahead explosion lead steps a copy of the world
///   (produceAuthoritativeSounds): about 30 ms of audio lead at 100 Hz. Kept short, only far
///   enough to cover the sound thread's own latency, since the further it reaches the more often
///   held-input drift mispredicts.
inline constexpr int k_explosion_sound_lookahead_ticks = 3;

/// \brief The gap between the two beeps of a mine's alert cue (pushMineSoundCues).
inline constexpr std::int64_t k_mine_alert_double_beep_gap_ns = 120'000'000;

/// \brief The predicted path's sound producer: sounds every projectile and explosion it has not
///   seen before, so a world it is shown again (a reconciliation replays stepWorld many times)
///   sounds nothing twice.
/// \detail Authoritative paths, which step each tick once, use produceAuthoritativeSounds
///   instead. A fresh SoundDiffer has seen nothing.
class SoundDiffer {
   public:
    /// \brief Pushes to `queue`, in order:
    ///   - for each projectile of `projectiles` not seen before and not a flag
    ///     (`projectileBody(p) == k_flag` never sounds and is not remembered), a k_fire
    ///     SoundEvent when a ShotCueFilter fresh for this call admits (weapon, owner, spawn
    ///     tick);
    ///   - then for each explosion of `explosions` not seen before, a k_explosion SoundEvent.
    ///   Each with `origin`, `play_at_ns` and tape epoch `epoch_ns`.
    /// \pre queue is non-null.
    /// \detail A fire carries the projectile's weapon, its owner as source_id, its id as
    ///   object_id, its position (toSoundVec3) and the owner's velocity from `agents`
    ///   (ownerVelocity). An explosion carries its source weapon, its owner as source_id, its
    ///   projectile_id as object_id and its position.
    ///   A projectile is "seen" by its id once offered, whether or not the filter admitted it.
    ///   An explosion is seen by its spawn time and its x, y and z in mm, so two explosions
    ///   sound once only when all four match.
    ///   After the call, a seen-set holding more than k_seen_set_prune_threshold entries is
    ///   pruned to the projectiles (non-flag) or explosions of this call, so a round or blast
    ///   still offered stays seen and never sounds again.
    void emit(std::vector<ProjectileState> const& projectiles,
              std::vector<Explosion> const& explosions, std::vector<PlayerState> const& agents,
              SoundOrigin origin, std::int64_t play_at_ns, std::int64_t epoch_ns,
              SoundQueue* queue);
    /// \brief Forgets every projectile and explosion seen (a world reset: respawn or rejoin).
    void reset();

    /// \brief The seen-set size above which emit prunes a set to the entries of its call.
    static constexpr std::size_t k_seen_set_prune_threshold = 4096;

   private:
    std::unordered_set<std::uint64_t> m_seen_projectiles;
    /// (spawn ns, x mm, y mm, z mm) of each explosion seen.
    std::set<std::tuple<std::int64_t, std::int64_t, std::int64_t, std::int64_t>> m_seen_explosions;
};

/// \brief Whether `event` confirms the LOCAL player's own shot landed on someone else --
///   source is `local_agent_id`, it isn't self-damage (source_owner == target_agent, e.g. a disc
///   jump catching its own blast), and it actually removed hitpoints (`amount > 0`) -- a
///   zero-amount event (a shock hit forcing a flag drop on an empty-energy target)
///   confirms no hit.
/// \detail Pure; the session loops call it once per tick's damage events to decide whether
///   to publish a HitConfirmation.
bool isLocalConfirmedHit(DamageEvent const& event, std::uint64_t local_agent_id);

/// \brief One explosion the look-ahead sound lead predicts within its window: the
///   detonating projectile's stable id and how many ticks past "now" it lands, so the
///   caller can stamp the sound at the true future wall-clock time.
/// \detail Carries the weapon, blast position and owner too, so the pre-scheduled sound has the
///   same timbre, placement and source the authoritative detonation would.
struct PredictedExplosion {
    std::uint64_t projectile_id = 0;
    int ticks_ahead = 0;
    weapon::WeaponType weapon =
        weapon::WeaponType::k_none;  ///< the blast's (`ExplosionEvent::weapon`)
    Vec3Point<ExactLength> position;
    std::uint64_t owner = 0;  ///< who fired the round (`ExplosionEvent::owner`)
};

/// \brief Steps a COPY of an authoritative world forward `lookahead_ticks` with held input
///   and returns the explosions it predicts, each tagged with the detonating projectile and
///   how far ahead it lands.
/// \detail `already_scheduled` dedups across ticks and against the authoritative play: an
///   id already present is skipped, a newly predicted one is inserted. Empty, and nothing
///   stepped, when `world` holds no projectiles. Otherwise the copy omits every round that is
///   small (`isSmall(projectileBody(p))`, physics/projectile.hpp) and has no explosion of its
///   own (`!yieldPropertiesForWeapon(p.spawn.weapon).has_explosion`) before stepping. Those
///   rounds cost most of a firefight's step but never explode, so the prediction equals that
///   of the same world without them: a shoot-down or a mine kill by such a round is not led
///   (the real blast then sounds at its own tick). The copy is discarded -- the caller's
///   world is never mutated. Pure (no clock/IO); the session wiring turns each ticks_ahead
///   into a play_at_ns and queues the sound.
/// \pre already_scheduled is non-null.
std::vector<PredictedExplosion> lookAheadExplosions(
    WorldState world, WorldInput const& held_input, GameMap const& map, int lookahead_ticks,
    std::unordered_set<std::uint64_t>* already_scheduled);

/// \brief One `WorldInput` for `agents` where the entry whose `AgentSpawn::agent_id` equals
///   `ego_agent_id` carries `ego_input` and every other agent gets a default (no-op) input (its
///   `select_slot` is empty, so it never switches).
/// \detail Matches by id, never by position (see `SessionViewBuilder::setWorld`'s own doc,
///   session/session_view.hpp, for the same rule over the published view) --
///   `produceAuthoritativeSounds`'s look-ahead copy needs the ego's real fire/aim/slot applied to
///   the EGO's own body even when a bot or a joiner sits ahead of it in `agents` (a bot death
///   pruning an earlier index, a joiner appended after construction), not to whichever agent
///   happens to be first. Pure.
[[nodiscard]] WorldInput heldInputForEgo(std::span<PlayerState const> agents,
                                         std::uint64_t ego_agent_id,
                                         PlayerInputState const& ego_input);

/// \brief Pushes the sounds of `cues`, in order, each at its mine's position (toSoundVec3),
///   weapon k_none, no source_id, object_id `deployableProjectileId(cue.id, 0)`, with `origin` and
///   tape epoch `epoch_ns`. A k_armed cue is one k_mine_armed event at `play_at_ns`. A k_alert
///   cue is two k_mine_alert events, at `play_at_ns` and at
///   `play_at_ns + k_mine_alert_double_beep_gap_ns`.
/// \pre queue is non-null.
/// \detail The one place a mine cue's event shape lives: the local and host paths call it once
///   per tick, a joined client once per applied snapshot.
void pushMineSoundCues(std::vector<MineSoundCueOut> const& cues, SoundOrigin origin,
                       std::int64_t play_at_ns, std::int64_t epoch_ns, SoundQueue* queue);

/// \brief The authoritative paths' feedback and announcer cues of one tick, pushed to `queue`:
///   the hit duo (authoritativeHitSounds), the ego's hurt/crash cue (damageTakenBy with the ego's
///   shield + armor after the tick, 0 when it was pruned or
///   is a victim in `events.deaths`, so a fatal hit reads as one even when the host gave the ego
///   a death-respawn body in the same tick) and, per match event, its
///   flagCueFor(event, agentTeam(k_ego_agent_id, scores, world.agents)) cue and its killSoundEvents
///   (local agent k_ego_agent_id, victims placed from `last_positions`), all at `now_ns` under
///   `epoch_ns`. Then `world`'s agent positions are observed into `last_positions`, so a victim
///   pruned on a later tick is still placed.
/// \pre last_positions and queue are non-null.
void pushAuthoritativeFeedback(WorldStepEvents const& events, WorldState const& world,
                               std::vector<MatchEventData> const& match_events,
                               std::vector<PlayerScore> const& scores, std::int64_t now_ns,
                               std::int64_t epoch_ns,
                               std::map<std::uint64_t, SoundVec3>* last_positions,
                               SoundQueue* queue);

/// \brief Publishes the hit marker of this tick for `local_agent_id`: at the first DamageEvent
///   of `events.damage` for which isLocalConfirmedHit(event, local_agent_id) holds, one
///   `session_view->setHit(HitConfirmation{true, now_ns, false})`; otherwise, when
///   `blockedHitFor(events, local_agent_id)` (net/game_events.hpp) is set, one
///   `session_view->setHit(HitConfirmation{true, now_ns, true})`. With neither, nothing is called
///   (the builder keeps its last HitConfirmation, which the render thread ages out by its time).
/// \pre session_view is non-null.
void publishHitConfirmation(WorldStepEvents const& events, std::uint64_t local_agent_id,
                            std::int64_t now_ns, SessionViewBuilder* session_view);

/// \brief The authoritative paths' (local play without a simulated ping, the listen host)
///   sounds of one tick, pushed to `queue` in three parts, in this order:
///   1. The look-ahead lead: for each PredictedExplosion of `lookAheadExplosions(world,
///      heldInputForEgo(world.agents, k_ego_agent_id, held_ego_input), map,
///      k_explosion_sound_lookahead_ticks, scheduled_explosions)`, one k_explosion, origin
///      k_local, its weapon, its owner as source_id, its projectile_id as object_id, its position,
///      `play_at_ns = now_ns + ticks_ahead * k_physics_tick_ns`, tape epoch `epoch_ns`.
///   2. Every SoundEvent of `authoritativeEventSounds(events, world.agents, now_ns, epoch_ns,
///      scheduled_explosions)`, in its order. That erases and skips an explosion the lead
///      already queued.
///   3. Every id of `scheduled_explosions` that is not the id of a projectile in
///      `world.projectiles` is erased.
/// \pre scheduled_explosions and queue are non-null.
/// \detail `world` is the state after the tick that produced `events`. The ego's input is
///   matched by k_ego_agent_id, not by position (heldInputForEgo). A led explosion whose
///   projectile is later deflected and never detonates still plays: an accepted, rare,
///   mistimed sound, never a sim effect. Step 3 is what clears such a projectile's id once it is
///   gone.
void produceAuthoritativeSounds(WorldState const& world, WorldStepEvents const& events,
                                PlayerInputState const& held_ego_input, GameMap const& map,
                                std::int64_t now_ns, std::int64_t epoch_ns,
                                std::unordered_set<std::uint64_t>* scheduled_explosions,
                                SoundQueue* queue);

}  // namespace unbound
