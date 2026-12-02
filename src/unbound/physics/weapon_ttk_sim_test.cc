/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld as the app runs it: a heavy shooter holds the trigger of one
// slot weapon at a resting target of each suit on a flat floor, both agents anchored in place, aim
// point and view both on the target's capsule centre, the trigger pressed every tick
// (semi-automatic rows fire on a press), and the measured first-shot tick, per-hit damage and kill
// tick match the weapon_ttk model.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/armor_hit.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/weapon_ttk.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 5;
constexpr std::uint64_t k_target = 9;
constexpr int k_max_ticks = 3000;

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

PlayerState* findAgent(WorldState& w, std::uint64_t id) {
    for (PlayerState& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

PlayerState makeAgent(std::uint64_t id, suit::SuitType suit, Loadout const& loadout,
                      Vec3Point<ExactLength> at) {
    PlayerState a;
    a.spawn.agent_id = id;
    a.spawn.suit_type = suit;
    a.spawn.loadout.weapons = loadout.weapons;
    a.live.vitals.energy = suit::describe(suit).energy;
    a.live.vitals.armor = suit::describe(suit).armor;
    a.live.body.grounded = true;
    a.live.body.position = at;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        a.live.slots.magazine_rounds[i] = magazineRounds(loadout.weapons[i]);
    }
    return a;
}

/// \brief A heavy loadout holding only the melee blade and `w` in the first numbered slot `w`
///   fits (`weaponFitsLoadout`), with that slot; empty when no numbered slot takes `w`.
std::optional<std::pair<Loadout, InventorySlot>> heavyLoadoutWith(WeaponType w) {
    Loadout loadout;
    loadout.suit = suit::SuitType::k_heavy;
    loadout.weapons.fill(WeaponType::k_none);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_sword;
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (!weaponFitsLoadout(loadout, slot, w)) continue;
        loadout.weapons[static_cast<std::size_t>(slot)] = w;
        return std::pair{loadout, slot};
    }
    return std::nullopt;
}

/// \brief The ticks `holdFireAt` observed; empty when the event never happened.
struct Measured {
    std::optional<int> first_fire;
    std::optional<int> first_damage;
    std::optional<int> kill;
    std::int64_t first_tick_impact = 0;   ///< k_projectile hitpoints on the first damage tick
    std::int64_t first_tick_blast = 0;    ///< k_explosion hitpoints on the first damage tick
    std::int64_t first_tick_removed = 0;  ///< shield + armor the target lost on that tick
    std::vector<std::int32_t> first_tick_impacts;  ///< each k_projectile amount of that tick
    int damage_ticks = 0;                          ///< ticks the target took any event on
};

/// \brief What `holdFireAt` changes about its target, and whether it stops after the first hit.
struct HoldFireOptions {
    std::optional<std::int32_t> shield;
    std::optional<std::int32_t> armor;
    bool stop_after_first_damage = false;
    std::optional<Vec3Point<ExactLength>> target_feet;  ///< replaces the target's place
    std::optional<Vec3Point<ExactLength>> aim_point;    ///< replaces the capsule-centre aim
    bool slowed_impact = false;  ///< air drag has slowed the round: no floor on an impact's amount
    bool wide_floor = false;     ///< `wideFlatFloor()` for `flatFloor()`
};

/// \brief A flat floor at z = 0 mm, 160 m on a side, for a target at a round's arming range.
GameMap wideFlatFloor() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 4000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    return map;
}

