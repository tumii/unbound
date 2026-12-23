/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/agent_drive.hpp"
#include "src/unbound/physics/ballistic_aim.hpp"
#include "src/unbound/physics/body_contacts.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/deployable_fall.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/grapple.hpp"
#include "src/unbound/physics/grapple_step.hpp"
#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/physics/late_judge.hpp"
#include "src/unbound/physics/launch_clearance.hpp"
#include "src/unbound/physics/midair.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/shockwave.hpp"
#include "src/unbound/physics/speed_lance.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/arm_pouch.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

namespace {

// Visual fade window for a rendered explosion burst -- also bounds how long
// a finished explosion is retained in WorldState (the one-shot force was
// applied on its spawn tick; this is purely how long the *visual* keeps
// being published for the render thread to fade it out smoothly).
constexpr std::int64_t k_explosion_visual_lifetime_ns = 350'000'000;  // 350ms

/// \brief The weapon whose table row a mine blast of `payload` reads (push, payload, source
///   weapon of the event): the hover mine of that payload, `weapon::armThrowWeapon(k_hover,
///   payload)`, for placed (ground) and hover mines alike.
/// \detail A payload no hover mine carries (`k_none`, `k_kinetic`, `k_deployable_protector`, never
///   produced by the sim and rejected by the wire decoder) falls back to the explosive hover mine,
///   so the result always has a `weapon::Explosion` extension.
weapon::WeaponType mineBlastWeapon(weapon::PayloadType payload) {
    weapon::WeaponType const own = weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, payload);
    return own != weapon::WeaponType::k_none
               ? own
               : weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover,
                                        weapon::PayloadType::k_explosive);
}

/// \brief std::chrono::steady_clock::now() since its epoch, in ns (the timing side channel's
/// clock).
std::int64_t steadyNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

AgentInput const k_default_input{};

/// \brief The live agents of a tick as judged at a past tick: `copies[k]` is
///   `judgedAt(live[live_index[k]], *entries[k])`, in live order, for every live agent with a
///   `frameAgent` entry.
struct JudgedAgents {
    std::vector<PlayerState> copies;
    std::vector<std::size_t> live_index;
    std::vector<PlayerState const*> entries;
};

/// \brief Whether a frame of `frames` holds the past tick `tick` (its tick is `tick` and before
///   `now`).
bool frameHolds(std::span<LateJudgeFrame const> frames, TickPoint tick, TickPoint now) {
    return tick < now &&
           std::ranges::any_of(
               frames, [&](LateJudgeFrame const& frame) { return frame.tick == tick; });
}

/// \brief The judged copies at `tick` of every agent of `live` with an entry
///   `frameAgent(frames, tick, now, agent_id)`, in `live` order.
JudgedAgents judgedAgentsAt(std::span<LateJudgeFrame const> frames, TickPoint tick, TickPoint now,
                            std::vector<PlayerState> const& live) {
    JudgedAgents judged;
    for (std::size_t i = 0; i < live.size(); ++i) {
        PlayerState const* const entry = frameAgent(frames, tick, now, live[i].spawn.agent_id);
        if (entry == nullptr) continue;
        judged.copies.push_back(judgedAt(live[i], *entry));
        judged.live_index.push_back(i);
        judged.entries.push_back(entry);
    }
    return judged;
}

/// \brief Lands every copy of `judged` on its agent of `live` (`landJudged`); a non-zero velocity
///   change of the agent `owner` is appended to `impulses_out` as `LateImpulse{owner, tick,
///   change, k_after_step}`. A landing that changes an agent's `vitals.last_damage` to a tick
///   before the produced tick `now` (a hit judged at the past tick `tick`) sets it to `now`
///   instead: damage lands at the produced tick.
void landJudgedAgents(JudgedAgents const& judged, std::vector<PlayerState>& live,
                      std::uint64_t owner, TickPoint tick, TickPoint now,
                      std::vector<LateImpulse>& impulses_out) {
    for (std::size_t k = 0; k < judged.copies.size(); ++k) {
        PlayerState& agent = live[judged.live_index[k]];
        std::optional<TickPoint> const damaged_before = agent.live.vitals.last_damage;
        Vec3<ExactSpeed> const change = landJudged(agent, judged.copies[k], *judged.entries[k]);
        std::optional<TickPoint>& last_damage = agent.live.vitals.last_damage;
        if (last_damage != damaged_before && last_damage.has_value() && *last_damage < now) {
            last_damage = now;
        }
        bool const moved =
            change.x != ExactSpeed{} || change.y != ExactSpeed{} || change.z != ExactSpeed{};
        if (agent.spawn.agent_id != owner || !moved) continue;
        impulses_out.push_back(
            LateImpulse{owner, tick, Vec3<Speed>{change}, LateImpulseStage::k_after_step});
    }
}

/// \brief What a late round's catch-up judges agents against and where its effects go: the past
///   worlds `frames`, this tick's stepped agents `agents` (judged copies land on them), the
///   friendly-fire rule, and the tick's damage, attach (optional), buckler-block and late-impulse
///   lists.
struct LateRoundJudge {
    std::span<LateJudgeFrame const> frames;
    std::vector<PlayerState>& agents;
    bool friendly_fire = false;
    std::vector<DamageEvent>& damage_out;
    std::vector<AttachEvent>* attach_out = nullptr;
    std::vector<BucklerBlockEvent>& block_out;
    std::vector<LateImpulse>& impulses_out;
};

/// \brief A late round as it enters the produced tick (nullopt when it expired on the way) and
///   the tick of its judged end, when its catch-up ended in a step a frame holds.
struct CaughtUpRound {
    std::optional<ProjectileState> round;
    std::optional<TickPoint> judged_end;
};

