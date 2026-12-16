/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/tutorial/director.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/tutorial/steps.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/flag.hpp"

namespace unbound::tutorial {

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

/// \brief The arm's index in an inventory array.
constexpr auto k_arm_slot = static_cast<std::size_t>(InventorySlot::k_arm);

/// \brief How high above its booth zone's floor (z span min) a booth prop's centre sits, mm
///   (engineering choice: chest height).
constexpr double k_booth_prop_height_mm = 1200.0;

/// \brief How high above its glow zone's floor (z span min) a course glow disc's centre sits, mm
///   (engineering choice: clear of the floor so it does not z-fight).
constexpr double k_glow_disc_lift_mm = 50.0;

/// \brief The tutor line ensureFlagArm queues when it swaps the ego's arm.
constexpr std::string_view k_flag_arm_line =
    "Your arm can't hold a flag with that in it -- it is back to its default throw.";

/// \brief Simulation ticks per second the respawn delay is converted with.
constexpr double k_ticks_per_second = 100.0;

/// \brief Whole seconds in `duration` (truncated).
std::int64_t wholeSeconds(NanosecondI64 duration) {
    constexpr std::int64_t k_ns_per_second = 1'000'000'000;
    return duration.numerical_value_in(ns) / k_ns_per_second;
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

/// \brief The popup of kind `kind`, numbers formatted from the constants and keys substituted
///   from `key_names`.
ui::TutorialPopup popupFor(ui::TutorialPopupKind kind, ui::TutorialKeyNames const& key_names) {
    std::string title;
    std::string body;
    switch (kind) {
        case ui::TutorialPopupKind::k_shield:
            title = "SHIELDS";
            body = replaceAll(
                "Your shield takes damage first. It starts to regenerate after {S} s without being "
                "hit; hitpoints never come back. Your disc launcher on {slot2} hits much harder "
                "than the pistol. Weapons you are not holding reload slower, and switching is "
                "instant, so keep both loaded.",
                "{S}", std::to_string(wholeSeconds(k_shield_regen_delay)));
            break;
        case ui::TutorialPopupKind::k_grenades:
            title = "GRENADES";
            body =
                "Your suit's arm throws grenades. Hold {throw} to charge, release to throw. You "
                "carry {N}; they regrow one at a time, {R} s each.";
            body = replaceAll(
                std::move(body), "{N}",
                std::to_string(static_cast<int>(suit::describe(suit::SuitType::k_light).grenades)));
            body = replaceAll(std::move(body), "{R}",
                              std::to_string(wholeSeconds(k_grenade_reload_ns)));
            break;
        case ui::TutorialPopupKind::k_shock_payload:
            title = "SHOCK";
            body =
                "Shock weapons -- the shock baton, shock grenades and shock mines -- overcharge "
                "whoever they hit for {S} s: no energy regeneration and no arm, and the hit costs "
                "them {P} % of their energy as armour. An overcharged flag carrier drops the flag "
                "where they are, without a push.";
            body =
                replaceAll(std::move(body), "{S}", std::to_string(wholeSeconds(k_overcharge_ns)));
            body = replaceAll(std::move(body), "{P}",
                              std::to_string(k_shock_damage_percent_of_energy));
            break;
        case ui::TutorialPopupKind::k_impulse_payload:
            title = "IMPULSE";
            body =
                "Impulse rounds do less damage than explosive ones but push much harder: move "
                "enemies around, or yourself. A direct hit with a thrown impulse grenade or mine "
                "knocks a carried flag loose and sends it flying.";
            break;
        case ui::TutorialPopupKind::k_protector:
            title = "PROTECTOR";
            body =
                "The protector turret shoots down slow enemy rounds near it: grenades, discs, "
                "mortar shells. It takes every grenade slot, so only the heavy suit carries one; "
                "set it down with {throw}. Stepping onto this booth makes the heavy target bot set "
                "down its own -- see what still gets through.";
            break;
        case ui::TutorialPopupKind::k_marker: {
            title = "MARKER";
            double const range_m = extension<weapon::Marker>(weapon::WeaponType::k_marker)
                                       ->range.numerical_value_in(m);
            body = replaceAll(
                "The marker turret locks its laser on the nearest enemy it can see within {R} m "
                "and keeps them marked, so your whole team sees where they are. Set it down with "
                "{throw}.",
                "{R}", std::to_string(static_cast<std::int64_t>(range_m)));
            break;
        }
        case ui::TutorialPopupKind::k_arm_weapons:
            title = "ARM WEAPONS";
            body =
                "The rail gun, the grappling hook and the guns along the west wall replace your "
                "grenade arm, and an arm holding one cannot carry a flag. When you head into the "
                "tunnel to the volcano, your arm goes back to grenades.";
            break;
        case ui::TutorialPopupKind::k_boom_blaster: {
            title = "BOOM BLASTER";
            double const range_m = extension<weapon::Shockwave>(weapon::WeaponType::k_boom_blaster)
                                       ->range.numerical_value_in(m);
            body = replaceAll(
                "The boom blaster fires a wave of pure force that grows as it flies, out to {R} m. "
                "It throws enemies, flags and rounds around and does next to no damage. Shoot the "
                "floor right at your feet to boom-jump.",
                "{R}", std::to_string(static_cast<std::int64_t>(range_m)));
            break;
        }
        case ui::TutorialPopupKind::k_laser_aim:
            title = "TARGETING LASER";
            body =
                "Shoulder weapons (your large weapon and your utility arm's weapon) start "
                "unguided: they fire along your crosshair. Press {laser} to switch them to "
                "guided: the targeting laser comes on, and once it has warmed up, arcing rounds "
                "like mortar shells land on its dot. Press it again to switch back. With any "
                "other weapon in hand, {laser} works your wrist laser: it marks enemies for your "
                "team.";
            break;
        case ui::TutorialPopupKind::k_map_screen:
            title = "MAP SCREEN";
            body = std::string(step(Phase::k_map).message);
            break;
        case ui::TutorialPopupKind::k_loadout_screen:
            title = "LOADOUT SCREEN";
            body = std::string(step(Phase::k_loadout).message);
            break;
        case ui::TutorialPopupKind::k_complete:
            title = "TUTORIAL COMPLETE";
            body =
                "You brought the flag home -- free play is unlocked. Roam on to keep practising on "
                "this map, or quit the game. Quit is also in the Escape menu.";
            break;
    }
    return ui::TutorialPopup{kind, std::move(title), ui::substituteKeyNames(body, key_names)};
}

/// \brief How far from the heavy bot's anchor toward +x it places its protector, mm.
constexpr std::int64_t k_protector_offset_mm = 3000;

/// \brief The tutorial spawn hold as a duration.
NanosecondI64 tutorialSpawnHold() {
    constexpr double k_ns_per_second = 1e9;
    return std::llround(k_tutorial_spawn_hold_s * k_ns_per_second) * ns;
}

/// \brief The point of `map`'s top terrain layer at (x_mm, y_mm), rounded to whole mm: the floor
///   under a roof, where makeSpawnState would stand a body on the roof.
Vec3Point<ExactLength> surfacePoint(GameMap const& map, double x_mm, double y_mm) {
    double const z_mm = layerSurfaceAt(map, map.layers.size() - 1, x_mm * mm, y_mm * mm)
                            .height_mm.numerical_value_in(mm);
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

/// \brief The agent with id `id` in `state`, or null.
PlayerState const* agentById(WorldState const& state, std::uint64_t id) {
    for (PlayerState const& a : state.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

/// \brief An opaque roster colour from 0-255 channels.
constexpr Color rosterColor(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
    return Color{red, green, blue, 255};
}

}  // namespace

TutorialDirector::TutorialDirector(double respawn_delay_s, GameMap const* map)
    : m_respawn_delay_s(respawn_delay_s), m_map(map), m_course(resolveCourseMap(*map)) {
    m_respawn_spawn_zone = m_course.start_spawn;
    m_booth_inside.assign(booths().size(), false);
    if (step(m_phase).popup.has_value()) raisePopup(*step(m_phase).popup);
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

void TutorialDirector::removeBlock(GameServer& server, std::size_t group, std::size_t index) {
    if (m_blocker_destroyed[group][index]) return;
    (void)server.removeDeployable(m_blocker_ids[group][index]);
    m_blocker_destroyed[group][index] = true;
}

void TutorialDirector::applyPhaseEntry(GameServer& server) {
    Step const& row = step(m_phase);
    switch (row.entry) {
        case EntryEffect::k_none:
            break;
        case EntryEffect::k_grant_weapons:
            (void)server.setAgentWeapons(0, row.weapons, row.spawn_slot);
            (void)server.setAgentArm(0, row.weapons[k_arm_slot]);
            break;
        case EntryEffect::k_open_group:
            for (std::size_t i = 0; i < m_blocker_ids[row.blocker_group].size(); ++i) {
                removeBlock(server, row.blocker_group, i);
            }
            break;
        case EntryEffect::k_spawn_bots:
            spawnBots(server);
            break;
        case EntryEffect::k_spawn_boss: {
            RegionPoint const anchor = planShapeAnchorMm(
                m_map->spawn_zones[m_course.boss_spawn].footprint, m_map->region_points);
            PlayerState const boss =
                makeSpawnState(*m_map, anchor.x_mm, anchor.y_mm, bossLoadout(), 0 * ns);
            (void)server.assignTeam(k_boss_agent_id, k_core_team);
            server.resetAgent(k_boss_agent_id, boss);
            m_boss_spawned = true;
            m_boss_dead = false;
            m_boss_script = BossScript{};
            break;
        }
    }
}

void TutorialDirector::spawnBot(GameServer& server, std::size_t bot) {
    ScriptedAgent const& agent = k_scripted_agents[bot + 1];
    BotRecord& record = m_bots[bot];
    PlayerState const spawn = makeSpawnStateOnSurface(
        static_cast<double>(toMillimeters(record.anchor.x)),
        static_cast<double>(toMillimeters(record.anchor.y)),
        static_cast<double>(toMillimeters(record.anchor.z)) - k_spawn_height_above_ground_mm,
        agent.loadout, tutorialSpawnHold());
    server.resetAgent(agent.id, spawn);
    record.alive = true;
    record.respawn_ticks_remaining = 0;
    if (agent.loadout.suit == suit::SuitType::k_heavy) m_hover_script = HoverScript{};
    if (agent.loadout.suit == suit::SuitType::k_light) {
        std::size_t const light = bot - 3;
        m_ring_script.targets[light] = static_cast<std::uint8_t>(2 * light);
    }
}

void TutorialDirector::spawnBots(GameServer& server) {
    auto const anchor_of = [&](std::size_t zone) {
        RegionPoint const c = planShapeAnchorMm(m_map->zones[zone].footprint, m_map->region_points);
        return surfacePoint(*m_map, c.x_mm, c.y_mm);
    };
    m_bots[0].anchor = anchor_of(m_course.bot_heavy);
    m_bots[1].anchor = anchor_of(m_course.bot_medium_a);
    m_bots[2].anchor = anchor_of(m_course.bot_medium_b);
    m_ring_centre = anchor_of(m_course.bot_ring);
    for (std::size_t light = 0; light < 3; ++light) {
        Vec3Point<ExactLength> const p =
            ringPoint(m_ring_centre, static_cast<std::uint8_t>(2 * light));
        m_bots[3 + light].anchor = surfacePoint(*m_map, static_cast<double>(toMillimeters(p.x)),
                                                static_cast<double>(toMillimeters(p.y)));
    }
    m_pair_script = PairScript{};
    m_ring_script = makeRingScript();
    for (std::size_t bot = 0; bot < k_bot_count; ++bot) {
        (void)server.assignTeam(k_scripted_agents[bot + 1].id, k_core_team);
        m_bots[bot].destroyed_once = false;
        spawnBot(server, bot);
    }
    m_bots_spawned = true;
}

void TutorialDirector::driveBots(GameServer& server) {
    if (!m_bots_spawned) return;
    for (std::size_t bot = 0; bot < k_bot_count; ++bot) {
        BotRecord& record = m_bots[bot];
        if (record.alive) continue;
        if (record.respawn_ticks_remaining > 0) --record.respawn_ticks_remaining;
        if (record.respawn_ticks_remaining <= 0) spawnBot(server, bot);
    }
    WorldState const& state = server.state();
    std::array<PlayerState const*, k_bot_count> live{};
    for (std::size_t bot = 0; bot < k_bot_count; ++bot) {
        if (m_bots[bot].alive) live[bot] = agentById(state, k_scripted_agents[bot + 1].id);
    }
    if (live[0] != nullptr) {
        Vec3Point<ExactLength> const target =
            m_bots[0].anchor + Vec3<ExactLength>{exactLengthFromMm(k_protector_offset_mm),
                                                 exactLengthFromMm(0), exactLengthFromMm(0)};
        server.setInput(k_scripted_agents[1].id, hoverInput(*live[0], m_bots[0].anchor, target,
                                                            state.tick, &m_hover_script));
    }
    std::array<PlayerInputState, 2> const pair = pairInputs(
        live[1], live[2], m_bots[1].anchor, m_bots[2].anchor, state.tick, &m_pair_script);
    for (std::size_t i = 0; i < 2; ++i) {
        if (live[1 + i] != nullptr) server.setInput(k_scripted_agents[2 + i].id, pair[i]);
    }
    std::array<PlayerInputState, 3> const ring =
        ringInputs({live[3], live[4], live[5]}, m_ring_centre, state.tick, &m_ring_script);
    for (std::size_t i = 0; i < 3; ++i) {
        if (live[3 + i] != nullptr) server.setInput(k_scripted_agents[4 + i].id, ring[i]);
    }
}

TutorialDirector::RespawnTools TutorialDirector::respawnTools() const {
    if (m_respawn_tools.has_value()) return *m_respawn_tools;
    Step const& row = step(m_phase);
    return RespawnTools{row.weapons, row.spawn_slot, false};
}

bool TutorialDirector::boothLive(std::size_t booth_index, suit::SuitType suit) const {
    if (!m_completed &&
        static_cast<std::uint8_t>(m_phase) < static_cast<std::uint8_t>(Phase::k_booths)) {
        return false;
    }
    Booth const& b = booths()[booth_index];
    return !(b.kind == BoothKind::k_suit && b.suit == suit::SuitType::k_light &&
             suit == suit::SuitType::k_light);
}

void TutorialDirector::applyBooths(GameServer& server) {
    std::vector<std::size_t> const queue = std::move(m_booth_queue);
    m_booth_queue.clear();
    for (std::size_t const index : queue) {
        PlayerState const* ego = nullptr;
        for (PlayerState const& a : server.state().agents) {
            if (a.spawn.agent_id == 0) ego = &a;
        }
        if (ego == nullptr) return;
        auto const arm_entry = [](PlayerState const& agent) {
            return agent.spawn.arm_weapon == weapon::k_default_arm_throw
                       ? weapon::WeaponType::k_none
                       : agent.spawn.arm_weapon;
        };
        std::array<weapon::WeaponType, k_inventory_slot_count> set = ego->spawn.loadout.weapons;
        set[k_arm_slot] = arm_entry(*ego);
        std::uint8_t const slot = ego->live.slots.current;
        suit::SuitType const suit = ego->spawn.suit_type;
        Booth const& booth = booths()[index];
        bool applied = false;
        if (booth.kind != BoothKind::k_suit) {
            BoothResult const result = boothEquip(booth, suit, set, slot);
            if (result.refusal == BoothRefusal::k_needs_medium) {
                m_tutor_lines.push_back("The " + std::string(suit::name(suit)) +
                                        " suit has no place for a medium weapon. Take the medium "
                                        "armour on this floor first.");
            } else if (result.refusal == BoothRefusal::k_needs_heavy) {
                m_tutor_lines.push_back(
                    booth.weapon == weapon::WeaponType::k_protector
                        ? "Only the heavy suit carries the protector. The heavy armour is on the "
                          "large-weapons floor."
                        : "Only the heavy suit carries large weapons. The heavy armour is on this "
                          "floor.");
            } else if (booth.kind == BoothKind::k_arm_weapon ||
                       weapon::category(booth.weapon) == weapon::WeaponCategoryType::k_arm) {
                if (slot == k_arm_slot) {
                    (void)server.setAgentWeapons(0, ego->spawn.loadout.weapons,
                                                 defaultSpawnSlot(ego->spawn.loadout.weapons));
                }
                applied = server.setAgentArm(0, booth.weapon);
            } else {
                std::array<weapon::WeaponType, k_inventory_slot_count> next = result.weapons;
                next[k_arm_slot] = ego->spawn.loadout.weapons[k_arm_slot];
                applied = server.setAgentWeapons(0, next, result.current_slot);
            }
        } else {
            BoothResult const result = suitSwapWeapons(set, booth.suit, slot);
            applied = server.setAgentSuit(0, booth.suit, result.weapons, result.current_slot);
        }
        if (!applied) continue;
        m_booth_used = true;
        if (std::optional<ui::TutorialPopupKind> const kind = boothPopup(booth)) raisePopup(*kind);
        if (boothRaisesLaserPopup(booth)) raisePopup(ui::TutorialPopupKind::k_laser_aim);
        for (PlayerState const& a : server.state().agents) {
            if (a.spawn.agent_id != 0) continue;
            std::array<weapon::WeaponType, k_inventory_slot_count> tools = a.spawn.loadout.weapons;
            tools[k_arm_slot] = arm_entry(a);
            std::uint8_t const current = a.live.slots.current;
            m_respawn_suit = a.spawn.suit_type;
            m_respawn_tools = RespawnTools{
                tools, current == k_arm_slot ? defaultSpawnSlot(tools) : current, true};
        }
    }
}

bool TutorialDirector::loadoutGateOpen() const {
    return m_completed || (unlocksAt(m_phase) & unlockBit(Unlock::k_loadout_screen)) != 0;
}

void TutorialDirector::notePick(double x_mm, double y_mm, Loadout const& loadout) {
    for (std::size_t i = 0; i < m_pickable_spawn_zones.size(); ++i) {
        std::size_t const spawn_zone = m_pickable_spawn_zones[i];
        if (!pointInOrOnPlanShape(*m_map, m_map->spawn_zones[spawn_zone].footprint, x_mm, y_mm)) {
            continue;
        }
        m_respawn_spawn_zone = spawn_zone;
        m_respawn_suit = loadout.suit;
        if (loadoutGateOpen()) {
            m_respawn_tools =
                RespawnTools{loadout.weapons, defaultSpawnSlot(loadout.weapons), true};
        } else {
            Step const& row =
                step(static_cast<Phase>(static_cast<std::uint8_t>(m_pickable_unlocked_by[i]) + 1));
            m_respawn_tools = RespawnTools{row.weapons, row.spawn_slot, false};
        }
        m_spawn_picked = true;
        return;
    }
}

void TutorialDirector::ensureFlagArm(GameServer& server) {
    if (m_completed ||
        (m_phase != Phase::k_volcano && m_phase != Phase::k_grab && m_phase != Phase::k_capture)) {
        return;
    }
    if (m_respawn_tools.has_value()) {
        weapon::WeaponType& stored = m_respawn_tools->weapons[k_arm_slot];
        if (stored != weapon::WeaponType::k_none &&
            !game::armCanHandleFlag(game::armItemForWeapon(stored))) {
            stored = weapon::WeaponType::k_none;
        }
    }
    PlayerState const* const ego = agentById(server.state(), 0);
    if (ego == nullptr || game::armCanHandleFlag(ego->live.arm.item)) return;
    if (ego->live.slots.current == k_arm_slot) {
        std::array<weapon::WeaponType, k_inventory_slot_count> const weapons =
            ego->spawn.loadout.weapons;
        (void)server.setAgentWeapons(0, weapons, defaultSpawnSlot(weapons));
    }
    if (server.setAgentArm(0, weapon::WeaponType::k_none) && !m_flag_arm_line_shown) {
        m_flag_arm_line_shown = true;
        m_tutor_lines.emplace_back(k_flag_arm_line);
    }
}

void TutorialDirector::spawnEgo(GameServer& server, PlayerState const& spawn) {
    RespawnTools const tools = respawnTools();
    server.resetAgent(0, spawn);
    (void)server.setAgentWeapons(0, tools.weapons, tools.spawn_slot);
    (void)server.setAgentArm(0, tools.weapons[k_arm_slot]);
    m_technique_latch = false;
    m_grounded_outside_ticks = 0;
    m_booth_inside.assign(booths().size(), false);
    ++m_respawn_generation;
    m_respawn_yaw = std::nullopt;
    std::optional<std::size_t> const face =
        m_completed ? std::nullopt : m_course.face_zone[static_cast<std::size_t>(m_phase)];
    if (!face.has_value()) return;
    RegionPoint const anchor =
        planShapeAnchorMm(m_map->spawn_zones[m_respawn_spawn_zone].footprint, m_map->region_points);
    RegionAabbMm const box = planShapeAabbMm(m_map->zones[*face].footprint, m_map->region_points);
    double const dx = 0.5 * (box.min_x_mm + box.max_x_mm) - anchor.x_mm;
    double const dy = 0.5 * (box.min_y_mm + box.max_y_mm) - anchor.y_mm;
    if (std::hypot(dx, dy) >= k_respawn_face_min_mm) m_respawn_yaw = std::atan2(dy, dx);
}

void TutorialDirector::queueEntryLines(Phase phase) {
    auto const index = static_cast<std::size_t>(phase);
    if (index > 0 && k_steps[index - 1].rule == CompletionRule::k_name_answered) {
        std::string const name =
            m_last_app_state.player_name.empty() ? "friend" : m_last_app_state.player_name;
        m_tutor_lines.push_back("Nice to meet you, " + name + "!");
    }
    if (step(phase).rule == CompletionRule::k_name_answered) return;
    m_tutor_lines.push_back(
        ui::substituteKeyNames(step(phase).message, m_last_app_state.key_names));
}

void TutorialDirector::raisePopup(ui::TutorialPopupKind kind) {
    auto const index = static_cast<std::size_t>(kind);
    if (m_popup_raised[index]) return;
    m_popup_raised[index] = true;
    m_popup_queue.push_back(kind);
}

void TutorialDirector::beforeTick(GameServer& server, TutorialAppState const& app_state) {
    std::erase_if(m_popup_queue, [&](ui::TutorialPopupKind kind) {
        return app_state.popups_dismissed[static_cast<std::size_t>(kind)];
    });
    m_last_app_state = app_state;
    if (!m_started) {
        m_started = true;
        server.assignSpectator(k_tutor_agent_id);
        (void)server.assignTeam(0, k_deep_team);
        PlayerState const spawn =
            spawnBodyAtAnchor(Loadout{m_respawn_suit, respawnTools().weapons}, 0 * ns);
        spawnEgo(server, spawn);
        for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
            MapZone const& zone = m_map->zones[m_course.blocker_zone[g]];
            RegionAabbMm const box = planShapeAabbMm(zone.footprint, m_map->region_points);
            for (DeployableState const& d :
                 blockerDeployables(g, box, zone.z_span.value_or(ZSpanMm{}))) {
                m_blocker_ids[g].push_back(server.addDeployable(d));
                m_blocker_destroyed[g].push_back(false);
            }
        }
        queueEntryLines(m_phase);
    }
    if (m_owners_dirty) {
        (void)server.setZoneOwners(pickableZoneOwners(*m_map, m_pickable_spawn_zones));
        m_owners_dirty = false;
    }
    for (auto const& [group, index] : m_melee_removals) removeBlock(server, group, index);
    m_melee_removals.clear();
    if (m_pending_phase_entry) {
        applyPhaseEntry(server);
        m_pending_phase_entry = false;
    }
    if (app_state.loadout_picks != m_loadout_picks_seen) {
        m_loadout_picks_seen = app_state.loadout_picks;
        if (loadoutGateOpen()) {
            m_respawn_suit = app_state.pending_loadout.suit;
            m_respawn_tools =
                RespawnTools{app_state.pending_loadout.weapons,
                             defaultSpawnSlot(app_state.pending_loadout.weapons), true};
        }
    }
    if (m_ego_dead) {
        if (m_respawn_ticks_remaining > 0) --m_respawn_ticks_remaining;
        if (m_respawn_ticks_remaining <= 0) {
            PlayerState const spawn =
                spawnBodyAtAnchor(Loadout{m_respawn_suit, respawnTools().weapons}, 0 * ns);
            spawnEgo(server, spawn);
            m_ego_dead = false;
        }
    }
    applyBooths(server);
    ensureFlagArm(server);
    driveBots(server);
    if (m_boss_spawned && !m_boss_dead) {
        WorldState const& state = server.state();
        PlayerState const* boss = nullptr;
        PlayerState const* ego = nullptr;
        for (PlayerState const& a : state.agents) {
            if (a.spawn.agent_id == k_boss_agent_id) boss = &a;
            if (a.spawn.agent_id == 0) ego = &a;
        }
        if (boss != nullptr) {
            std::optional<Vec3Point<ExactLength>> target;
            if (ego != nullptr) target = ego->live.body.position;
            server.setInput(k_boss_agent_id, bossInput(*boss, target, state.tick, &m_boss_script));
        }
    }
}

bool TutorialDirector::phaseComplete(std::optional<PlayerState> const& ego) const {
    Step const& row = step(m_phase);
    auto const in_target_zone = [&] {
        auto const zone = m_course.target_zone[static_cast<std::size_t>(m_phase)];
        return ego.has_value() && zone.has_value() && egoInZone(*ego, *zone);
    };
    switch (row.rule) {
        case CompletionRule::k_never:
            return false;
        case CompletionRule::k_name_answered:
            return m_last_app_state.name_answered;
        case CompletionRule::k_in_zone:
            return in_target_zone();
        case CompletionRule::k_in_zone_after_wall_ride:
        case CompletionRule::k_in_zone_after_blast_jump:
        case CompletionRule::k_in_zone_after_rubber_bounce:
        case CompletionRule::k_in_zone_after_grapple:
        case CompletionRule::k_in_zone_after_dash:
            return in_target_zone() && m_technique_latch;
        case CompletionRule::k_jumped:
            return m_jumped;
        case CompletionRule::k_ski_ticks:
            return m_ski_ticks >= k_ski_ticks_to_advance;
        case CompletionRule::k_fired:
            return m_fired;
        case CompletionRule::k_group_cleared:
        case CompletionRule::k_group_meleed:
            return blockerGroupCleared(row.blocker_group);
        case CompletionRule::k_group_hit_or_cleared:
            return m_group_hit_this_phase || blockerGroupCleared(row.blocker_group);
        case CompletionRule::k_boss_dead:
            return m_boss_dead;
        case CompletionRule::k_view_not_side_2d:
            return m_last_app_state.view != TutorialViewKind::k_side_2d;
        case CompletionRule::k_view_third: {
            std::uint8_t enabled = 0;
            for (std::size_t port = 0; port < 3; ++port) {
                if (m_last_app_state.third_ports_enabled[port]) enabled |= 1U << port;
            }
            return (m_third_ports_seen & enabled) == enabled;
        }
        case CompletionRule::k_view_first:
            return m_last_app_state.view == TutorialViewKind::k_first;
        case CompletionRule::k_loadout_visited:
            return m_last_app_state.loadout_screen_visited;
        case CompletionRule::k_spawn_picked:
            return m_spawn_picked;
        case CompletionRule::k_booth_used:
            return m_booth_used;
        case CompletionRule::k_bots_destroyed:
            return m_bots_spawned &&
                   std::ranges::all_of(m_bots, [](BotRecord const& b) { return b.destroyed_once; });
        case CompletionRule::k_flag_grabbed:
            return m_flag_grabbed;
        case CompletionRule::k_flag_captured:
            return m_flag_captured;
    }
    return false;
}

void TutorialDirector::advancePhase() {
    m_technique_latch = false;
    m_grounded_outside_ticks = 0;
    m_third_ports_seen = 0;
    m_row_hint_shown = false;
    m_group_hit_this_phase = false;
    m_spawn_picked = false;
    m_booth_used = false;
    m_flag_grabbed = false;
    m_flag_captured = false;
    m_flag_arm_line_shown = false;
    if (auto const spawn = m_course.respawn_after[static_cast<std::size_t>(m_phase)]) {
        m_respawn_spawn_zone = *spawn;
        if (!m_respawn_tools.has_value() || !m_respawn_tools->keep_on_anchor_move) {
            m_respawn_tools = std::nullopt;
        }
        if (step(m_phase).pickable) {
            auto const at = std::ranges::lower_bound(m_pickable_spawn_zones, *spawn);
            if (at == m_pickable_spawn_zones.end() || *at != *spawn) {
                auto const offset = at - m_pickable_spawn_zones.begin();
                m_pickable_spawn_zones.insert(at, *spawn);
                m_pickable_unlocked_by.insert(m_pickable_unlocked_by.begin() + offset, m_phase);
                m_owners_dirty = true;
            }
        }
    }
    m_phase = static_cast<Phase>(static_cast<std::uint8_t>(m_phase) + 1);
    if (m_phase == Phase::k_done) m_completed = true;
    queueEntryLines(m_phase);
    if (step(m_phase).popup.has_value()) raisePopup(*step(m_phase).popup);
    if (step(m_phase).entry != EntryEffect::k_none) m_pending_phase_entry = true;
}

void TutorialDirector::afterTick(GameServer const& server, WorldStepEvents const& events) {
    WorldState const& state = server.state();
    Step const& row = step(m_phase);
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
        if (d.victim == k_boss_agent_id) m_boss_dead = true;
    }
    if (m_bots_spawned) {
        for (std::size_t bot = 0; bot < k_bot_count; ++bot) {
            BotRecord& record = m_bots[bot];
            std::uint64_t const id = k_scripted_agents[bot + 1].id;
            bool const died = std::ranges::any_of(
                events.deaths, [id](DeathEvent const& d) { return d.victim == id; });
            if (!record.alive || (!died && agentById(state, id) != nullptr)) continue;
            record.alive = false;
            record.destroyed_once = true;
            record.respawn_ticks_remaining = std::llround(k_bot_respawn_s * k_ticks_per_second);
        }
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
        if (isTechniqueRule(row.rule)) {
            auto const zone = m_course.target_zone[static_cast<std::size_t>(m_phase)];
            bool const in_target = zone.has_value() && egoInZone(*ego, *zone);
            bool const grounded = ego->live.body.grounded;
            bool const dash_rule = row.rule == CompletionRule::k_in_zone_after_dash;
            bool const used = techniqueUsed(row.rule, m_prev_ego, *ego, events.damage,
                                            state.rubber_patches, state.tick) &&
                              (!dash_rule || egoInZone(*ego, m_course.pipe_hole_zone));
            if (used) {
                m_grounded_outside_ticks = 0;
            } else if (grounded && !in_target) {
                ++m_grounded_outside_ticks;
            } else {
                m_grounded_outside_ticks = 0;
            }
            m_technique_latch = nextTechniqueLatch(
                m_technique_latch, used,
                !dash_rule && m_grounded_outside_ticks >= k_technique_clear_ground_ticks);
            if (grounded && in_target && !m_technique_latch) m_row_hint_shown = true;
        }
        if (m_phase == Phase::k_leg_c && ego->live.body.grounded &&
            egoInZone(*ego, m_course.bowl_zone) &&
            static_cast<double>(ego->live.vitals.energy) <=
                k_bowl_hint_energy_fraction *
                    static_cast<double>(suit::describe(ego->spawn.suit_type).energy)) {
            m_row_hint_shown = true;
        }
        if (m_phase == Phase::k_gap) {
            if (ego->live.body.grounded && egoInZone(*ego, m_course.valley_zone)) {
                ++m_valley_grounded_ticks;
                if (m_valley_grounded_ticks >= k_valley_stuck_ticks) m_valley_hint_shown = true;
            } else {
                m_valley_grounded_ticks = 0;
            }
        }
    }

    for (FireEvent const& f : events.fires) {
        if (f.owner == 0) m_fired = true;
    }
    if (row.rule == CompletionRule::k_flag_grabbed &&
        std::ranges::any_of(state.flags, [](FlagState const& f) {
            return f.spawn.team_id == k_core_team && f.live.phase == FlagPhase::k_carried &&
                   f.live.holder == 0;
        })) {
        m_flag_grabbed = true;
    }
    for (FlagEvent const& f : events.flags) {
        if (f.agent != 0) continue;
        if (row.rule == CompletionRule::k_flag_grabbed && f.kind == FlagEventKind::k_grabbed &&
            f.flag_team == k_core_team) {
            m_flag_grabbed = true;
        }
        if (row.rule == CompletionRule::k_flag_captured && f.kind == FlagEventKind::k_captured) {
            m_flag_captured = true;
        }
    }
    for (DeployableDestroyedEvent const& d : events.deployable_destroyed) {
        for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
            for (std::size_t i = 0; i < m_blocker_ids[g].size(); ++i) {
                if (d.deployable_id == m_blocker_ids[g][i]) m_blocker_destroyed[g][i] = true;
            }
        }
    }
    if (row.rule == CompletionRule::k_group_hit_or_cleared) {
        std::vector<std::uint64_t> const& group_ids = m_blocker_ids[row.blocker_group];
        for (DeployableDamageEvent const& d : events.deployable_damage) {
            if (std::ranges::find(group_ids, d.deployable_id) != group_ids.end()) {
                m_group_hit_this_phase = true;
            }
        }
    }

    if (row.rule == CompletionRule::k_group_meleed && ego.has_value()) {
        std::size_t const group = row.blocker_group;
        for (MeleeSwingEvent const& swing : events.melee_swings) {
            if (swing.owner != 0) continue;
            for (DeployableState const& d : state.deployables) {
                for (std::size_t i = 0; i < m_blocker_ids[group].size(); ++i) {
                    if (d.spawn.id != m_blocker_ids[group][i] || m_blocker_destroyed[group][i]) {
                        continue;
                    }
                    if (meleeReachesBlock(swing, ego->spawn.suit_type, row.weapons[0], d)) {
                        m_melee_removals.emplace_back(group, i);
                    }
                }
            }
        }
    }

    if (ego.has_value()) {
        for (std::size_t b = 0; b < booths().size(); ++b) {
            bool const inside =
                boothLive(b, ego->spawn.suit_type) && egoInZone(*ego, m_course.booth_zone[b]);
            if (inside && !m_booth_inside[b]) {
                m_booth_queue.push_back(b);
                if (booths()[b].kind == BoothKind::k_weapon &&
                    booths()[b].weapon == weapon::WeaponType::k_protector && m_bots[0].alive) {
                    m_hover_script.protector_pending = true;
                }
            }
            m_booth_inside[b] = inside;
        }
    }

    if (row.rule == CompletionRule::k_view_third &&
        m_last_app_state.view == TutorialViewKind::k_third && m_last_app_state.third_port >= 1 &&
        m_last_app_state.third_port <= 3) {
        m_third_ports_seen |= static_cast<std::uint8_t>(1U << (m_last_app_state.third_port - 1));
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

std::vector<AgentIdentity> TutorialDirector::rosterIdentities() const {
    std::vector<AgentIdentity> out = {
        AgentIdentity{.agent_id = k_tutor_agent_id,
                      .name = "unbound-tutor",
                      .body_color = rosterColor(200, 200, 200),
                      .effect_color = rosterColor(200, 200, 200)},
    };
    for (ScriptedAgent const& agent : k_scripted_agents) {
        out.push_back(AgentIdentity{.agent_id = agent.id,
                                    .name = std::string(agent.name),
                                    .body_color = rosterColor(200, 40, 40),
                                    .effect_color = rosterColor(255, 90, 60)});
    }
    return out;
}

void TutorialDirector::rebuildView() {
    Step const& row = step(m_phase);
    m_view.active = true;
    m_view.completed = m_completed;
    m_view.respawn_generation = m_respawn_generation;
    m_view.respawn_yaw_rad = m_respawn_yaw;
    m_view.tasks.clear();
    std::uint8_t const first_task_index =
        m_completed ? 0 : static_cast<std::uint8_t>(taskGroupStart(m_phase));
    std::uint8_t const last_task_index = m_completed ? static_cast<std::uint8_t>(k_phase_count) - 2
                                                     : static_cast<std::uint8_t>(m_phase);
    m_view.tasks.reserve(static_cast<std::size_t>(last_task_index - first_task_index) + 1);
    for (std::uint8_t i = first_task_index; i <= last_task_index; ++i) {
        ui::TutorialTask task;
        task.text = std::string(k_steps[i].task);
        task.done = m_completed || static_cast<std::uint8_t>(m_phase) > i;
        task.active = !m_completed && static_cast<std::uint8_t>(m_phase) == i;
        m_view.tasks.push_back(std::move(task));
    }
    m_view.message = std::string(row.message);
    if (m_row_hint_shown && !row.hint.empty()) {
        m_view.hint = std::string(row.hint);
    } else if (m_phase == Phase::k_gap && m_valley_hint_shown) {
        m_view.hint = "You are in the valley. Press {respawn} to respawn on the roof.";
    } else if (static_cast<std::uint8_t>(m_phase) >= static_cast<std::uint8_t>(Phase::k_gap)) {
        m_view.hint = "Stuck? {respawn} restarts the section.";
    } else {
        m_view.hint.clear();
    }
    UnlockSet const unlocks = m_completed ? k_all_unlocks : unlocksAt(m_phase);
    auto const has = [unlocks](Unlock u) { return (unlocks & unlockBit(u)) != 0; };
    m_view.gates = gatesFor(unlocks);
    m_view.hide_melee = !has(Unlock::k_melee_row);
    m_view.hide_arm = !has(Unlock::k_arm_row);
    m_view.awaiting_name = row.rule == CompletionRule::k_name_answered;
    m_view.show_energy_bar = has(Unlock::k_energy_bar);
    m_view.show_health_bars = has(Unlock::k_health_bars);
    m_view.show_teams = has(Unlock::k_teams);
    m_view.show_flags = has(Unlock::k_flags);
    m_view.lit_sign =
        m_completed ? std::nullopt : m_course.lit_sign[static_cast<std::size_t>(m_phase)];
    m_view.done_signs.clear();
    std::size_t const done_rows =
        m_completed ? m_course.lit_sign.size() : static_cast<std::size_t>(m_phase);
    for (std::size_t p = 0; p < done_rows; ++p) {
        if (m_course.lit_sign[p].has_value() && m_course.lit_sign[p] != m_view.lit_sign) {
            m_view.done_signs.push_back(*m_course.lit_sign[p]);
        }
    }
    std::ranges::sort(m_view.done_signs);
    auto const duplicates = std::ranges::unique(m_view.done_signs);
    m_view.done_signs.erase(duplicates.begin(), duplicates.end());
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
    m_view.props.clear();
    suit::SuitType const ego_suit =
        m_prev_ego.has_value() ? m_prev_ego->spawn.suit_type : m_respawn_suit;
    for (std::size_t b = 0; b < booths().size(); ++b) {
        if (!boothLive(b, ego_suit)) continue;
        MapZone const& zone = m_map->zones[m_course.booth_zone[b]];
        RegionAabbMm const box = planShapeAabbMm(zone.footprint, m_map->region_points);
        ZSpanMm const span = zone.z_span.value_or(ZSpanMm{});
        Booth const& booth = booths()[b];
        ui::TutorialProp prop;
        prop.center_x_mm = 0.5 * (box.min_x_mm + box.max_x_mm);
        prop.center_y_mm = 0.5 * (box.min_y_mm + box.max_y_mm);
        prop.center_z_mm =
            booth.kind == BoothKind::k_suit
                ? span.min_mm + 0.5 * suit::describe(booth.suit).height.numerical_value_in(mm)
                : span.min_mm + k_booth_prop_height_mm;
        prop.half_x_mm = 0.5 * (box.max_x_mm - box.min_x_mm);
        prop.half_y_mm = 0.5 * (box.max_y_mm - box.min_y_mm);
        prop.floor_z_mm = span.min_mm;
        prop.is_suit = booth.kind == BoothKind::k_suit;
        prop.weapon = static_cast<std::uint8_t>(booth.weapon);
        prop.suit = static_cast<std::uint8_t>(booth.suit);
        m_view.props.push_back(prop);
    }
    m_view.glows.clear();
    {
        MapZone const& zone = m_map->zones[m_course.glow_zone];
        RegionAabbMm const box = planShapeAabbMm(zone.footprint, m_map->region_points);
        ZSpanMm const span = zone.z_span.value_or(ZSpanMm{});
        ui::TutorialGlow glow;
        glow.center_x_mm = 0.5 * (box.min_x_mm + box.max_x_mm);
        glow.center_y_mm = 0.5 * (box.min_y_mm + box.max_y_mm);
        glow.center_z_mm = span.min_mm + k_glow_disc_lift_mm;
        glow.radius_mm = 0.5 * std::max(box.max_x_mm - box.min_x_mm, box.max_y_mm - box.min_y_mm);
        glow.red = k_crater_glow_rgb[0];
        glow.green = k_crater_glow_rgb[1];
        glow.blue = k_crater_glow_rgb[2];
        m_view.glows.push_back(glow);
    }
    m_view.popup = std::nullopt;
    if (!m_popup_queue.empty()) {
        m_view.popup = popupFor(m_popup_queue.front(), m_last_app_state.key_names);
    }
}

}  // namespace unbound::tutorial
