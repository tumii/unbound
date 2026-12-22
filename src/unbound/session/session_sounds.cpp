/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_sounds.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

void SoundDiffer::emit(std::vector<ProjectileState> const& projectiles,
                       std::vector<Explosion> const& explosions,
                       std::vector<PlayerState> const& agents, SoundOrigin origin,
                       std::int64_t play_at_ns, std::int64_t epoch_ns, SoundQueue* queue) {
    ShotCueFilter shots;
    for (ProjectileState const& p : projectiles) {
        if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
        if (m_seen_projectiles.insert(p.spawn.id).second &&
            shots.admits(p.spawn.weapon, p.spawn.owner, p.spawn.spawn_timestamp)) {
            queue->push(SoundEvent{.kind = SoundKind::k_fire,
                                   .origin = origin,
                                   .weapon = p.spawn.weapon,
                                   .source_id = p.spawn.owner,
                                   .object_id = p.spawn.id,
                                   .source_position = toSoundVec3(p.live.position),
                                   .source_velocity = ownerVelocity(agents, p.spawn.owner),
                                   .play_at_ns = play_at_ns,
                                   .tape_epoch_ns = epoch_ns});
        }
    }
    for (Explosion const& e : explosions) {
        if (m_seen_explosions
                .emplace(toNanos(e.spawn_timestamp), toMillimeters(e.position.x),
                         toMillimeters(e.position.y), toMillimeters(e.position.z))
                .second) {
            queue->push(SoundEvent{.kind = SoundKind::k_explosion,
                                   .origin = origin,
                                   .weapon = e.source_weapon,
                                   .source_id = e.owner,
                                   .object_id = e.projectile_id,
                                   .source_position = toSoundVec3(e.position),
                                   .play_at_ns = play_at_ns,
                                   .tape_epoch_ns = epoch_ns});
        }
    }
    if (m_seen_projectiles.size() > k_seen_set_prune_threshold) {
        std::unordered_set<std::uint64_t> still_offered;
        for (ProjectileState const& p : projectiles) {
            if (projectileBody(p) != weapon::ProjectileType::k_flag)
                still_offered.insert(p.spawn.id);
        }
        m_seen_projectiles = std::move(still_offered);
    }
    if (m_seen_explosions.size() > k_seen_set_prune_threshold) {
        decltype(m_seen_explosions) still_offered;
        for (Explosion const& e : explosions) {
            still_offered.emplace(toNanos(e.spawn_timestamp), toMillimeters(e.position.x),
                                  toMillimeters(e.position.y), toMillimeters(e.position.z));
        }
        m_seen_explosions = std::move(still_offered);
    }
}

void SoundDiffer::reset() {
    m_seen_projectiles.clear();
    m_seen_explosions.clear();
}

WorldInput heldInputForEgo(std::span<PlayerState const> agents, std::uint64_t ego_agent_id,
                           PlayerInputState const& ego_input) {
    WorldInput input;
    input.agent_inputs.reserve(agents.size());
    for (PlayerState const& agent : agents) {
        if (agent.spawn.agent_id == ego_agent_id) {
            input.agent_inputs.push_back(ego_input);
            continue;
        }
        input.agent_inputs.push_back(PlayerInputState{});
    }
    return input;
}

std::vector<PredictedExplosion> lookAheadExplosions(
    WorldState world, WorldInput const& held_input, GameMap const& map, int lookahead_ticks,
    std::unordered_set<std::uint64_t>* already_scheduled) {
    std::vector<PredictedExplosion> out;
    if (world.projectiles.empty()) return out;  // nothing aloft: skip the whole sim
    std::erase_if(world.projectiles, [](ProjectileState const& p) {
        return isSmall(projectileBody(p)) &&
               !yieldPropertiesForWeapon(p.spawn.weapon).has_explosion;
    });
    for (int offset = 1; offset <= lookahead_ticks; ++offset) {
        WorldStepEvents events;
        world = stepWorld(world, held_input, map, /*timing_out=*/nullptr, &events);
        for (ExplosionEvent const& e : events.explosions) {
            if (already_scheduled->insert(e.projectile_id).second) {
                out.push_back(
                    PredictedExplosion{e.projectile_id, offset, e.weapon, e.position, e.owner});
            }
        }
    }
    return out;
}

void pushMineSoundCues(std::vector<MineSoundCueOut> const& cues, SoundOrigin origin,
                       std::int64_t play_at_ns, std::int64_t epoch_ns, SoundQueue* queue) {
    for (MineSoundCueOut const& cue : cues) {
        SoundVec3 const position = toSoundVec3(cue.position);
        std::uint64_t const object_id = deployableProjectileId(cue.id, 0);
        if (cue.cue == MineSoundCue::k_armed) {
            queue->push(SoundEvent{.kind = SoundKind::k_mine_armed,
                                   .origin = origin,
                                   .weapon = weapon::WeaponType::k_none,
                                   .object_id = object_id,
                                   .source_position = position,
                                   .play_at_ns = play_at_ns,
                                   .tape_epoch_ns = epoch_ns});
        } else {
            queue->push(SoundEvent{.kind = SoundKind::k_mine_alert,
                                   .origin = origin,
                                   .weapon = weapon::WeaponType::k_none,
                                   .object_id = object_id,
                                   .source_position = position,
                                   .play_at_ns = play_at_ns,
                                   .tape_epoch_ns = epoch_ns});
            queue->push(SoundEvent{.kind = SoundKind::k_mine_alert,
                                   .origin = origin,
                                   .weapon = weapon::WeaponType::k_none,
                                   .object_id = object_id,
                                   .source_position = position,
                                   .play_at_ns = play_at_ns + k_mine_alert_double_beep_gap_ns,
                                   .tape_epoch_ns = epoch_ns});
        }
    }
}

