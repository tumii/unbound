/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenarios through stepWorld as the app runs it: a heavy fires the boom blaster on a flat
// floor. Each fired world is compared against a control world stepped identically without the
// trigger, so gravity, friction and regen cancel out and only the shot's effect remains.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/physics/ballistic_aim.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_heavy = 1;
constexpr std::uint64_t k_light = 2;
constexpr std::uint64_t k_mate = 3;
constexpr WeaponType k_w = WeaponType::k_boom_blaster;

weapon::Shockwave const& row() { return *extension<weapon::Shockwave>(k_w); }

PlayerState const& agentOf(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return a;
    }
    ADD_FAILURE() << "agent " << id << " missing";
    return w.agents.front();
}

PlayerState standing(std::uint64_t id, suit::SuitType suit, std::int64_t x_mm, std::int64_t y_mm,
                     std::uint8_t team) {
    PlayerState a;
    a.spawn.agent_id = id;
    a.spawn.team_id = team;
    a.spawn.suit_type = suit;
    a.live.vitals.energy = suit::describe(suit).energy / 2;
    a.live.vitals.armor = suit::describe(suit).armor;
    a.live.body.grounded = true;
    a.live.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, 0 * mm};
    a.live.body.prev_position = a.live.body.position;
    return a;
}

PlayerState boomHeavy() {
    PlayerState h = standing(k_heavy, suit::SuitType::k_heavy, 0, 0, 1);
    for (std::size_t i = 1; i <= 4; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        auto weapons = h.spawn.loadout.weapons;
        weapons[i] = k_w;
        if (holdClassForSlot(suit::SuitType::k_heavy, slot, weapons) == HoldClass::k_large) {
            h.spawn.loadout.weapons = weapons;
            h.live.slots.current = static_cast<std::uint8_t>(i);
            return h;
        }
    }
    ADD_FAILURE() << "no slot of the heavy holds the boom blaster on its large carrier";
    return h;
}

struct Pair {
    WorldState fired;
    WorldState control;
    // Damage events of the boom blaster only (a thrown agent may still take landing damage).
    std::vector<DamageEvent> damage;
    int shots = 0;
    bool owner_pushed_after_bounce = false;
    int max_bounces = 0;
    // The largest upward velocity of the heavy over the control's, any tick.
    ExactSpeed max_heavy_rise = 0 * mm / s;
    // The heavy's velocity over the control's on the tick it fired.
    std::optional<Vec3<ExactSpeed>> recoil;
    // Per agent: its velocity over the control's on the first tick a part recorded it.
    std::map<std::uint64_t, Vec3<ExactSpeed>> first_push;
    // Per agent: how many parts recorded it.
    std::map<std::uint64_t, int> parts_reaching;
    // Per push on the light: the hitpoints the damage rule gives it,
    // llround(percent / 100 * bluntHitpoints(shockwavePush(part, tick))).
    std::vector<std::int32_t> expected_light_damage;
    // Whether some part recorded the free flag round.
    bool flag_recorded = false;
    // The free flag round's x velocity over the control's on the first tick a part recorded it
    // (unset while either world has no such round on that tick).
    std::optional<ExactSpeed> flag_first_push_x;
};

Vec3<ExactSpeed> velocityOver(WorldState const& fired, WorldState const& control, std::uint64_t id);
ProjectileState const* flagRound(WorldState const& w);

