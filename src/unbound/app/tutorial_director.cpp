#include "src/unbound/app/tutorial_director.hpp"

#include <array>
#include <string>
#include <utility>

#include "src/unbound/app/session.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"

namespace unbound::app {

namespace {

double xMm(PlayerState const& s) { return static_cast<double>(toMillimeters(s.position.x)); }

struct PhaseInfo {
    std::string_view task_text;
    std::string_view message;
};

// k_grenades' own hint states the arm's regen rule with real numbers (PLAN-tutorial-playtest-
// findings finding 4); these static_asserts are the sentinel that the hardcoded text below stays
// in sync with physics/constants.hpp and physics/suit.hpp's own CSV-sourced numbers -- a build
// break here is the sign the hint text needs updating too.
static_assert(k_grenade_reload_ns == 10'000'000'000 * ns);
static_assert(LightSuit::grenadeCount() == 3);

/// \brief The task/prompt for `phase` -- the phase table's fixed text.
/// \detail Deviation from the plan's literal k_boss text (developer correction 2026-09-05): the
///   tutorial's light suit can never hold a medium-category weapon alongside a sidearm one (see
///   physics/tutorial_course.hpp's weaponsForPhase), so k_boss's text drops the disc-launcher/
///   slot-3 mention. Finding 4 (2026-09-06): the ball-launcher blocks and the shielded blocks now
///   flank an interior room (k_room); k_shielded teaches the pistol (granted on room entry) by a
///   single landed hit; k_disc teaches the disc launcher S by destroying the first shielded
///   block; k_grenades teaches the arm's bouncy explosive grenades by destroying the second.
PhaseInfo phaseInfo(tutorial::Phase phase) {
    using tutorial::Phase;
    switch (phase) {
        case Phase::k_name:
            return {"Tell me your name",
                    "What is your name, friend? Press {chat}, type it and hit Enter."};
        case Phase::k_move:
            return {"Move left and right", "Move around with {left} and {right}."};
        case Phase::k_jump:
            return {"Jump", "Jump with {up}."};
        case Phase::k_step:
            return {"Walk to the slope",
                    "Head right to the slope. There is a step in the way -- jump over it."};
        case Phase::k_ski:
            return {"Ski down the slope",
                    "Hold {down} while going downhill to ski. Try it in the bowl below."};
        case Phase::k_bowl_exit:
            return {"Move on to the right",
                    "Play around as long as you like, then keep going right. Curious what pushes "
                    "you around? F3 shows the force arrows."};
        case Phase::k_building:
            return {
                "Jet onto the building",
                "That wall is too high to jump. Jump, then hold {jet} to fly up onto the roof."};
        case Phase::k_gap:
            return {"Cross the valley",
                    "Ski down the ramp, take the kicker and hold {jet} at the top to reach the "
                    "ledge. The wall is more than 50 m -- you cannot jet up it from the valley "
                    "floor."};
        case Phase::k_fire:
            return {"Fire the ball launcher",
                    "You picked up a ball launcher. Aim with the mouse and fire with {fire}. "
                    "{slot1} also selects it."};
        case Phase::k_blocks:
            return {"Shoot the blocks", "Blocks are in your way. Shoot them down."};
        case Phase::k_room:
            return {"Enter the room",
                    "The path is clear. Head into the room -- a pistol is waiting for you inside."};
        case Phase::k_shielded:
            return {"Fire the pistol at the shielded blocks",
                    "The ball launcher will not cut it any more. Take the pistol and hit one of "
                    "these shielded blocks -- aim with the mouse and fire with {fire}."};
        case Phase::k_disc:
            return {"Switch to the disc launcher, destroy it",
                    "Nice hit! Grab the disc launcher on {slot2} and destroy that block."};
        case Phase::k_grenades:
            return {"Learn: grenades",
                    "You also carry bouncy explosive grenades: they regenerate one at a time, "
                    "10 seconds each, up to 3 in your pouch. Destroy the last block."};
        case Phase::k_lessons:
            return {
                "Learn: shield and reload",
                "Shields regenerate after a few seconds without damage (the bar blinks while "
                "it does); hitpoints never come back. Weapons you are not holding reload at "
                "half speed -- switching is instant, so keep both loaded. Go right when ready."};
        case Phase::k_boss:
            return {"Defeat the heavy",
                    "A heavy armor guards the exit. Take it down to leave the second dimension."};
        case Phase::k_view_3d:
            return {"Press {side_view}: 3D side view",
                    "Press {side_view} to see this world in 3D."};
        case Phase::k_view_third:
            return {"Press {toggle_view}: third person",
                    "Press {toggle_view} for the third-person view. Look around with the mouse."};
        case Phase::k_view_first:
            return {"Press {toggle_view}: first person",
                    "Press {toggle_view} again for first person."};
        case Phase::k_done:
            return {"",
                    "Part 1 complete -- free play is unlocked. Explore, or press Escape for "
                    "the menu."};
    }
    return {"", ""};
}

ui::TutorialGates gatesForPhase(tutorial::Phase phase, bool completed) {
    if (completed) {
        return ui::TutorialGates{true, true, true, true, true, true, true, true, true};
    }
    using tutorial::Phase;
    auto const p = static_cast<std::uint8_t>(phase);
    ui::TutorialGates gates;
    gates.move = p >= static_cast<std::uint8_t>(Phase::k_move);
    gates.jump = p >= static_cast<std::uint8_t>(Phase::k_jump);
    gates.ski = p >= static_cast<std::uint8_t>(Phase::k_ski);
    gates.jet = p >= static_cast<std::uint8_t>(Phase::k_building);
    gates.fire = p >= static_cast<std::uint8_t>(Phase::k_fire);
    gates.weapon_slot_1 = p >= static_cast<std::uint8_t>(Phase::k_fire);
    gates.weapon_select = p >= static_cast<std::uint8_t>(Phase::k_disc);
    gates.view_toggle = p >= static_cast<std::uint8_t>(Phase::k_view_3d);
    gates.throw_grenade = p >= static_cast<std::uint8_t>(Phase::k_grenades);
    return gates;
}

}  // namespace

TutorialDirector::TutorialDirector(double respawn_delay_s) : m_respawn_delay_s(respawn_delay_s) {
    rebuildView();
}

void TutorialDirector::applyPhaseEntry(GameServer& server) {
    using tutorial::Phase;
    if (m_phase == Phase::k_fire || m_phase == Phase::k_shielded || m_phase == Phase::k_disc) {
        (void)server.setAgentWeapons(0, tutorial::weaponsForPhase(m_phase),
                                     tutorial::spawnSlotForPhase(m_phase));
    } else if (m_phase == Phase::k_boss) {
        PlayerState boss = makeSpawnStateOnSurface(
            tutorial::k_boss_x_mm, 0.0, tutorial::k_boss_z_mm, tutorial::bossLoadout(), 0 * ns);
        server.resetAgent(tutorial::k_boss_agent_id, boss);
        m_boss_spawned = true;
        m_boss_dead = false;
        m_boss_script = BossScript{};
    }
}

void TutorialDirector::queueEntryLines(tutorial::Phase phase) {
    using tutorial::Phase;
    if (phase == Phase::k_move) {
        std::string const name =
            m_last_app_state.player_name.empty() ? "friend" : m_last_app_state.player_name;
        m_tutor_lines.push_back("Nice to meet you, " + name + "!");
    }
    PhaseInfo const info = phaseInfo(phase);
    m_tutor_lines.push_back(ui::substituteKeyNames(info.message, m_last_app_state.key_names));
}

void TutorialDirector::beforeTick(GameServer& server, TutorialAppState const& app_state) {
    m_last_app_state = app_state;
    if (!m_started) {
        m_started = true;
        server.assignSpectator(tutorial::k_tutor_agent_id);
        (void)server.assignTeam(0, 0);
        PlayerState const spawn = makeSpawnStateOnSurface(
            tutorial::sectionSpawnXmm(m_phase), 0.0, tutorial::sectionSpawnZmm(m_phase),
            Loadout{SuitType::k_light, tutorial::weaponsForPhase(m_phase)}, 0 * ns);
        server.resetAgent(0, spawn);
        m_fresh_ego_slot = spawn.current_slot;
        for (DeployableState const& d : tutorial::courseDeployables()) {
            m_deployable_ids.push_back(server.addDeployable(d));
        }
    }
    if (!m_name_message_queued && m_phase == tutorial::Phase::k_name &&
        !app_state.key_names.chat.empty()) {
        queueEntryLines(m_phase);
        m_name_message_queued = true;
    }
    if (m_pending_phase_entry) {
        applyPhaseEntry(server);
        m_pending_phase_entry = false;
    }
    if (m_ego_dead) {
        if (m_respawn_ticks_remaining > 0) --m_respawn_ticks_remaining;
        if (m_respawn_ticks_remaining <= 0) {
            PlayerState const spawn = makeSpawnStateOnSurface(
                tutorial::sectionSpawnXmm(m_phase), 0.0, tutorial::sectionSpawnZmm(m_phase),
                Loadout{SuitType::k_light, tutorial::weaponsForPhase(m_phase)}, 0 * ns);
            server.resetAgent(0, spawn);
            m_fresh_ego_slot = spawn.current_slot;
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
}

bool TutorialDirector::phaseComplete(std::optional<PlayerState> const& ego) const {
    using tutorial::Phase;
    switch (m_phase) {
        case Phase::k_name:
            return m_last_app_state.name_answered;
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
                   xMm(*ego) < tutorial::k_tunnel_wall_x_min_mm;
        case Phase::k_fire:
            return m_fired;
        case Phase::k_blocks:
            return m_block_destroyed[0] && m_block_destroyed[1] && m_block_destroyed[2];
        case Phase::k_room:
            return ego.has_value() && xMm(*ego) >= tutorial::k_room_entry_x_mm;
        case Phase::k_shielded:
            return m_pistol_hit_landed;
        case Phase::k_disc:
            return m_shielded_destroyed[0];
        case Phase::k_grenades:
            return m_shielded_destroyed[1];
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
        queueEntryLines(m_phase);
        return;
    }
    m_phase = static_cast<Phase>(static_cast<std::uint8_t>(m_phase) + 1);
    queueEntryLines(m_phase);
    if (m_phase == Phase::k_fire || m_phase == Phase::k_shielded || m_phase == Phase::k_disc ||
        m_phase == Phase::k_boss) {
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
        if (m_phase == Phase::k_shielded && 3 < m_deployable_ids.size() &&
            d.deployable_id == m_deployable_ids[3]) {
            m_pistol_hit_landed = true;
        }
    }

    if (phaseComplete(ego)) advancePhase();

    Phase const active_zone = tutorial::zoneStartPhase(m_phase);
    if (active_zone != m_displayed_zone_start && ego.has_value() &&
        xMm(*ego) >= tutorial::sectionSpawnXmm(active_zone)) {
        m_displayed_zone_start = active_zone;
    }

    m_prev_ego = ego;
    rebuildView();
}

std::vector<std::string> TutorialDirector::takeTutorLines() {
    std::vector<std::string> lines = std::move(m_tutor_lines);
    m_tutor_lines.clear();
    return lines;
}

std::optional<std::uint8_t> TutorialDirector::takeFreshEgoSlot() {
    return std::exchange(m_fresh_ego_slot, std::nullopt);
}

void TutorialDirector::rebuildView() {
    using tutorial::Phase;
    m_view.active = true;
    m_view.completed = m_completed;
    m_view.tasks.clear();
    // Zone-scoped checklist (PLAN-tutorial-playtest-findings finding 2): `m_displayed_zone_start`
    // is the active phase's own zone once the ego has reached it, otherwise the previous
    // (finished) zone the ego has not yet walked out of -- see afterTick's own update of it.
    bool const showing_active_zone = tutorial::zoneStartPhase(m_phase) == m_displayed_zone_start;
    std::uint8_t const first_task_index =
        m_completed ? 0 : static_cast<std::uint8_t>(m_displayed_zone_start);
    std::uint8_t const last_task_index =
        m_completed ? static_cast<std::uint8_t>(tutorial::k_phase_count) - 2
        : showing_active_zone
            ? static_cast<std::uint8_t>(m_phase)
            : static_cast<std::uint8_t>(tutorial::zoneEndPhase(m_displayed_zone_start));
    m_view.tasks.reserve(static_cast<std::size_t>(last_task_index - first_task_index) + 1);
    for (std::uint8_t i = first_task_index; i <= last_task_index; ++i) {
        Phase const p = static_cast<Phase>(i);
        PhaseInfo const info = phaseInfo(p);
        ui::TutorialTask task;
        task.text = std::string(info.task_text);
        task.done = m_completed || static_cast<std::uint8_t>(m_phase) > i;
        task.active = !m_completed && static_cast<std::uint8_t>(m_phase) == i;
        m_view.tasks.push_back(std::move(task));
    }
    m_view.message = std::string(phaseInfo(m_phase).message);
    if (!m_completed && !showing_active_zone) {
        m_view.hint = "You may proceed to the next task (move right).";
    } else if (m_phase == Phase::k_gap && m_valley_hint_shown) {
        m_view.hint = "You are in the valley. Press {respawn} to respawn on the roof.";
    } else if (static_cast<std::uint8_t>(m_phase) >= static_cast<std::uint8_t>(Phase::k_gap)) {
        m_view.hint = "Stuck? {respawn} restarts the section.";
    } else {
        m_view.hint.clear();
    }
    m_view.gates = gatesForPhase(m_phase, m_completed);
    m_view.hide_melee = !tutorial::meleeVisibleForPhase(m_phase);
    m_view.hide_arm = !tutorial::armVisibleForPhase(m_phase);
    m_view.awaiting_name = m_phase == Phase::k_name;
    m_view.show_energy_bar = tutorial::energyBarVisibleForPhase(m_phase);
    m_view.show_health_bars = tutorial::healthBarsVisibleForPhase(m_phase);
}

}  // namespace unbound::app