bool isLocalConfirmedHit(DamageEvent const& event, std::uint64_t local_agent_id) {
    return event.source_owner == local_agent_id && event.target_agent != event.source_owner &&
           event.amount > 0;
}

void pushAuthoritativeFeedback(WorldStepEvents const& events, WorldState const& world,
                               std::vector<MatchEventData> const& match_events,
                               std::vector<PlayerScore> const& scores, std::int64_t now_ns,
                               std::int64_t epoch_ns,
                               std::map<std::uint64_t, SoundVec3>* last_positions,
                               SoundQueue* queue) {
    for (SoundEvent const& event :
         authoritativeHitSounds(events, k_ego_agent_id, now_ns, epoch_ns)) {
        queue->push(event);
    }
    std::int32_t pool_after = 0;
    bool const died = std::ranges::any_of(
        events.deaths, [](DeathEvent const& death) { return death.victim == k_ego_agent_id; });
    for (PlayerState const& agent : world.agents) {
        if (!died && agent.spawn.agent_id == k_ego_agent_id)
            pool_after = agent.live.vitals.shield + agent.live.vitals.armor;
    }
    if (std::optional<DamageTakenData> const taken =
            damageTakenBy(events, k_ego_agent_id, pool_after)) {
        queue->push(hurtSoundEvent(*taken, now_ns, epoch_ns));
    }
    std::uint8_t const listener_team = agentTeam(k_ego_agent_id, scores, world.agents);
    for (MatchEventData const& match_event : match_events) {
        if (std::optional<SoundKind> const cue = flagCueFor(match_event, listener_team)) {
            queue->push(SoundEvent{.kind = *cue, .play_at_ns = now_ns, .tape_epoch_ns = epoch_ns});
        }
        for (SoundEvent const& event :
             killSoundEvents(match_event, k_ego_agent_id, *last_positions, now_ns, epoch_ns)) {
            queue->push(event);
        }
    }
    observeAgentPositions(world.agents, last_positions);
}

void publishHitConfirmation(WorldStepEvents const& events, std::uint64_t local_agent_id,
                            std::int64_t now_ns, SessionViewBuilder* session_view) {
    for (DamageEvent const& e : events.damage) {
        if (isLocalConfirmedHit(e, local_agent_id)) {
            session_view->setHit(HitConfirmation{true, now_ns, false});
            return;
        }
    }
    if (blockedHitFor(events, local_agent_id)) {
        session_view->setHit(HitConfirmation{true, now_ns, true});
    }
}

void produceAuthoritativeSounds(WorldState const& world, WorldStepEvents const& events,
                                PlayerInputState const& held_ego_input, GameMap const& map,
                                std::int64_t now_ns, std::int64_t epoch_ns,
                                std::unordered_set<std::uint64_t>* scheduled_explosions,
                                SoundQueue* queue) {
    WorldInput const held = heldInputForEgo(world.agents, k_ego_agent_id, held_ego_input);
    for (PredictedExplosion const& pe : lookAheadExplosions(
             world, held, map, k_explosion_sound_lookahead_ticks, scheduled_explosions)) {
        // A mispredicted lead still plays its pre-scheduled sound -- an accepted
        // rare mistimed blip, never a sim effect. Two kinds: the projectile is
        // later deflected and never detonates, or the lead misses a shoot-down
        // or a mine kill by a small round the look-ahead copy omits.
        queue->push(SoundEvent{
            .kind = SoundKind::k_explosion,
            .origin = SoundOrigin::k_local,
            .weapon = pe.weapon,
            .source_id = pe.owner,
            .object_id = pe.projectile_id,
            .source_position = toSoundVec3(pe.position),
            .play_at_ns = now_ns + static_cast<std::int64_t>(pe.ticks_ahead) * k_physics_tick_ns,
            .tape_epoch_ns = epoch_ns});
    }
    for (SoundEvent const& event :
         authoritativeEventSounds(events, world.agents, now_ns, epoch_ns, scheduled_explosions)) {
        queue->push(event);
    }
    // Prune the dedup set to ids still aloft, so a mispredicted (deflected,
    // never-detonating) projectile's marker eventually clears.
    if (!scheduled_explosions->empty()) {
        std::unordered_set<std::uint64_t> aloft;
        for (ProjectileState const& p : world.projectiles) aloft.insert(p.spawn.id);
        std::erase_if(*scheduled_explosions,
                      [&](std::uint64_t id) { return aloft.count(id) == 0; });
    }
}

}  // namespace unbound