/// \brief Where a row with an Explosion places a holdFireAt shooter.
Vec3Point<ExactLength> explosiveShooterFeet() {
    return Vec3Point<ExactLength>{-5'000 * mm, 0 * mm, 0 * mm};
}

/// \brief The view pitch that looks from `shooter`'s eye at `aim_point`, along +x.
std::int16_t pitchAt(PlayerState const& shooter, Vec3Point<ExactLength> aim_point) {
    Vec3<Length> const eye = eyePoint(shooter);
    return pitchToQuantum(std::atan2((Length{aim_point.z} - eye.z).numerical_value_in(mm),
                                     (Length{aim_point.x} - eye.x).numerical_value_in(mm)));
}

/// \brief Where the shooter's first round of `in` spawns, the target removed from `world`; empty
///   when it fires nothing within `k_max_ticks`.
std::optional<Vec3Point<ExactLength>> firstShotSpawn(WorldState world, PlayerInputState in) {
    world.agents.resize(1);
    GameMap const map = flatFloor();
    for (int t = 0; t < k_max_ticks; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        world = stepWorld(world, wi, map, nullptr, &events);
        for (FireEvent const& f : events.fires) {
            if (f.owner == k_shooter) return f.position;
        }
    }
    return std::nullopt;
}

/// \brief Fires `w` from a heavy at a fresh `suit` under weapon_ttk.hpp's reference condition and
///   returns the first shot, first damage and kill ticks (counted from the first step, index 0).
/// \detail Both agents stand on `flatFloor()`, 3 m apart (10 m for a row with an Explosion), and
///   are anchored (position and velocity restored after every step). The aim point lies on the
///   target's capsule axis at the muzzle's height (clamped to the cylinder), found by a dry run
///   without the target, so the round flies level through the axis and hits head on; the view
///   pitch looks at it. The trigger is held and `fire_pressed` is set
///   on every tick, so an automatic row fires with the held trigger and a semi-automatic row
///   (which fires only on a press) refires on every tick its slot is ready. The world is
///   free-heading: a clamped session projects the round onto its slice, which drops the muzzle's
///   sideways offset from the launch speed. Every non-lethal hit is checked against `directHit(w)`:
///   a blast's `amount` lies in `[blast_hp - r, blast_hp]` and an impact's in `[impact_hp - r,
///   D + 1]`, `D` the rounded `directHitDemand` against the target suit's mass at launch speed
///   (a heavier target than the nominal light takes a larger push part), `r` being the target
///   suit's reduction, which a hit pays only on what reaches armor; gravity adds a little speed to
///   a falling round in flight and can round its hit up by one; `options.slowed_impact` drops the
///   impact's lower bound for a target far enough for air drag to count. `options.target_feet` and
///   `options.aim_point`, when set, replace the target's place and the aim on its centre.
Measured holdFireAt(WeaponType w, suit::SuitType suit, HoldFireOptions const& options = {}) {
    Measured out;
    std::optional<std::pair<Loadout, InventorySlot>> const setup = heavyLoadoutWith(w);
    if (!setup) {
        ADD_FAILURE() << "no heavy slot fits";
        return out;
    }
    DirectHit const hit = *directHit(w);
    std::int64_t const upper_impact =
        std::llround(directHitDemand(w, suit::describe(suit).mass,
                                     Speed{weapon::describe(w).launch_speed})) +
        1;
    std::int32_t const reduction = suit::describe(suit).armor_damage_reduction;
    bool const exploding = extension<weapon::Explosion>(w) != nullptr;
    GameMap const map = options.wide_floor ? wideFlatFloor() : flatFloor();
    ExactLength const half_gap = (exploding ? 5'000 : 1'500) * mm;
    PlayerState shooter = makeAgent(k_shooter, suit::SuitType::k_heavy, setup->first,
                                    Vec3Point<ExactLength>{-half_gap, 0 * mm, 0 * mm});
    shooter.live.slots.current = static_cast<std::uint8_t>(setup->second);
    Loadout target_loadout;
    target_loadout.suit = suit;
    PlayerState target =
        makeAgent(k_target, suit, target_loadout,
                  options.target_feet.value_or(Vec3Point<ExactLength>{half_gap, 0 * mm, 0 * mm}));
    if (options.shield) target.live.vitals.shield = *options.shield;
    if (options.armor) target.live.vitals.armor = *options.armor;
    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(shooter);
    world.agents.push_back(target);

    PlayerInputState in;
    in.controls.aim_target = options.aim_point.value_or(
        Vec3Point<ExactLength>{target.live.body.position.x, target.live.body.position.y,
                               target.live.body.position.z + suit::describe(suit).height / 2});
    in.controls.view_pitch = pitchAt(shooter, *in.controls.aim_target);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    if (!options.aim_point && !exploding) {
        // Head on: lift the aim on the target's axis to the muzzle's height, so the round flies
        // level through the capsule axis and the contact normal lies along its flight. An
        // exploding row keeps the centre aim: its blast is checked at falloff 1, which needs the
        // hit near the capsule centre.
        ExactLength const low = target.live.body.position.z + suit::describe(suit).radius;
        ExactLength const high =
            target.live.body.position.z + suit::describe(suit).height - suit::describe(suit).radius;
        for (int pass = 0; pass < 2; ++pass) {
            std::optional<Vec3Point<ExactLength>> const muzzle = firstShotSpawn(world, in);
            if (!muzzle) break;
            in.controls.aim_target->z = std::clamp(muzzle->z, low, high);
            in.controls.view_pitch = pitchAt(shooter, *in.controls.aim_target);
        }
    }

    for (int t = 0; t < k_max_ticks; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        PlayerInputState idle;
        idle.controls.tick = in.controls.tick;
        wi.agent_inputs.push_back(AgentInput(idle));
        WorldStepEvents events;
        PlayerState const* const victim_before = findAgent(world, k_target);
        std::int64_t const hp_before =
            victim_before->live.vitals.shield + victim_before->live.vitals.armor;
        world = stepWorld(world, wi, map, nullptr, &events);
        for (FireEvent const& f : events.fires) {
            if (f.owner == k_shooter && !out.first_fire) out.first_fire = t;
        }
        PlayerState* const victim = findAgent(world, k_target);
        bool const dead = victim == nullptr || victim->live.vitals.armor <= 0;
        bool damaged = false;
        for (DamageEvent const& d : events.damage) {
            if (d.target_agent != k_target) continue;
            damaged = true;
            if (!out.first_damage) out.first_damage = t;
            if (t == *out.first_damage) {
                if (d.source != DamageSource::k_explosion) {
                    out.first_tick_impacts.push_back(d.amount);
                }
                (d.source == DamageSource::k_explosion ? out.first_tick_blast
                                                       : out.first_tick_impact) += d.amount;
            }
            if (dead) continue;
            if (d.source == DamageSource::k_explosion) {
                EXPECT_GE(d.amount, hit.blast_hp - reduction) << "tick " << t;
                EXPECT_LE(d.amount, hit.blast_hp) << "tick " << t;
            } else {
                EXPECT_EQ(d.source, DamageSource::k_projectile) << "tick " << t;
                if (!options.slowed_impact) {
                    EXPECT_GE(d.amount, hit.impact_hp - reduction) << "tick " << t;
                }
                EXPECT_LE(d.amount, upper_impact) << "tick " << t;
            }
        }
        if (damaged) ++out.damage_ticks;
        if (victim != nullptr && out.first_damage == t) {
            out.first_tick_removed =
                hp_before - victim->live.vitals.shield - victim->live.vitals.armor;
        }
        if (dead) {
            out.kill = t;
            return out;
        }
        if (options.stop_after_first_damage && out.first_damage) return out;
        PlayerState* const anchored_shooter = findAgent(world, k_shooter);
        if (anchored_shooter == nullptr) return out;
        anchored_shooter->live.body.position = shooter.live.body.position;
        anchored_shooter->live.body.velocity = shooter.live.body.velocity;
        victim->live.body.position = target.live.body.position;
        victim->live.body.velocity = target.live.body.velocity;
    }
    return out;
}

/// \brief Where a lone heavy's first mortar shell, aimed at `aim_point`, is on the tick after it
///   arms; empty when no shell gets there.
std::optional<Vec3Point<ExactLength>> mortarShellAfterArming(Vec3Point<ExactLength> aim_point) {
    std::optional<std::pair<Loadout, InventorySlot>> const setup =
        heavyLoadoutWith(WeaponType::k_mortar);
    if (!setup) return std::nullopt;
    GameMap const map = wideFlatFloor();
    PlayerState shooter =
        makeAgent(k_shooter, suit::SuitType::k_heavy, setup->first, explosiveShooterFeet());
    shooter.live.slots.current = static_cast<std::uint8_t>(setup->second);
    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(shooter);
    PlayerInputState in;
    in.controls.aim_target = aim_point;
    in.controls.view_pitch = pitchAt(shooter, aim_point);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    std::optional<int> first_fire;
    std::int64_t const flight = ticksCovering(directHit(WeaponType::k_mortar)->impact_delay) + 1;
    for (int t = 0; t < k_max_ticks; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput input;
        input.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        if (!first_fire && !events.fires.empty()) first_fire = t;
        if (first_fire && t == *first_fire + flight) {
            if (world.projectiles.empty()) return std::nullopt;
            return world.projectiles.front().live.position;
        }
        world.agents[0].live.body.position = shooter.live.body.position;
        world.agents[0].live.body.velocity = shooter.live.body.velocity;
    }
    return std::nullopt;
}

TEST(WeaponTtkSimTest, DiscSOnAStationaryLightRemovesDirectPlusBlastInTheSameTick) {
    WeaponType const w = WeaponType::k_disc_launcher_s;
    DirectHit const hit = *directHit(w);
    Measured const m = holdFireAt(w, suit::SuitType::k_light);
    ASSERT_TRUE(m.first_damage.has_value());
    EXPECT_GT(m.first_tick_impact, 0);
    EXPECT_GE(m.first_tick_impact, hit.impact_hp);  // holdFireAt's band for a non-lethal impact
    EXPECT_LE(m.first_tick_impact, hit.impact_hp + 1);
    EXPECT_GE(m.first_tick_blast,
              hit.blast_hp - suit::describe(suit::SuitType::k_light).armor_damage_reduction);
    EXPECT_LE(m.first_tick_blast, hit.blast_hp);
    EXPECT_EQ(m.first_tick_removed, m.first_tick_impact + m.first_tick_blast);
}

TEST(WeaponTtkSimTest, DiscSDirectHitsKillAFreshSuitOnTheModelledShot) {
    WeaponType const w = WeaponType::k_disc_launcher_s;
    for (suit::SuitDescription const& suit : suit::k_suits) {
        Measured const m = holdFireAt(w, suit.type);
        ASSERT_TRUE(m.kill.has_value()) << suit.name;
        EXPECT_EQ(m.damage_ticks, hitsToKill(w, suit.type)) << suit.name;
    }
}

// One shot of every multi-pellet row on an empty shield: each pellet that lands pays the reduction
// on its own, so every event is a pellet's hit less the reduction and they add up to the armor
// lost.
TEST(WeaponTtkSimTest, AMultiPelletShotPaysTheReductionOncePerPellet) {
    constexpr std::int32_t k_armor = 1'000'000;
    int rows = 0;
    for (weapon::WeaponDescription const& weapon : weapon::k_weapons) {
        if (!isSlotDamageRow(weapon.type) || weapon.firing.pellets < 2) continue;
        ++rows;
        DirectHit const hit = *directHit(weapon.type);
        for (suit::SuitDescription const& suit : suit::k_suits) {
            SCOPED_TRACE(std::string(weapon.name) + " vs " + std::string(suit.name));
            Measured const m = holdFireAt(
                weapon.type, suit.type,
                HoldFireOptions{.shield = 0, .armor = k_armor, .stop_after_first_damage = true});
            ASSERT_GE(m.first_tick_impacts.size(), 2U);
            std::int64_t removed = 0;
            for (std::int32_t const amount : m.first_tick_impacts) {
                EXPECT_GE(amount, hit.impact_hp - suit.armor_damage_reduction);
                EXPECT_LE(amount, hit.impact_hp + 1 - suit.armor_damage_reduction);
                removed += amount;
            }
            EXPECT_EQ(m.first_tick_removed, removed + m.first_tick_blast);
        }
    }
    EXPECT_GT(rows, 0);
}

TEST(WeaponTtkSimTest, EverySlotRowKillsEverySuitOnTheModelledTick) {
    for (weapon::WeaponDescription const& weapon : weapon::k_weapons) {
        if (!isSlotDamageRow(weapon.type)) continue;
        // Unarmed at point-blank: the shell arms only after its arm delay.
        if (weapon.type == WeaponType::k_mortar) continue;
        for (suit::SuitDescription const& suit : suit::k_suits) {
            SCOPED_TRACE(std::string(weapon.name) + " vs " + std::string(suit.name));
            Measured const m = holdFireAt(weapon.type, suit.type);
            ASSERT_TRUE(m.first_fire.has_value());
            ASSERT_TRUE(m.first_damage.has_value());
            ASSERT_TRUE(m.kill.has_value());
            std::int64_t const first_shot = *shotTick(weapon.type, 0);
            EXPECT_EQ(*m.first_fire, first_shot) << "expected first shot tick " << first_shot;
            int const flight = *m.first_damage - *m.first_fire;
            std::int64_t const expected =
                timeToKill(weapon.type, suit.type)->numerical_value_in(ns) / k_physics_tick_ns;
            EXPECT_EQ(*m.kill - flight, expected) << "kill tick " << *m.kill << ", flight ticks "
                                                  << flight << ", expected TTK ticks " << expected;
        }
    }
}

// The target stands where a dry run finds the shell on the tick after arming, so every shell
// reaches it armed. The aim climbs so the shell stays clear of the floor.
TEST(WeaponTtkSimTest, MortarKillsEverySuitOnTheModelledTickAtArmingRange) {
    Vec3Point<ExactLength> const aim_point{100'000 * mm, 0 * mm, 12'000 * mm};
    std::optional<Vec3Point<ExactLength>> const shell = mortarShellAfterArming(aim_point);
    ASSERT_TRUE(shell.has_value());
    for (suit::SuitDescription const& suit : suit::k_suits) {
        SCOPED_TRACE(std::string(suit.name));
        Vec3Point<ExactLength> feet = *shell;
        feet.z -= suit.height / 2;
        Measured const m = holdFireAt(WeaponType::k_mortar, suit.type,
                                      HoldFireOptions{.target_feet = feet,
                                                      .aim_point = aim_point,
                                                      .slowed_impact = true,
                                                      .wide_floor = true});
        ASSERT_TRUE(m.first_fire.has_value());
        ASSERT_TRUE(m.first_damage.has_value());
        ASSERT_TRUE(m.kill.has_value());
        EXPECT_EQ(*m.first_fire, *shotTick(WeaponType::k_mortar, 0));
        // An armed hit: no earlier than the arming tick, impact and blast on one tick.
        EXPECT_GE(*m.first_damage - *m.first_fire,
                  ticksCovering(directHit(WeaponType::k_mortar)->impact_delay));
        EXPECT_GT(m.first_tick_impact, 0);
        EXPECT_GT(m.first_tick_blast, 0);
        std::int64_t const expected =
            timeToKill(WeaponType::k_mortar, suit.type)->numerical_value_in(ns) / k_physics_tick_ns;
        // Tick 0 is the trigger, as for timeToKill.
        EXPECT_GE(*m.kill, expected - 1);
        EXPECT_LE(*m.kill, expected + 1);
    }
}

// A heavy presses melee on every tick beside a resting target; the swing lands on its commit tick
// and goes around the shield.
TEST(WeaponTtkSimTest, MeleeKillsEverySuitOnTheModelledTickWithTheShieldUntouched) {
    GameMap const map = flatFloor();
    Loadout loadout;
    loadout.suit = suit::SuitType::k_heavy;
    loadout.weapons.fill(WeaponType::k_none);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_sword;
    for (suit::SuitDescription const& suit : suit::k_suits) {
        SCOPED_TRACE(std::string(suit.name));
        PlayerState const shooter = makeAgent(k_shooter, suit::SuitType::k_heavy, loadout,
                                              Vec3Point<ExactLength>{-500 * mm, 0 * mm, 0 * mm});
        Loadout target_loadout;
        target_loadout.suit = suit.type;
        PlayerState target = makeAgent(k_target, suit.type, target_loadout,
                                       Vec3Point<ExactLength>{500 * mm, 0 * mm, 0 * mm});
        target.live.vitals.shield = k_shield_max_hitpoints;
        WorldState world;
        world.rules.constraint = freeHeading();
        world.agents = {shooter, target};
        PlayerInputState in;
        in.intents.melee_pressed = true;
        std::optional<int> kill;
        for (int t = 0; t < k_max_ticks && !kill; ++t) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            WorldInput input;
            input.agent_inputs.push_back(AgentInput(in));
            PlayerInputState idle;
            idle.controls.tick = in.controls.tick;
            input.agent_inputs.push_back(AgentInput(idle));
            world = stepWorld(world, input, map);
            PlayerState* const victim = findAgent(world, k_target);
            if (victim == nullptr || victim->live.vitals.armor <= 0) {
                kill = t;
                break;
            }
            EXPECT_EQ(victim->live.vitals.shield, k_shield_max_hitpoints);
            PlayerState* const anchored = findAgent(world, k_shooter);
            ASSERT_NE(anchored, nullptr);
            anchored->live.body = shooter.live.body;
            victim->live.body = target.live.body;
        }
        ASSERT_TRUE(kill.has_value());
        EXPECT_EQ(*kill, timeToKill(WeaponType::k_sword, suit.type)->numerical_value_in(ns) /
                             k_physics_tick_ns);
    }
}