// Steps a fired and a control world `ticks` ticks; the heavy presses the trigger on the first tick
// of the fired world only, aiming at `aim`.
Pair run(WorldState const& start, Vec3Point<ExactLength> aim, int ticks) {
    GameMap const map = flatFloor();
    Pair r{start, start};
    std::map<std::uint64_t, std::size_t> seen_agent_count_by_part;
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState in;
        in.controls.aim_target = aim;
        in.controls.tick = r.fired.tick + k_physics_tick_ns * ns;
        PlayerInputState fire = in;
        fire.controls.fire_held = t == 0;
        fire.intents.fire_pressed = t == 0;
        auto inputs_for = [&](WorldState const& w, PlayerInputState const& heavy_in) {
            WorldInput wi;
            for (PlayerState const& a : w.agents) {
                PlayerInputState i = in;
                if (a.spawn.agent_id == k_heavy) i = heavy_in;
                wi.agent_inputs.push_back(AgentInput(i));
            }
            return wi;
        };
        WorldStepEvents events;
        r.fired = stepWorld(r.fired, inputs_for(r.fired, fire), map, nullptr, &events);
        r.control = stepWorld(r.control, inputs_for(r.control, in), map);
        for (DamageEvent const& d : events.damage) {
            if (d.weapon == k_w) r.damage.push_back(d);
        }
        for (AgentActionRecord const& a : events.actions) {
            if (a.agent_id == k_heavy && a.action.kind == ActionKind::k_fire) {
                ++r.shots;
                r.recoil = velocityOver(r.fired, r.control, k_heavy);
            }
        }
        auto const rise = agentOf(r.fired, k_heavy).live.body.velocity.z -
                          agentOf(r.control, k_heavy).live.body.velocity.z;
        if (rise > r.max_heavy_rise) r.max_heavy_rise = rise;
        for (ProjectileState const& p : r.fired.projectiles) {
            if (p.spawn.weapon != k_w) continue;
            ShockwaveHits const& h = p.live.shockwave_hits;
            r.max_bounces = std::max<int>(r.max_bounces, h.bounces);
            for (std::size_t i = 0; i < h.flag_count; ++i) {
                if (h.flags[i] != flagProjectileId(0, 1) || r.flag_recorded) continue;
                r.flag_recorded = true;
                ProjectileState const* fired_flag = flagRound(r.fired);
                ProjectileState const* control_flag = flagRound(r.control);
                if (fired_flag != nullptr && control_flag != nullptr) {
                    r.flag_first_push_x =
                        fired_flag->live.velocity.x - control_flag->live.velocity.x;
                }
            }
            std::size_t& counted = seen_agent_count_by_part[p.spawn.id];
            for (std::size_t i = counted; i < h.agent_count; ++i) {
                ++r.parts_reaching[h.agents[i]];
                if (h.agents[i] == k_light) {
                    r.expected_light_damage.push_back(static_cast<std::int32_t>(
                        std::llround(bluntHitpoints(shockwavePush(p, r.fired.tick)))));
                }
            }
            counted = h.agent_count;
            for (std::size_t i = 0; i < h.agent_count; ++i) {
                if (h.agents[i] == k_heavy) r.owner_pushed_after_bounce = true;
                if (!r.first_push.contains(h.agents[i])) {
                    r.first_push[h.agents[i]] = velocityOver(r.fired, r.control, h.agents[i]);
                }
            }
        }
    }
    return r;
}

// Velocity of `id` in the fired world minus the control world.
Vec3<ExactSpeed> velocityOver(WorldState const& fired, WorldState const& control,
                              std::uint64_t id) {
    Vec3<ExactSpeed> const a = agentOf(fired, id).live.body.velocity;
    Vec3<ExactSpeed> const b = agentOf(control, id).live.body.velocity;
    return Vec3<ExactSpeed>{a.x - b.x, a.y - b.y, a.z - b.z};
}

Vec3<ExactSpeed> deltaV(Pair const& r, std::uint64_t id) {
    return velocityOver(r.fired, r.control, id);
}

Vec3Point<ExactLength> aimAt(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

WorldState scenarioOne() {
    WorldState w;
    w.rules.constraint = freeHeading();
    w.rules.friendly_fire = false;
    w.agents.push_back(boomHeavy());
    // The light's arm holds its weapon, so it cannot intercept the free flag it is pushed toward.
    PlayerState light = standing(k_light, suit::SuitType::k_light, 10'000, 0, 2);
    light.live.arm.item = ArmItem::k_weapon;
    w.agents.push_back(light);
    w.agents.push_back(standing(k_mate, suit::SuitType::k_medium, 10'000, 3'000, 1));
    // A free flag 15 m ahead: a flying flag round just above the floor on the line.
    FlagState flag;
    flag.spawn.team_id = 2;
    flag.live.phase = FlagPhase::k_flying;
    flag.live.launches = 1;
    flag.live.return_remaining_ns = 30'000'000'000 * ns;
    flag.live.position = aimAt(15'000, 0, 400);
    w.flags.push_back(flag);
    ProjectileState round;
    round.spawn.id = flagProjectileId(0, 1);
    round.spawn.weapon = WeaponType::k_flag_throw;
    round.spawn.owner = 99;
    auto const flag_radius = static_cast<std::int64_t>(
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm));
    round.live.position = aimAt(15'000, 0, 400 + flag_radius);
    round.live.prev_position = round.live.position;
    w.projectiles.push_back(round);
    return w;
}

ProjectileState const* flagRound(WorldState const& w) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == flagProjectileId(0, 1)) return &p;
    }
    return nullptr;
}

