#include "src/unbound/app/tutorial_director.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

#include "src/unbound/app/session.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/jet_ground_effect.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::app {

namespace {

/// \brief `s`'s own world x, millimetres.
double xMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.x));
}
/// \brief `s`'s own world y, millimetres.
double yMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.y));
}
/// \brief `s`'s own world z, millimetres.
double zMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.z));
}

/// \brief Simulation ticks per second the respawn delay is converted with.
constexpr double k_ticks_per_second = 100.0;

/// \brief Whole seconds in `duration` (truncated).
std::int64_t wholeSeconds(NanosecondI64 duration) {
    constexpr std::int64_t k_ns_per_second = 1'000'000'000;
    return duration.numerical_value_in(ns) / k_ns_per_second;
}

struct PhaseInfo {
    std::string_view task_text;
    std::string_view message;
};

/// \brief The task/prompt for `phase` -- the phase table's fixed text.
PhaseInfo phaseInfo(tutorial::Phase phase) {
    using tutorial::Phase;
    switch (phase) {
        case Phase::k_name:
            return {"Tell me your name", "Welcome to unbound! Tell me who you are."};
        case Phase::k_move_left:
            return {"Move left", "Walk left with {left} into the marked zone."};
        case Phase::k_move_right:
            return {"Move right", "Now walk right with {right} into the marked zone."};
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
            return {"Fire the pistol",
                    "You picked up a pistol. Aim with the mouse and fire with {fire}. {slot1} "
                    "also selects it."};
        case Phase::k_blocks:
            return {"Shoot the blocks", "Three blocks bar the entrance. Shoot them down."};
        case Phase::k_shielded:
            return {"Hit the shielded block",
                    "This block carries a shield. Hit it with the pistol."};
        case Phase::k_disc:
            return {"Destroy it with the disc launcher",
                    "Take the disc launcher on {slot2} and destroy that block."};
        case Phase::k_mixed:
            return {"Hit the last barrier",
                    "Blocks, some shielded, bar the last entrance. Hit one."};
        case Phase::k_grenades:
            return {"Clear the barrier",
                    "Throw grenades with {throw}, or use your guns. Clear every block."};
        case Phase::k_arena:
            return {"Enter the arena", "The way is clear. Head into the next room."};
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
        case Phase::k_keys:
            return {"Set up your keys",
                    "Last thing: your controls. Keep the recommended keys, or press your own -- "
                    "{chat} still opens chat if you want to say something."};
        case Phase::k_p_leave:
            return {"Leave the base",
                    "The way home is a half circle around the valley. Head north out of the "
                    "arena and fly through the marker."};
        case Phase::k_p_ski:
            return {"Ski the hills",
                    "Hold {down} going downhill -- gravity is your engine out here. Follow the "
                    "markers."};
        case Phase::k_p_dash:
            return {"Dash over the wall",
                    "That wall is too tall to jump. Tap a direction twice and hold {jet} to dash "
                    "over it."};
        case Phase::k_p_grind:
            return {"Grind the wall",
                    "Ski into the long wall and keep {down} held to ride its face. Let go and "
                    "you drop."};
        case Phase::k_p_pipe:
            return {"Ride the pipe", "Drop into the pipe and ride the walls. Keep your speed."};
        case Phase::k_p_speed:
            return {"Hit the speed gate", "Use the whole hill: you need 90 km/h through this one."};
        case Phase::k_p_height:
            return {"Reach the beacon", "The last marker is up in the air. Jet."};
        case Phase::k_p_exit:
            return {"Get home",
                    "There is your spawn. Fly through the last marker and the tutorial is done."};
        case Phase::k_done:
            return {"",
                    "Part 1 complete -- free play is unlocked. Explore, or press Escape for "
                    "the menu."};
    }
    return {"", ""};
}

/// \brief `text` with every occurrence of `token` replaced by `value`.
std::string replaceAll(std::string text, std::string_view token, std::string const& value) {
    std::size_t pos = 0;
    while ((pos = text.find(token, pos)) != std::string::npos) {
        text.replace(pos, token.size(), value);
        pos += value.size();
    }
    return text;
}