PlayerState freshSuit(suit::SuitType s) {
    PlayerState a;
    a.spawn.agent_id = k_target;
    a.spawn.suit_type = s;
    a.spawn.team_id = 1;
    a.live.vitals.energy = suit::describe(s).energy;
    a.live.vitals.armor = suit::describe(s).armor;
    a.live.vitals.shield = k_shield_max_hitpoints;
    a.live.body.grounded = true;
    return a;
}

WorldInput idleInput(WorldState const& world) {
    PlayerInputState idle;
    idle.controls.tick = world.tick + k_physics_tick_ns * ns;
    WorldInput input;
    input.agent_inputs.push_back(AgentInput(idle));
    return input;
}

/// A disc S round just above the floor beside `target`, clear of its capsule and inside the
/// explosion's full-falloff band, falling onto the floor.
ProjectileState discBeside(PlayerState const& target, WorldState const& world, std::uint64_t id) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = 5;
    p.spawn.owner_team = 2;
    p.spawn.weapon = weapon::WeaponType::k_disc_launcher_s;
    p.spawn.spawn_timestamp = world.tick;
    p.live.position = target.live.body.position;
    p.live.position.x += suit::describe(target.spawn.suit_type).radius + 150 * mm;
    p.live.position.z += 100 * mm;
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -60'000 * mm / s};
    return p;
}

