#include "src/unbound/app/tutorial_director.hpp"

#include <array>
#include <string>
#include <utility>

#include "src/unbound/app/session.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"

namespace unbound::app {

namespace {

double xMm(PlayerState const& s) { return static_cast<double>(toMillimeters(s.position.x)); }

/// The corridor barrier's near face (x 98..100 m, see tutorial_source/gen_tutorial.py) -- the
/// upper bound of k_gap's "landed on the far shore or the corridor roof" completion band.
constexpr double k_corridor_barrier_x_min_mm = 98000.0;

struct PhaseInfo {
    std::string_view task_text;
    std::string_view message;
    std::span<ui::TutorialCap const> caps;
};

constexpr std::array<ui::TutorialCap, 2> k_caps_move = {ui::TutorialCap::k_left,
                                                        ui::TutorialCap::k_right};
constexpr std::array<ui::TutorialCap, 1> k_caps_jump = {ui::TutorialCap::k_up};
constexpr std::array<ui::TutorialCap, 2> k_caps_step = {ui::TutorialCap::k_right,
                                                        ui::TutorialCap::k_up};
constexpr std::array<ui::TutorialCap, 1> k_caps_ski = {ui::TutorialCap::k_down};
constexpr std::array<ui::TutorialCap, 1> k_caps_right = {ui::TutorialCap::k_right};
constexpr std::array<ui::TutorialCap, 2> k_caps_building = {ui::TutorialCap::k_up,
                                                            ui::TutorialCap::k_jet};
constexpr std::array<ui::TutorialCap, 2> k_caps_gap = {ui::TutorialCap::k_down,
                                                       ui::TutorialCap::k_jet};
constexpr std::array<ui::TutorialCap, 1> k_caps_fire = {ui::TutorialCap::k_fire};
constexpr std::array<ui::TutorialCap, 2> k_caps_switch = {ui::TutorialCap::k_slot_2,
                                                          ui::TutorialCap::k_fire};
constexpr std::array<ui::TutorialCap, 2> k_caps_boss = {ui::TutorialCap::k_fire,
                                                        ui::TutorialCap::k_slot_2};
constexpr std::array<ui::TutorialCap, 1> k_caps_side_view = {ui::TutorialCap::k_side_view};
constexpr std::array<ui::TutorialCap, 1> k_caps_toggle_view = {ui::TutorialCap::k_toggle_view};
constexpr std::array<ui::TutorialCap, 0> k_caps_none{};

/// \brief The task/prompt/caps for `phase` -- the phase table's fixed text.
/// \detail Deviation from the plan's literal k_switch/k_boss text (developer correction
///   2026-09-05): the tutorial's light suit can never hold a medium-category weapon alongside a
///   sidearm one (see physics/tutorial_course.hpp's weaponsForPhase), so k_switch replaces the
///   ball launcher with the pistol (still the sidearm slot) and grants a chaingun on the small
///   slot (key 2) -- the disc-launcher/slot-3 mention is dropped from both this phase's and
///   k_boss's text and caps.
PhaseInfo phaseInfo(tutorial::Phase phase) {
    using tutorial::Phase;
    switch (phase) {
        case Phase::k_move:
            return {"Move left and right", "Move around with {left} and {right}.", k_caps_move};
        case Phase::k_jump:
            return {"Jump", "Jump with {up}.", k_caps_jump};
        case Phase::k_step:
            return {"Walk to the slope",
                    "Head right to the slope. There is a step in the way -- jump over it.",
                    k_caps_step};
        case Phase::k_ski:
            return {"Ski down the slope",
                    "Hold {down} while going downhill to ski. Try it in the bowl below.",
                    k_caps_ski};
        case Phase::k_bowl_exit:
            return {"Move on to the right",
                    "Play around as long as you like, then keep going right.", k_caps_right};
        case Phase::k_building:
            return {"Jet onto the building",
                    "That wall is too high to jump. Jump, then hold {jet} to fly up onto the roof.",
                    k_caps_building};
        case Phase::k_gap:
            return {"Cross the valley",
                    "Ski down the ramp, take the kicker and hold {jet} at the top to reach the "
                    "far side. You cannot jet up from the valley floor.",
                    k_caps_gap};
        case Phase::k_fire:
            return {"Fire the ball launcher",
                    "You picked up a ball launcher. Aim with the mouse and fire with {fire}.",
                    k_caps_fire};
        case Phase::k_blocks:
            return {"Shoot the blocks", "Blocks are in your way. Shoot them down.", k_caps_fire};
        case Phase::k_shielded:
            return {"Hit the shielded blocks", "These blocks have shields. Keep shooting.",
                    k_caps_fire};
        case Phase::k_switch:
            return {"Switch weapons, destroy them",
                    "Balls will not cut it. Your sidearm is now a pistol, and you got a chaingun "
                    "on {slot2}. Switch and destroy the shielded blocks.",
                    k_caps_switch};
        case Phase::k_lessons:
            return {"Learn: shield and reload",
                    "Shields regenerate after a few seconds without damage (the bar blinks while "
                    "it does); hitpoints never come back. Weapons you are not holding reload at "
                    "half speed -- switching is instant, so keep both loaded. Go right when ready.",
                    k_caps_right};
        case Phase::k_boss:
            return {"Defeat the heavy",
                    "A heavy armor guards the exit. Take it down to leave the second dimension.",
                    k_caps_boss};
        case Phase::k_view_3d:
            return {"Press {side_view}: 3D side view", "Press {side_view} to see this world in 3D.",
                    k_caps_side_view};
        case Phase::k_view_third:
            return {"Press {toggle_view}: third person",
                    "Press {toggle_view} for the third-person view. Look around with the mouse.",
                    k_caps_toggle_view};
        case Phase::k_view_first:
            return {"Press {toggle_view}: first person",
                    "Press {toggle_view} again for first person.", k_caps_toggle_view};
        case Phase::k_done:
            return {
                "",
                "Part 1 complete -- free play is unlocked. Explore, or press Escape for the menu.",
                k_caps_none};
    }
    return {"", "", k_caps_none};
}

ui::TutorialGates gatesForPhase(tutorial::Phase phase, bool completed) {
    if (completed) return ui::TutorialGates{true, true, true, true, true, true, true};
    using tutorial::Phase;
    auto const p = static_cast<std::uint8_t>(phase);
    ui::TutorialGates gates;
    gates.move = p >= static_cast<std::uint8_t>(Phase::k_move);
    gates.jump = p >= static_cast<std::uint8_t>(Phase::k_jump);
    gates.ski = p >= static_cast<std::uint8_t>(Phase::k_ski);
    gates.jet = p >= static_cast<std::uint8_t>(Phase::k_building);
    gates.fire = p >= static_cast<std::uint8_t>(Phase::k_fire);
    gates.weapon_select = p >= static_cast<std::uint8_t>(Phase::k_switch);
    gates.view_toggle = p >= static_cast<std::uint8_t>(Phase::k_view_3d);
    return gates;
}

}  // namespace

TutorialDirector::TutorialDirector(GameMap const* map, double respawn_delay_s)
    : m_map(map), m_respawn_delay_s(respawn_delay_s) {
    rebuildView();
}

void TutorialDirector::applyPhaseEntry(GameServer& server) {
    using tutorial::Phase;
    if (m_phase == Phase::k_fire || m_phase == Phase::k_switch) {
        (void)server.setAgentWeapons(0, tutorial::weaponsForPhase(m_phase),
                                     tutorial::spawnSlotForPhase(m_phase));
    } else if (m_phase == Phase::k_boss) {
        PlayerState boss =
            makeSpawnState(*m_map, tutorial::k_boss_x_mm, 0.0, tutorial::bossLoadout(), 0 * ns);
        server.resetAgent(tutorial::k_boss_agent_id, boss);
        m_boss_spawned = true;
        m_boss_dead = false;
        m_boss_script = BossScript{};
    }
}

void TutorialDirector::beforeTick(GameServer& server, TutorialAppState const& app_state) {
    if (!m_started) {
        m_started = true;
        (void)server.assignTeam(0, 0);
        server.resetAgent(
            0, makeSpawnState(
                   *m_map, tutorial::sectionSpawnXmm(tutorial::Phase::k_move), 0.0,
                   Loadout{SuitType::k_light, tutorial::weaponsForPhase(tutorial::Phase::k_move)},
                   0 * ns));
        for (DeployableState const& d : tutorial::courseDeployables()) {
            m_deployable_ids.push_back(server.addDeployable(d));
        }
    }
    if (m_pending_phase_entry) {
        applyPhaseEntry(server);
        m_pending_phase_entry = false;
    }
    if (m_ego_dead) {
        if (m_respawn_ticks_remaining > 0) --m_respawn_ticks_remaining;
        if (m_respawn_ticks_remaining <= 0) {
            server.resetAgent(
                0, makeSpawnState(*m_map, tutorial::sectionSpawnXmm(m_phase), 0.0,
                                  Loadout{SuitType::k_light, tutorial::weaponsForPhase(m_phase)},
                                  0 * ns));
            m_ego_dead = false;
        }
    }
    if (m_boss_spawned && !m_boss_dead) {
        WorldState const& state = server.state();
        PlayerState const* boss = nullptr;
        PlayerState const* ego = nullptr;
        for (PlayerState const& a : state.agents) {
            if (a.agent_id == tutorial::k_boss_agent_id) boss = &a;
            if (a.agent_id == 0) ego = &a;
        }
        if (boss != nullptr) {
            std::optional<Vec3Point<ExactLength>> target;
            if (ego != nullptr) target = ego->position;
            server.setInput(tutorial::k_boss_agent_id,
                            bossInput(*boss, target, state.tick, &m_boss_script));
        }
    }
    m_last_app_state = app_state;
}

bool TutorialDirector::phaseComplete(std::optional<PlayerState> const& ego) const {
    using tutorial::Phase;
    switch (m_phase) {
        case Phase::k_move:
            return m_seen_move_left && m_seen_move_right;
        case Phase::k_jump:
            return m_jumped;
        case Phase::k_step:
            return ego.has_value() && xMm(*ego) >= tutorial::k_slope_x_mm;
        case Phase::k_ski:
            return m_ski_ticks >= tutorial::k_ski_ticks_to_advance;
        case Phase::k_bowl_exit:
            return ego.has_value() && xMm(*ego) >= tutorial::k_bowl_exit_x_mm;
        case Phase::k_building:
            return ego.has_value() && ego->grounded && xMm(*ego) >= tutorial::k_roof_x_min_mm &&
                   xMm(*ego) <= tutorial::k_roof_x_max_mm;
        case Phase::k_gap:
            return ego.has_value() && ego->grounded && xMm(*ego) >= tutorial::k_far_shore_x_mm &&
                   xMm(*ego) < k_corridor_barrier_x_min_mm;
        case Phase::k_fire:
            return m_fired;
        case Phase::k_blocks:
            return m_block_destroyed[0] && m_block_destroyed[1] && m_block_destroyed[2];
        case Phase::k_shielded:
            return m_shielded_damage_total >= tutorial::k_shielded_damage_to_advance;
        case Phase::k_switch:
            return m_shielded_destroyed[0] && m_shielded_destroyed[1];
        case Phase::k_lessons:
            return ego.has_value() && xMm(*ego) >= tutorial::k_arena_entry_x_mm;
        case Phase::k_boss:
            return m_boss_dead;
        case Phase::k_view_3d:
            return m_last_app_state.view == TutorialViewKind::k_side_3d;
        case Phase::k_view_third:
            return m_last_app_state.view == TutorialViewKind::k_third;
        case Phase::k_view_first:
            return m_last_app_state.view == TutorialViewKind::k_first;
        case Phase::k_done:
            return false;
    }
    return false;
}

void TutorialDirector::advancePhase() {
    using tutorial::Phase;
    if (m_phase == Phase::k_view_first) {
        m_completed = true;
        m_phase = Phase::k_done;
        return;
    }
    m_phase = static_cast<Phase>(static_cast<std::uint8_t>(m_phase) + 1);
    if (m_phase == Phase::k_fire || m_phase == Phase::k_switch || m_phase == Phase::k_boss) {
        m_pending_phase_entry = true;
    }
}

void TutorialDirector::afterTick(GameServer const& server, WorldStepEvents const& events) {
    using tutorial::Phase;
    WorldState const& state = server.state();
    std::optional<PlayerState> ego;
    for (PlayerState const& a : state.agents) {
        if (a.agent_id == 0) {
            ego = a;
            break;
        }
    }

    bool ego_died_this_tick = false;
    for (DeathEvent const& d : events.deaths) {
        if (d.victim == 0) ego_died_this_tick = true;
        if (d.victim == tutorial::k_boss_agent_id) m_boss_dead = true;
    }
    if (!ego.has_value() && m_prev_ego.has_value()) ego_died_this_tick = true;
    if (ego_died_this_tick && !m_ego_dead) {
        m_ego_dead = true;
        double const ticks = m_respawn_delay_s * 100.0;
        m_respawn_ticks_remaining = ticks > 0.0 ? static_cast<std::int64_t>(ticks + 0.5) : 0;
    }
    if (ego.has_value()) m_ego_dead = false;

    if (ego.has_value()) {
        double const x = xMm(*ego);
        if (x <= tutorial::k_move_left_x_mm) m_seen_move_left = true;
        if (x >= tutorial::k_move_right_x_mm) m_seen_move_right = true;
        if (m_prev_ego.has_value() && m_prev_ego->grounded && !ego->grounded) {
            double const vz = ego->velocity.z.numerical_value_in(mm / s);
            if (vz >= 3000.0) m_jumped = true;
        }
        if (ego->skiing) ++m_ski_ticks;
        if (m_phase == Phase::k_gap) {
            bool const in_valley = ego->grounded && x >= tutorial::k_valley_x_min_mm &&
                                   x <= tutorial::k_valley_x_max_mm;
            if (in_valley) {
                ++m_valley_grounded_ticks;
                if (m_valley_grounded_ticks >= tutorial::k_valley_stuck_ticks) {
                    m_valley_hint_shown = true;
                }
            } else {
                m_valley_grounded_ticks = 0;
            }
        }
    }

    for (FireEvent const& f : events.fires) {
        if (f.owner == 0) m_fired = true;
    }
    for (DeployableDestroyedEvent const& d : events.deployable_destroyed) {
        for (std::size_t i = 0; i < 3; ++i) {
            if (i < m_deployable_ids.size() && d.deployable_id == m_deployable_ids[i]) {
                m_block_destroyed[i] = true;
            }
        }
        for (std::size_t i = 0; i < 2; ++i) {
            if (3 + i < m_deployable_ids.size() && d.deployable_id == m_deployable_ids[3 + i]) {
                m_shielded_destroyed[i] = true;
            }
        }
    }
    for (DeployableDamageEvent const& d : events.deployable_damage) {
        for (std::size_t i = 0; i < 2; ++i) {
            if (3 + i < m_deployable_ids.size() && d.deployable_id == m_deployable_ids[3 + i]) {
                m_shielded_damage_total += d.amount;
            }
        }
    }

    if (phaseComplete(ego)) advancePhase();

    m_prev_ego = ego;
    rebuildView();
}

void TutorialDirector::rebuildView() {
    using tutorial::Phase;
    m_view.active = true;
    m_view.completed = m_completed;
    m_view.tasks.clear();
    m_view.tasks.reserve(tutorial::k_phase_count - 1);
    for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(tutorial::k_phase_count) - 1; ++i) {
        Phase const p = static_cast<Phase>(i);
        PhaseInfo const info = phaseInfo(p);
        ui::TutorialTask task;
        task.text = std::string(info.task_text);
        task.done = m_completed || static_cast<std::uint8_t>(m_phase) > i;
        task.active = !m_completed && static_cast<std::uint8_t>(m_phase) == i;
        m_view.tasks.push_back(std::move(task));
    }
    PhaseInfo const current = phaseInfo(m_phase);
    m_view.message = std::string(current.message);
    m_view.caps.assign(current.caps.begin(), current.caps.end());
    if (m_phase == Phase::k_gap && m_valley_hint_shown) {
        m_view.hint = "You are in the valley. Press {respawn} to respawn on the roof.";
        m_view.caps.push_back(ui::TutorialCap::k_respawn);
    } else if (static_cast<std::uint8_t>(m_phase) >= static_cast<std::uint8_t>(Phase::k_gap)) {
        m_view.hint = "Stuck? {respawn} restarts the section.";
    } else {
        m_view.hint.clear();
    }
    m_view.gates = gatesForPhase(m_phase, m_completed);
    m_view.hide_melee = !tutorial::meleeVisibleForPhase(m_phase);
    m_view.hide_arm = !tutorial::armVisibleForPhase(m_phase);
}

}  // namespace unbound::app