Vec3Point<ExactLength> aimAtLightsChest() {
    auto const h = suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm);
    return aimAt(10'000, 0, h / 2);
}

}  // namespace

TEST(BoomBlasterSmokeTest, PushesTheLightForwardAndThrowsTheShooterBack) {
    WorldState const start = scenarioOne();
    Pair const r = run(start, aimAtLightsChest(), 30);
    EXPECT_EQ(r.shots, 1);

    ASSERT_TRUE(r.first_push.contains(k_light));
    Vec3<ExactSpeed> const light = r.first_push.at(k_light);
    EXPECT_GT(light.x, 0 * mm / s);
    EXPECT_LT(abs(light.y), light.x);

    // The teammate 3 m off the line at 10 m is out of every part's reach: no part records it and
    // it moves exactly as in the control world.
    EXPECT_FALSE(r.parts_reaching.contains(k_mate));
    EXPECT_QUANTITY_EQ(0 * mm / s, deltaV(r, k_mate).x);
    EXPECT_QUANTITY_EQ(0 * mm / s, deltaV(r, k_mate).y);
    EXPECT_QUANTITY_EQ(0 * mm / s, deltaV(r, k_mate).z);

    // The free flag 15 m ahead is reached by a part and pushed forward on that tick.
    EXPECT_TRUE(r.flag_recorded);
    ASSERT_TRUE(r.flag_first_push_x.has_value())
        << "the flag round was gone when a part reached it";
    EXPECT_GT(*r.flag_first_push_x, 0 * mm / s);

    // Recoil: on the shot's tick the shooter is pushed back along the aim.
    ASSERT_TRUE(r.recoil.has_value());
    EXPECT_LT(r.recoil->x, 0 * mm / s);
}

TEST(BoomBlasterSmokeTest, TheShotCostsItsEnergyOnce) {
    WorldState const start = scenarioOne();
    Pair const r = run(start, aimAtLightsChest(), 5);
    ASSERT_EQ(r.shots, 1);
    EXPECT_EQ(agentOf(r.control, k_heavy).live.vitals.energy -
                  agentOf(r.fired, k_heavy).live.vitals.energy,
              weapon::fireEnergyCost(k_w));
}

TEST(BoomBlasterSmokeTest, TooLittleEnergyRefusesTheShot) {
    WorldState start = scenarioOne();
    start.agents[0].live.vitals.energy = weapon::fireEnergyCost(k_w) - 1;
    Pair const r = run(start, aimAtLightsChest(), 1);
    EXPECT_EQ(r.shots, 0);
    for (ProjectileState const& p : r.fired.projectiles) EXPECT_NE(p.spawn.weapon, k_w);
}

TEST(BoomBlasterSmokeTest, OneShotSpawnsEveryPelletWithConsecutiveIds) {
    Pair const r = run(scenarioOne(), aimAtLightsChest(), 1);
    ASSERT_EQ(r.shots, 1);
    std::vector<std::uint64_t> ids;
    for (ProjectileState const& p : r.fired.projectiles) {
        if (p.spawn.weapon == k_w) ids.push_back(p.spawn.id);
    }
    ASSERT_EQ(ids.size(), static_cast<std::size_t>(weapon::describe(k_w).firing.pellets));
    std::sort(ids.begin(), ids.end());
    for (std::size_t i = 1; i < ids.size(); ++i) EXPECT_EQ(ids[i], ids[i - 1] + 1);
}