/// \brief The popup `phase` shows, numbers formatted from the constants and keys substituted
///   from `key_names`, or nullopt for a phase without one.
std::optional<ui::TutorialPopup> popupForPhase(tutorial::Phase phase,
                                               ui::TutorialKeyNames const& key_names) {
    if (phase == tutorial::Phase::k_disc) {
        std::string const body = replaceAll(
            "Your shield takes damage first. It starts to regenerate after {S} s without being "
            "hit; hitpoints never come back. Your disc launcher on {slot2} hits much harder than "
            "the pistol. Weapons you are not holding reload slower, and switching is instant, so "
            "keep both loaded.",
            "{S}", std::to_string(wholeSeconds(k_shield_regen_delay)));
        return ui::TutorialPopup{ui::TutorialPopupKind::k_shield, "SHIELDS",
                                 ui::substituteKeyNames(body, key_names)};
    }
    if (phase == tutorial::Phase::k_grenades) {
        std::string body =
            "Your suit's arm throws grenades. Hold {throw} to charge, release to throw. You carry "
            "{N}; they regrow one at a time, {R} s each.";
        body = replaceAll(
            std::move(body), "{N}",
            std::to_string(static_cast<int>(suit::describe(suit::SuitType::k_light).grenades)));
        body =
            replaceAll(std::move(body), "{R}", std::to_string(wholeSeconds(k_grenade_reload_ns)));
        return ui::TutorialPopup{ui::TutorialPopupKind::k_grenades, "GRENADES",
                                 ui::substituteKeyNames(body, key_names)};
    }
    return std::nullopt;
}

ui::TutorialGates gatesForPhase(tutorial::Phase phase, bool completed) {
    if (completed) {
        return ui::TutorialGates{true, true, true, true, true, true, true, true, true, true, true};
    }
    using tutorial::Phase;
    auto const p = static_cast<std::uint8_t>(phase);
    ui::TutorialGates gates;
    gates.move = p >= static_cast<std::uint8_t>(Phase::k_move_left);
    gates.jump = p >= static_cast<std::uint8_t>(Phase::k_jump);
    gates.ski = p >= static_cast<std::uint8_t>(Phase::k_ski);
    gates.jet = p >= static_cast<std::uint8_t>(Phase::k_building);
    gates.fire = p >= static_cast<std::uint8_t>(Phase::k_fire);
    gates.weapon_slot_1 = p >= static_cast<std::uint8_t>(Phase::k_fire);
    gates.weapon_select = p >= static_cast<std::uint8_t>(Phase::k_disc);
    gates.view_toggle = p >= static_cast<std::uint8_t>(Phase::k_view_3d);
    gates.throw_grenade = p >= static_cast<std::uint8_t>(Phase::k_grenades);
    gates.side_view = p >= static_cast<std::uint8_t>(Phase::k_view_3d) &&
                      p < static_cast<std::uint8_t>(Phase::k_p_leave);
    gates.attach = p >= static_cast<std::uint8_t>(Phase::k_p_grind);
    return gates;
}

}  // namespace

TutorialDirector::TutorialDirector(double respawn_delay_s, GameMap const* map)
    : m_respawn_delay_s(respawn_delay_s), m_map(map), m_course(tutorial::resolveCourseMap(*map)) {
    m_respawn_spawn_zone = m_course.start_spawn;
    rebuildView();
}

PlayerState TutorialDirector::spawnBodyAtAnchor(Loadout const& loadout,
                                                NanosecondI64 spawn_hold) const {
    RegionPoint const anchor =
        planShapeAnchorMm(m_map->spawn_zones[m_respawn_spawn_zone].footprint, m_map->region_points);
    return makeSpawnState(*m_map, anchor.x_mm, anchor.y_mm, loadout, spawn_hold);
}

bool TutorialDirector::egoInZone(PlayerState const& ego, std::size_t zone_index) const {
    return mapZoneContains(*m_map, m_map->zones[zone_index], xMm(ego), yMm(ego), zMm(ego));
}

bool TutorialDirector::blockerGroupCleared(std::size_t group) const {
    std::vector<bool> const& destroyed = m_blocker_destroyed[group];
    return !destroyed.empty() && std::ranges::all_of(destroyed, [](bool d) { return d; });
}

void TutorialDirector::applyPhaseEntry(GameServer& server) {
    using tutorial::Phase;
    if (m_phase == Phase::k_fire || m_phase == Phase::k_disc) {
        (void)server.setAgentWeapons(0, tutorial::weaponsForPhase(m_phase),
                                     tutorial::spawnSlotForPhase(m_phase));
    } else if (m_phase == Phase::k_boss) {
        RegionPoint const anchor = planShapeAnchorMm(
            m_map->spawn_zones[m_course.boss_spawn].footprint, m_map->region_points);
        PlayerState const boss =
            makeSpawnState(*m_map, anchor.x_mm, anchor.y_mm, tutorial::bossLoadout(), 0 * ns);
        server.resetAgent(tutorial::k_boss_agent_id, boss);
        m_boss_spawned = true;
        m_boss_dead = false;
        m_boss_script = BossScript{};
    }
}

