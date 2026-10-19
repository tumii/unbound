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
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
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
};

Vec3<ExactSpeed> velocityOver(WorldState const& fired, WorldState const& control, std::uint64_t id);

// Steps a fired and a control world `ticks` ticks; the heavy presses the trigger on the first tick
// of the fired world only, aiming at `aim`.
Pair run(WorldState const& start, Vec3Point<ExactLength> aim, int ticks) {
    GameMap const map = flatFloor();
    Pair r{start, start};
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
    w.agents.push_back(standing(k_light, suit::SuitType::k_light, 10'000, 0, 2));
    w.agents.push_back(standing(k_mate, suit::SuitType::k_medium, 10'000, 3'000, 1));
    return w;
}

Vec3Point<ExactLength> aimAtLightsChest() {
    auto const h = suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm);
    return aimAt(10'000, 0, h / 2);
}

}  // namespace

TEST(BoomBlasterSmokeTest, PushesTheLightForwardWithoutDamageAndThrowsTheShooterBack) {
    WorldState const start = scenarioOne();
    Pair const r = run(start, aimAtLightsChest(), 30);
    EXPECT_EQ(r.shots, 1);

    ASSERT_TRUE(r.first_push.contains(k_light));
    Vec3<ExactSpeed> const light = r.first_push.at(k_light);
    EXPECT_GT(light.x, 0 * mm / s);
    EXPECT_LT(abs(light.y), light.x);
    EXPECT_TRUE(r.damage.empty());

    // The teammate 3 m off the line moves only if a part reached it, and then away from the line.
    if (r.first_push.contains(k_mate)) {
        EXPECT_GE(r.first_push.at(k_mate).y, 0 * mm / s);
    } else {
        EXPECT_QUANTITY_EQ(0 * mm / s, deltaV(r, k_mate).x);
        EXPECT_QUANTITY_EQ(0 * mm / s, deltaV(r, k_mate).y);
        EXPECT_QUANTITY_EQ(0 * mm / s, deltaV(r, k_mate).z);
    }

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
    EXPECT_TRUE(r.fired.projectiles.empty());
}

TEST(BoomBlasterSmokeTest, OneShotSpawnsSevenPartsWithConsecutiveIds) {
    Pair const r = run(scenarioOne(), aimAtLightsChest(), 1);
    ASSERT_EQ(r.shots, 1);
    std::vector<std::uint64_t> ids;
    for (ProjectileState const& p : r.fired.projectiles) {
        if (p.spawn.weapon == k_w) ids.push_back(p.spawn.id);
    }
    ASSERT_EQ(ids.size(), 7U);
    std::sort(ids.begin(), ids.end());
    for (std::size_t i = 1; i < ids.size(); ++i) EXPECT_EQ(ids[i], ids[i - 1] + 1);
}

TEST(BoomBlasterSmokeTest, WithADamageShareTheLightTakesHitpointsFromThePushes) {
    WorldState start = scenarioOne();
    start.rules.shockwave_damage_percent = 10;
    Pair const r = run(start, aimAtLightsChest(), 30);
    std::int32_t total = 0;
    for (DamageEvent const& d : r.damage) {
        if (d.target_agent != k_light) continue;
        EXPECT_EQ(d.source_owner, k_heavy);
        EXPECT_EQ(d.weapon, k_w);
        // Each push deals 10 % of the rule's hitpoints; one part's push is at most peak / 7.
        double const most = 0.10 * bluntHitpoints(row().peak_impulse / 7.0);
        EXPECT_GT(d.amount, 0);
        EXPECT_LE(d.amount, std::llround(most));
        total += d.amount;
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

}  // namespace unbound