// ISSUE 26-10-29-07 Boom blaster: push-damage agreement and the light's armor margin untested
TEST(BoomBlasterSmokeTest, TheLightTakesThePushDamageFromThePushes) {
    WorldState start = scenarioOne();
    Pair const r = run(start, aimAtLightsChest(), 30);
    std::int32_t total = 0;
    std::vector<std::int32_t> got;
    for (DamageEvent const& d : r.damage) {
        if (d.target_agent != k_light) continue;
        EXPECT_EQ(d.source_owner, k_heavy);
        EXPECT_EQ(d.weapon, k_w);
        got.push_back(d.amount);
        total += d.amount;
    }
    // One event per push, each the blunt hitpoints of that part's push, less the light's armor
    // reduction once the shield is gone.
    std::vector<std::int32_t> want = r.expected_light_damage;
    std::sort(got.begin(), got.end());
    std::sort(want.begin(), want.end());
    EXPECT_FALSE(want.empty());
    ASSERT_EQ(got.size(), want.size());
    std::int32_t const reduction = suit::describe(suit::SuitType::k_light).armor_damage_reduction;
    for (std::size_t i = 0; i < got.size(); ++i) {
        EXPECT_LE(got[i], want[i]);
        EXPECT_GE(got[i], want[i] - reduction);
    }
    EXPECT_GT(total, 0);
    // The teammate takes nothing (friendly fire off).
    for (DamageEvent const& d : r.damage) EXPECT_NE(d.target_agent, k_mate);
}

namespace {

// Fires from a standing heavy `degrees_down` below level, 20 m along the aim.
Pair boomJump(double degrees_down) {
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents.push_back(boomHeavy());
    double const down = degrees_down * std::numbers::pi / 180.0;
    Vec3<Length> const eye = eyePoint(w.agents[0]);
    auto const ex = std::llround(eye.x.numerical_value_in(mm));
    auto const ez = std::llround(eye.z.numerical_value_in(mm));
    double const reach = 20'000.0;
    return run(w,
               aimAt(ex + std::llround(std::cos(down) * reach), 0,
                     ez - std::llround(std::sin(down) * reach)),
               20);
}

}  // namespace

TEST(BoomBlasterSmokeTest, BoomJumpAtEightyFiveDegreesLiftsBeyondTheRecoil) {
    Pair const r = boomJump(85.0);
    ASSERT_EQ(r.shots, 1);
    EXPECT_GE(r.max_bounces, 1);
    EXPECT_TRUE(r.owner_pushed_after_bounce);
    auto const recoil_up = row().recoil_impulse * std::sin(85.0 * std::numbers::pi / 180.0) /
                           suit::describe(suit::SuitType::k_heavy).mass;
    EXPECT_GT(r.max_heavy_rise, recoil_up);
}

TEST(BoomBlasterSmokeTest, AtSixtyDegreesTheReboundLeavesAndOnlyTheRecoilLifts) {
    Pair const r = boomJump(60.0);
    ASSERT_EQ(r.shots, 1);
    EXPECT_FALSE(r.owner_pushed_after_bounce);
    ASSERT_TRUE(r.recoil.has_value());
    EXPECT_GT(r.recoil->z, 0 * mm / s);
}

TEST(BoomBlasterSmokeTest, TwoRunsGiveIdenticalStates) {
    Pair const a = run(scenarioOne(), aimAtLightsChest(), 20);
    Pair const b = run(scenarioOne(), aimAtLightsChest(), 20);
    ASSERT_EQ(a.fired.agents.size(), b.fired.agents.size());
    for (std::size_t i = 0; i < a.fired.agents.size(); ++i) {
        EXPECT_QUANTITY_EQ(a.fired.agents[i].live.body.velocity.x,
                           b.fired.agents[i].live.body.velocity.x);
        EXPECT_QUANTITY_EQ(a.fired.agents[i].live.body.velocity.z,
                           b.fired.agents[i].live.body.velocity.z);
    }
    ASSERT_EQ(a.fired.projectiles.size(), b.fired.projectiles.size());
    for (std::size_t i = 0; i < a.fired.projectiles.size(); ++i) {
        EXPECT_EQ(a.fired.projectiles[i].live.shockwave_hits,
                  b.fired.projectiles[i].live.shockwave_hits);
    }
}