void TutorialDirector::queueEntryLines(tutorial::Phase phase) {
    using tutorial::Phase;
    if (phase == Phase::k_move_left) {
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
        PlayerState const spawn = spawnBodyAtAnchor(
            Loadout{suit::SuitType::k_light, tutorial::weaponsForPhase(m_phase)}, 0 * ns);
        server.resetAgent(0, spawn);
        for (std::size_t g = 0; g < tutorial::k_blocker_group_count; ++g) {
            MapZone const& zone = m_map->zones[m_course.blocker_zone[g]];
            RegionAabbMm const box = planShapeAabbMm(zone.footprint, m_map->region_points);
            for (DeployableState const& d :
                 tutorial::blockerDeployables(g, box, zone.z_span.value_or(ZSpanMm{}))) {
                m_blocker_ids[g].push_back(server.addDeployable(d));
                m_blocker_destroyed[g].push_back(false);
            }
        }
        queueEntryLines(m_phase);
    }
    if (m_pending_phase_entry) {
        applyPhaseEntry(server);
        m_pending_phase_entry = false;
    }
    if (m_ego_dead) {
        if (m_respawn_ticks_remaining > 0) --m_respawn_ticks_remaining;
        if (m_respawn_ticks_remaining <= 0) {
            PlayerState const spawn = spawnBodyAtAnchor(
                Loadout{suit::SuitType::k_light, tutorial::weaponsForPhase(m_phase)}, 0 * ns);
            server.resetAgent(0, spawn);
            m_ego_dead = false;
        }
    }
    if (m_boss_spawned && !m_boss_dead) {
        WorldState const& state = server.state();
        PlayerState const* boss = nullptr;
        PlayerState const* ego = nullptr;
        for (PlayerState const& a : state.agents) {
            if (a.spawn.agent_id == tutorial::k_boss_agent_id) boss = &a;
            if (a.spawn.agent_id == 0) ego = &a;
        }
        if (boss != nullptr) {
            std::optional<Vec3Point<ExactLength>> target;
            if (ego != nullptr) target = ego->live.body.position;
            server.setInput(tutorial::k_boss_agent_id,
                            bossInput(*boss, target, state.tick, &m_boss_script));
        }
    }
}

bool TutorialDirector::phaseComplete(std::optional<PlayerState> const& ego) const {
    using tutorial::Phase;
    auto const phase_index = static_cast<std::size_t>(m_phase);
    if (auto const zone = m_course.target_zone[phase_index]) {
        if (!ego.has_value() || !egoInZone(*ego, *zone)) return false;
        if (m_phase == Phase::k_p_dash) return m_dashed_this_phase;
        if (m_phase == Phase::k_p_grind) return m_wall_ridden_this_phase;
        if (m_phase == Phase::k_p_speed) {
            double const speed_mm_s = magnitude(ego->live.body.velocity).numerical_value_in(mm / s);
            return speed_mm_s >= tutorial::k_speed_gate_min_mm_s;
        }
        return true;
    }
    switch (m_phase) {
        case Phase::k_name:
            return m_last_app_state.name_answered;
        case Phase::k_jump:
            return m_jumped;
        case Phase::k_ski:
            return m_ski_ticks >= tutorial::k_ski_ticks_to_advance;
        case Phase::k_fire:
            return m_fired;
        case Phase::k_blocks:
            return blockerGroupCleared(0);
        case Phase::k_shielded:
            return m_shielded_hit_landed || blockerGroupCleared(1);
        case Phase::k_disc:
            return blockerGroupCleared(1);
        case Phase::k_mixed:
            return m_mixed_hit_landed || blockerGroupCleared(2);
        case Phase::k_grenades:
            return blockerGroupCleared(2);
        case Phase::k_boss:
            return m_boss_dead;
        case Phase::k_view_3d:
            return m_last_app_state.view == TutorialViewKind::k_side_3d;
        case Phase::k_view_third:
            return m_last_app_state.view == TutorialViewKind::k_third;
        case Phase::k_view_first:
            return m_last_app_state.view == TutorialViewKind::k_first;
        case Phase::k_keys:
            return m_last_app_state.keys_configured;
        default:
            return false;
    }
}

void TutorialDirector::advancePhase() {
    using tutorial::Phase;
    m_dashed_this_phase = false;
    m_wall_ridden_this_phase = false;
    if (auto const spawn = m_course.respawn_after[static_cast<std::size_t>(m_phase)]) {
        m_respawn_spawn_zone = *spawn;
    }
    if (m_phase == Phase::k_p_exit) {
        m_completed = true;
        m_phase = Phase::k_done;
        queueEntryLines(m_phase);
        return;
    }
    m_phase = static_cast<Phase>(static_cast<std::uint8_t>(m_phase) + 1);
    queueEntryLines(m_phase);
    if (m_phase == Phase::k_fire || m_phase == Phase::k_disc || m_phase == Phase::k_boss) {
        m_pending_phase_entry = true;
    }
}

