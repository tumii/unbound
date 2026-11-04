#include "src/unbound/client/game_client.hpp"

#include <algorithm>
#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

GameClient::GameClient(GameMap map, std::uint64_t local_agent_id, WorldState initial,
                       std::size_t input_log_capacity, std::uint64_t first_action_seq)
    : m_map(std::move(map)),
      m_local_agent_id(local_agent_id),
      m_world(std::move(initial)),
      m_log_capacity(input_log_capacity == 0 ? 1 : input_log_capacity),
      m_next_action_seq(first_action_seq) {
    for (PlayerState const& agent : m_world.agents)
        m_loadouts[agent.spawn.agent_id] = agent.spawn.loadout;
    rememberCarried(m_world, true);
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
    WorldInput input;
    input.agent_inputs.reserve(m_world.agents.size());
    for (PlayerState const& agent : m_world.agents) {
        if (agent.spawn.agent_id == m_local_agent_id) {
            input.agent_inputs.push_back(local_input);
            continue;
        }
        input.agent_inputs.push_back(AgentInput{PlayerControls{}, std::vector<AgentAction>{}});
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
    WorldState next = stepWorld(m_world, buildInput(AgentInput{local_input}), m_map,
                                /*timing_out=*/nullptr, &events, debug_out);
    m_presentation = foldWorldPresentation(m_presentation, m_world, next, events);
    m_world = std::move(next);
    applyCarriedRemotes();
    notePredictedDamage(events, m_world.tick);
    PredictedTick predicted;
    predicted.controls = local_input.controls;
    for (AgentActionRecord const& record : events.actions) {
        if (record.agent_id != m_local_agent_id) continue;
        AgentAction action = record.action;
        action.seq = m_next_action_seq++;
        predicted.actions.push_back(action);
        m_action_log.push_back(LoggedAction{action, std::nullopt});
    }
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
        m_action_log.erase(it);
        if (rejected.first_projectile_id == 0) continue;
        std::size_t rounds = 1;
        for (PlayerState const& agent : m_world.agents) {
            if (agent.spawn.agent_id == m_local_agent_id) rounds = roundsSpawnedBy(agent, rejected);
        }
        std::erase_if(m_world.projectiles, [&](ProjectileState const& projectile) {
            return projectile.spawn.id >= rejected.first_projectile_id &&
                   projectile.spawn.id < rejected.first_projectile_id + rounds;
        });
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

void GameClient::rememberCarried(WorldState const& source, bool clear) {
    if (clear) m_carried.clear();
    for (PlayerState const& agent : source.agents) {
        if (agent.spawn.agent_id == m_local_agent_id) continue;
        m_carried[agent.spawn.agent_id] =
            CarriedRemote{.look = agent.live.look,
                          .jetting = agent.live.body.jetting,
                          .jet_thrust_dir = agent.live.body.jet_thrust_dir};
    }
}

// ISSUE 26-10-29-16 Remote look steps at the snapshot rate on a joined client
void GameClient::applyCarriedRemotes() {
    for (PlayerState& agent : m_world.agents) {
        if (agent.spawn.agent_id == m_local_agent_id) continue;
        auto const it = m_carried.find(agent.spawn.agent_id);
        if (it == m_carried.end()) continue;
        agent.live.look = it->second.look;
        agent.live.body.jetting = it->second.jetting;
        agent.live.body.jet_thrust_dir = it->second.jet_thrust_dir;
    }
}

void GameClient::applySnapshot(WorldState const& authoritative, bool full,
                               std::uint64_t actions_received, bool complete) {
    if (!complete) full = false;
    std::vector<PlayerState> uncovered;
    if (!complete) {
        for (PlayerState const& agent : m_world.agents) {
            if (std::ranges::none_of(authoritative.agents, [&](PlayerState const& covered) {
                    return covered.spawn.agent_id == agent.spawn.agent_id;
                })) {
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
    std::vector<ProjectileState> saved_projectiles;
    std::vector<Explosion> saved_explosions;
    if (!full) {
        saved_projectiles = std::move(prior.projectiles);
        saved_explosions = std::move(prior.explosions);
    }
    m_world = authoritative;
    rememberCarried(authoritative, complete);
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
    for (LoggedAction const& logged : m_action_log) {
        if (!logged.applied_at.has_value() && toNanos(logged.action.tick) <= snapshot_ns &&
            logged.action.seq > actions_received) {
            in_flight.push_back(logged.action);
        }
    }
    std::ranges::stable_sort(
        in_flight, [](AgentAction const& a, AgentAction const& b) { return a.tick < b.tick; });
    // ISSUE 26-10-17-03 Remote spin direction flickers on a joined client
    m_presentation = foldWorldPresentation(m_presentation, prior, m_world, WorldStepEvents{});
    std::optional<WorldState> previous_authoritative;
    if (!complete) previous_authoritative = std::move(m_last_authoritative);
    foldAuthoritativeChanges(authoritative,
                             complete ? m_last_authoritative : previous_authoritative);
    if (!complete) {
        keepUncoveredAuthoritative(previous_authoritative);
        // ISSUE 26-11-04-10 Uncovered agents replay from their predicted state on a partial
        // snapshot tick
        m_world.agents.insert(m_world.agents.end(), uncovered.begin(), uncovered.end());
    }
    TickPoint const first_replayed = authoritative.tick + k_physics_tick_ns * ns;
    for (auto const& [produced_tick, controls] : m_input_log) {
        std::vector<AgentAction> actions;
        for (LoggedAction const& logged : m_action_log) {
            if (!logged.applied_at.has_value() && logged.action.tick == produced_tick) {
                actions.push_back(logged.action);
            }
        }
        if (produced_tick == first_replayed) {
            actions.insert(actions.end(), in_flight.begin(), in_flight.end());
        }
        for (LoggedAction const& logged : m_action_log) {
            if (logged.applied_at.has_value() && *logged.applied_at == produced_tick) {
                actions.push_back(logged.action);
            }
        }
        WorldStepEvents events;
        WorldState next = stepWorld(m_world, buildInput(AgentInput{controls, std::move(actions)}),
                                    m_map, /*timing_out=*/nullptr, &events);
        m_presentation = foldWorldPresentation(m_presentation, m_world, next, events);
        m_world = std::move(next);
        applyCarriedRemotes();
        notePredictedDamage(events, m_world.tick);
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
        m_world.projectiles = std::move(saved_projectiles);
        m_world.explosions = std::move(saved_explosions);
    }
}

void GameClient::notePredictedDamage(WorldStepEvents const& events, TickPoint tick) {
    for (PresentationSample const& sample : events.presentation) {
        if (sample.damage_yaw.has_value()) m_predicted_damage.emplace_back(sample.agent_id, tick);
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
                                          std::optional<WorldState> const& previous) {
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
            // ISSUE 26-10-17-04 Remote dash flash lost at a high render lead
            if (remote && !hit &&
                now.live.vitals.overcharge_remaining_ns > was.live.vitals.overcharge_remaining_ns) {
                presentation.last_dash_at = authoritative.tick;
            }
            if (!hit) continue;
            if (now.live.vitals.shield < was.live.vitals.shield &&
                (!presentation.last_shield_block.has_value() ||
                 *presentation.last_shield_block < *hit_at)) {
                presentation.last_shield_block = *hit_at;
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
    std::erase_if(m_predicted_damage, [&](std::pair<std::uint64_t, TickPoint> const& entry) {
        return entry.second <= authoritative.tick;
    });
    m_last_authoritative = authoritative;
}

}  // namespace unbound