/// Blasts of `blast_hp` a fresh suit takes before armor reaches 0, by the header's rule.
int blastsByTheRule(suit::SuitDescription const& s, std::int32_t blast_hp) {
    std::int32_t shield = k_shield_max_hitpoints;
    std::int64_t armor = s.armor;
    int blasts = 0;
    while (armor > 0) {
        ArmorHit const hit = splitArmorHit(shield, blast_hp, s.armor_damage_reduction);
        shield -= hit.shield_absorbed;
        armor -= hit.armor_demand;
        ++blasts;
    }
    return blasts;
}

TEST(ArmorReductionSimTest, DiscSBlastsAtFalloffOneTakeOneShotMoreThanThePoolOverTheBlast) {
    GameMap const map = flatFloor();
    std::int32_t const blast_hp = directHit(weapon::WeaponType::k_disc_launcher_s)->blast_hp;
    for (suit::SuitDescription const& s : suit::k_suits) {
        SCOPED_TRACE(std::string(s.name));
        WorldState world;
        world.rules.constraint = freeHeading();
        PlayerState const start = freshSuit(s.type);
        world.agents = {start};
        int const expected = blastsByTheRule(s, blast_hp);
        std::int64_t const pool = killHitpoints(s.type);
        EXPECT_EQ(expected, (pool + blast_hp - 1) / blast_hp + 1)
            << "a fresh suit's pool is a whole number of unreduced blasts";

        int blasts = 0;
        bool dead = false;
        for (int shot = 1; shot <= 2 * expected && !dead; ++shot) {
            world.projectiles.push_back(discBeside(world.agents[0], world, shot));
            bool landed = false;
            for (int t = 0; t < 10 && !landed; ++t) {
                std::int64_t const before =
                    world.agents[0].live.vitals.shield + world.agents[0].live.vitals.armor;
                WorldStepEvents events;
                world = stepWorld(world, idleInput(world), map, nullptr, &events);
                std::int64_t amount = 0;
                for (DamageEvent const& d : events.damage) {
                    if (d.target_agent != k_target) continue;
                    EXPECT_EQ(d.source, DamageSource::k_explosion);
                    amount += d.amount;
                    landed = true;
                }
                if (!landed) continue;
                ++blasts;
                if (world.agents.empty() || world.agents[0].live.vitals.armor <= 0) {
                    dead = true;
                    break;
                }
                EXPECT_EQ(
                    before - world.agents[0].live.vitals.shield - world.agents[0].live.vitals.armor,
                    amount);
                world.agents[0].live.body = start.live.body;
            }
            ASSERT_TRUE(landed) << "shot " << shot << " never hurt the target";
        }
        EXPECT_TRUE(dead);
        EXPECT_EQ(blasts, expected);
    }
}