void TutorialDirector::afterTick(GameServer const& server, WorldStepEvents const& events) {
    using tutorial::Phase;
    WorldState const& state = server.state();
    std::optional<PlayerState> ego;
    for (PlayerState const& a : state.agents) {
        if (a.spawn.agent_id == 0) {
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
        double const ticks = m_respawn_delay_s * k_ticks_per_second;
        m_respawn_ticks_remaining = ticks > 0.0 ? static_cast<std::int64_t>(ticks + 0.5) : 0;
    }
    if (ego.has_value()) m_ego_dead = false;

    if (ego.has_value()) {
        if (m_prev_ego.has_value() && m_prev_ego->live.body.grounded && !ego->live.body.grounded) {
            double const vz = ego->live.body.velocity.z.numerical_value_in(mm / s);
            if (vz >= 3000.0) m_jumped = true;
        }
        if (ego->live.body.skiing) ++m_ski_ticks;
        if (m_phase == Phase::k_p_dash &&
            dashFlashActive(presentationOf(server.presentation(), ego->spawn.agent_id),
                            state.tick)) {
            m_dashed_this_phase = true;
        }
        if (m_phase == Phase::k_p_grind && ego->live.body.ski_locked) {
            m_wall_ridden_this_phase = true;
        }
        if (m_phase == Phase::k_gap) {
            if (ego->live.body.grounded && egoInZone(*ego, m_course.valley_zone)) {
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
        for (std::size_t g = 0; g < tutorial::k_blocker_group_count; ++g) {
            for (std::size_t i = 0; i < m_blocker_ids[g].size(); ++i) {
                if (d.deployable_id == m_blocker_ids[g][i]) m_blocker_destroyed[g][i] = true;
            }
        }
    }
    for (DeployableDamageEvent const& d : events.deployable_damage) {
        bool const in_group_1 =
            std::ranges::find(m_blocker_ids[1], d.deployable_id) != m_blocker_ids[1].end();
        bool const in_group_2 =
            std::ranges::find(m_blocker_ids[2], d.deployable_id) != m_blocker_ids[2].end();
        if (m_phase == Phase::k_shielded && in_group_1) m_shielded_hit_landed = true;
        if (m_phase == Phase::k_mixed && in_group_2) m_mixed_hit_landed = true;
    }

    if (phaseComplete(ego)) advancePhase();

    m_prev_ego = ego;
    rebuildView();
}

std::vector<std::string> TutorialDirector::takeTutorLines() {
    std::vector<std::string> lines = std::move(m_tutor_lines);
    m_tutor_lines.clear();
    return lines;
}

void TutorialDirector::rebuildView() {
    using tutorial::Phase;
    m_view.active = true;
    m_view.completed = m_completed;
    m_view.tasks.clear();
    std::uint8_t const first_task_index =
        m_completed ? 0 : static_cast<std::uint8_t>(tutorial::taskGroupStart(m_phase));
    std::uint8_t const last_task_index =
        m_completed ? static_cast<std::uint8_t>(tutorial::k_phase_count) - 2
                    : static_cast<std::uint8_t>(m_phase);
    m_view.tasks.reserve(static_cast<std::size_t>(last_task_index - first_task_index) + 1);
    for (std::uint8_t i = first_task_index; i <= last_task_index; ++i) {
        PhaseInfo const info = phaseInfo(static_cast<Phase>(i));
        ui::TutorialTask task;
        task.text = std::string(info.task_text);
        task.done = m_completed || static_cast<std::uint8_t>(m_phase) > i;
        task.active = !m_completed && static_cast<std::uint8_t>(m_phase) == i;
        m_view.tasks.push_back(std::move(task));
    }
    m_view.message = std::string(phaseInfo(m_phase).message);
    if (m_phase == Phase::k_gap && m_valley_hint_shown) {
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
    m_view.awaiting_keys = m_phase == Phase::k_keys;
    m_view.show_energy_bar = tutorial::energyBarVisibleForPhase(m_phase);
    m_view.show_health_bars = tutorial::healthBarsVisibleForPhase(m_phase);
    m_view.marker = std::nullopt;
    if (auto const zone_index = m_course.target_zone[static_cast<std::size_t>(m_phase)];
        zone_index.has_value() && !m_completed) {
        MapZone const& zone = m_map->zones[*zone_index];
        RegionAabbMm const box = planShapeAabbMm(zone.footprint, m_map->region_points);
        ZSpanMm const span = zone.z_span.value_or(ZSpanMm{});
        m_view.marker = ui::TutorialMarker{
            0.5 * (box.min_x_mm + box.max_x_mm), 0.5 * (box.min_y_mm + box.max_y_mm),
            0.5 * (span.min_mm + span.max_mm),   0.5 * (box.max_x_mm - box.min_x_mm),
            0.5 * (box.max_y_mm - box.min_y_mm), 0.5 * (span.max_mm - span.min_mm)};
    }
    m_view.popup = popupForPhase(m_phase, m_last_app_state.key_names);
}

}  // namespace unbound::app
