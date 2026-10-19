#include "src/unbound/app/sound_feed.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <utility>

#include "src/unbound/audio/sound_cues.hpp"
#include "src/unbound/audio/spatial.hpp"
#include "src/unbound/net/messages.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

namespace {

/// \brief The mm/s-equivalent work rate that maps to full pitch lift (audio tuning; smaller is
///   more sensitive).
constexpr double k_carve_work_reference_mm_s = 8'000.0;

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

double carveWork(Vec3d const& prev_vel, Vec3d const& curr_vel) {
    double const speed_prev = std::sqrt(dot(prev_vel, prev_vel));
    double const speed_curr = std::sqrt(dot(curr_vel, curr_vel));
    double const dissipation = std::max(0.0, speed_prev - speed_curr);
    double turn = 0.0;
    if (speed_prev > 1.0 && speed_curr > 1.0) {
        double const cos_ang =
            std::clamp(dot(prev_vel, curr_vel) / (speed_prev * speed_curr), -1.0, 1.0);
        turn = std::acos(cos_ang) * speed_curr;
    }
    return std::min(1.0, (dissipation + turn) / k_carve_work_reference_mm_s);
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

SoundScene collectSoundScene(WorldState const& world, TapeState tape, std::int64_t stamp_ns,
                             std::map<std::uint64_t, Vec3d>* prev_velocity) {
    SoundScene scene;
    scene.tape = tape;
    scene.stamp_ns = stamp_ns;
    std::map<std::uint64_t, Vec3d> next_velocity;
    for (PlayerState const& agent : world.agents) {
        Vec3d const vel = velocityMmPerS(agent.live.body.velocity);
        next_velocity[agent.spawn.agent_id] = vel;
        if (agent.live.body.jetting) scene.loops.push_back(agentLoop(agent, LoopKind::k_jet));
        if (agent.live.body.ski_locked) {
            LoopSource attach = agentLoop(agent, LoopKind::k_attach);
            auto const prev = prev_velocity->find(agent.spawn.agent_id);
            attach.carve_work = prev == prev_velocity->end() ? 0.0 : carveWork(prev->second, vel);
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
    *prev_velocity = std::move(next_velocity);
    return scene;
}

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
                                 .source_position = toSoundVec3(fire.position),
                                 .source_velocity = ownerVelocity(agents, fire.owner),
                                 .play_at_ns = now_ns,
                                 .tape_epoch_ns = epoch_ns});
    }
    for (MeleeSwingEvent const& swing : events.melee_swings) {
        out.push_back(SoundEvent{.kind = SoundKind::k_melee_swing,
                                 .source_id = swing.owner,
                                 .source_position = toSoundVec3(swing.position),
                                 .source_velocity = ownerVelocity(agents, swing.owner),
                                 .play_at_ns = now_ns,
                                 .tape_epoch_ns = epoch_ns});
    }
    for (ExplosionEvent const& explosion : events.explosions) {
        if (scheduled_explosions->erase(explosion.projectile_id) > 0) continue;
        out.push_back(SoundEvent{.kind = SoundKind::k_explosion,
                                 .weapon = explosion.weapon,
                                 .source_id = explosion.owner,
                                 .source_position = toSoundVec3(explosion.position),
                                 .play_at_ns = now_ns,
                                 .tape_epoch_ns = epoch_ns});
    }
    std::vector<SoundEvent> const bounces =
        bounceSoundEvents(events.bounces, SoundOrigin::k_local, now_ns, epoch_ns);
    out.insert(out.end(), bounces.begin(), bounces.end());
    return out;
}

std::vector<SoundEvent> liveNetEventSounds(std::vector<NetGameEvent> const& events,
                                           std::uint64_t local_agent,
                                           std::vector<PlayerState> const& agents,
                                           std::int64_t now_ns, std::int64_t epoch_ns) {
    std::vector<SoundEvent> out;
    if (events.empty()) return out;
    TickPoint earliest = events.front().tick;
    for (NetGameEvent const& event : events) earliest = std::min(earliest, event.tick);
    ShotCueFilter shots;
    for (NetGameEvent const& event : events) {
        if (event.owner == local_agent) continue;
        bool const fire = event.kind == NetEventKind::k_fire;
        if (fire && !shots.admits(event.weapon, event.owner, event.tick)) continue;
        if (!fire && event.kind != NetEventKind::k_explosion) continue;
        std::int64_t const spread =
            std::min((event.tick - earliest).numerical_value_in(ns), k_max_remote_spread_ns);
        out.push_back(
            SoundEvent{.kind = fire ? SoundKind::k_fire : SoundKind::k_explosion,
                       .origin = SoundOrigin::k_remote,
                       .weapon = event.weapon,
                       .source_id = event.owner,
                       .source_position = toSoundVec3(event.position),
                       .source_velocity = fire ? ownerVelocity(agents, event.owner) : SoundVec3{},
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
                                 .source_position = toSoundVec3(bounce.position),
                                 .source_velocity = velocity,
                                 .intensity = bounceIntensity(bounce.weapon, velocity),
                                 .play_at_ns = now_ns,
                                 .tape_epoch_ns = epoch_ns});
    }
    return out;
}

std::optional<SoundKind> flagCueFor(MatchEventData const& event) {
    switch (event.kind) {
        case MatchEventKind::k_flag_taken:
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
                                       std::vector<PlayerState> const& agents) {
    std::vector<SoundEvent> out;
    try {
        MessageType const type = messageType(datagram);
        if (type == MessageType::k_match_event) {
            if (std::optional<SoundKind> const cue = flagCueFor(decodeMatchEvent(datagram))) {
                out.push_back(SoundEvent{.kind = *cue});
            }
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
                    sound.source_velocity = ownerVelocity(agents, event.owner);
                    break;
                case NetEventKind::k_explosion:
                    sound.kind = SoundKind::k_explosion;
                    break;
                case NetEventKind::k_bounce:
                    sound.kind = SoundKind::k_bounce;
                    sound.source_velocity = toSoundVelocity(event.velocity);
                    sound.intensity = bounceIntensity(event.weapon, sound.source_velocity);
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

std::vector<SoundEvent> playbackSoundEvents(std::vector<replay::TimedMessage> const& messages,
                                            NanosecondI64 from, NanosecondI64 to,
                                            std::optional<std::uint64_t> viewer,
                                            std::vector<PlayerState> const& agents, TapeState tape,
                                            std::int64_t now_ns) {
    std::vector<SoundEvent> out;
    if (tape.rate == 0.0 || from == to) return out;
    double const speed = std::abs(tape.rate);
    std::int64_t const from_ns = from.numerical_value_in(ns);
    std::int64_t const to_ns = to.numerical_value_in(ns);
    bool const forward = from_ns < to_ns;
    for (replay::TimedMessage const& message : messages) {
        std::int64_t const t = message.time.numerical_value_in(ns);
        for (SoundEvent sound : recordedSounds(message.datagram, viewer, agents)) {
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
    if (!confirm) return {};
    return {hitSoundEvent(SoundKind::k_hit_local, now_ns, epoch_ns),
            hitConfirmSoundEvent(*confirm, now_ns, epoch_ns)};
}

}  // namespace unbound
