/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/game_client.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <iterator>
#include <limits>
#include <memory>
#include <utility>

#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/client/round_contact.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/late_action.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

namespace {

/// \brief The distance (mm) between `a` and `b`.
double distanceMm(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    double const dx =
        static_cast<double>(toMillimeters(a.x)) - static_cast<double>(toMillimeters(b.x));
    double const dy =
        static_cast<double>(toMillimeters(a.y)) - static_cast<double>(toMillimeters(b.y));
    double const dz =
        static_cast<double>(toMillimeters(a.z)) - static_cast<double>(toMillimeters(b.z));
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

/// \brief Whether `explosion` is a blast of `local_agent`'s that PredictedTick::explosions
///   reports, judged on the stepped world `after` and the agents `before_agents` of the world
///   before the step.
/// \detail Applies PredictedTick::explosions' rules: owner, agent-minted id, round present in
///   `after`, no struck agent, not attached, and the proximity clearance against every pre-step
///   agent when the round's proximity radius at the event tick is live.
bool leadableOwnBlast(ExplosionEvent const& explosion, std::uint64_t local_agent,
                      WorldState const& after, std::vector<PlayerState> const& before_agents) {
    if (explosion.owner != local_agent) return false;
    if ((explosion.projectile_id & game::k_deployable_projectile_id_flag) != 0) return false;
    auto const round = std::ranges::find_if(after.projectiles, [&](ProjectileState const& p) {
        return p.spawn.id == explosion.projectile_id;
    });
    if (round == after.projectiles.end()) return false;
    if (round->scratch.struck_agent.has_value()) return false;
    if (round->live.motion == ProjectileMotion::k_attached) return false;
    double const reach = toMillimetersF64(contactRule(*round, explosion.tick).proximity_radius);
    if (reach <= 0.0) return true;
    double const travel = distanceMm(round->live.position, round->live.prev_position);
    for (PlayerState const& agent : before_agents) {
        double const height = toMillimetersF64(suitCapsule(agent.spawn.suit_type).heightMm());
        Vec3Point<ExactLength> centre = agent.live.body.position;
        centre.z += static_cast<std::int64_t>(std::llround(height / 2.0)) * mm;
        double const bound = reach + height / 2.0 + travel + k_proximity_lead_clearance_mm;
        if (distanceMm(round->live.position, centre) <= bound) return false;
    }
    return true;
}

/// \brief The agent whose proximity detonated `round` in the step that produced `result`, or
///   nothing: `round` (an element of `result.projectiles`) ended this step (should_despawn) without
///   a struck agent, and firstAgentContact of it with should_despawn cleared, against every agent
///   of `result` at `result.tick`, is a k_proximity contact (the kernel's proximity gate).
std::optional<std::uint64_t> proximityAgent(ProjectileState const& round,
                                            WorldState const& result) {
    if (!round.live.should_despawn || round.scratch.struck_agent.has_value()) return std::nullopt;
    ProjectileState probe = round;
    probe.live.should_despawn = false;
    std::vector<ContactTarget> targets;
    targets.reserve(result.agents.size());
    for (PlayerState const& agent : result.agents) {
        targets.push_back(contactTargetOf(agent, result.tick));
    }
    std::optional<RoundContact> const contact = firstAgentContact(probe, result.tick, targets);
    if (!contact.has_value() || contact->kind != RoundContactKind::k_proximity) return std::nullopt;
    return contact->agent_id;
}

}  // namespace

bool isRemoteAgentRound(ProjectileState const& round, std::uint64_t local_agent_id) {
    return isAgentMintedProjectileId(round.spawn.id) && round.spawn.owner != local_agent_id;
}

GameClient::GameClient(GameMap map, std::uint64_t local_agent_id, WorldState initial,
                       std::size_t input_log_capacity, std::uint64_t first_action_seq)
    : GameClient(
          [&map] {
              dropSkyboxPixels(map);
              return std::make_shared<GameMap const>(std::move(map));
          }(),
          local_agent_id, std::move(initial), input_log_capacity, first_action_seq) {}

GameClient::GameClient(std::shared_ptr<GameMap const> map, std::uint64_t local_agent_id,
                       WorldState initial, std::size_t input_log_capacity,
                       std::uint64_t first_action_seq)
    : m_map(std::move(map)),
      m_local_agent_id(local_agent_id),
      m_world(std::move(initial)),
      m_log_capacity(input_log_capacity == 0 ? 1 : input_log_capacity),
      m_next_action_seq(first_action_seq) {
    for (PlayerState const& agent : m_world.agents)
        m_loadouts[agent.spawn.agent_id] = agent.spawn.loadout;
}

void GameClient::setAgentLoadout(std::uint64_t agent_id, AgentLoadout const& loadout) {
    m_loadouts[agent_id] = loadout;
    for (PlayerState& agent : m_world.agents) {
        if (agent.spawn.agent_id == agent_id) agent.spawn.loadout = loadout;
    }
}

void GameClient::applyLoadouts() {
    for (PlayerState& agent : m_world.agents) {
        auto const it = m_loadouts.find(agent.spawn.agent_id);
        if (it != m_loadouts.end()) agent.spawn.loadout = it->second;
    }
}

WorldInput GameClient::buildInput(AgentInput const& local_input) const {
    TickPoint const tick = m_world.tick + k_physics_tick_ns * ns;
    WorldInput input;
    input.agent_inputs.reserve(m_world.agents.size());
    for (PlayerState const& agent : m_world.agents) {
        if (agent.spawn.agent_id == m_local_agent_id) {
            input.agent_inputs.push_back(local_input);
            continue;
        }
        AgentLook const& look = agent.live.look;
        PlayerControls const carried = withHeld(PlayerControls{.tick = tick,
                                                               .laser_held = look.laser_on,
                                                               .view_yaw = look.view_yaw,
                                                               .view_pitch = look.view_pitch},
                                                look.held);
        input.agent_inputs.push_back(AgentInput{carried, std::vector<AgentAction>{}});
    }
    return input;
}

PredictedTick GameClient::predict(PlayerInputState local_input,
                                  std::vector<AgentDebugSample>* debug_out) {
    // Tick-tag: whatever timestamp the caller sampled (render-thread wall
    // clock) is irrelevant to the sim and would desync the server's
    // application tick from ours -- overwrite it with the tick this input
    // actually produces.
    local_input.controls.tick = m_world.tick + k_physics_tick_ns * ns;
    WorldStepEvents events;
    std::vector<FedRoundContact> guarded_contacts;
    WorldState next = stepGuarded(m_world, buildInput(AgentInput{local_input}), &events, debug_out,
                                  std::nullopt, {}, &guarded_contacts);
    removeEndedRounds(&next);
    std::vector<FedRoundContact> fed_contacts;
    if (m_remote_source == RemoteRoundSource::k_feed) {
        appendFedContacts(m_world, next, {}, &fed_contacts);
        fed_contacts.insert(fed_contacts.end(), guarded_contacts.begin(), guarded_contacts.end());
    }
    m_presentation = foldWorldPresentation(m_presentation, m_world, next, events);
    std::vector<ExplosionEvent> led_explosions;
    for (ExplosionEvent const& explosion : events.explosions) {
        if (leadableOwnBlast(explosion, m_local_agent_id, next, m_world.agents)) {
            led_explosions.push_back(explosion);
        }
    }
    WorldState const before = std::exchange(m_world, std::move(next));
    notePredictedDamage(events, m_world.tick);
    PredictedTick predicted;
    predicted.controls = local_input.controls;
    for (AgentActionRecord& record : events.actions) {
        if (record.agent_id != m_local_agent_id) continue;
        record.action.seq = m_next_action_seq++;
        predicted.actions.push_back(record.action);
        m_action_log.push_back(LoggedAction{record.action, std::nullopt, std::nullopt});
    }
    notePlacements(events, before, m_world);
    appendHistory();
    for (DamageEvent const& damage : events.damage) {
        if (damage.source_owner == m_local_agent_id && damage.target_agent != m_local_agent_id &&
            damage.amount > 0) {
            predicted.local_hit = true;
        }
    }
    for (BounceEvent const& bounce : events.bounces) {
        if (bounce.owner == m_local_agent_id) predicted.bounces.push_back(bounce);
    }
    for (MeleeSwingEvent const& swing : events.melee_swings) {
        if (swing.owner == m_local_agent_id) predicted.melee_swings.push_back(swing);
    }
    for (FireEvent const& fire : events.fires) {
        if (fire.owner == m_local_agent_id) predicted.fires.push_back(fire);
    }
    predicted.local_blocked_hit = blockedHitFor(events, m_local_agent_id).has_value();
    predicted.explosions = std::move(led_explosions);
    predicted.fed_round_contacts = std::move(fed_contacts);
    m_input_log.emplace_back(m_world.tick, local_input.controls);
    while (m_input_log.size() > m_log_capacity) m_input_log.pop_front();
    while (m_action_log.size() > m_log_capacity * k_max_actions_per_message) {
        m_action_log.pop_front();
    }
    return predicted;
}

WorldState const* GameClient::lastSnapshot() const {
    return m_last_authoritative.has_value() ? &*m_last_authoritative : nullptr;
}

void GameClient::applyVerdicts(std::vector<ActionVerdict> const& verdicts) {
    for (ActionVerdict const& verdict : verdicts) {
        auto const it = std::ranges::find_if(m_action_log, [&](LoggedAction const& logged) {
            return logged.action.seq == verdict.seq;
        });
        if (it == m_action_log.end()) continue;
        if (verdict.kind == VerdictKind::k_applied_late) {
            it->applied_at = verdict.applied_at;
            continue;
        }
        AgentAction const rejected = it->action;
        std::optional<std::uint64_t> const placed = it->placed_deployable_id;
        m_action_log.erase(it);
        if (placed.has_value()) {
            std::erase_if(m_world.deployables, [&](DeployableState const& deployable) {
                return deployable.spawn.id == *placed && deployable.spawn.owner == m_local_agent_id;
            });
        }
        auto const body = std::ranges::find_if(m_world.agents, [&](PlayerState const& agent) {
            return agent.spawn.agent_id == m_local_agent_id;
        });
        std::size_t const rounds =
            ownRoundCount(rejected, body != m_world.agents.end() ? &*body : nullptr);
        if (rounds == 0) continue;
        auto const of_rejected = [&](ProjectileState const& projectile) {
            return projectile.spawn.id >= rejected.first_projectile_id &&
                   projectile.spawn.id < rejected.first_projectile_id + rounds;
        };
        std::erase_if(m_world.projectiles, of_rejected);
        for (PredictedFrame& frame : m_history) std::erase_if(frame.projectiles, of_rejected);
    }
}

void GameClient::endRound(std::uint64_t projectile_id, TickPoint end_tick) {
    auto const [it, inserted] = m_ended_rounds.try_emplace(projectile_id, end_tick);
    if (!inserted && end_tick < it->second) it->second = end_tick;
    auto const same_id = [&](ProjectileState const& projectile) {
        return projectile.spawn.id == projectile_id;
    };
    if (m_world.tick > end_tick) std::erase_if(m_world.projectiles, same_id);
    for (PredictedFrame& frame : m_history) {
        if (frame.tick > end_tick) std::erase_if(frame.projectiles, same_id);
    }
    std::erase_if(m_joins, [&](Join const& join) { return join.round.spawn.id == projectile_id; });
}

void GameClient::setRemoteRoundSource(RemoteRoundSource source) {
    if (source == m_remote_source) return;
    m_remote_source = source;
    m_joins.clear();
    if (source != RemoteRoundSource::k_feed) return;
    auto const remote = [&](ProjectileState const& projectile) {
        return isRemoteAgentRound(projectile, m_local_agent_id);
    };
    std::erase_if(m_world.projectiles, remote);
    for (PredictedFrame& frame : m_history) std::erase_if(frame.projectiles, remote);
}

void GameClient::addRemoteRounds(std::span<ProjectileState const> rounds) {
    if (m_remote_source != RemoteRoundSource::k_feed) return;
    for (ProjectileState const& round : rounds) {
        if (!isRemoteAgentRound(round, m_local_agent_id) || !isPredictableRemoteRound(round)) {
            continue;
        }
        if (round.spawn.spawn_timestamp > m_world.tick) continue;
        if (std::ranges::any_of(m_world.projectiles, [&](ProjectileState const& held) {
                return held.spawn.id == round.spawn.id;
            })) {
            continue;
        }
        if (m_ended_rounds.contains(round.spawn.id)) continue;
        m_world.projectiles.push_back(round);
        if (!m_history.empty() && m_history.back().tick == m_world.tick) {
            m_history.back().projectiles.push_back(round);
        }
        m_joins.push_back(Join{m_world.tick, round});
    }
}

WorldState GameClient::stepGuarded(WorldState const& start, WorldInput const& input,
                                   WorldStepEvents* events,
                                   std::vector<AgentDebugSample>* debug_out,
                                   std::optional<std::uint64_t> prejudged_agent,
                                   std::span<LateJudgeFrame const> late_frames,
                                   std::vector<FedRoundContact>* guarded) const {
    *events = WorldStepEvents{};
    WorldState next = stepWorld(start, input, *m_map, /*timing_out=*/nullptr, events, debug_out,
                                prejudged_agent, late_frames);
    if (m_remote_source != RemoteRoundSource::k_feed) return next;
    std::optional<WorldState> reduced;
    for (;;) {
        WorldState const& from = reduced.has_value() ? *reduced : start;
        std::vector<std::pair<std::uint64_t, std::uint64_t>> lethal;
        for (DamageEvent const& damage : events->damage) {
            auto const has_target = [&](WorldState const& world) {
                return std::ranges::any_of(world.agents, [&](PlayerState const& agent) {
                    return agent.spawn.agent_id == damage.target_agent;
                });
            };
            if (!has_target(from) || has_target(next)) continue;
            bool const by_remote_round =
                std::ranges::any_of(from.projectiles, [&](ProjectileState const& round) {
                    return round.spawn.id == damage.projectile_id &&
                           isRemoteAgentRound(round, m_local_agent_id);
                });
            if (by_remote_round && std::ranges::none_of(lethal, [&](auto const& entry) {
                    return entry.first == damage.projectile_id;
                })) {
                lethal.emplace_back(damage.projectile_id, damage.target_agent);
            }
        }
        if (lethal.empty()) return next;
        if (guarded != nullptr) appendFedContacts(from, next, lethal, guarded);
        if (!reduced.has_value()) reduced = start;
        std::erase_if(reduced->projectiles, [&](ProjectileState const& round) {
            return std::ranges::any_of(
                lethal, [&](auto const& entry) { return entry.first == round.spawn.id; });
        });
        *events = WorldStepEvents{};
        next = stepWorld(*reduced, input, *m_map, /*timing_out=*/nullptr, events, debug_out,
                         prejudged_agent, late_frames);
    }
}

void GameClient::appendFedContacts(WorldState const& start, WorldState const& result,
                                   std::span<std::pair<std::uint64_t, std::uint64_t> const> removed,
                                   std::vector<FedRoundContact>* out) const {
    for (ProjectileState const& round : result.projectiles) {
        if (!isRemoteAgentRound(round, m_local_agent_id)) continue;
        auto const removal = std::ranges::find_if(
            removed, [&](auto const& entry) { return entry.first == round.spawn.id; });
        if (!removed.empty() && removal == removed.end()) continue;
        std::optional<std::uint64_t> agent;
        FedRoundContactKind kind = FedRoundContactKind::k_struck;
        if (round.live.should_despawn && round.scratch.struck_agent.has_value()) {
            agent = *round.scratch.struck_agent;
        } else if (round.live.motion == ProjectileMotion::k_attached) {
            auto const before = std::ranges::find_if(
                start.projectiles,
                [&](ProjectileState const& p) { return p.spawn.id == round.spawn.id; });
            if (before == start.projectiles.end() ||
                before->live.motion != ProjectileMotion::k_attached) {
                agent = round.live.attached_agent;
                kind = FedRoundContactKind::k_attached;
            }
        }
        if (!agent.has_value()) {
            agent = proximityAgent(round, result);
            if (!agent.has_value() && removal != removed.end()) agent = removal->second;
            kind = FedRoundContactKind::k_near;
        }
        if (!agent.has_value()) continue;
        out->push_back(FedRoundContact{.projectile_id = round.spawn.id,
                                       .agent_id = *agent,
                                       .tick = result.tick,
                                       .position = round.live.position,
                                       .kind = kind});
    }
}

void GameClient::readdJoins() {
    for (Join const& join : m_joins) {
        if (join.tick != m_world.tick) continue;
        if (std::ranges::any_of(m_world.projectiles, [&](ProjectileState const& held) {
                return held.spawn.id == join.round.spawn.id;
            })) {
            continue;
        }
        auto const ended = m_ended_rounds.find(join.round.spawn.id);
        if (ended != m_ended_rounds.end() && ended->second < join.tick) continue;
        m_world.projectiles.push_back(join.round);
    }
}

std::size_t GameClient::ownRoundCount(AgentAction const& action, PlayerState const* body) const {
    if (action.first_projectile_id == 0) return 0;
    if (action.kind == ActionKind::k_arm_throw) return 1;
    if (action.kind != ActionKind::k_fire) return 0;
    AgentLoadout const* loadout = body != nullptr ? &body->spawn.loadout : nullptr;
    if (loadout == nullptr) {
        auto const remembered = m_loadouts.find(m_local_agent_id);
        if (remembered == m_loadouts.end()) return 1;
        loadout = &remembered->second;
    }
    return weapon::describe(loadout->weapons[action.slot]).firing.pellets;
}

void GameClient::removeEndedRounds(WorldState* world) const {
    if (m_ended_rounds.empty()) return;
    std::erase_if(world->projectiles, [&](ProjectileState const& projectile) {
        auto const it = m_ended_rounds.find(projectile.spawn.id);
        return it != m_ended_rounds.end() && it->second < world->tick;
    });
}

void GameClient::appendHistory() {
    PredictedFrame frame;
    if (m_history.size() >= m_log_capacity) {
        frame = std::move(m_history.front());
        m_history.pop_front();
    }
    frame.tick = m_world.tick;
    frame.agents = m_world.agents;
    frame.projectiles = m_world.projectiles;
    m_history.push_back(std::move(frame));
}

void GameClient::notePlacements(WorldStepEvents const& events, WorldState const& before,
                                WorldState const& after) {
    auto const body = std::ranges::find_if(before.agents, [&](PlayerState const& agent) {
        return agent.spawn.agent_id == m_local_agent_id;
    });
    if (body == before.agents.end() || !armPlaces(body->live.arm.item, body->spawn.arm_weapon)) {
        return;
    }
    std::vector<std::uint64_t> placements;
    for (AgentActionRecord const& record : events.actions) {
        if (record.agent_id == m_local_agent_id && record.action.kind == ActionKind::k_arm_throw) {
            placements.push_back(record.action.seq);
        }
    }
    if (placements.empty()) return;
    std::vector<std::uint64_t> minted;
    for (DeployableState const& deployable : after.deployables) {
        if (deployable.spawn.id >= before.next_deployable_id &&
            deployable.spawn.owner == m_local_agent_id && !deployable.spawn.mine_hovers) {
            minted.push_back(deployable.spawn.id);
        }
    }
    std::ranges::sort(minted);
    bool const paired = minted.size() == placements.size();
    for (std::size_t k = 0; k < placements.size(); ++k) {
        auto const logged = std::ranges::find_if(m_action_log, [&](LoggedAction const& entry) {
            return entry.action.seq == placements[k];
        });
        if (logged == m_action_log.end()) continue;
        logged->placed_deployable_id =
            paired ? std::optional<std::uint64_t>{minted[k]} : std::nullopt;
    }
}

void GameClient::setConstraintOverride(MovementConstraint const& constraint) {
    m_constraint_override = constraint;
    // Takes effect immediately: the next predict() must already run in the
    // new movement mode, not wait for a snapshot to bounce it back.
    applyConstraintOverride();
}

void GameClient::applyConstraintOverride() {
    if (!m_constraint_override.has_value()) return;
    m_world.rules.constraint = *m_constraint_override;
    // Mirror GameServer::setConstraint: a carried plane IS the clamped plane
    // (world.rules.slice is its source of truth -- see world_state.hpp).
    if (m_constraint_override->clamped()) m_world.rules.slice = m_constraint_override->slice();
}

void GameClient::setMatchOverride(bool friendly_fire) {
    m_match_override = MatchOverride{friendly_fire};
    // Takes effect immediately, same reasoning as setConstraintOverride.
    applyMatchOverride();
}

void GameClient::applyMatchOverride() {
    if (!m_match_override.has_value()) return;
    m_world.rules.friendly_fire = m_match_override->friendly_fire;
}

void GameClient::applySnapshot(WorldState const& authoritative, bool full,
                               std::uint64_t actions_received, bool complete) {
    if (!complete) full = false;
    bool const feed = m_remote_source == RemoteRoundSource::k_feed;
    auto const remote = [&](ProjectileState const& projectile) {
        return isRemoteAgentRound(projectile, m_local_agent_id);
    };
    auto const has_agent = [](std::vector<PlayerState> const& agents, std::uint64_t id) {
        return std::ranges::any_of(
            agents, [&](PlayerState const& agent) { return agent.spawn.agent_id == id; });
    };
    std::optional<PredictedFrame> seed;
    if (!full || feed) {
        auto const frame = std::ranges::find_if(m_history, [&](PredictedFrame const& entry) {
            return entry.tick == authoritative.tick;
        });
        if (frame != m_history.end()) seed = *frame;
    }
    std::vector<PlayerState> uncovered;
    if (!complete) {
        for (PlayerState const& agent : m_world.agents) {
            if (!has_agent(authoritative.agents, agent.spawn.agent_id) &&
                !(seed.has_value() && has_agent(seed->agents, agent.spawn.agent_id))) {
                uncovered.push_back(agent);
            }
        }
    }
    std::map<std::uint64_t, AgentPresentation> uncovered_presentation;
    for (PlayerState const& agent : uncovered) {
        auto const it = m_presentation.agents.find(agent.spawn.agent_id);
        if (it != m_presentation.agents.end()) uncovered_presentation.insert(*it);
    }
    WorldState prior = std::move(m_world);
    std::vector<ProjectileState> prior_remote;
    if (feed) std::ranges::copy_if(prior.projectiles, std::back_inserter(prior_remote), remote);
    if (feed && !seed.has_value()) m_joins.clear();
    std::vector<ProjectileState> saved_projectiles;
    std::vector<Explosion> saved_explosions;
    if (!full) {
        saved_projectiles = std::move(prior.projectiles);
        saved_explosions = std::move(prior.explosions);
    }
    m_world = authoritative;
    bool seeded_local = false;
    if (seed.has_value() && !complete) {
        for (std::size_t k = 0; k < seed->agents.size(); ++k) {
            PlayerState const& agent = seed->agents[k];
            if (has_agent(authoritative.agents, agent.spawn.agent_id)) continue;
            auto at = m_world.agents.begin();
            for (std::size_t before = k; before-- > 0;) {
                auto const held = std::ranges::find_if(m_world.agents, [&](PlayerState const& p) {
                    return p.spawn.agent_id == seed->agents[before].spawn.agent_id;
                });
                if (held != m_world.agents.end()) {
                    at = held + 1;
                    break;
                }
            }
            m_world.agents.insert(at, agent);
            if (agent.spawn.agent_id == m_local_agent_id) seeded_local = true;
        }
    }
    applyLoadouts();
    // Re-assert the session's movement mode before replaying: a deserialized
    // snapshot's constraint always reads clamped (deliberately not
    // serialized), so without this the replay would run against the wrong
    // movement mode and silently re-clamp the predicted world.
    applyConstraintOverride();
    applyMatchOverride();
    // Reconcile by the snapshot's own tick: replay exactly the logged inputs
    // tagged after it (s+1 .. now), which advances the world back to `now`.
    // The server applies each input at its tagged tick (queueControls), so a
    // snapshot at tick s has consumed exactly the inputs tagged <= s -- this
    // replay re-applies the not-yet-consumed ones at the very ticks the
    // server will use, and a correct prediction reconciles as a
    // bit-identical no-op (see NetSessionTest,
    // CorrectionsAreNoOpsWhenPredictionIsPerfect).
    std::int64_t const snapshot_ns = toNanos(authoritative.tick);
    while (!m_input_log.empty() && toNanos(m_input_log.front().first) <= snapshot_ns) {
        m_input_log.pop_front();
    }
    std::erase_if(m_action_log, [&](LoggedAction const& logged) {
        if (logged.applied_at.has_value()) return toNanos(*logged.applied_at) <= snapshot_ns;
        return toNanos(logged.action.tick) + k_action_late_window_ticks * k_physics_tick_ns <=
               snapshot_ns;
    });
    std::vector<AgentAction> in_flight;
    if (!seeded_local) {
        for (LoggedAction const& logged : m_action_log) {
            if (!logged.applied_at.has_value() && toNanos(logged.action.tick) <= snapshot_ns &&
                logged.action.seq > actions_received) {
                in_flight.push_back(logged.action);
            }
        }
    }
    std::ranges::stable_sort(
        in_flight, [](AgentAction const& a, AgentAction const& b) { return a.tick < b.tick; });
    m_presentation = foldWorldPresentation(m_presentation, prior, m_world, WorldStepEvents{});
    std::optional<WorldState> previous_authoritative;
    if (!complete) previous_authoritative = std::move(m_last_authoritative);
    foldAuthoritativeChanges(authoritative,
                             complete ? m_last_authoritative : previous_authoritative, prior.tick,
                             complete);
    if (!complete) {
        keepUncoveredAuthoritative(previous_authoritative);
        m_world.agents.insert(m_world.agents.end(), uncovered.begin(), uncovered.end());
    }
    TickPoint const first_replayed = authoritative.tick + k_physics_tick_ns * ns;
    std::vector<std::vector<AgentAction>> replayed_actions;
    replayed_actions.reserve(m_input_log.size());
    for (auto const& entry : m_input_log) {
        TickPoint const produced_tick = entry.first;
        std::vector<AgentAction>& actions = replayed_actions.emplace_back();
        for (LoggedAction const& logged : m_action_log) {
            if (!logged.applied_at.has_value() && logged.action.tick == produced_tick) {
                actions.push_back(logged.action);
            }
        }
        if (produced_tick == first_replayed) {
            actions.insert(actions.end(), in_flight.begin(), in_flight.end());
        }
        for (LoggedAction const& logged : m_action_log) {
            if (logged.applied_at.has_value() && *logged.applied_at == produced_tick &&
                !(seeded_local && toNanos(logged.action.tick) <= snapshot_ns)) {
                actions.push_back(logged.action);
            }
        }
    }
    std::vector<std::uint64_t> rebuilt_flags;
    if (seed.has_value() && full) {
        std::vector<ProjectileState> start;
        start.reserve(seed->projectiles.size() + authoritative.projectiles.size());
        for (ProjectileState const& kept : seed->projectiles) {
            if (remote(kept)) {
                start.push_back(kept);
                continue;
            }
            auto const fresh = std::ranges::find_if(
                authoritative.projectiles,
                [&](ProjectileState const& p) { return p.spawn.id == kept.spawn.id; });
            if (fresh != authoritative.projectiles.end()) start.push_back(*fresh);
        }
        for (ProjectileState const& fresh : authoritative.projectiles) {
            if (remote(fresh)) continue;
            if (std::ranges::none_of(seed->projectiles, [&](ProjectileState const& p) {
                    return p.spawn.id == fresh.spawn.id;
                })) {
                start.push_back(fresh);
            }
        }
        m_world.projectiles = std::move(start);
        rebuilt_flags = rebuildMissingFlagProjectiles(&m_world, saved_projectiles);
    } else if (seed.has_value()) {
        m_world.projectiles = std::move(seed->projectiles);
        std::erase_if(m_world.projectiles, [&](ProjectileState const& projectile) {
            if (projectile.spawn.weapon != weapon::WeaponType::k_flag_throw) return false;
            for (std::size_t i = 0; i < authoritative.flags.size(); ++i) {
                if (authoritative.flags[i].live.phase == FlagPhase::k_flying &&
                    projectile.spawn.id ==
                        flagProjectileId(i, authoritative.flags[i].live.launches)) {
                    return false;
                }
            }
            return true;
        });
        auto const body = std::ranges::find_if(m_world.agents, [&](PlayerState const& agent) {
            return agent.spawn.agent_id == m_local_agent_id;
        });
        if (body != m_world.agents.end()) {
            for (std::vector<AgentAction> const& actions : replayed_actions) {
                for (AgentAction const& action : actions) {
                    std::size_t const rounds = ownRoundCount(action, &*body);
                    if (rounds == 0) continue;
                    std::erase_if(m_world.projectiles, [&](ProjectileState const& projectile) {
                        return projectile.spawn.id >= action.first_projectile_id &&
                               projectile.spawn.id < action.first_projectile_id + rounds;
                    });
                }
            }
        }
        rebuildMissingFlagProjectiles(&m_world, {});
    } else {
        if (feed) std::erase_if(m_world.projectiles, remote);
        rebuilt_flags = rebuildMissingFlagProjectiles(&m_world, saved_projectiles);
    }
    std::vector<bool> late_step(replayed_actions.size(), false);
    std::optional<std::size_t> last_late_step;
    for (std::size_t step = 0; step < replayed_actions.size(); ++step) {
        TickPoint const produced_tick = m_input_log[step].first;
        late_step[step] = std::ranges::any_of(
            replayed_actions[step], [&](AgentAction const& a) { return a.tick < produced_tick; });
        if (late_step[step]) last_late_step = step;
    }
    // ISSUE 26-12-11-66 the frame at S can differ from the server's history after host edits
    std::deque<std::pair<TickPoint, std::vector<PlayerState>>> judge;
    if (last_late_step.has_value()) {
        TickPoint const oldest =
            m_world.tick - (k_action_late_window_ticks - 1) * k_physics_tick_ns * ns;
        for (PredictedFrame const& frame : m_history) {
            if (frame.tick >= oldest && frame.tick < m_world.tick) {
                judge.emplace_back(frame.tick, frame.agents);
            }
        }
        judge.emplace_back(m_world.tick, m_world.agents);
    }
    m_history.clear();
    for (std::size_t step = 0; step < replayed_actions.size(); ++step) {
        PlayerControls const& controls = m_input_log[step].second;
        std::vector<LateJudgeFrame> late_frames;
        if (late_step[step]) {
            late_frames.reserve(judge.size());
            for (auto const& [tick, agents] : judge) late_frames.push_back({tick, agents});
        }
        WorldStepEvents events;
        WorldState next = stepGuarded(
            m_world, buildInput(AgentInput{controls, std::move(replayed_actions[step])}), &events,
            /*debug_out=*/nullptr, m_local_agent_id, late_frames,
            /*guarded=*/nullptr);
        removeEndedRounds(&next);
        m_presentation = foldWorldPresentation(m_presentation, m_world, next, events);
        WorldState const before = std::exchange(m_world, std::move(next));
        notePredictedDamage(events, m_world.tick);
        notePlacements(events, before, m_world);
        if (feed) readdJoins();
        appendHistory();
        if (last_late_step.has_value() && step < *last_late_step) {
            judge.emplace_back(m_world.tick, m_world.agents);
        }
    }
    for (PlayerState const& before : uncovered) {
        auto const it = std::ranges::find_if(m_world.agents, [&](PlayerState const& agent) {
            return agent.spawn.agent_id == before.spawn.agent_id;
        });
        if (it != m_world.agents.end()) {
            *it = before;
        } else {
            m_world.agents.push_back(before);
        }
    }
    for (auto const& [id, presentation] : uncovered_presentation) {
        m_presentation.agents[id] = presentation;
    }
    if (!full) {
        if (!seed.has_value()) {
            for (ProjectileState const& projectile : m_world.projectiles) {
                if (std::ranges::find(rebuilt_flags, projectile.spawn.id) != rebuilt_flags.end()) {
                    saved_projectiles.push_back(projectile);
                }
            }
            m_world.projectiles = std::move(saved_projectiles);
            m_history.clear();
        }
        m_world.explosions = std::move(saved_explosions);
    } else if (feed && !seed.has_value()) {
        for (ProjectileState const& round : prior_remote) {
            auto const ended = m_ended_rounds.find(round.spawn.id);
            if (ended != m_ended_rounds.end() && ended->second < prior.tick) continue;
            m_world.projectiles.push_back(round);
        }
        if (!prior_remote.empty()) m_history.clear();
    }
    std::erase_if(m_joins, [&](Join const& join) { return join.tick <= authoritative.tick; });
    std::erase_if(m_ended_rounds,
                  [&](auto const& entry) { return entry.second <= authoritative.tick; });
}

// ISSUE 26-12-08-08 a client-rebuilt flag round's origin is its mid-flight position
std::vector<std::uint64_t> GameClient::rebuildMissingFlagProjectiles(
    WorldState* world, std::vector<ProjectileState> const& preserved) {
    std::vector<std::uint64_t> rebuilt;
    for (std::size_t i = 0; i < world->flags.size(); ++i) {
        if (world->flags[i].live.phase != FlagPhase::k_flying) continue;
        ProjectileState const projectile =
            flagProjectileFromState(*world, i, std::numeric_limits<std::uint64_t>::max());
        auto const has_id = [&](ProjectileState const& p) {
            return p.spawn.id == projectile.spawn.id;
        };
        if (std::ranges::any_of(world->projectiles, has_id) ||
            std::ranges::any_of(preserved, has_id)) {
            continue;
        }
        world->projectiles.push_back(projectile);
        rebuilt.push_back(projectile.spawn.id);
    }
    return rebuilt;
}

void GameClient::notePredictedDamage(WorldStepEvents const& events, TickPoint tick) {
    for (PresentationSample const& sample : events.presentation) {
        if (sample.damage_yaw.has_value()) m_predicted_damage.emplace_back(sample.agent_id, tick);
        if (sample.shield_blocked) m_predicted_shield_blocks.emplace_back(sample.agent_id, tick);
    }
}

void GameClient::keepUncoveredAuthoritative(std::optional<WorldState> const& previous) {
    if (!previous.has_value()) return;
    std::size_t const covered_count = m_last_authoritative->agents.size();
    for (PlayerState const& was : previous->agents) {
        auto const covered_end =
            m_last_authoritative->agents.begin() + static_cast<std::ptrdiff_t>(covered_count);
        if (std::none_of(m_last_authoritative->agents.begin(), covered_end,
                         [&](PlayerState const& covered) {
                             return covered.spawn.agent_id == was.spawn.agent_id;
                         })) {
            m_last_authoritative->agents.push_back(was);
        }
    }
}

void GameClient::foldAuthoritativeChanges(WorldState const& authoritative,
                                          std::optional<WorldState> const& previous,
                                          TickPoint present, bool complete) {
    if (previous.has_value()) {
        for (PlayerState const& now : authoritative.agents) {
            std::uint64_t const id = now.spawn.agent_id;
            auto const was_it = std::ranges::find_if(
                previous->agents,
                [&](PlayerState const& agent) { return agent.spawn.agent_id == id; });
            if (was_it == previous->agents.end()) continue;
            PlayerState const& was = *was_it;
            AgentPresentation& presentation = m_presentation.agents[id];
            std::optional<TickPoint> const hit_at = now.live.vitals.last_damage;
            bool const hit = hit_at.has_value() && (!was.live.vitals.last_damage.has_value() ||
                                                    *was.live.vitals.last_damage < *hit_at);
            bool const remote = id != m_local_agent_id;
            if (remote && !hit &&
                now.live.vitals.overcharge_remaining_ns > was.live.vitals.overcharge_remaining_ns &&
                (!presentation.last_dash_at.has_value() || *presentation.last_dash_at < present)) {
                presentation.last_dash_at = present;
            }
            if (!hit) continue;
            bool const block_predicted = std::ranges::any_of(
                m_predicted_shield_blocks, [&](std::pair<std::uint64_t, TickPoint> const& entry) {
                    return entry.first == id && entry.second == *hit_at;
                });
            if (now.live.vitals.shield < was.live.vitals.shield && !block_predicted &&
                (!presentation.last_shield_block.has_value() ||
                 *presentation.last_shield_block < present)) {
                presentation.last_shield_block = present;
            }
            bool const predicted = std::ranges::any_of(
                m_predicted_damage, [&](std::pair<std::uint64_t, TickPoint> const& entry) {
                    return entry.first == id && entry.second == *hit_at;
                });
            if (predicted) continue;
            Vec3<ExactSpeed> const lost = was.live.body.velocity - now.live.body.velocity;
            std::optional<std::uint16_t> const yaw = damageYawToward(
                Vec3<double>{static_cast<double>(lost.x.numerical_value_in(mm / s)),
                             static_cast<double>(lost.y.numerical_value_in(mm / s)),
                             static_cast<double>(lost.z.numerical_value_in(mm / s))});
            if (yaw.has_value()) presentation.last_damage_yaw = *yaw;
        }
    }
    auto const settled = [&](std::pair<std::uint64_t, TickPoint> const& entry) {
        if (entry.second > authoritative.tick) return false;
        if (complete) return true;
        return std::ranges::any_of(authoritative.agents, [&](PlayerState const& covered) {
            return covered.spawn.agent_id == entry.first;
        });
    };
    std::erase_if(m_predicted_damage, settled);
    std::erase_if(m_predicted_shield_blocks, settled);
    m_last_authoritative = authoritative;
}

}  // namespace unbound
