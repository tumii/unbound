/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/sound_feed.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <utility>

#include "src/unbound/audio/sound_cues.hpp"
#include "src/unbound/audio/spatial.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/beam_timing.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

namespace {

Vec3d velocityMmPerS(Vec3<ExactSpeed> const& v) {
    return Vec3d{static_cast<double>(v.x.numerical_value_in(mm / s)),
                 static_cast<double>(v.y.numerical_value_in(mm / s)),
                 static_cast<double>(v.z.numerical_value_in(mm / s))};
}

double magnitude(SoundVec3 const& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

/// \brief An agent loop source of `agent`.
LoopSource agentLoop(PlayerState const& agent, LoopKind kind) {
    LoopSource source;
    source.source_id = agent.spawn.agent_id;
    source.owner = agent.spawn.agent_id;
    source.kind = kind;
    source.position = toSoundVec3(agent.live.body.position);
    source.velocity = toSoundVelocity(agent.live.body.velocity);
    return source;
}

}  // namespace

SoundVec3 toSoundVec3(Vec3Point<ExactLength> const& p) {
    return SoundVec3{static_cast<double>(toMillimeters(p.x)),
                     static_cast<double>(toMillimeters(p.y)),
                     static_cast<double>(toMillimeters(p.z))};
}

SoundVec3 toSoundVelocity(Vec3<ExactSpeed> const& v) {
    Vec3d const mm_s = velocityMmPerS(v);
    return SoundVec3{mm_s.x, mm_s.y, mm_s.z};
}

double attachCarveLevel(std::uint16_t attach_work_mm_s) {
    return std::min(1.0, static_cast<double>(attach_work_mm_s) / k_attach_work_reference_mm_s);
}

std::array<double, 2> chaingunSpinLevels(PlayerState const& state, InventorySlot slot) {
    auto const index = static_cast<std::size_t>(slot);
    weapon::WeaponType const w = state.spawn.loadout.weapons[index];
    int const rotors = spinRotorCount(w);
    if (rotors == 0 || index != state.live.slots.current) return {0.0, 0.0};
    auto const spinup = static_cast<double>(weaponSpinup(w).numerical_value_in(ns));
    double level = 1.0;
    if (spinup > 0.0) {
        level = std::clamp(
            static_cast<double>(state.live.slots.spin_ns.numerical_value_in(ns)) / spinup, 0.0,
            1.0);
    }
    return {level, rotors == 2 ? level : 0.0};
}

SoundScene collectSoundScene(WorldState const& world, TapeState tape, std::int64_t stamp_ns) {
    SoundScene scene;
    scene.tape = tape;
    scene.stamp_ns = stamp_ns;
    for (PlayerState const& agent : world.agents) {
        if (agent.live.body.jetting) {
            LoopSource jet = agentLoop(agent, LoopKind::k_jet);
            Vec3<double> const thrust = agent.live.body.jet_thrust_dir;
            jet.thrust_dir = SoundVec3{thrust.x, thrust.y, thrust.z};
            scene.loops.push_back(jet);
        }
        if (agent.live.body.ski_locked) {
            LoopSource attach = agentLoop(agent, LoopKind::k_attach);
            attach.carve_work = attachCarveLevel(agent.live.body.attach_work_mm_s);
            scene.loops.push_back(attach);
        }
        if (agent.live.body.skiing) scene.loops.push_back(agentLoop(agent, LoopKind::k_ski));
        if (agent.live.vitals.overcharge_remaining_ns > 0 * ns) {
            scene.loops.push_back(agentLoop(agent, LoopKind::k_overcharge));
        }
        std::size_t const current = agent.live.slots.current;
        if (current < k_inventory_slot_count) {
            weapon::WeaponType const held = agent.spawn.loadout.weapons[current];
            if (spinRotorCount(held) > 0) {
                LoopSource spin = agentLoop(agent, LoopKind::k_spin);
                spin.weapon = held;
                spin.spin_levels = chaingunSpinLevels(agent, static_cast<InventorySlot>(current));
                scene.loops.push_back(spin);
            }
        }
    }
    for (ProjectileState const& projectile : world.projectiles) {
        if (projectile.live.motion != ProjectileMotion::k_free ||
            !hasFlyby(projectile.spawn.weapon))
            continue;
        LoopSource flyby;
        flyby.source_id = projectile.spawn.id;
        flyby.kind = LoopKind::k_flyby;
        flyby.weapon = projectile.spawn.weapon;
        flyby.owner = projectile.spawn.owner;
        flyby.position = toSoundVec3(projectile.live.position);
        flyby.velocity = toSoundVelocity(projectile.live.velocity);
        scene.loops.push_back(flyby);
    }
    for (PlayerState const& agent : world.agents) {
        scene.agents.push_back(SourcePose{agent.spawn.agent_id,
                                          toSoundVec3(agent.live.body.position),
                                          toSoundVelocity(agent.live.body.velocity)});
    }
    return scene;
}

std::vector<LoopSource> beamHumLoops(std::span<EndedRound const> rounds, TickPoint now) {
    std::vector<LoopSource> loops;
    for (EndedRound const& round : rounds) {
        if (!isBeamProjectile(weapon::projectile(round.weapon))) continue;
        double const level = beamFadeLevel(toNanos(now) - toNanos(round.spawn_tick));
        if (level <= 0.0) continue;
        LoopSource source;
        source.source_id = round.id;
        source.kind = LoopKind::k_beam_hum;
        source.weapon = round.weapon;
        source.owner = round.owner;
        source.position = toSoundVec3(round.muzzle);
        source.path_end = toSoundVec3(round.end_position);
        source.level = level;
        loops.push_back(source);
    }
    return loops;
}

WorldState withSnapshotLoopFields(WorldState world, WorldState const* snapshot,
                                  std::uint64_t local_agent) {
    if (snapshot == nullptr) return world;
    for (PlayerState& agent : world.agents) {
        if (agent.spawn.agent_id == local_agent) continue;
        auto const found = std::ranges::find_if(snapshot->agents, [&](PlayerState const& other) {
            return other.spawn.agent_id == agent.spawn.agent_id;
        });
        if (found == snapshot->agents.end()) continue;
        agent.live.body.skiing = found->live.body.skiing;
        agent.live.body.ski_locked = found->live.body.ski_locked;
        agent.live.body.attach_work_mm_s = found->live.body.attach_work_mm_s;
        agent.live.vitals.overcharge_remaining_ns = found->live.vitals.overcharge_remaining_ns;
        agent.live.slots.current = found->live.slots.current;
        agent.live.slots.spin_ns = found->live.slots.spin_ns;
    }
    return world;
}

void observeAgentPositions(std::vector<PlayerState> const& agents,
                           std::map<std::uint64_t, SoundVec3>* positions) {
    for (PlayerState const& agent : agents) {
        (*positions)[agent.spawn.agent_id] = toSoundVec3(agent.live.body.position);
    }
}

std::vector<SoundEvent> killSoundEvents(MatchEventData const& event,
                                        std::optional<std::uint64_t> local_agent,
                                        std::map<std::uint64_t, SoundVec3> const& last_positions,
                                        std::int64_t play_at_ns, std::int64_t epoch_ns) {
    std::vector<SoundEvent> out;
    if (event.kind != MatchEventKind::k_kill) return out;
    SoundEvent death{
        .kind = SoundKind::k_death, .play_at_ns = play_at_ns, .tape_epoch_ns = epoch_ns};
    auto const victim = last_positions.find(event.subject_agent);
    if (victim != last_positions.end()) {
        death.source_id = event.subject_agent;
        death.source_position = victim->second;
    }
    out.push_back(death);
    if (local_agent && event.other_agent == *local_agent &&
        event.other_agent != event.subject_agent) {
        out.push_back(SoundEvent{
            .kind = SoundKind::k_kill, .play_at_ns = play_at_ns, .tape_epoch_ns = epoch_ns});
    }
    return out;
}

std::vector<SoundEvent> meleeSwingSounds(std::vector<MeleeSwingEvent> const& swings,
                                         std::vector<PlayerState> const& agents, SoundOrigin origin,
                                         std::int64_t now_ns, std::int64_t epoch_ns) {
    std::vector<SoundEvent> out;
    out.reserve(swings.size());
    for (MeleeSwingEvent const& swing : swings) {
        out.push_back(SoundEvent{.kind = SoundKind::k_melee_swing,
                                 .origin = origin,
                                 .source_id = swing.owner,
                                 .source_position = toSoundVec3(swing.position),
                                 .source_velocity = ownerVelocity(agents, swing.owner),
                                 .play_at_ns = now_ns,
                                 .tape_epoch_ns = epoch_ns});
    }
    return out;
}

std::vector<SoundEvent> bucklerBlockSounds(std::vector<BucklerBlockEvent> const& blocks,
                                           std::vector<PlayerState> const& agents,
                                           SoundOrigin origin, std::int64_t now_ns,
                                           std::int64_t epoch_ns) {
    std::vector<SoundEvent> out;
    std::unordered_set<std::uint64_t> wielders;
    for (BucklerBlockEvent const& block : blocks) {
        if (!wielders.insert(block.target_agent).second) continue;
        out.push_back(SoundEvent{.kind = SoundKind::k_buckler_block,
                                 .origin = origin,
                                 .source_id = block.target_agent,
                                 .source_position = toSoundVec3(block.position),
                                 .source_velocity = ownerVelocity(agents, block.target_agent),
                                 .play_at_ns = now_ns,
                                 .tape_epoch_ns = epoch_ns});
    }
    return out;
}

void LedExplosions::lead(std::uint64_t projectile_id, SoundVec3 const& position,
                         std::int64_t now_ns) {
    m_leads[projectile_id] = Lead{position, now_ns};
}

bool LedExplosions::consume(std::uint64_t projectile_id, SoundVec3 const& position) {
    auto const found = m_leads.find(projectile_id);
    if (found == m_leads.end()) return false;
    SoundVec3 const delta{position.x - found->second.position.x,
                          position.y - found->second.position.y,
                          position.z - found->second.position.z};
    m_leads.erase(found);
    return magnitude(delta) <= k_led_explosion_match_mm;
}

void LedExplosions::prune(std::int64_t now_ns) {
    std::erase_if(m_leads, [&](auto const& entry) {
        return now_ns - entry.second.led_at_ns > k_led_explosion_retention_ns;
    });
}

void LedExplosions::clear() { m_leads.clear(); }

std::size_t LedExplosions::size() const { return m_leads.size(); }

bool OwnBlastLeads::tryLead(std::uint64_t projectile_id, std::int64_t now_ns) {
    return m_first_held_ns.try_emplace(projectile_id, now_ns).second;
}

void OwnBlastLeads::hold(std::uint64_t projectile_id, std::int64_t now_ns) {
    m_first_held_ns.try_emplace(projectile_id, now_ns);
}

void OwnBlastLeads::prune(std::int64_t now_ns) {
    std::erase_if(m_first_held_ns, [&](auto const& entry) {
        return now_ns - entry.second > k_led_explosion_retention_ns;
    });
}

void OwnBlastLeads::clear() { m_first_held_ns.clear(); }

std::size_t OwnBlastLeads::size() const { return m_first_held_ns.size(); }

bool ShotCueFilter::admits(weapon::WeaponType weapon, std::uint64_t owner, TickPoint tick) {
    if (!hasExtension<weapon::Shockwave>(weapon)) return true;
    std::pair<std::uint64_t, TickPoint> const key{owner, tick};
    if (std::ranges::find(m_cued, key) != m_cued.end()) return false;
    m_cued.push_back(key);
    return true;
}

SoundVec3 ownerVelocity(std::vector<PlayerState> const& agents, std::uint64_t owner) {
    for (PlayerState const& agent : agents) {
        if (agent.spawn.agent_id == owner) return toSoundVelocity(agent.live.body.velocity);
    }
    return SoundVec3{};
}

double bounceIntensity(weapon::WeaponType weapon, SoundVec3 const& velocity) {
    auto const launch =
        static_cast<double>(weapon::describe(weapon).launch_speed.numerical_value_in(mm / s));
    if (launch <= 0.0) return 1.0;
    return std::clamp(magnitude(velocity) / launch, 0.0, 1.0);
}

std::vector<SoundEvent> authoritativeEventSounds(
    WorldStepEvents const& events, std::vector<PlayerState> const& agents, std::int64_t now_ns,
    std::int64_t epoch_ns, std::unordered_set<std::uint64_t>* scheduled_explosions) {
    std::vector<SoundEvent> out;
    ShotCueFilter shots;
    for (FireEvent const& fire : events.fires) {
        if (!shots.admits(fire.weapon, fire.owner, fire.tick)) continue;
        out.push_back(SoundEvent{.kind = SoundKind::k_fire,
                                 .weapon = fire.weapon,
                                 .source_id = fire.owner,
                                 .object_id = fire.projectile_id,
                                 .source_position = toSoundVec3(fire.position),
                                 .source_velocity = ownerVelocity(agents, fire.owner),
                                 .play_at_ns = now_ns,
                                 .tape_epoch_ns = epoch_ns});
    }
    std::vector<SoundEvent> const swings =
        meleeSwingSounds(events.melee_swings, agents, SoundOrigin::k_local, now_ns, epoch_ns);
    out.insert(out.end(), swings.begin(), swings.end());
    for (ExplosionEvent const& explosion : events.explosions) {
        if (scheduled_explosions->erase(explosion.projectile_id) > 0) continue;
        out.push_back(SoundEvent{.kind = SoundKind::k_explosion,
                                 .weapon = explosion.weapon,
                                 .source_id = explosion.owner,
                                 .object_id = explosion.projectile_id,
                                 .source_position = toSoundVec3(explosion.position),
                                 .play_at_ns = now_ns,
                                 .tape_epoch_ns = epoch_ns});
    }
    std::vector<SoundEvent> const bounces =
        bounceSoundEvents(events.bounces, SoundOrigin::k_local, now_ns, epoch_ns);
    out.insert(out.end(), bounces.begin(), bounces.end());
    std::vector<SoundEvent> const blocks =
        bucklerBlockSounds(events.buckler_blocks, agents, SoundOrigin::k_local, now_ns, epoch_ns);
    out.insert(out.end(), blocks.begin(), blocks.end());
    return out;
}

OwnStepCues ownStepCues(std::vector<FireEvent> const& fires,
                        std::vector<ExplosionEvent> const& explosions, bool blocked_hit,
                        std::vector<PlayerState> const& agents, std::int64_t play_at_ns,
                        std::int64_t epoch_ns, OwnBlastLeads* leads) {
    OwnStepCues out;
    ShotCueFilter shots;
    for (FireEvent const& fire : fires) {
        if (!shots.admits(fire.weapon, fire.owner, fire.tick)) continue;
        out.sounds.push_back(SoundEvent{.kind = SoundKind::k_fire,
                                        .origin = SoundOrigin::k_local,
                                        .weapon = fire.weapon,
                                        .source_id = fire.owner,
                                        .object_id = fire.projectile_id,
                                        .source_position = toSoundVec3(fire.position),
                                        .source_velocity = ownerVelocity(agents, fire.owner),
                                        .play_at_ns = play_at_ns,
                                        .tape_epoch_ns = epoch_ns});
    }
    for (ExplosionEvent const& explosion : explosions) {
        if (!leads->tryLead(explosion.projectile_id, play_at_ns)) continue;
        out.sounds.push_back(SoundEvent{.kind = SoundKind::k_explosion,
                                        .origin = SoundOrigin::k_local,
                                        .weapon = explosion.weapon,
                                        .source_id = explosion.owner,
                                        .object_id = explosion.projectile_id,
                                        .source_position = toSoundVec3(explosion.position),
                                        .play_at_ns = play_at_ns,
                                        .tape_epoch_ns = epoch_ns});
        out.led.push_back(explosion);
    }
    if (blocked_hit)
        out.sounds.push_back(hitSoundEvent(SoundKind::k_hit_blocked, play_at_ns, epoch_ns));
    return out;
}

std::vector<SoundEvent> liveNetEventSounds(std::vector<NetGameEvent> const& events,
                                           std::uint64_t local_agent,
                                           std::vector<PlayerState> const& agents,
                                           std::int64_t now_ns, std::int64_t epoch_ns,
                                           LedExplosions* led) {
    std::vector<SoundEvent> out;
    if (events.empty()) return out;
    TickPoint earliest = events.front().tick;
    for (NetGameEvent const& event : events) earliest = std::min(earliest, event.tick);
    ShotCueFilter shots;
    for (NetGameEvent const& event : events) {
        if (event.owner == local_agent && event.kind != NetEventKind::k_explosion) continue;
        SoundKind kind = SoundKind::k_fire;
        switch (event.kind) {
            case NetEventKind::k_fire:
                if (!shots.admits(event.weapon, event.owner, event.tick)) continue;
                kind = SoundKind::k_fire;
                break;
            case NetEventKind::k_explosion:
                if (led->consume(event.projectile_id, toSoundVec3(event.position))) continue;
                kind = SoundKind::k_explosion;
                break;
            case NetEventKind::k_melee_swing:
                kind = SoundKind::k_melee_swing;
                break;
            default:
                continue;
        }
        bool const moving = kind != SoundKind::k_explosion;
        std::optional<std::uint64_t> const object_id =
            kind == SoundKind::k_melee_swing ? std::nullopt : std::optional{event.projectile_id};
        std::int64_t const spread =
            std::min((event.tick - earliest).numerical_value_in(ns), k_max_remote_spread_ns);
        out.push_back(
            SoundEvent{.kind = kind,
                       .origin = SoundOrigin::k_remote,
                       .weapon = event.weapon,
                       .source_id = event.owner,
                       .object_id = object_id,
                       .source_position = toSoundVec3(event.position),
                       .source_velocity = moving ? ownerVelocity(agents, event.owner) : SoundVec3{},
                       .play_at_ns = now_ns + spread,
                       .tape_epoch_ns = epoch_ns});
    }
    return out;
}

std::vector<SoundEvent> bounceSoundEvents(std::vector<BounceEvent> const& bounces,
                                          SoundOrigin origin, std::int64_t now_ns,
                                          std::int64_t epoch_ns) {
    std::vector<SoundEvent> out;
    out.reserve(bounces.size());
    for (BounceEvent const& bounce : bounces) {
        SoundVec3 const velocity = toSoundVelocity(bounce.velocity);
        out.push_back(SoundEvent{.kind = SoundKind::k_bounce,
                                 .origin = origin,
                                 .weapon = bounce.weapon,
                                 .source_id = bounce.owner,
                                 .object_id = bounce.projectile_id,
                                 .source_position = toSoundVec3(bounce.position),
                                 .source_velocity = velocity,
                                 .intensity = bounceIntensity(bounce.weapon, velocity),
                                 .play_at_ns = now_ns,
                                 .tape_epoch_ns = epoch_ns});
    }
    return out;
}

std::uint8_t agentTeam(std::uint64_t const agent, std::vector<PlayerScore> const& scores,
                       std::vector<PlayerState> const& agents) {
    auto const row = std::ranges::find_if(
        scores, [agent](PlayerScore const& score) { return score.agent_id == agent; });
    if (row != scores.end()) {
        return row->team_id;
    }
    auto const body = std::ranges::find_if(
        agents, [agent](PlayerState const& state) { return state.spawn.agent_id == agent; });
    if (body != agents.end()) {
        return body->spawn.team_id;
    }
    return 0;
}

std::optional<SoundKind> flagCueFor(MatchEventData const& event, std::uint8_t const listener_team) {
    switch (event.kind) {
        case MatchEventKind::k_flag_taken:
            if (event.detail == 0 && isNumberedTeam(listener_team) &&
                listener_team == event.winner_team) {
                return SoundKind::k_flag_alarm;
            }
            return SoundKind::k_flag_grab;
        case MatchEventKind::k_flag_dropped:
            return SoundKind::k_flag_drop;
        case MatchEventKind::k_flag_captured:
            return SoundKind::k_flag_capture;
        default:
            return std::nullopt;
    }
}

namespace {

/// \brief The playback one-shots one recorded datagram stands for (untimed), empty when it is
///   undecodable or carries none.
std::vector<SoundEvent> recordedSounds(std::vector<std::byte> const& datagram,
                                       std::optional<std::uint64_t> viewer,
                                       std::vector<PlayerState> const& agents,
                                       std::vector<PlayerScore> const& scores,
                                       std::map<std::uint64_t, SoundVec3> const& last_positions) {
    std::vector<SoundEvent> out;
    try {
        MessageType const type = messageType(datagram);
        if (type == MessageType::k_match_event) {
            MatchEventData const event = decodeMatchEvent(datagram);
            if (std::optional<SoundKind> const cue =
                    flagCueFor(event, viewer ? agentTeam(*viewer, scores, agents) : 0)) {
                out.push_back(SoundEvent{.kind = *cue});
            }
            std::vector<SoundEvent> const kills =
                killSoundEvents(event, viewer, last_positions, 0, 0);
            out.insert(out.end(), kills.begin(), kills.end());
            return out;
        }
        if (type != MessageType::k_game_events) return out;
        ShotCueFilter shots;
        for (NetGameEvent const& event : decodeGameEvents(datagram)) {
            if (event.kind == NetEventKind::k_fire &&
                !shots.admits(event.weapon, event.owner, event.tick)) {
                continue;
            }
            SoundOrigin const origin =
                viewer && *viewer == event.owner ? SoundOrigin::k_local : SoundOrigin::k_remote;
            SoundEvent sound{.origin = origin,
                             .weapon = event.weapon,
                             .source_id = event.owner,
                             .source_position = toSoundVec3(event.position)};
            switch (event.kind) {
                case NetEventKind::k_fire:
                    sound.kind = SoundKind::k_fire;
                    sound.object_id = event.projectile_id;
                    sound.source_velocity = ownerVelocity(agents, event.owner);
                    break;
                case NetEventKind::k_explosion:
                    sound.kind = SoundKind::k_explosion;
                    sound.object_id = event.projectile_id;
                    break;
                case NetEventKind::k_bounce:
                    sound.kind = SoundKind::k_bounce;
                    sound.object_id = event.projectile_id;
                    sound.source_velocity = toSoundVelocity(event.velocity);
                    sound.intensity = bounceIntensity(event.weapon, sound.source_velocity);
                    break;
                case NetEventKind::k_melee_swing:
                    sound.kind = SoundKind::k_melee_swing;
                    sound.source_velocity = ownerVelocity(agents, event.owner);
                    break;
                default:
                    continue;
            }
            out.push_back(sound);
        }
    } catch (std::exception const&) {
        out.clear();
    }
    return out;
}

}  // namespace

std::vector<SoundEvent> playbackSoundEvents(
    std::vector<replay::TimedMessage> const& messages, NanosecondI64 from, NanosecondI64 to,
    std::optional<std::uint64_t> viewer, std::vector<PlayerState> const& agents,
    std::vector<PlayerScore> const& scores,
    std::map<std::uint64_t, SoundVec3> const& last_positions, TapeState tape, std::int64_t now_ns) {
    std::vector<SoundEvent> out;
    if (tape.rate == 0.0 || from == to) return out;
    double const speed = std::abs(tape.rate);
    std::int64_t const from_ns = from.numerical_value_in(ns);
    std::int64_t const to_ns = to.numerical_value_in(ns);
    bool const forward = from_ns < to_ns;
    for (replay::TimedMessage const& message : messages) {
        std::int64_t const t = message.time.numerical_value_in(ns);
        for (SoundEvent sound :
             recordedSounds(message.datagram, viewer, agents, scores, last_positions)) {
            std::int64_t wait_ns = 0;
            if (forward) {
                if (t <= from_ns || t > to_ns) continue;
                wait_ns = t - from_ns;
            } else {
                std::int64_t const ends = t + reverseLeadNs(cueDurationNs(sound), tape.rate);
                if (ends < to_ns || ends >= from_ns) continue;
                wait_ns = from_ns - ends;
            }
            sound.play_at_ns = now_ns + std::llround(static_cast<double>(wait_ns) / speed);
            sound.tape_epoch_ns = tape.epoch_ns;
            sound.reversed = tape.rate < 0.0;
            out.push_back(sound);
        }
    }
    return out;
}

double hurtSeverity(std::int32_t amount, std::int32_t pool_after) {
    if (amount <= 0) return 0.0;
    if (pool_after <= 0) return 1.0;
    return static_cast<double>(amount) / (static_cast<double>(amount) + pool_after);
}

SoundEvent hurtSoundEvent(DamageTakenData const& taken, std::int64_t play_at_ns,
                          std::int64_t epoch_ns) {
    bool const crash =
        taken.source == DamageSource::k_environment || taken.source == DamageSource::k_collision;
    return SoundEvent{.kind = crash ? SoundKind::k_crash : SoundKind::k_hurt,
                      .intensity = hurtSeverity(taken.amount, taken.pool_after),
                      .play_at_ns = play_at_ns,
                      .tape_epoch_ns = epoch_ns};
}

SoundEvent hitSoundEvent(SoundKind kind, std::int64_t play_at_ns, std::int64_t epoch_ns) {
    return SoundEvent{.kind = kind, .play_at_ns = play_at_ns, .tape_epoch_ns = epoch_ns};
}

SoundEvent hitConfirmSoundEvent(HitConfirmData const& confirm, std::int64_t play_at_ns,
                                std::int64_t epoch_ns) {
    return hitSoundEvent(confirm.midair ? SoundKind::k_hit_midair : SoundKind::k_hit_confirmed,
                         play_at_ns, epoch_ns);
}

std::vector<SoundEvent> authoritativeHitSounds(WorldStepEvents const& events,
                                               std::uint64_t local_agent, std::int64_t now_ns,
                                               std::int64_t epoch_ns) {
    std::optional<HitConfirmData> const confirm = hitConfirmFor(events, local_agent);
    if (!confirm) {
        if (blockedHitFor(events, local_agent)) {
            return {hitSoundEvent(SoundKind::k_hit_blocked, now_ns, epoch_ns)};
        }
        return {};
    }
    return {hitSoundEvent(SoundKind::k_hit_local, now_ns, epoch_ns),
            hitConfirmSoundEvent(*confirm, now_ns, epoch_ns)};
}

}  // namespace unbound