TEST(BoomBlasterSmokeTest, AnOverchargedHeavyStillFires) {
    WorldState start = scenarioOne();
    start.agents[0].live.vitals.overcharge_remaining_ns = 2'000'000'000 * ns;
    Pair const r = run(start, aimAtLightsChest(), 1);
    EXPECT_EQ(r.shots, 1);
}

TEST(BoomBlasterBallisticAimTest, TheBoomBlasterOnTheLargeCarrierGetsNoBallisticAim) {
    PlayerState heavy = boomHeavy();
    heavy.live.look.laser_warmup_ns = k_laser_warmup_ns;
    heavy.live.look.large_laser_off = false;
    std::uint8_t const slot = heavy.live.slots.current;
    EXPECT_FALSE(ballisticAimApplies(heavy, slot, freeHeading()));

    // Control: the mortar (a gravity-bound round) on the same carrier gets it.
    heavy.spawn.loadout.weapons[slot] = WeaponType::k_mortar;
    ASSERT_TRUE(weapon::describe(weapon::projectile(WeaponType::k_mortar)).affected_by_gravity);
    EXPECT_TRUE(ballisticAimApplies(heavy, slot, freeHeading()));
}

namespace {

Vec3<double> unitOf(Vec3<ExactSpeed> const& v) {
    return normalized(Vec3<double>{static_cast<double>(v.x.numerical_value_in(mm / s)),
                                   static_cast<double>(v.y.numerical_value_in(mm / s)),
                                   static_cast<double>(v.z.numerical_value_in(mm / s))});
}

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::atan2(magnitude(cross(a, b)), dot(a, b));
}

}  // namespace