/// \brief Advances `round`, spawned late at its authored tick `from`, through every tick from
///   `from` up to but not including `to` (each step with that tick as its clock, against `solids`),
///   so it enters `to` where an in-time spawn would; `round` is nullopt when it expires on the way;
///   every step sees `rubber_patches`. Per step at tick τ: `stepProjectile`; when a frame of
///   `judge.frames` holds τ, a `k_attached` round is carried (`carryAttachedProjectiles`) against
///   the judged copies at τ of `judge.agents`; the expiry check and the shockwave sweep record;
///   when a frame holds τ and at least one agent has an entry at τ, `resolveProjectileCollisions`
///   at τ of the round alone against those copies (`judge.friendly_fire`, no flags, events to
///   `judge`'s lists), whose copies then land on their agents (`landJudgedAgents`, the round's
///   owner's change into `judge.impulses_out` at τ, a changed `last_damage` raised to `to`).
///   Without a frame at τ, or without an agent with an entry at τ, no agent is judged in that
///   step. Stops early once the round despawns or a hover mine settles: the round enters `to` in
///   that state, and its despawn, blast or conversion happens at `to`; a round that despawned in
///   a step that judged agents (a frame holds it and at least one agent has an entry) has
///   `judged_end` = that step's tick. For a `k_shockwave`
///   body that does not expire, appends to `sweeps_out` one `LateShockwaveSweep` per step after
///   which it is `k_free`, not `should_despawn` and without `left_map_at` (in tick order);
///   appends nothing otherwise.
CaughtUpRound catchUpLateRound(ProjectileState round, TickPoint from, TickPoint to,
                               GameMap const& map, MovementConstraint const& constraint,
                               SolidSet solids, std::span<RubberPatch const> rubber_patches,
                               std::vector<LateShockwaveSweep>& sweeps_out,
                               LateRoundJudge const& judge) {
    bool const shockwave = projectileBody(round) == weapon::ProjectileType::k_shockwave;
    std::vector<LateShockwaveSweep> sweeps;
    CaughtUpRound caught_up;
    for (TickPoint tick = from; tick < to; tick += k_physics_tick_ns * ns) {
        round = stepProjectile(round, map, tick, constraint, solids, rubber_patches);
        bool const framed = frameHolds(judge.frames, tick, to);
        JudgedAgents judged;
        if (framed) {
            judged = judgedAgentsAt(judge.frames, tick, to, judge.agents);
            if (round.live.motion == ProjectileMotion::k_attached) {
                std::vector<ProjectileState> carried{round};
                carryAttachedProjectiles(judged.copies, &carried);
                round = carried.front();
            }
        }
        if (isProjectileExpired(round, tick)) return CaughtUpRound{};
        if (shockwave && round.live.motion == ProjectileMotion::k_free &&
            !round.live.should_despawn && !round.live.left_map_at.has_value()) {
            sweeps.push_back(LateShockwaveSweep{.round_id = round.spawn.id,
                                                .tick = tick,
                                                .from = round.live.prev_position,
                                                .to = round.live.position,
                                                .bounces = round.live.shockwave_hits.bounces});
        }
        if (framed && !judged.copies.empty()) {
            std::vector<ProjectileState> resolved{round};
            resolveProjectileCollisions(&judged.copies, tick, &resolved, &judge.damage_out,
                                        judge.friendly_fire, judge.attach_out, {},
                                        &judge.block_out);
            round = resolved.front();
            landJudgedAgents(judged, judge.agents, round.spawn.owner, tick, to, judge.impulses_out);
        }
        if (round.live.should_despawn || settledHoverMine(round)) {
            if (framed && !judged.copies.empty() && round.live.should_despawn) {
                caught_up.judged_end = tick;
            }
            break;
        }
    }
    sweeps_out.insert(sweeps_out.end(), sweeps.begin(), sweeps.end());
    caught_up.round = round;
    return caught_up;
}

/// \brief The aim point agent `i` (stepped to `agent`) decides its spawns toward:
///   `effectiveAimTarget(agent, controls.aim_target)` of its input, or nullopt when its input is an
///   action list (the actions carry their own bases).
std::optional<Vec3Point<ExactLength>> decidingAimTarget(WorldInput const& input, std::size_t i,
                                                        PlayerState const& agent) {
    AgentInput const& in = i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
    if (!std::holds_alternative<PlayerIntents>(in.decisions)) return std::nullopt;
    return effectiveAimTarget(agent, in.controls.aim_target);
}

/// \brief Pushes `shooter` back by its weapon's `weapon::Shockwave::recoil_impulse` along the
///   launch direction of `centre_round` (its velocity minus `basis.shooter_velocity`), divided by
///   the shooter's suit mass and rounded to whole mm/s; no change for a weapon without a
///   `Shockwave` row or a zero launch direction. Returns the velocity change applied (zero when
///   none).
Vec3<ExactSpeed> applyShotRecoil(PlayerState& shooter, ProjectileState const& centre_round,
                                 LaunchBasis const& basis) {
    weapon::Shockwave const* const wave = extension<weapon::Shockwave>(centre_round.spawn.weapon);
    if (wave == nullptr) return {};
    Vec3<ExactSpeed> const launch = centre_round.live.velocity - basis.shooter_velocity;
    Vec3d const launch_mm_s{static_cast<double>(launch.x.numerical_value_in(mm / s)),
                            static_cast<double>(launch.y.numerical_value_in(mm / s)),
                            static_cast<double>(launch.z.numerical_value_in(mm / s))};
    Vec3d const forward = normalized(launch_mm_s);
    double const delta = (wave->recoil_impulse / suit::describe(shooter.spawn.suit_type).mass)
                             .numerical_value_in(mm / s);
    Vec3<ExactSpeed> const change{
        -static_cast<Millimeters>(std::llround(forward.x * delta)) * (mm / s),
        -static_cast<Millimeters>(std::llround(forward.y * delta)) * (mm / s),
        -static_cast<Millimeters>(std::llround(forward.z * delta)) * (mm / s)};
    Vec3<ExactSpeed>& velocity = shooter.live.body.velocity;
    velocity.x += change.x;
    velocity.y += change.y;
    velocity.z += change.z;
    return change;
}

/// \brief `velocity` rounded per axis to whole mm/s.
Vec3<ExactSpeed> roundedSpeed(Vec3<Speed> const& velocity) {
    return {
        static_cast<Millimeters>(std::llround(velocity.x.numerical_value_in(mm / s))) * (mm / s),
        static_cast<Millimeters>(std::llround(velocity.y.numerical_value_in(mm / s))) * (mm / s),
        static_cast<Millimeters>(std::llround(velocity.z.numerical_value_in(mm / s))) * (mm / s)};
}

/// \brief Moves `agent` by `backDate(impulses, now, started.live.body.grounded, friction,
///   startSupport(started, map, solids, capsule).normal)`, where `started` is the agent at the
///   start of the produced tick and `friction` is `groundFrictionCoeff(suit)`, or zero when
///   `started.live.body.skiing` or `started.live.body.jetting` (step() applies no ground friction
///   to a skiing or jetting body): adds its velocity change,
///   rounded per axis to whole mm/s, to `agent.live.body.velocity`, and when its displacement is
///   non-zero sweeps the feet from `body.position` by it with `resolveBodyContacts` (the agent's
///   capsule and suit mass, its start face from `startSupport`, at `now`, against `solids` and
///   `rubber_patches`) and keeps the resulting feet, rounded to whole mm. `grounded` then says
///   what the in-time path would have stored at `now`: false when backDate's `lifted_off`; else,
///   for an author that started grounded and was swept, `startSupport`'s `walk_grounded` at the
///   new feet (step()'s ground and structure support rule), or true when the agent is skiing and
///   its stored `grounded` was true (the ski field's bearing is not judged again); else unchanged
///   (an airborne author keeps it). Every other field of the agent, `prev_position` included, is
///   unchanged.
/// \pre Every element of `impulses` names `agent`.
void backDateAgent(PlayerState& agent, PlayerState const& started,
                   std::span<LateImpulse const> impulses, TickPoint now, GameMap const& map,
                   MovementConstraint const& constraint, SolidSet solids,
                   std::span<RubberPatch const> rubber_patches) {
    Capsule const started_volume = suitCapsule(started.spawn.suit_type);
    PerSecondF64 const friction = started.live.body.skiing || started.live.body.jetting
                                      ? PerSecondF64{}
                                      : groundFrictionCoeff(started.spawn.suit_type);
    LateBackDate const moved = backDate(impulses, now, started.live.body.grounded, friction,
                                        startSupport(started, map, solids, started_volume).normal);
    agent.live.body.velocity = agent.live.body.velocity + roundedSpeed(moved.velocity_change);
    if (moved.lifted_off) agent.live.body.grounded = false;
    if (moved.displacement.x == Length{} && moved.displacement.y == Length{} &&
        moved.displacement.z == Length{}) {
        return;
    }
    Capsule const volume = suitCapsule(agent.spawn.suit_type);
    Vec3Point<ExactLength> const& position = agent.live.body.position;
    Vec3<Length> const feet{position.x, position.y, position.z};
    BodyContacts const swept =
        resolveBodyContacts(feet, moved.displacement / k_physics_tick, volume,
                            suit::describe(agent.spawn.suit_type).mass,
                            startSupport(agent, map, solids, volume).contact.face, now, map,
                            constraint, solids, rubber_patches);
    agent.live.body.position = {
        static_cast<Millimeters>(std::llround(swept.feet.x.numerical_value_in(mm))) * mm,
        static_cast<Millimeters>(std::llround(swept.feet.y.numerical_value_in(mm))) * mm,
        static_cast<Millimeters>(std::llround(swept.feet.z.numerical_value_in(mm))) * mm};
    // ISSUE 26-12-11-62 an author that started the tick airborne keeps a stale grounded
    if (started.live.body.grounded && !moved.lifted_off) {
        bool const ski_borne = agent.live.body.skiing && agent.live.body.grounded;
        agent.live.body.grounded =
            startSupport(agent, map, solids, volume).walk_grounded || ski_borne;
    }
}

}  // namespace