TEST(ArmorReductionSimTest, ALandingRemovesTheStepsImpactHitpointsUnreduced) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        SCOPED_TRACE(std::string(row.name));
        WorldState world;
        world.rules.constraint = freeHeading();
        PlayerState agent = freshSuit(row.type);
        agent.live.body.grounded = false;
        agent.live.body.position.z = 500 * mm;
        agent.live.body.velocity.z = -40'000 * mm / s;
        world.agents = {agent};

        bool landed = false;
        for (int t = 0; t < 30 && !landed; ++t) {
            WorldInput const input = idleInput(world);
            PlayerState const before = world.agents[0];
            std::int32_t const demand =
                step(before, input.agent_inputs[0], world.tick + k_physics_tick_ns * ns, map,
                     freeHeading())
                    .output.impact_hitpoints;
            world = stepWorld(world, input, map);
            if (demand == 0) continue;
            landed = true;
            ASSERT_GT(demand, row.armor_damage_reduction);
            ASSERT_LT(demand, before.live.vitals.armor);
            ASSERT_EQ(world.agents.size(), 1U);
            EXPECT_EQ(before.live.vitals.armor - world.agents[0].live.vitals.armor, demand);
            EXPECT_EQ(world.agents[0].live.vitals.shield, before.live.vitals.shield);
        }
        EXPECT_TRUE(landed);
    }
}

}  // namespace
}  // namespace unbound