// A standing shooter's shotgun shot: the six launch directions average to the centre pellet's,
// and every ring pellet sits atan(k_shotgun_ring_tan) off it. Velocities are whole mm/s, so the
// angular tolerance is the quantisation's (2 mm/s over the launch speed), not 1e-6 rad.
TEST(ShotgunPatternSmokeTest, FiredPelletsRingTheCentreEvenly) {
    PlayerState shooter = standing(k_heavy, suit::SuitType::k_light, 0, 0, 0);
    shooter.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    shooter.spawn.loadout.weapons[slot] = WeaponType::k_shotgun;
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents.push_back(shooter);
    Pair const r = run(w, aimAt(20'000, 3'000, 2'500), 1);
    ASSERT_EQ(r.shots, 1);

    std::vector<ProjectileState> pellets;
    for (ProjectileState const& p : r.fired.projectiles) {
        if (p.spawn.weapon == WeaponType::k_shotgun) pellets.push_back(p);
    }
    ASSERT_EQ(pellets.size(), k_shotgun_pattern.size());
    std::sort(
        pellets.begin(), pellets.end(),
        [](ProjectileState const& a, ProjectileState const& b) { return a.spawn.id < b.spawn.id; });
    double const speed =
        weapon::describe(WeaponType::k_shotgun).launch_speed.numerical_value_in(mm / s);
    double const tolerance = 2.0 / speed;
    Vec3<double> const centre = unitOf(pellets[0].live.velocity);
    Vec3<double> sum{0.0, 0.0, 0.0};
    for (ProjectileState const& p : pellets) sum = sum + unitOf(p.live.velocity);
    EXPECT_NEAR(angleBetween(normalized(sum), centre), 0.0, tolerance);
    for (std::size_t k = 1; k < pellets.size(); ++k) {
        EXPECT_NEAR(angleBetween(unitOf(pellets[k].live.velocity), centre),
                    std::atan(k_shotgun_ring_tan), tolerance)
            << k;
    }
}

// A teammate just off the line at 10 m is reached by some parts of the cluster but not all, and
// is pushed forward and away from the line.
TEST(BoomBlasterSmokeTest, ATeammateAtTheClustersEdgeIsPushedByThePartsThatReachIt) {
    WorldState start = scenarioOne();
    for (PlayerState& a : start.agents) {
        if (a.spawn.agent_id == k_mate) {
            a.live.body.position = aimAt(10'000, 1'200, 0);
            a.live.body.prev_position = a.live.body.position;
        }
    }
    Pair const r = run(start, aimAtLightsChest(), 30);
    ASSERT_TRUE(r.parts_reaching.contains(k_mate));
    EXPECT_GE(r.parts_reaching.at(k_mate), 1);
    EXPECT_LT(r.parts_reaching.at(k_mate), static_cast<int>(weapon::describe(k_w).firing.pellets));
    Vec3<ExactSpeed> const mate = r.first_push.at(k_mate);
    EXPECT_GT(mate.x, 0 * mm / s);
    EXPECT_GT(mate.y, 0 * mm / s);
    for (DamageEvent const& d : r.damage) EXPECT_NE(d.target_agent, k_mate);
}

// A client that takes the world mid-flight off the wire and re-simulates it sees the same part
// radii, hit lists and bounces as the server.
TEST(BoomBlasterSmokeTest, AClientResimulatingThePartsSeesTheSameRadiiAndBounces) {
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents.push_back(boomHeavy());
    w.agents.push_back(standing(k_light, suit::SuitType::k_light, 6'000, 0, 2));
    // Aimed down at the floor 4 m ahead so parts bounce during the re-simulated span.
    Pair const r = run(w, aimAt(4'000, 0, 0), 3);
    ASSERT_EQ(r.shots, 1);

    GameMap const map = flatFloor();
    WorldState server = r.fired;
    WorldState client = deserializeWorldState(serializeWorldState(server));
    // The session rules are not on the wire; a client re-applies them (GameClient's overrides).
    client.rules.constraint = server.rules.constraint;
    client.rules.friendly_fire = server.rules.friendly_fire;
    int bounced = 0;
    for (int t = 0; t < 25; ++t) {
        auto idle = [](WorldState const& s) {
            WorldInput wi;
            for (std::size_t i = 0; i < s.agents.size(); ++i) {
                PlayerInputState in;
                in.controls.tick = s.tick + k_physics_tick_ns * ns;
                wi.agent_inputs.push_back(AgentInput(in));
            }
            return wi;
        };
        server = stepWorld(server, idle(server), map);
        client = stepWorld(client, idle(client), map);
        ASSERT_EQ(server.projectiles.size(), client.projectiles.size()) << t;
        for (std::size_t i = 0; i < server.projectiles.size(); ++i) {
            ProjectileState const& a = server.projectiles[i];
            ProjectileState const& b = client.projectiles[i];
            EXPECT_EQ(a.spawn.id, b.spawn.id);
            EXPECT_QUANTITY_EQ(projectileRadius(a, server.tick), projectileRadius(b, client.tick));
            ShockwaveHits const& ha = a.live.shockwave_hits;
            ShockwaveHits const& hb = b.live.shockwave_hits;
            EXPECT_EQ(ha.bounces, hb.bounces) << t << " part " << i;
            ASSERT_EQ(ha.agent_count, hb.agent_count) << t << " part " << i;
            for (std::size_t k = 0; k < ha.agent_count; ++k) {
                EXPECT_EQ(ha.agents[k], hb.agents[k]) << t << " part " << i;
            }
            ASSERT_EQ(ha.flag_count, hb.flag_count) << t << " part " << i;
            for (std::size_t k = 0; k < ha.flag_count; ++k) {
                EXPECT_EQ(ha.flags[k], hb.flags[k]) << t << " part " << i;
            }
            bounced = std::max<int>(bounced, a.live.shockwave_hits.bounces);
        }
    }
    EXPECT_GE(bounced, 1) << "setup: some part bounced in the re-simulated span";
}

}  // namespace unbound

namespace unbound {
namespace {

// A world with the boom heavy alone, or with one light standing on the firing line at `x_mm`.
WorldState lineWorld(std::optional<std::int64_t> light_x_mm) {
    WorldState w;
    w.rules.constraint = freeHeading();
    w.rules.friendly_fire = false;
    w.agents.push_back(boomHeavy());
    if (light_x_mm) {
        w.agents.push_back(standing(k_light, suit::SuitType::k_light, *light_x_mm, 0, 2));
    }
    return w;
}

std::int64_t lightsChestMm() {
    return suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm) / 2;
}

}  // namespace

// Every part flies its row's range of nominal flight (launch speed x lifetime) and then expires.
TEST(BoomBlasterRangeTest, APartFliesTheRowsRangeAndThenExpires) {
    GameMap const map = flatFloor();
    WorldState w = lineWorld(std::nullopt);
    double const tick_travel_mm =
        static_cast<double>(weapon::describe(k_w).launch_speed.numerical_value_in(mm / s)) *
        static_cast<double>(k_physics_tick_ns) / 1e9;
    double const range_mm = row().range.numerical_value_in(mm);
    std::map<std::uint64_t, double> flown_mm_by_part;
    std::map<std::uint64_t, bool> alive;
    int const max_ticks = static_cast<int>(std::ceil(range_mm / tick_travel_mm)) + 20;
    for (int t = 0; t < max_ticks; ++t) {
        PlayerInputState in;
        // Up and forward into open air, away from the floor.
        in.controls.aim_target = aimAt(100'000, 0, 40'000);
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        in.controls.fire_held = t == 0;
        in.intents.fire_pressed = t == 0;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        w = stepWorld(w, wi, map);
        for (auto& entry : alive) entry.second = false;
        for (ProjectileState const& p : w.projectiles) {
            if (p.spawn.weapon != k_w) continue;
            alive[p.spawn.id] = true;
            double const dx = (p.live.position.x - p.live.prev_position.x).numerical_value_in(mm);
            double const dy = (p.live.position.y - p.live.prev_position.y).numerical_value_in(mm);
            double const dz = (p.live.position.z - p.live.prev_position.z).numerical_value_in(mm);
            flown_mm_by_part[p.spawn.id] += std::hypot(dx, dy, dz);
        }
    }
    ASSERT_EQ(flown_mm_by_part.size(), 7U);
    for (auto const& [id, a] : alive) EXPECT_FALSE(a) << "part " << id << " outlived its range";
    for (auto const& [id, d] : flown_mm_by_part) {
        // The muzzle tick's travel may be partial; allow one tick's travel each way.
        EXPECT_NEAR(d, range_mm, 2.0 * tick_travel_mm) << "part " << id;
    }
}

// The push falls off as 1 - d / range: a target near the muzzle gets more than one far down the
// range, which the wave still reaches and pushes.
TEST(BoomBlasterRangeTest, ANearerTargetIsPushedHarderThanOneFarDownTheRange) {
    Pair const near = run(lineWorld(5'000), aimAt(5'000, 0, lightsChestMm()), 30);
    Pair const far = run(lineWorld(24'000), aimAt(24'000, 0, lightsChestMm()), 40);
    ASSERT_TRUE(near.first_push.contains(k_light));
    ASSERT_TRUE(far.first_push.contains(k_light));
    EXPECT_GT(far.first_push.at(k_light).x, 0 * mm / s);
    EXPECT_GT(near.first_push.at(k_light).x, far.first_push.at(k_light).x);
}

// The wave reaches past 25 m: a target halfway between 25 m and the row's range is pushed.
TEST(BoomBlasterRangeTest, ATargetBeyondTwentyFiveMetresWithinTheRangeIsPushed) {
    double const range_mm = row().range.numerical_value_in(mm);
    constexpr double k_beyond_mm = 25'000.0;
    ASSERT_GT(range_mm, k_beyond_mm);
    auto const x_mm = static_cast<std::int64_t>(std::llround((k_beyond_mm + range_mm) / 2.0));
    double const tick_travel_mm =
        static_cast<double>(weapon::describe(k_w).launch_speed.numerical_value_in(mm / s)) *
        static_cast<double>(k_physics_tick_ns) / 1e9;
    int const ticks = static_cast<int>(std::ceil(range_mm / tick_travel_mm)) + 10;
    Pair const r = run(lineWorld(x_mm), aimAt(x_mm, 0, lightsChestMm()), ticks);
    ASSERT_TRUE(r.first_push.contains(k_light)) << "light at " << x_mm << " mm";
    EXPECT_GT(r.first_push.at(k_light).x, 0 * mm / s);
}

}  // namespace unbound