WorldState stepWorld(WorldState const& prev, WorldInput const& input, GameMap const& map,
                     WorldStepTiming* timing_out, WorldStepEvents* events_out,
                     std::vector<AgentDebugSample>* debug_out,
                     std::optional<std::uint64_t> prejudged_agent,
                     std::span<LateJudgeFrame const> late_frames,
                     std::span<std::int64_t const> blind_window_ticks) {
    std::int64_t const tick_start_ns = steadyNs();
    MovementConstraint const constraint = effectiveConstraint(prev);
    // Damage/explosion records are always collected locally, regardless of whether the caller
    // wants a copy back (events_out may be null on the client/replay hot path) -- the flag pass
    // below (applyForcedFlagDrops, unearthPlantedFlags) reads them to decide whether a hit or a
    // blast frees a flag, and that physical effect on WorldState must not depend on the caller's
    // own logging choice (events.hpp's own
    // "never affecting the next step" invariant is about events_out's absence never CHANGING
    // stepWorld's result, not about these two vectors never being built at all). Copied into
    // events_out, if present, once nothing later in this tick still needs them.
    std::vector<DamageEvent> local_damage;
    std::vector<DamageEvent>* damage_out = &local_damage;
    std::vector<BucklerBlockEvent> local_blocks;
    std::vector<ExplosionEvent> local_explosions;

    WorldState next;
    next.rules.slice = prev.rules.slice;
    next.rules.constraint =
        prev.rules.constraint;  // session movement mode is carried forward unchanged
    next.rules.friendly_fire = prev.rules.friendly_fire;
    // The world clock advances by exactly one fixed tick, unconditionally --
    // never derived from any agent's own timestamp: an agent-derived clock
    // lets a respawn reset drag the world clock backwards, making clients
    // reject all later snapshots as stale.
    next.tick = prev.tick + k_physics_tick_ns * ns;

    // Deployables carry forward unchanged before this tick's damage/regen/prune passes below --
    // every alive one is a solid the kernel treats exactly like a map structure this tick (see
    // `solids` below: map structures first, then one entry per deployable, in order).
    next.deployables = prev.deployables;
    next.next_deployable_id = prev.next_deployable_id;
    // Flags carry forward unchanged before the flag pass below, same convention as
    // deployables above.
    next.flags = prev.flags;
    next.rules.flag_return_ns = prev.rules.flag_return_ns;
    next.rubber_patches = prev.rubber_patches;
    std::erase_if(next.rubber_patches, [&](RubberPatch const& patch) {
        return next.tick - patch.spawn_tick >= k_rubber_patch_lifetime_ns;
    });
    std::vector<StructurePrimitive> const deployable_solids = deployableSolids(next.deployables);
    SolidSet const solids{map, deployable_solids};
    std::int64_t const agents_start_ns = steadyNs();
    NanosecondI64 const dt = k_physics_tick_ns * ns;

    // Step every agent by its own input (missing input => default/no-keys, the
    // uncontrolled bots).
    next.agents.reserve(prev.agents.size());
    // This tick's per-agent step outputs, parallel to next.agents by index until the death prune
    // at the end of this function (nothing in between adds or removes an agent).
    std::vector<AgentStepOutput> outputs;
    outputs.reserve(prev.agents.size());
    std::vector<AgentDebugSample> debug_samples;
    if (debug_out != nullptr) debug_samples.reserve(prev.agents.size());
    std::vector<PresentationSample> samples;
    samples.reserve(prev.agents.size());
    for (std::size_t i = 0; i < prev.agents.size(); ++i) {
        AgentInput const& in =
            i < input.agent_inputs.size() ? input.agent_inputs[i] : k_default_input;
        std::uint8_t const live_owned_placed_count =
            livePlacedCountForArm(next.deployables, prev.agents[i].spawn.agent_id,
                                  prev.agents[i].live.arm.item, prev.agents[i].spawn.arm_weapon);
        // ISSUE 26-09-26-10 Late-action ordering and fallbacks in step()
        std::vector<AgentAction> const* const authored_list =
            std::get_if<std::vector<AgentAction>>(&in.decisions);
        AgentStep step_result =
            authored_list != nullptr
                ? stepAuthored(prev.agents[i], in.controls, *authored_list, next.tick, map,
                               constraint, solids, live_owned_placed_count, next.rubber_patches,
                               !(prejudged_agent.has_value() &&
                                 *prejudged_agent == prev.agents[i].spawn.agent_id),
                               i < blind_window_ticks.size() ? blind_window_ticks[i] : 0)
                : step(prev.agents[i], in, next.tick, map, constraint, solids,
                       live_owned_placed_count, next.rubber_patches);
        PlayerState stepped = std::move(step_result.state);
        AgentStepOutput& output = step_result.output;
        if (output.impact_hitpoints > 0) {
            std::int32_t const removed =
                applyArmorDamage(stepped, output.impact_hitpoints, next.tick);
            if (removed > 0) {
                Vec3<ExactSpeed> const lost =
                    prev.agents[i].live.body.velocity - stepped.live.body.velocity;
                Vec3<double> const lost_mm_s{
                    static_cast<double>(lost.x.numerical_value_in(mm / s)),
                    static_cast<double>(lost.y.numerical_value_in(mm / s)),
                    static_cast<double>(lost.z.numerical_value_in(mm / s))};
                DamageEvent event{stepped.spawn.agent_id,
                                  stepped.spawn.agent_id,
                                  removed,
                                  stepped.live.body.position,
                                  stepped.live.body.velocity,
                                  DamageSource::k_environment};
                event.source_yaw = damageYawToward(lost_mm_s);
                damage_out->push_back(event);
            }
        }
        if (events_out != nullptr) {
            events_out->rejected_actions.insert(events_out->rejected_actions.end(),
                                                output.rejected.begin(), output.rejected.end());
        }
        if (debug_out != nullptr) {
            debug_samples.push_back(AgentDebugSample{stepped.spawn.agent_id, step_result.debug});
        }
        next.agents.push_back(std::move(stepped));
        outputs.push_back(std::move(output));
        samples.push_back(step_result.presentation);
    }

    // A melee swing's own event, one per commit -- the local/host sound path's trigger. The wedge
    // visual is drawn from the swing state itself (AgentLive::melee.swing_remaining_ns/
    // melee.swing_yaw/melee.swing_pitch), so a joined client needs none of this to see a remote
    // swing.
    if (events_out != nullptr) {
        for (std::size_t i = 0; i < next.agents.size(); ++i) {
            PlayerState const& agent = next.agents[i];
            if (!outputs[i].melee_committed) continue;
            events_out->melee_swings.push_back(
                MeleeSwingEvent{next.tick, agent.spawn.agent_id, agent.live.body.position,
                                agent.live.melee.swing_yaw, agent.live.melee.swing_pitch});
        }
    }

    // Carry projectiles forward, dropping the previous tick's despawned/expired
    // ones now. This tick's newly-flagged despawns stay in the output below and
    // are only dropped on the *next* stepWorld, so a freshly-impacted round is
    // still rendered for its impact frame.
    for (ProjectileState const& p : prev.projectiles) {
        if (p.live.should_despawn || isProjectileExpired(p, prev.tick)) continue;
        next.projectiles.push_back(p);
    }

    std::vector<LateShockwaveSweep> late_sweeps;
    std::vector<ShotRecoil> shot_recoils;
    // Every velocity change a late action made on its own author this tick, back-dated once after
    // the explosion pass's mine chain.
    std::vector<LateImpulse> late_impulses;
    for (AgentStepOutput const& output : outputs) {
        late_impulses.insert(late_impulses.end(), output.late_impulses.begin(),
                             output.late_impulses.end());
    }
    // A late round's catch-up judges agents in the steps late_frames holds; a round whose
    // catch-up ended in such a step keeps that step's tick here (its judged end).
    LateRoundJudge const late_judge{
        .frames = late_frames,
        .agents = next.agents,
        .friendly_fire = next.rules.friendly_fire,
        .damage_out = local_damage,
        .attach_out = events_out != nullptr ? &events_out->attaches : nullptr,
        .block_out = local_blocks,
        .impulses_out = late_impulses};
    std::map<std::uint64_t, TickPoint> judged_ends;
    /// \brief The author a spawn's launch is cleared from: its entry in `late_frames` at the
    ///   action's tick `tick` when that is before the produced tick and it has one, else `live`.
    auto const launch_author = [&](PlayerState const& live, TickPoint tick) -> PlayerState const& {
        PlayerState const* const entry =
            frameAgent(late_frames, tick, next.tick, live.spawn.agent_id);
        return entry != nullptr ? *entry : live;
    };
    /// \brief Keeps `caught_up`'s round, when it did not expire, and its judged end.
    auto const keep_caught_up = [&](CaughtUpRound const& caught_up) {
        if (!caught_up.round.has_value()) return;
        if (caught_up.judged_end.has_value()) {
            judged_ends.emplace(caught_up.round->spawn.id, *caught_up.judged_end);
        }
        next.projectiles.push_back(*caught_up.round);
    };
    /// \brief Removes every round with a judged end from `next.projectiles` and returns each with
    ///   its former index, ascending.
    auto const hold_out_judged_ends = [&] {
        std::vector<std::pair<std::size_t, ProjectileState>> held;
        for (std::size_t p = 0; p < next.projectiles.size(); ++p) {
            if (judged_ends.contains(next.projectiles[p].spawn.id)) {
                held.emplace_back(p, next.projectiles[p]);
            }
        }
        std::erase_if(next.projectiles, [&](ProjectileState const& round) {
            return judged_ends.contains(round.spawn.id);
        });
        return held;
    };
    /// \brief Puts the rounds `hold_out_judged_ends` returned back at their former indices.
    auto const restore_judged_ends =
        [&](std::vector<std::pair<std::size_t, ProjectileState>>& held) {
            for (auto& [index, round] : held) {
                next.projectiles.insert(
                    next.projectiles.begin() + static_cast<std::ptrdiff_t>(index),
                    std::move(round));
            }
        };
    // Spawn any fired projectiles before stepping, so a just-fired round takes
    // its own first stepProjectile on the tick it was created.
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        PlayerState& agent = next.agents[i];
        // ISSUE 26-09-28-24 Late-fire switch gating, chaingun spin during switch, throw arm
        for (AgentAction& fire_action : outputs[i].actions) {
            if (fire_action.kind != ActionKind::k_fire) continue;
            AgentAction* const fire = &fire_action;
            if (std::optional<Vec3Point<ExactLength>> const aim_target =
                    decidingAimTarget(input, i, agent)) {
                fire->first_projectile_id =
                    (agent.spawn.agent_id << 32) | agent.live.projectiles_spawned;
                fire->basis = tickStartLaunchBasis(
                    agent, fireLaunchBasis(
                               agent,
                               ballisticAimTarget(next.agents, map, constraint, agent, fire->slot,
                                                  *aim_target, fire->first_projectile_id),
                               fire->first_projectile_id, constraint.plane));
            }
            // One fire spawns weapon::describe(weapon).firing.pellets projectiles (1 for every
            // weapon but the shotgun's 6) from the action's basis -- each its own id (consecutive
            // from the action's first id: high half the firer's stable agent id, low half its own
            // spawn counter) and its own FireEvent carrying the muzzle state before this tick's own
            // stepProjectile.
            std::uint8_t const pellets =
                weapon::describe(agent.spawn.loadout.weapons[fire->slot]).firing.pellets;
            for (std::uint8_t pellet = 0; pellet < pellets; ++pellet) {
                ProjectileState const fired =
                    clearLaunchStart(spawnFromBasis(agent, *fire, pellet, constraint.plane),
                                     launch_author(agent, fire->tick), map, solids);
                if (pellet == 0) {
                    // ISSUE 26-10-19-10 Boom blaster leftovers
                    Vec3<ExactSpeed> const recoil = applyShotRecoil(agent, fired, fire->basis);
                    shot_recoils.push_back(
                        ShotRecoil{.agent_id = agent.spawn.agent_id, .velocity_delta = recoil});
                    if (fire->tick < next.tick) {
                        late_impulses.push_back(LateImpulse{agent.spawn.agent_id, fire->tick,
                                                            Vec3<Speed>{recoil},
                                                            LateImpulseStage::k_after_step});
                    }
                }
                if (events_out != nullptr) {
                    events_out->fires.push_back(
                        FireEvent{fire->tick, fired.spawn.owner, fired.spawn.id, fired.spawn.weapon,
                                  fired.live.position, fired.live.velocity});
                }
                keep_caught_up(catchUpLateRound(fired, fire->tick, next.tick, map, constraint,
                                                solids, next.rubber_patches, late_sweeps,
                                                late_judge));
            }
            agent.live.projectiles_spawned =
                std::max<std::uint64_t>(agent.live.projectiles_spawned,
                                        (fire->first_projectile_id & 0xFFFF'FFFFULL) + pellets);
        }
    }
    std::int64_t const projectiles_start_ns = steadyNs();
    // The arm's launch: independent of the fire loop above, so a chaingun burst and an arm
    // launch on the same tick get consecutive projectile ids (both draw from the same per-agent
    // projectiles_spawned counter) and each its own FireEvent -- see
    // AgentStepOutput::throw_released. armPlaces (weapon.hpp) decides whether this is a
    // PLACEMENT (the protector, the marker, or a ground mine: an arm throwable with behavior
    // k_placed) instead of a throw: a protector placement (never a marker's) first destroys the
    // placer's own previous protector, if any (cap replacement, "placing a new one destroys the
    // owner's previous one") -- its own DeployableDestroyedEvent is pushed here, before any later
    // pass this tick, since it is skipped by every one of them once hitpoints <= 0.
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        PlayerState& agent = next.agents[i];
        for (AgentAction& arm_throw : outputs[i].actions) {
            if (arm_throw.kind != ActionKind::k_arm_throw) continue;
            AgentAction* const thrown_action = &arm_throw;
            std::optional<Vec3Point<ExactLength>> const aim_target =
                decidingAimTarget(input, i, agent);
            if (agent.live.arm.item == ArmItem::k_flag) {
                if (aim_target.has_value()) {
                    thrown_action->basis = tickStartLaunchBasis(
                        agent, flagThrowLaunchBasis(agent, *aim_target, constraint.plane));
                }
                launchFlag(&next, agent, thrown_action->basis, events_out);
                continue;
            }
            if (armPlaces(agent.live.arm.item, agent.spawn.arm_weapon)) {
                DeployableKind const kind = armPlacedKind(agent.live.arm.item);
                if (aim_target.has_value()) {
                    thrown_action->basis = placementLaunchBasis(
                        agent, *aim_target, agent.live.look.view_yaw, map, kind);
                }
                std::optional<std::uint64_t> const replaced_owner =
                    kind == DeployableKind::k_protector_turret
                        ? std::optional<std::uint64_t>{agent.spawn.agent_id}
                        : std::nullopt;
                if (placementBlocked(kind, thrown_action->basis.origin, next.deployables,
                                     replaced_owner)) {
                    agent.live.arm.items_ready = std::min<std::uint8_t>(
                        static_cast<std::uint8_t>(agent.live.arm.items_ready + 1),
                        armCapacity(agent.spawn.suit_type, agent.live.arm.item));
                    continue;
                }
                if (kind == DeployableKind::k_protector_turret) {
                    for (DeployableState& existing : next.deployables) {
                        if (existing.spawn.kind != DeployableKind::k_protector_turret ||
                            existing.spawn.owner != agent.spawn.agent_id ||
                            existing.live.hitpoints <= 0) {
                            continue;
                        }
                        existing.live.hitpoints = 0;
                        if (events_out != nullptr) {
                            events_out->deployable_destroyed.push_back(
                                DeployableDestroyedEvent{agent.spawn.agent_id, existing.spawn.id});
                        }
                    }
                }
                DeployPlacement const placement = deployPlacement(
                    agent, thrown_action->basis.aim_target, thrown_action->basis.yaw, map, kind);
                DeployableState placed =
                    placedDeployable(kind, agent, thrown_action->basis.yaw,
                                     thrown_action->basis.origin, next.next_deployable_id);
                if (placement.falls) {
                    placed.live.falling = true;
                    placed.live.fall_velocity = agent.live.body.velocity;
                }
                next.deployables.push_back(placed);
                ++next.next_deployable_id;
                continue;
            }
            if (aim_target.has_value()) {
                thrown_action->basis = tickStartLaunchBasis(
                    agent, throwLaunchBasis(agent, *aim_target, constraint.plane));
                thrown_action->first_projectile_id =
                    (agent.spawn.agent_id << 32) | agent.live.projectiles_spawned;
            }
            ProjectileState const thrown =
                clearLaunchStart(spawnFromBasis(agent, *thrown_action, 0, constraint.plane),
                                 launch_author(agent, thrown_action->tick), map, solids);
            agent.live.projectiles_spawned =
                std::max<std::uint64_t>(agent.live.projectiles_spawned,
                                        (thrown_action->first_projectile_id & 0xFFFF'FFFFULL) + 1);
            if (events_out != nullptr) {
                events_out->fires.push_back(FireEvent{thrown_action->tick, thrown.spawn.owner,
                                                      thrown.spawn.id, thrown.spawn.weapon,
                                                      thrown.live.position, thrown.live.velocity});
            }
            keep_caught_up(catchUpLateRound(thrown, thrown_action->tick, next.tick, map, constraint,
                                            solids, next.rubber_patches, late_sweeps, late_judge));
        }
    }

    // The grapple's launch, beside the throw loop above: independent of it
    // (AgentStepOutput::grapple_launched, set by step() on an ArmItem::k_grapple launch, never
    // AgentStepOutput::throw_released), no projectile, no event, no force of its own here. The
    // hook starts flying from `grappleLaunchBasis`'s origin (the launcher's own muzzle, a pure
    // function of the state and the aim, not the drawn hand) with `hookLaunchVelocity`; the
    // basis is refined toward the deciding aim target as the throw loop does. A late cast catches
    // ISSUE 26-10-25-06 A late grapple cast flies longer than the hook's flight time limit
    // its hook up to this tick with one `advanceGrappleHook` per tick of lateness (the late-round
    // catch-up's idea), stopping once the hook no longer flies. The tether pass below then flies
    // it one more tick.
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        for (AgentAction& grapple_cast : outputs[i].actions) {
            if (grapple_cast.kind != ActionKind::k_grapple_cast) continue;
            AgentAction* const cast = &grapple_cast;
            PlayerState& agent = next.agents[i];
            if (std::optional<Vec3Point<ExactLength>> const aim_target =
                    decidingAimTarget(input, i, agent)) {
                cast->basis = grappleLaunchBasis(agent, *aim_target, constraint.plane);
            }
            AgentGrapple hook;
            hook.phase = GrapplePhase::k_flying;
            hook.anchor = cast->basis.origin;
            hook.hook_velocity = hookLaunchVelocity(cast->basis);
            hook.remaining_ns = weapon::describe(weapon::WeaponType::k_grapple).lifetime;
            agent.live.grapple = hook;
            std::int64_t const lag_ticks = toNanos(next.tick - cast->tick) / k_physics_tick_ns;
            for (std::int64_t late_step = 0; late_step < lag_ticks; ++late_step) {
                if (next.agents[i].live.grapple.phase != GrapplePhase::k_flying) break;
                advanceGrappleHook(&next, i, map, solids);
            }
        }
    }
    if (events_out != nullptr) {
        for (std::size_t i = 0; i < next.agents.size(); ++i) {
            for (AgentAction const& action : outputs[i].actions) {
                events_out->actions.push_back(
                    AgentActionRecord{next.agents[i].spawn.agent_id, action});
            }
        }
    }

    // The fall pass: every live deployable still in flight after its placement takes one fall
    // step, in vector order, against the map and the other live deployables at their current
    // centres (earlier ones have already moved this tick).
    std::vector<StructurePrimitive> other_solids;
    for (std::size_t i = 0; i < next.deployables.size(); ++i) {
        if (next.deployables[i].live.hitpoints <= 0 || !next.deployables[i].live.falling) continue;
        other_solids.clear();
        for (std::size_t j = 0; j < next.deployables.size(); ++j) {
            if (j == i || next.deployables[j].live.hitpoints <= 0) continue;
            other_solids.push_back(deployableSolid(next.deployables[j]));
        }
        next.deployables[i] =
            stepDeployableFall(next.deployables[i], map, other_solids, next.tick, dt).next;
    }

    // The protector pass: every alive turret tracks and, on its own cooldown, fires at the
    // closest hostile large projectile within range -- before the projectile step below, so a
    // round fired this tick takes its own first stepProjectile the same as an agent's shot does.
    for (DeployableState& turret : next.deployables) {
        if (turret.spawn.kind != DeployableKind::k_protector_turret || turret.live.hitpoints <= 0 ||
            turret.live.falling)
            continue;
        ProtectorTick const tick = stepProtector(turret, next.projectiles, next.tick, dt);
        turret = tick.next;
        if (!tick.round.has_value()) continue;
        ProjectileState const& round = *tick.round;
        if (events_out != nullptr) {
            events_out->fires.push_back(FireEvent{next.tick, round.spawn.owner, round.spawn.id,
                                                  round.spawn.weapon, round.live.position,
                                                  round.live.velocity});
        }
        next.projectiles.push_back(round);
    }

    // The marker pass: every alive agent with its laser shown records the agent its laser rests
    // on (all queries read this tick's post-step agents before any mark is written); then every
    // alive marker turret picks the closest visible hostile agent in range, turns toward it and
    // marks whichever hostile agent its beam rests on.
    std::vector<std::optional<std::uint64_t>> laser_marks(next.agents.size());
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        PlayerState const& agent = next.agents[i];
        if (agent.live.vitals.armor <= 0 || !laserShown(agent)) continue;
        laser_marks[i] = laserRayAgent(next.agents, map, agent.spawn.agent_id, eyePoint(agent),
                                       aimDirFromViewAngles(agent), k_marker_laser_range_mm,
                                       k_marker_laser_solid_step_mm);
    }
    for (std::size_t i = 0; i < next.agents.size(); ++i)
        next.agents[i].live.look.laser_mark = laser_marks[i];
    for (DeployableState& marker : next.deployables) {
        if (marker.spawn.kind != DeployableKind::k_marker_turret || marker.live.hitpoints <= 0 ||
            marker.live.falling)
            continue;
        marker = stepMarker(marker, next.agents, map, dt);
    }

    for (ProjectileState& projectile : next.projectiles) {
        if (projectile.live.should_despawn || settledHoverMine(projectile)) continue;
        Vec3<ExactSpeed> const v0 = projectile.live.velocity;
        projectile =
            stepProjectile(projectile, map, next.tick, constraint, solids, next.rubber_patches);
        if (events_out != nullptr && projectile.scratch.bounced_this_tick) {
            events_out->bounces.push_back(BounceEvent{
                next.tick, projectile.spawn.owner, projectile.spawn.id, projectile.spawn.weapon,
                projectile.live.position, projectile.live.velocity});
        }
        // ISSUE 26-12-22-43 A round sliding along a deployable damages it on every tick
        // A structure impact this tick that lands on a deployable (index past the map's own
        // structures in the shared solids span) deals the direct hit on an immovable target at
        // the round's PRE-step speed -- stepProjectile's own bounce/wall
        // resolution has already redirected/dulled the post-step velocity by the time we get
        // here, which would understate the true impact. A landing (flag) round deals none.
        if (projectileBehavior(projectile) != weapon::ImpactBehavior::k_landing &&
            projectile.scratch.impact_solid >= 0 &&
            static_cast<std::size_t>(projectile.scratch.impact_solid) >= map.structures.size()) {
            std::size_t const deployable_index =
                static_cast<std::size_t>(projectile.scratch.impact_solid) - map.structures.size();
            if (deployable_index < next.deployables.size()) {
                DeployableState& deployable = next.deployables[deployable_index];
                if (damageLands(projectile.spawn.owner_team, deployable.spawn.team_id,
                                next.rules.friendly_fire)) {
                    std::int32_t const removed = applyDeployableDamage(
                        deployable,
                        directImpactHitpoints(projectile.spawn.weapon, std::nullopt,
                                              magnitude(Vec3<Speed>{v0})),
                        next.tick);
                    if (events_out != nullptr && removed > 0) {
                        events_out->deployable_damage.push_back(DeployableDamageEvent{
                            projectile.spawn.owner, deployable.spawn.id, removed});
                    }
                }
            }
        }
    }
    // A round whose catch-up ended in a judged step stays where its catch-up carried it.
    std::vector<std::pair<std::size_t, ProjectileState>> judged_out = hold_out_judged_ends();
    carryAttachedProjectiles(next.agents, &next.projectiles);
    restore_judged_ends(judged_out);

    // Mine conversion: a thrown hover mine that just settled (stepProjectile set motion to
    // k_hover this tick) becomes a mine deployable instead of ever surviving as a projectile --
    // no k_hover projectile is left standing past this point. Vector order, so minted ids ascend
    // in that same order.
    for (ProjectileState const& p : next.projectiles) {
        if (!settledHoverMine(p)) continue;
        if (events_out != nullptr) {
            events_out->despawns.push_back(DespawnEvent{next.tick, p.spawn.owner, p.spawn.id,
                                                        p.spawn.weapon, p.live.position});
        }
        next.deployables.push_back(mineFromProjectile(p, next.next_deployable_id));
        ++next.next_deployable_id;
    }
    std::erase_if(next.projectiles, settledHoverMine);

    std::int64_t const collisions_start_ns = steadyNs();
    // A swing lands the tick it commits -- resolved before the projectile pass, so melee and a
    // simultaneous shot both land on the same tick they're each requested.
    resolveMeleeHits(map, &next.agents, outputs, next.tick, damage_out, next.rules.friendly_fire);
    resolveSpeedLanceHits(map, &next.agents, next.tick, damage_out, next.rules.friendly_fire);
    // owner is a stable agent id, so the self-collision grace applies to
    // the firer only; agents also push apart from each other.
    // Rounds whose catch-up ended in a judged step sit this pass out (their struck_agent stays,
    // they are never swept against the live agents) and return to their indices after it.
    judged_out = hold_out_judged_ends();
    resolveProjectileCollisions(
        &next.agents, next.tick, &next.projectiles, damage_out, next.rules.friendly_fire,
        events_out != nullptr ? &events_out->attaches : nullptr, next.flags, &local_blocks);
    restore_judged_ends(judged_out);
    std::vector<PlantedFlagPush> shockwave_flag_pushes;
    applyShockwavePushes(next.projectiles, next.agents, next.flags, next.rules, next.tick,
                         late_sweeps, shot_recoils, *damage_out, shockwave_flag_pushes,
                         &local_blocks, late_frames, &late_impulses);
    resolveAgentCollisions(&next.agents, prev.agents, next.tick, map, constraint, solids,
                           damage_out, next.rules.friendly_fire);
    std::int64_t const tethers_mines_start_ns = steadyNs();

    // The grapple hook and rope pass:
    // after resolveAgentCollisions so it sees this tick's final positions, before the mine pass --
    // velocity-only, so the next tick's step() integrates and resolves collisions as usual (the
    // positional drift of a velocity-level rope constraint is removed by the hard-stop's
    // Baumgarte bias term instead). `solids` is the same span the cast above already built.
    // A rope on a deployable that fell this tick is solved against its place in `solids`; its
    // anchor follows only then.
    applyGrappleTethers(&next, map, solids, k_physics_tick);
    carryRopeAnchors(&next, prev.deployables);

    // Mine pass: every live mine arms/detonates against this tick's final agent positions (after
    // melee/projectile/agent collisions above have all resolved). A detonating mine is only
    // zeroed here -- the actual blast is the mine-chain sub-pass of the explosion pass below, so
    // a mine zeroed by direct damage earlier this tick (the structure-impact pass, or a
    // protector's own round) explodes through that exact same path.
    for (DeployableState& mine : next.deployables) {
        if (mine.spawn.kind != DeployableKind::k_mine || mine.live.hitpoints <= 0) continue;
        MineTick const tick = stepMine(mine, next.agents, next.tick, dt);
        mine = tick.next;
        if (tick.detonate) mine.live.hitpoints = 0;
    }

    // Bounds: a deployable placed/settled/found outside the map's effective play bounds this
    // tick is destroyed without a blast (killer 0 -- environmental, not attributable to any
    // agent) and marked suppressed so the mine-chain sub-pass below never detonates it. Already-
    // dead deployables (an earlier pass this tick, e.g. the protector cap-replacement above)
    // are skipped so they don't get a second DeployableDestroyedEvent.
    std::vector<bool> deployable_suppressed(next.deployables.size(), false);
    PlayBoundsMm const play_bounds = effectivePlayBounds(map);
    for (std::size_t i = 0; i < next.deployables.size(); ++i) {
        DeployableState& deployable = next.deployables[i];
        if (deployable.live.hitpoints <= 0) continue;
        if (boundsContain(play_bounds, static_cast<double>(toMillimeters(deployable.live.center.x)),
                          static_cast<double>(toMillimeters(deployable.live.center.y)))) {
            continue;
        }
        deployable.live.hitpoints = 0;
        deployable_suppressed[i] = true;
        if (events_out != nullptr) {
            events_out->deployable_destroyed.push_back(
                DeployableDestroyedEvent{0, deployable.spawn.id});
        }
    }
    std::int64_t const explosions_start_ns = steadyNs();

    // Any projectile flagged for despawn this tick spawns its explosion (if its
    // kind has one) and applies the one-shot blast to every agent before it's
    // pruned (below, on the next tick's carry-forward).
    next.explosions = prev.explosions;
    for (ProjectileState const& p : next.projectiles) {
        if (!p.live.should_despawn) continue;
        if (events_out != nullptr) {
            events_out->despawns.push_back(DespawnEvent{next.tick, p.spawn.owner, p.spawn.id,
                                                        p.spawn.weapon, p.live.position});
        }
        ProjectileYieldProperties const yield_props = yieldPropertiesForWeapon(p.spawn.weapon);
        if (!yield_props.has_explosion) continue;

        Explosion explosion;
        explosion.position = p.live.position;
        explosion.source_weapon = p.spawn.weapon;
        explosion.spawn_timestamp = next.tick;
        explosion.owner = p.spawn.owner;
        explosion.projectile_id = p.spawn.id;
        local_explosions.push_back(ExplosionEvent{next.tick, explosion.owner,
                                                  explosion.projectile_id, explosion.source_weapon,
                                                  explosion.position});
        std::vector<DeployableDamageEvent>* deployable_damage_out =
            events_out != nullptr ? &events_out->deployable_damage : nullptr;
        std::size_t const first = damage_out->size();
        std::optional<std::uint64_t> const struck = p.scratch.struck_agent;
        std::uint64_t const owner = p.spawn.owner;
        std::uint8_t const owner_team = p.spawn.owner_team;
        weapon::WeaponType const fired_by = p.spawn.weapon;
        auto const judged_end = judged_ends.find(p.spawn.id);
        std::optional<JudgedAgents> judged_blast;
        if (judged_end == judged_ends.end()) {
            applyExplosionForce(explosion, yield_props.explosion_peak_impulse,
                                yield_props.explosion_blast_yield, owner, owner_team, &next.agents,
                                &next.projectiles, damage_out, next.rules.friendly_fire,
                                &next.deployables, deployable_damage_out, &local_blocks, &map);
        } else {
            judged_blast = judgedAgentsAt(late_frames, judged_end->second, next.tick, next.agents);
            std::vector<ProjectileState> no_projectiles;
            std::vector<PlayerState> no_agents;
            applyExplosionForce(explosion, yield_props.explosion_peak_impulse,
                                yield_props.explosion_blast_yield, owner, owner_team,
                                &judged_blast->copies, &no_projectiles, damage_out,
                                next.rules.friendly_fire, nullptr, nullptr, &local_blocks, &map);
            applyExplosionForce(explosion, yield_props.explosion_peak_impulse,
                                yield_props.explosion_blast_yield, owner, owner_team, &no_agents,
                                &next.projectiles, damage_out, next.rules.friendly_fire,
                                &next.deployables, deployable_damage_out, &local_blocks, &map);
            landJudgedAgents(*judged_blast, next.agents, owner, judged_end->second, next.tick,
                             late_impulses);
        }
        if (explosionPayload(explosion) == weapon::PayloadType::k_rubber) {
            next.rubber_patches.push_back(
                RubberPatch{explosion.position, explosion.source_weapon, next.tick});
        }
        next.explosions.push_back(explosion);
        for (std::size_t e = first; e < damage_out->size(); ++e) {
            (*damage_out)[e].projectile_id = p.spawn.id;
        }
        if (!struck.has_value()) continue;
        std::vector<PlayerState> const& marked =
            judged_blast.has_value() ? judged_blast->copies : next.agents;
        auto const target = std::ranges::find(
            marked, *struck, [](PlayerState const& agent) { return agent.spawn.agent_id; });
        if (target == marked.end()) continue;
        for (std::size_t e = first; e < damage_out->size(); ++e) {
            DamageEvent& event = (*damage_out)[e];
            if (event.source != DamageSource::k_explosion || event.target_agent != *struck) {
                continue;
            }
            event.midair = event.amount > 0 && isMidairHit(HitDelivery::k_own_contact_blast,
                                                           fired_by, owner, owner_team, *target);
        }
    }

    // Mine chain reactions: repeat over next.deployables until a full sweep finds nothing new --
    // a mine at hitpoints <= 0 (from any source this tick: a direct structure-impact hit above,
    // its own stepMine detonation just above, or another mine's blast in this very loop), not
    // suppressed (the bounds pass above) and not yet detonated, explodes with the yield of the
    // hover mine of its own stored payload (mineBlastWeapon).
    // applyExplosionForce's deployable pass skips any deployable already at hitpoints <= 0, so a
    // chain reaction can zero but never re-damage a mine that has already gone off.
    std::vector<bool> mine_detonated(next.deployables.size(), false);
    bool mine_chain_progressed = true;
    while (mine_chain_progressed) {
        mine_chain_progressed = false;
        for (std::size_t i = 0; i < next.deployables.size(); ++i) {
            DeployableState const& mine = next.deployables[i];
            if (mine.spawn.kind != DeployableKind::k_mine || mine.live.hitpoints > 0) continue;
            if (deployable_suppressed[i] || mine_detonated[i]) continue;
            mine_detonated[i] = true;
            mine_chain_progressed = true;

            Explosion explosion;
            explosion.position = mine.live.center;
            explosion.source_weapon = mineBlastWeapon(mine.spawn.payload);
            explosion.spawn_timestamp = next.tick;
            explosion.owner = mine.spawn.owner;
            explosion.projectile_id = deployableProjectileId(mine.spawn.id, 0);
            local_explosions.push_back(ExplosionEvent{next.tick, explosion.owner,
                                                      explosion.projectile_id,
                                                      explosion.source_weapon, explosion.position});
            ProjectileYieldProperties const mine_yield =
                yieldPropertiesForWeapon(explosion.source_weapon);
            std::vector<DeployableDamageEvent>* deployable_damage_out =
                events_out != nullptr ? &events_out->deployable_damage : nullptr;
            applyExplosionForce(explosion, mine_yield.explosion_peak_impulse,
                                mine_yield.explosion_blast_yield, mine.spawn.owner,
                                mine.spawn.team_id, &next.agents, &next.projectiles, damage_out,
                                next.rules.friendly_fire, &next.deployables, deployable_damage_out,
                                &local_blocks, &map);
            if (explosionPayload(explosion) == weapon::PayloadType::k_rubber) {
                next.rubber_patches.push_back(
                    RubberPatch{explosion.position, explosion.source_weapon, next.tick});
            }
            next.explosions.push_back(explosion);
        }
    }

    // Back-dating: every author with late impulses this tick moves as if each had acted at its
    // own tick (late_judge.hpp's backDate), after every pass above has seen it unmoved.
    // next.agents is still index-parallel to prev.agents here.
    std::vector<LateImpulse> own_impulses;
    for (std::size_t i = 0; i < next.agents.size(); ++i) {
        PlayerState& agent = next.agents[i];
        own_impulses.clear();
        for (LateImpulse const& impulse : late_impulses) {
            if (impulse.agent_id == agent.spawn.agent_id) own_impulses.push_back(impulse);
        }
        if (own_impulses.empty()) continue;
        backDateAgent(agent, prev.agents[i], own_impulses, next.tick, map, constraint, solids,
                      next.rubber_patches);
    }

    // Rope cuts: every damaging round that moved this tick and every damaging blast spawned this
    // tick (the mine chain's included) cuts the ropes it touches.
    cutRopesByDamage(&next, map);

    std::erase_if(next.explosions, [&](Explosion const& e) {
        return toNanos(next.tick - e.spawn_timestamp) >= k_explosion_visual_lifetime_ns;
    });
    std::int64_t const deployables_start_ns = steadyNs();

    // Shield regen runs after this tick's damage, so a hit this tick closes the gate this tick --
    // the same order as an agent's own step().
    for (DeployableState& deployable : next.deployables) {
        deployable = stepDeployableShield(deployable, next.tick);
    }

    // A deployable drained to 0 hitpoints is pruned; the killer is the source of the LAST
    // DeployableDamageEvent this tick naming it, or 0 if none landed this tick (e.g. it was
    // already at 0 from an earlier tick's rounding, though applyDeployableDamage floors at 0 so
    // that cannot actually happen -- kept for symmetry with the agent death attribution
    // above). Skips any id already named in events_out->deployable_destroyed this tick -- the
    // protector cap-replacement pass and the bounds pass each push their own event immediately,
    // ahead of every later pass this tick, so this loop must not double-report them.
    if (events_out != nullptr) {
        for (DeployableState const& deployable : next.deployables) {
            if (deployable.live.hitpoints > 0) continue;
            bool already_named = false;
            for (DeployableDestroyedEvent const& e : events_out->deployable_destroyed) {
                if (e.deployable_id == deployable.spawn.id) {
                    already_named = true;
                    break;
                }
            }
            if (already_named) continue;
            std::uint64_t killer = 0;
            for (auto it = events_out->deployable_damage.rbegin();
                 it != events_out->deployable_damage.rend(); ++it) {
                if (it->deployable_id == deployable.spawn.id) {
                    killer = it->source_owner;
                    break;
                }
            }
            events_out->deployable_destroyed.push_back(
                DeployableDestroyedEvent{killer, deployable.spawn.id});
        }
    }
    std::erase_if(next.deployables, [](DeployableState const& d) { return d.live.hitpoints <= 0; });
    std::int64_t const flags_start_ns = steadyNs();

    // The flag pass: the forced drops of this tick's direct
    // hits and the overcharge drops launch
    // their flag projectiles after every blast of the tick, so none of them pushes a flag it has
    // just freed; advanceFlags then mirrors/plants flying flags, drops the flags of dead carriers
    // and runs the return timers; unearthPlantedFlags lets this tick's blasts free planted flags;
    // resolveFlagTouches does the grabs/returns/captures -- every tick in every mode (a map with no
    // flag stands leaves next.flags empty and every call a no-op), before the death-attribution
    // block below so a carrier that died this tick already has its flag dropped (with its arm
    // restored) by the time that death is attributed and its body pruned.
    applyForcedFlagDrops(&next, prev.agents, local_damage, events_out);
    dropFlagsOfOverchargedCarriers(&next, events_out);
    advanceFlags(&next, map, dt, events_out);
    unearthPlantedFlags(&next, local_explosions, shockwave_flag_pushes, &map);
    resolveFlagTouches(map, &next, events_out);
    std::int64_t const finish_start_ns = steadyNs();

    // An agent drained to 0 armor is dead -- remove its capsule, the EGO
    // INCLUDED: "I have no body" is the app's death signal (the published
    // LocalPlayerView::has_body drives the respawn picker). Respawn re-adds by
    // stable id (resetAgent), and owners are stable agent ids, so removal never
    // invalidates a projectile.
    // Attribute each death before pruning: the killer is the source of the
    // LAST damage that landed on the victim this tick (== victim for a
    // self/environment kill). All damage flows through applyDamage's events,
    // so every armor<=0 death this tick has at least one -- with real (> 0)
    // amount: a zero-amount event (a flag-forcing shock hit on an empty-energy
    // target) never removed any armor, so it
    // must never win attribution over a real hit that actually did.
    if (events_out != nullptr) {
        for (PlayerState const& agent : next.agents) {
            if (agent.live.vitals.armor > 0) continue;
            std::uint64_t killer = agent.spawn.agent_id;
            DamageSource cause = DamageSource::k_environment;
            weapon::WeaponType fired_by = weapon::WeaponType::k_none;
            bool midair = false;
            for (auto it = local_damage.rbegin(); it != local_damage.rend(); ++it) {
                if (it->target_agent == agent.spawn.agent_id && it->amount > 0) {
                    killer = it->source_owner;
                    cause = it->source;
                    fired_by = it->weapon;
                    midair = it->midair;
                    break;
                }
            }
            events_out->deaths.push_back(
                DeathEvent{killer, agent.spawn.agent_id, cause, fired_by, midair});
        }
        for (DamageEvent const& damage : local_damage) {
            for (PresentationSample& sample : samples) {
                if (sample.agent_id != damage.target_agent) continue;
                sample.shield_blocked = sample.shield_blocked || damage.shield_blocked;
                if (damage.source_yaw.has_value()) sample.damage_yaw = damage.source_yaw;
            }
        }
        for (BucklerBlockEvent const& block : local_blocks) {
            for (PresentationSample& sample : samples) {
                if (sample.agent_id != block.target_agent) continue;
                sample.buckler_blocked = true;
                sample.buckler_broke = sample.buckler_broke || block.dropped;
            }
        }
        for (std::size_t i = 0; i < next.agents.size(); ++i) {
            if (next.agents[i].live.vitals.armor > 0) {
                events_out->presentation.push_back(samples[i]);
            }
        }
        events_out->damage = std::move(local_damage);
        events_out->buckler_blocks = std::move(local_blocks);
        events_out->explosions = std::move(local_explosions);
    }
    if (debug_out != nullptr) {
        debug_out->clear();
        for (std::size_t i = 0; i < next.agents.size(); ++i) {
            if (next.agents[i].live.vitals.armor > 0) debug_out->push_back(debug_samples[i]);
        }
    }
    std::erase_if(next.agents, [](PlayerState const& a) { return a.live.vitals.armor <= 0; });

    if (timing_out != nullptr) {
        std::int64_t const finish_end_ns = steadyNs();
        timing_out->started_ns = tick_start_ns;
        timing_out->solids_ns = agents_start_ns - tick_start_ns;
        timing_out->agents_ns = projectiles_start_ns - agents_start_ns;
        timing_out->projectiles_ns = collisions_start_ns - projectiles_start_ns;
        timing_out->collisions_ns = tethers_mines_start_ns - collisions_start_ns;
        timing_out->tethers_mines_ns = explosions_start_ns - tethers_mines_start_ns;
        timing_out->explosions_ns = deployables_start_ns - explosions_start_ns;
        timing_out->deployables_ns = flags_start_ns - deployables_start_ns;
        timing_out->flags_ns = finish_start_ns - flags_start_ns;
        timing_out->finish_ns = finish_end_ns - finish_start_ns;
        timing_out->total_ns = finish_end_ns - tick_start_ns;
        timing_out->agent_count = static_cast<int>(next.agents.size());
        timing_out->projectile_count = static_cast<int>(next.projectiles.size());
    }
    return next;
}

}  // namespace unbound
