/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/ballistic_aim.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/free_flight.hpp"
#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The pure elevation solve (ballisticFlight, ballisticLaunchDirection),
// the rule that picks which shots get it (ballisticAimApplies), the lifted aim point
// (ballisticAimTarget), and stepWorld's decide path launching toward it.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)
using weapon::ProjectileType;
using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 5;
constexpr std::uint64_t k_other = 9;
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr auto k_w3 = InventorySlot::k_weapon_3;
constexpr auto k_w4 = InventorySlot::k_weapon_4;

Vec3<Length> at(double x_mm, double y_mm, double z_mm) {
    return Vec3<Length>{x_mm * mm, y_mm * mm, z_mm * mm};
}

Vec3<Speed> const k_at_rest{0.0 * mm / s, 0.0 * mm / s, 0.0 * mm / s};

Speed speedOf(double mm_per_s) { return mm_per_s * mm / s; }

double elevationOf(Vec3<double> const& d) { return std::atan2(d.z, std::hypot(d.x, d.y)); }

double elevationOf(Vec3<Length> const& d) {
    return std::atan2(d.z.numerical_value_in(mm),
                      std::hypot(d.x.numerical_value_in(mm), d.y.numerical_value_in(mm)));
}

double horizontalMm(Vec3<Length> const& d) {
    return std::hypot(d.x.numerical_value_in(mm), d.y.numerical_value_in(mm));
}

Vec3<Length> asLength(Vec3Point<ExactLength> const& p) { return Vec3<Length>{p.x, p.y, p.z}; }

bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

// The closed-form low-arc elevation of a drag-free point mass.
double closedFormLowArc(double v_mm_s, double d_mm, double h_mm) {
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    double const v2 = v_mm_s * v_mm_s;
    return std::atan((v2 - std::sqrt(v2 * v2 - g * (g * d_mm * d_mm + 2.0 * h_mm * v2))) /
                     (g * d_mm));
}

// --- ballisticFlight ---

TEST(BallisticFlightTest, AStraightFlyingBodyAtTheLineOfSightReachesTheTargetsHeight) {
    ASSERT_FALSE(weapon::describe(ProjectileType::k_rail_slug).affected_by_gravity);
    Vec3<Length> const origin = at(0, 0, 1000);
    Vec3<Length> const target = at(60'000, 80'000, 11'000);
    double const los = elevationOf(target - origin);
    BallisticFlight const f = ballisticFlight(origin, target, k_at_rest, speedOf(200'000.0),
                                              ProjectileType::k_rail_slug, los, 1000);
    EXPECT_TRUE(f.reaches);
    EXPECT_LT(std::abs(f.height_error_mm), 1.0);
    EXPECT_LT(f.closest_mm, 1.0);
}

TEST(BallisticFlightTest, AGravityBodyAtTheLineOfSightPassesBelowTheTarget) {
    ASSERT_TRUE(weapon::describe(ProjectileType::k_mortar_shell).affected_by_gravity);
    Vec3<Length> const origin = at(0, 0, 1500);
    Vec3<Length> const target = at(20'000, 0, 0);
    BallisticFlight const f =
        ballisticFlight(origin, target, k_at_rest, speedOf(50'000.0),
                        ProjectileType::k_mortar_shell, elevationOf(target - origin), 1000);
    ASSERT_TRUE(f.reaches);
    EXPECT_LT(f.height_error_mm, 0.0);
}

TEST(BallisticFlightTest, ASteepShotAtAFarTargetDoesNotReach) {
    Vec3<Length> const origin = at(0, 0, 0);
    Vec3<Length> const target = at(400'000, 0, 0);
    BallisticFlight const f = ballisticFlight(origin, target, k_at_rest, speedOf(30'000.0),
                                              ProjectileType::k_mortar_shell, 80.0 * k_deg, 1000);
    EXPECT_FALSE(f.reaches);
    EXPECT_EQ(f.height_error_mm, 0.0);
}

TEST(BallisticFlightTest, ClosestNeverExceedsTheStartDistance) {
    Vec3<Length> const origin = at(0, 0, 1000);
    Vec3<Length> const target = at(30'000, -10'000, 3000);
    double const start = std::hypot(horizontalMm(target - origin), 2000.0);
    for (ProjectileType const body : {ProjectileType::k_mortar_shell, ProjectileType::k_bolt,
                                      ProjectileType::k_rail_slug, ProjectileType::k_grenade}) {
        for (int e = -80; e <= 80; e += 10) {
            BallisticFlight const f = ballisticFlight(origin, target, k_at_rest, speedOf(40'000.0),
                                                      body, e * k_deg, 1000);
            EXPECT_LE(f.closest_mm, start + 1e-6) << "elevation " << e;
            EXPECT_GE(f.closest_mm, 0.0);
            if (!f.reaches) {
                EXPECT_EQ(f.height_error_mm, 0.0);
            }
        }
    }
}

TEST(BallisticFlightTest, OneTickReachesANearTargetButNotAFarOne) {
    Vec3<Length> const origin = at(0, 0, 0);
    BallisticFlight const near =
        ballisticFlight(origin, at(500, 0, 0), k_at_rest, speedOf(1'000'000.0),
                        ProjectileType::k_rail_slug, 0.0, 1);
    EXPECT_TRUE(near.reaches);
    EXPECT_LT(std::abs(near.height_error_mm), 1.0);
    BallisticFlight const far =
        ballisticFlight(origin, at(100'000, 0, 0), k_at_rest, speedOf(1'000'000.0),
                        ProjectileType::k_rail_slug, 0.0, 1);
    EXPECT_FALSE(far.reaches);
    EXPECT_LE(far.closest_mm, 100'000.0);
}

TEST(BallisticFlightTest, ATargetBelowTheOriginIsReachedAlongTheDownwardLineOfSight) {
    Vec3<Length> const origin = at(0, 0, 20'000);
    Vec3<Length> const target = at(0, 30'000, 0);
    double const los = elevationOf(target - origin);
    ASSERT_LT(los, 0.0);
    BallisticFlight const f = ballisticFlight(origin, target, k_at_rest, speedOf(300'000.0),
                                              ProjectileType::k_rail_slug, los, 1000);
    EXPECT_TRUE(f.reaches);
    EXPECT_LT(std::abs(f.height_error_mm), 1.0);
    BallisticFlight const g = ballisticFlight(origin, target, k_at_rest, speedOf(30'000.0),
                                              ProjectileType::k_mortar_shell, los, 1000);
    ASSERT_TRUE(g.reaches);
    EXPECT_LT(g.height_error_mm, 0.0);
}

// --- ballisticLaunchDirection ---

TEST(BallisticLaunchDirectionTest, TheResultIsUnitAndOnTheTargetsBearing) {
    Vec3<Length> const origin = at(1000, 2000, 500);
    Vec3<Length> const target = at(21'000, -13'000, 0);
    Vec3<double> const d = ballisticLaunchDirection(origin, target, k_at_rest, speedOf(40'000.0),
                                                    ProjectileType::k_grenade, 1000)
                               .direction;
    EXPECT_NEAR(magnitude(d), 1.0, 1e-9);
    double const ax = 20'000.0;
    double const ay = -15'000.0;
    EXPECT_NEAR(d.x * ay - d.y * ax, 0.0, 1e-6 * std::hypot(ax, ay));
    EXPECT_GT(d.x * ax + d.y * ay, 0.0);
}

TEST(BallisticLaunchDirectionTest, AStraightFlyingBodyFromRestPointsAtTheTarget) {
    Vec3<Length> const origin = at(0, 0, 1000);
    Vec3<Length> const target = at(40'000, 30'000, 6000);
    Vec3<double> const d = ballisticLaunchDirection(origin, target, k_at_rest, speedOf(100'000.0),
                                                    ProjectileType::k_rail_slug, 1000)
                               .direction;
    Vec3<Length> const to = target - origin;
    double const n = magnitude(to).numerical_value_in(mm);
    EXPECT_NEAR(d.x, to.x.numerical_value_in(mm) / n, 1e-5);
    EXPECT_NEAR(d.y, to.y.numerical_value_in(mm) / n, 1e-5);
    EXPECT_NEAR(d.z, to.z.numerical_value_in(mm) / n, 1e-5);
}

TEST(BallisticLaunchDirectionTest, ALowDragBodyMatchesTheClosedFormLowArcAtShortAndMediumRange) {
    constexpr double k_v = 60'000.0;
    struct Case {
        double d_mm;
        double h_mm;
    };
    for (Case const c : {Case{15'000.0, 0.0}, Case{40'000.0, 1000.0}, Case{80'000.0, -2000.0}}) {
        Vec3<Length> const origin = at(0, 0, 2000);
        Vec3<Length> const target = at(c.d_mm, 0, 2000 + c.h_mm);
        Vec3<double> const d = ballisticLaunchDirection(origin, target, k_at_rest, speedOf(k_v),
                                                        ProjectileType::k_bolt, 1000)
                                   .direction;
        EXPECT_NEAR(elevationOf(d), closedFormLowArc(k_v, c.d_mm, c.h_mm), 1.0 * k_deg)
            << "D " << c.d_mm;
    }
}

TEST(BallisticLaunchDirectionTest, TheFlightAtTheResultHitsTheTargetWithinHalfAPercentOfRange) {
    for (ProjectileType const body :
         {ProjectileType::k_bolt, ProjectileType::k_grenade, ProjectileType::k_mortar_shell}) {
        for (double const dist : {10'000.0, 35'000.0, 60'000.0}) {
            Vec3<Length> const origin = at(0, 0, 1800);
            Vec3<Length> const target = at(0, -dist, 200);
            Speed const v = speedOf(45'000.0);
            Vec3<double> const d =
                ballisticLaunchDirection(origin, target, k_at_rest, v, body, 1000).direction;
            BallisticFlight const f =
                ballisticFlight(origin, target, k_at_rest, v, body, elevationOf(d), 1000);
            ASSERT_TRUE(f.reaches) << "body " << static_cast<int>(body) << " D " << dist;
            EXPECT_LT(std::abs(f.height_error_mm), 0.005 * dist)
                << "body " << static_cast<int>(body) << " D " << dist;
        }
    }
}

TEST(BallisticLaunchDirectionTest, WithTwoArcsThroughTheTargetTheLowerOneIsReturned) {
    constexpr double k_v = 40'000.0;
    constexpr double k_dist = 50'000.0;
    ASSERT_FALSE(std::isnan(closedFormLowArc(k_v, k_dist, 0.0)));
    Vec3<Length> const origin = at(0, 0, 0);
    Vec3<Length> const target = at(k_dist, 0, 0);
    Vec3<double> const d = ballisticLaunchDirection(origin, target, k_at_rest, speedOf(k_v),
                                                    ProjectileType::k_bolt, 1000)
                               .direction;
    EXPECT_GT(elevationOf(d), 0.0);
    EXPECT_LT(elevationOf(d), 45.0 * k_deg);
    BallisticFlight const steep = ballisticFlight(origin, target, k_at_rest, speedOf(k_v),
                                                  ProjectileType::k_bolt, 60.0 * k_deg, 1000);
    ASSERT_TRUE(steep.reaches);
    EXPECT_GE(steep.height_error_mm, 0.0);
}

TEST(BallisticLaunchDirectionTest,
     OutOfReachGivesAPositiveElevationThrowingAtLeastAsFarAsAnyCandidate) {
    Vec3<Length> const origin = at(0, 0, 1500);
    Vec3<Length> const target = at(300'000, 0, 0);
    Speed const v = speedOf(30'000.0);
    ProjectileType const body = ProjectileType::k_mortar_shell;
    BallisticDirection const solved =
        ballisticLaunchDirection(origin, target, k_at_rest, v, body, k_ballistic_max_ticks);
    EXPECT_FALSE(solved.reaches);
    double const e = elevationOf(solved.direction);
    EXPECT_GT(e, 0.0);
    BallisticFlight const chosen =
        ballisticFlight(origin, target, k_at_rest, v, body, e, k_ballistic_max_ticks);
    EXPECT_FALSE(chosen.reaches);
    ASSERT_TRUE(chosen.range_mm.has_value());
    for (int deg = -k_ballistic_scan_limit_deg; deg <= k_ballistic_scan_limit_deg;
         deg += k_ballistic_scan_step_deg) {
        BallisticFlight const c =
            ballisticFlight(origin, target, k_at_rest, v, body, deg * k_deg, k_ballistic_max_ticks);
        EXPECT_GE(*chosen.range_mm, c.range_mm.value_or(0.0) - 1e-6)
            << "candidate " << deg << " deg";
    }
}

TEST(BallisticLaunchDirectionTest, AForwardShooterVelocityLowersTheElevationABackwardOneRaisesIt) {
    Vec3<Length> const origin = at(0, 0, 1500);
    Vec3<Length> const target = at(0, 40'000, 0);
    Speed const v = speedOf(35'000.0);
    auto const elevation = [&](double vy) {
        Vec3<Speed> const shooter{0.0 * mm / s, vy * mm / s, 0.0 * mm / s};
        return elevationOf(
            ballisticLaunchDirection(origin, target, shooter, v, ProjectileType::k_grenade, 1000)
                .direction);
    };
    double const rest = elevation(0.0);
    EXPECT_LT(elevation(10'000.0), rest);
    EXPECT_GT(elevation(-10'000.0), rest);
}

// --- agents ---

// A grounded `suit` with full energy and armour at `feet`, no numbered weapon, and its wrist laser
// warm (held, or its large weapon drawn, longer than the warm-up).
PlayerState suitAt(std::uint64_t id, suit::SuitType suit, Vec3Point<ExactLength> feet) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.grounded = true;
    p.live.look.laser_warmup_ns = k_laser_warmup_ns;
    p.live.look.guided = true;
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        p.spawn.loadout.weapons[static_cast<std::size_t>(s)] = WeaponType::k_none;
    }
    return p;
}

void putInSlot(PlayerState& p, InventorySlot slot, WeaponType w) {
    auto const i = static_cast<std::size_t>(slot);
    p.spawn.loadout.weapons[i] = w;
    p.live.slots.magazine_rounds[i] = magazineRounds(w);
}

void select(PlayerState& p, InventorySlot slot) {
    p.live.slots.current = static_cast<std::uint8_t>(slot);
}

// A heavy with `w` alone in position 4 (the large carrier for a large weapon), selected and
// spun up (a chaingun held for its whole spin-up).
PlayerState heavyWith(WeaponType w, InventorySlot slot = k_w4) {
    PlayerState p = suitAt(k_shooter, suit::SuitType::k_heavy, Vec3Point<ExactLength>{});
    putInSlot(p, slot, w);
    select(p, slot);
    p.live.slots.spin_ns = weaponSpinup(w);
    return p;
}

// A heavy whose medium gravity weapon lands on the large carrier (the medium carrier already
// taken by position 3, loadout.hpp's carrierClass example).
PlayerState heavyWithMediumOnLarge(WeaponType w) {
    PlayerState p = heavyWith(w, k_w4);
    putInSlot(p, k_w3, WeaponType::k_chaingun_m);
    return p;
}

std::uint8_t slotOf(InventorySlot s) { return static_cast<std::uint8_t>(s); }

std::vector<WeaponType> const k_large_gravity{
    WeaponType::k_chaingun_l, WeaponType::k_impaler_l, WeaponType::k_imploder_l,
    WeaponType::k_grenade_launcher_l, WeaponType::k_mortar};

// --- ballisticAimApplies ---

TEST(BallisticAimAppliesTest, EveryGravityWeaponOnTheHeavysLargeCarrierApplies) {
    for (WeaponType const w : k_large_gravity) {
        PlayerState const p = heavyWith(w);
        ASSERT_EQ(carrierClass(p.spawn.suit_type, p.spawn.loadout.weapons, k_w4),
                  weapon::WeaponCategoryType::k_large)
            << weapon::name(w);
        EXPECT_TRUE(ballisticAimApplies(p, slotOf(k_w4), freeHeading())) << weapon::name(w);
    }
}

TEST(BallisticAimAppliesTest, DiscAndShurikenLargeDoNotApply) {
    for (WeaponType const w : {WeaponType::k_disc_launcher_l, WeaponType::k_shuriken_launcher_l}) {
        PlayerState const p = heavyWith(w);
        ASSERT_EQ(carrierClass(p.spawn.suit_type, p.spawn.loadout.weapons, k_w4),
                  weapon::WeaponCategoryType::k_large);
        EXPECT_FALSE(ballisticAimApplies(p, slotOf(k_w4), freeHeading())) << weapon::name(w);
    }
}

TEST(BallisticAimAppliesTest, AClampedSessionNeverApplies) {
    for (WeaponType const w : k_large_gravity) {
        EXPECT_FALSE(ballisticAimApplies(heavyWith(w), slotOf(k_w4), clampedTo(Slice{})))
            << weapon::name(w);
    }
}

std::vector<WeaponType> gravityHandWeapons() {
    std::vector<WeaponType> out;
    for (auto i = 1U; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        weapon::WeaponCategoryType const c = weapon::category(w);
        bool const carried = c == weapon::WeaponCategoryType::k_side_arm ||
                             c == weapon::WeaponCategoryType::k_small ||
                             c == weapon::WeaponCategoryType::k_medium ||
                             c == weapon::WeaponCategoryType::k_large;
        if (carried && weapon::describe(w).launch_speed > 0 * mm / s &&
            weapon::describe(weapon::projectile(w)).affected_by_gravity) {
            out.push_back(w);
        }
    }
    return out;
}

TEST(BallisticAimAppliesTest, AdmittedLoadoutsOfLightAndMediumSuitsNeverApply) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        int admitted = 0;
        for (WeaponType const w : gravityHandWeapons()) {
            for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                          InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
                PlayerState q = suitAt(k_shooter, suit, Vec3Point<ExactLength>{});
                putInSlot(q, s, w);
                if (!capacityHolds(q.spawn.suit_type, q.spawn.loadout.weapons)) continue;
                ++admitted;
                EXPECT_FALSE(ballisticAimApplies(q, slotOf(s), freeHeading()))
                    << weapon::name(w) << " slot " << static_cast<int>(s);
            }
        }
        EXPECT_GT(admitted, 0);
    }
}

TEST(BallisticAimAppliesTest, AnOverCapacityLargeGravityWeaponOnALightOrMediumSuitApplies) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        PlayerState p = suitAt(k_shooter, suit, Vec3Point<ExactLength>{});
        putInSlot(p, k_w4, WeaponType::k_mortar);
        ASSERT_FALSE(capacityHolds(p.spawn.suit_type, p.spawn.loadout.weapons));
        EXPECT_TRUE(ballisticAimApplies(p, slotOf(k_w4), freeHeading()));
        EXPECT_FALSE(ballisticAimApplies(p, slotOf(k_w4), clampedTo(Slice{})));
    }
}

TEST(BallisticAimAppliesTest, AGravityWeaponOnAHeavysSmallOrSideArmCarrierDoesNotApply) {
    int seen = 0;
    for (WeaponType const w : gravityHandWeapons()) {
        PlayerState p = heavyWith(WeaponType::k_mortar);
        putInSlot(p, InventorySlot::k_weapon_1, w);
        if (!capacityHolds(p.spawn.suit_type, p.spawn.loadout.weapons)) continue;
        weapon::WeaponCategoryType const c =
            carrierClass(p.spawn.suit_type, p.spawn.loadout.weapons, InventorySlot::k_weapon_1);
        if (c != weapon::WeaponCategoryType::k_small && c != weapon::WeaponCategoryType::k_side_arm)
            continue;
        ++seen;
        EXPECT_FALSE(ballisticAimApplies(p, slotOf(InventorySlot::k_weapon_1), freeHeading()))
            << weapon::name(w);
        EXPECT_TRUE(ballisticAimApplies(p, slotOf(k_w4), freeHeading())) << weapon::name(w);
    }
    EXPECT_GT(seen, 0);
}

TEST(BallisticAimAppliesTest, AMediumWeaponAppliesOnTheLargeCarrierButNotOnTheMedium) {
    for (WeaponType const w : {WeaponType::k_grenade_launcher_m, WeaponType::k_impaler_m}) {
        PlayerState on_medium = heavyWith(w, k_w3);
        ASSERT_EQ(carrierClass(on_medium.spawn.suit_type, on_medium.spawn.loadout.weapons, k_w3),
                  weapon::WeaponCategoryType::k_medium);
        EXPECT_FALSE(ballisticAimApplies(on_medium, slotOf(k_w3), freeHeading()))
            << weapon::name(w);
        PlayerState const on_large = heavyWithMediumOnLarge(w);
        ASSERT_EQ(carrierClass(on_large.spawn.suit_type, on_large.spawn.loadout.weapons, k_w4),
                  weapon::WeaponCategoryType::k_large);
        EXPECT_TRUE(ballisticAimApplies(on_large, slotOf(k_w4), freeHeading())) << weapon::name(w);
    }
}

TEST(BallisticAimAppliesTest, MeleeArmAndEmptySlotsNeverApply) {
    PlayerState p = heavyWith(WeaponType::k_mortar);
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        WeaponType::k_grenade_impact_explosive;
    EXPECT_FALSE(ballisticAimApplies(p, slotOf(InventorySlot::k_melee), freeHeading()));
    EXPECT_FALSE(ballisticAimApplies(p, slotOf(InventorySlot::k_arm), freeHeading()));
    EXPECT_FALSE(ballisticAimApplies(p, slotOf(InventorySlot::k_weapon_1), freeHeading()));
}

// --- ballisticAimTarget ---

// View pitch whose eye ray meets the floor `ahead_mm` in front of `p` (yaw 0, +x).
std::int16_t pitchOnFloorAhead(PlayerState const& p, double ahead_mm) {
    double const eye_z = eyePoint(p).z.numerical_value_in(mm);
    return pitchToQuantum(-std::atan2(eye_z, ahead_mm));
}

std::uint64_t firstId(PlayerState const& p) {
    return (p.spawn.agent_id << 32U) | p.live.projectiles_spawned;
}

LaserRayHit laserOf(std::vector<PlayerState> const& agents, GameMap const& map,
                    PlayerState const& author) {
    return castLaserRay(agents, map, author.spawn.agent_id, eyePoint(author),
                        aimDirFromViewAngles(author), k_marker_laser_range_mm,
                        k_marker_laser_solid_step_mm);
}

Length bodyRadius(WeaponType w) { return Length{weapon::describe(weapon::projectile(w)).radius}; }

// The mark the header documents: the ray's end, lifted by the body radius on a solid.
Vec3<Length> markOf(LaserRayHit const& hit, WeaponType w) {
    Vec3<Length> m = hit.end;
    if (hit.solid) m.z = m.z + bodyRadius(w);
    return m;
}

Vec3Point<ExactLength> const k_plain_aim{35'000 * mm, 0 * mm, 0 * mm};

TEST(BallisticAimTargetTest, ALaserOnTheSkyReturnsTheAimPointExactly) {
    GameMap const map = vastFlatFloor();
    PlayerState p = heavyWith(WeaponType::k_mortar);
    p.live.look.view_pitch = pitchToQuantum(20.0 * k_deg);
    std::vector<PlayerState> const agents{p};
    ASSERT_FALSE(laserOf(agents, map, p).solid);
    Vec3Point<ExactLength> const r =
        ballisticAimTarget(agents, map, freeHeading(), p, slotOf(k_w4), k_plain_aim, firstId(p));
    EXPECT_TRUE(samePoint(r, k_plain_aim));
}

TEST(BallisticAimTargetTest, AShotTheRuleDoesNotCoverReturnsTheAimPointExactly) {
    GameMap const map = vastFlatFloor();
    for (bool const clamped : {true, false}) {
        PlayerState p =
            clamped ? heavyWith(WeaponType::k_mortar) : heavyWith(WeaponType::k_disc_launcher_l);
        p.live.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
        std::vector<PlayerState> const agents{p};
        ASSERT_TRUE(laserOf(agents, map, p).solid);
        MovementConstraint const c = clamped ? clampedTo(Slice{}) : freeHeading();
        Vec3Point<ExactLength> const r =
            ballisticAimTarget(agents, map, c, p, slotOf(k_w4), k_plain_aim, firstId(p));
        EXPECT_TRUE(samePoint(r, k_plain_aim)) << (clamped ? "clamped" : "disc");
    }
}

TEST(BallisticAimTargetTest, ALaserOnTheFloorLiftsTheMortarsAimAboveTheMarksLineOfSight) {
    GameMap const map = vastFlatFloor();
    PlayerState p = heavyWith(WeaponType::k_mortar);
    p.live.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
    std::vector<PlayerState> const agents{p};
    LaserRayHit const hit = laserOf(agents, map, p);
    ASSERT_TRUE(hit.solid);
    Vec3<Length> const mark = markOf(hit, WeaponType::k_mortar);
    Vec3Point<ExactLength> const r =
        ballisticAimTarget(agents, map, freeHeading(), p, slotOf(k_w4), k_plain_aim, firstId(p));
    Vec3<Length> const muzzle = asLength(fireLaunchBasis(p, r, firstId(p)).origin);
    EXPECT_GT(elevationOf(asLength(r) - muzzle), elevationOf(mark - muzzle));
}

TEST(BallisticAimTargetTest, TheResultLiesNearTheMarksBearingFromTheShotsRealMuzzle) {
    GameMap const map = vastFlatFloor();
    for (WeaponType const w : k_large_gravity) {
        PlayerState p = heavyWith(w);
        p.live.look.view_yaw = yawToQuantum(30.0 * k_deg);
        p.live.look.view_pitch = pitchOnFloorAhead(p, 25'000.0);
        std::vector<PlayerState> const agents{p};
        LaserRayHit const hit = laserOf(agents, map, p);
        ASSERT_TRUE(hit.solid);
        Vec3<Length> const mark = markOf(hit, w);
        Vec3Point<ExactLength> const r = ballisticAimTarget(agents, map, freeHeading(), p,
                                                            slotOf(k_w4), k_plain_aim, firstId(p));
        Vec3<Length> const muzzle = asLength(fireLaunchBasis(p, r, firstId(p)).origin);
        Vec3<Length> const to_r = asLength(r) - muzzle;
        Vec3<Length> const to_mark = mark - muzzle;
        double const bearing_r =
            std::atan2(to_r.y.numerical_value_in(mm), to_r.x.numerical_value_in(mm));
        double const bearing_mark =
            std::atan2(to_mark.y.numerical_value_in(mm), to_mark.x.numerical_value_in(mm));
        EXPECT_NEAR(bearing_r, bearing_mark, 2e-3) << weapon::name(w);
    }
}

TEST(BallisticAimTargetTest, ALaserOnAnAgentAimsAtTheEntryPointWithoutTheRadiusLift) {
    GameMap const map = vastFlatFloor();
    PlayerState p = heavyWith(WeaponType::k_mortar);
    PlayerState const enemy = suitAt(k_other, suit::SuitType::k_heavy,
                                     Vec3Point<ExactLength>{25'000 * mm, 0 * mm, 0 * mm});
    std::vector<PlayerState> agents{p, enemy};
    LaserRayHit const hit = laserOf(agents, map, p);
    ASSERT_TRUE(hit.agent_id.has_value());
    ASSERT_EQ(*hit.agent_id, k_other);
    ASSERT_FALSE(hit.solid);
    Vec3Point<ExactLength> const r =
        ballisticAimTarget(agents, map, freeHeading(), p, slotOf(k_w4), k_plain_aim, firstId(p));
    EXPECT_FALSE(samePoint(r, k_plain_aim));
    LaunchBasis const basis = fireLaunchBasis(p, r, firstId(p));
    Vec3<Length> const muzzle = asLength(basis.origin);
    double const e = elevationOf(asLength(r) - muzzle);
    Speed const v = weapon::describe(WeaponType::k_mortar).launch_speed;
    Vec3<Length> const entry = hit.end;
    Vec3<Length> lifted = entry;
    lifted.z = lifted.z + bodyRadius(WeaponType::k_mortar);
    BallisticFlight const to_entry = ballisticFlight(
        muzzle, entry, k_at_rest, v, ProjectileType::k_mortar_shell, e, k_ballistic_max_ticks);
    BallisticFlight const to_lifted = ballisticFlight(
        muzzle, lifted, k_at_rest, v, ProjectileType::k_mortar_shell, e, k_ballistic_max_ticks);
    ASSERT_TRUE(to_entry.reaches);
    ASSERT_TRUE(to_lifted.reaches);
    EXPECT_LT(std::abs(to_entry.height_error_mm), 0.005 * horizontalMm(entry - muzzle));
    EXPECT_LT(std::abs(to_entry.height_error_mm), std::abs(to_lifted.height_error_mm));
}

// --- ballisticMark: the laser's reach ---

TEST(BallisticMarkTest, AFloorMarkSevenHundredMetresOutIsWithinTheLaserRangeAndIsTheMark) {
    GameMap const map = kilometreFlatFloor();
    PlayerState p = heavyWith(WeaponType::k_chaingun_l);
    p.live.look.view_pitch = pitchOnFloorAhead(p, 700'000.0);
    std::vector<PlayerState> const agents{p};
    LaserRayHit const hit = laserOf(agents, map, p);
    ASSERT_TRUE(hit.solid);
    // Beyond a few-hundred-metre range, within k_marker_laser_range_mm.
    double const ahead_mm = horizontalMm(hit.end - asLength(p.live.body.position));
    EXPECT_GT(ahead_mm, 600'000.0);
    EXPECT_LT(ahead_mm, k_marker_laser_range_mm);
    std::optional<Vec3Point<ExactLength>> const mark =
        ballisticMark(agents, map, freeHeading(), p, slotOf(k_w4));
    ASSERT_TRUE(mark.has_value());
    Vec3<Length> const expected = markOf(hit, WeaponType::k_chaingun_l);
    EXPECT_QUANTITY_NEAR(Length{mark->x}, expected.x, 0.5 * mm);
    EXPECT_QUANTITY_NEAR(Length{mark->y}, expected.y, 0.5 * mm);
    EXPECT_QUANTITY_NEAR(Length{mark->z}, expected.z, 0.5 * mm);
}

// --- stepWorld: the decide path launches toward the lifted aim point ---

struct Shot {
    AgentAction action;
    PlayerState author;
    WorldState world;
};

WorldState sceneFor(PlayerState const& shooter, bool clamped) {
    WorldState w;
    w.rules.constraint = clamped ? clampedTo(Slice{}) : freeHeading();
    w.agents.push_back(shooter);
    return w;
}

PlayerInputState fireAt(WorldState const& w, std::int16_t pitch, Vec3Point<ExactLength> aim) {
    PlayerInputState in;
    in.controls.tick = w.tick + k_physics_tick_ns * ns;
    in.controls.view_pitch = pitch;
    in.controls.aim_target = aim;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    return in;
}

std::optional<Shot> fireOnce(WorldState const& w, GameMap const& map, PlayerInputState const& in) {
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(in));
    WorldStepEvents events;
    WorldState const next = stepWorld(w, wi, map, nullptr, &events);
    for (AgentActionRecord const& r : events.actions) {
        if (r.agent_id == k_shooter && r.action.kind == ActionKind::k_fire) {
            for (PlayerState const& a : next.agents) {
                if (a.spawn.agent_id == k_shooter) return Shot{r.action, a, next};
            }
        }
    }
    return std::nullopt;
}

// Steps without input until the round first meets the floor (z = 0): its despawn point, or, at
// the first tick its centre is within its radius plus one tick of vertical travel of the floor,
// the point where that tick's velocity carries its surface onto the floor.
std::optional<Vec3<Length>> firstFloorContact(WorldState w, GameMap const& map, std::uint64_t id,
                                              WeaponType weapon) {
    double const radius = bodyRadius(weapon).numerical_value_in(mm);
    double const tick_s = k_physics_tick.numerical_value_in(s);
    for (int t = 0; t < k_ballistic_max_ticks; ++t) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        w = stepWorld(w, wi, map, nullptr, &events);
        for (DespawnEvent const& d : events.despawns) {
            if (d.projectile_id == id) return asLength(d.position);
        }
        for (ProjectileState const& p : w.projectiles) {
            if (p.spawn.id != id) continue;
            double const z = p.live.position.z.numerical_value_in(mm);
            double const vz =
                std::abs(static_cast<double>(p.live.velocity.z.numerical_value_in(mm / s)));
            if (z - radius > vz * tick_s) continue;
            double const dt = vz > 0.0 ? std::max(0.0, z - radius) / vz : 0.0;
            Vec3<Length> contact = asLength(p.live.position);
            contact.x = contact.x +
                        static_cast<double>(p.live.velocity.x.numerical_value_in(mm / s)) * dt * mm;
            contact.y = contact.y +
                        static_cast<double>(p.live.velocity.y.numerical_value_in(mm / s)) * dt * mm;
            return contact;
        }
    }
    return std::nullopt;
}

double horizontalMiss(Vec3<Length> const& a, Vec3<Length> const& b) { return horizontalMm(a - b); }

struct Landing {
    Vec3<Length> mark;
    double miss_mm = 0.0;
    double distance_mm = 0.0;
    Shot shot;
};

std::optional<Landing> landOnFloor(PlayerState const& shooter, bool clamped, double ahead_mm,
                                   GameMap const& map, WeaponType w) {
    WorldState const w0 = sceneFor(shooter, clamped);
    std::int16_t const pitch = pitchOnFloorAhead(shooter, ahead_mm);
    Vec3Point<ExactLength> const plain{std::llround(ahead_mm) * mm, 0 * mm, 0 * mm};
    std::optional<Shot> const shot = fireOnce(w0, map, fireAt(w0, pitch, plain));
    if (!shot) return std::nullopt;
    LaserRayHit const hit = laserOf(shot->world.agents, map, shot->author);
    Vec3<Length> const mark = markOf(hit, w);
    std::optional<Vec3<Length>> const contact =
        firstFloorContact(shot->world, map, shot->action.first_projectile_id, w);
    if (!contact) return std::nullopt;
    Vec3<Length> const eye = eyePoint(shot->author);
    return Landing{mark, horizontalMiss(*contact, mark), horizontalMiss(mark, eye), *shot};
}

void expectLandsOnTheMark(PlayerState const& shooter, WeaponType w, double ahead_mm,
                          GameMap const& map) {
    std::optional<Landing> const with = landOnFloor(shooter, false, ahead_mm, map, w);
    ASSERT_TRUE(with.has_value()) << weapon::name(w) << ": no shot or no floor contact";
    Vec3<Length> const origin = asLength(with->shot.action.basis.origin);
    Vec3<ExactSpeed> const sv = with->shot.author.live.body.velocity;
    Vec3<Speed> const shooter_v{Speed{sv.x}, Speed{sv.y}, Speed{sv.z}};
    Speed const launch = weapon::describe(w).launch_speed;
    ProjectileType const body = weapon::projectile(w);
    Vec3<double> const d = ballisticLaunchDirection(origin, with->mark, shooter_v, launch, body,
                                                    ballisticFlightTicks(w))
                               .direction;
    BallisticFlight const reach = ballisticFlight(origin, with->mark, shooter_v, launch, body,
                                                  elevationOf(d), ballisticFlightTicks(w));
    ASSERT_TRUE(reach.reaches) << weapon::name(w) << " cannot reach " << ahead_mm << " mm";
    ASSERT_LT(std::abs(reach.height_error_mm), 0.005 * horizontalMm(with->mark - origin))
        << weapon::name(w) << " out of reach at " << ahead_mm << " mm";
    std::optional<Landing> const without = landOnFloor(shooter, true, ahead_mm, map, w);
    ASSERT_TRUE(without.has_value()) << weapon::name(w) << ": clamped run has no contact";
    double const tolerance = std::max(1500.0, 0.05 * with->distance_mm);
    EXPECT_LT(with->miss_mm, tolerance) << weapon::name(w) << " at " << ahead_mm << " mm";
    EXPECT_LE(with->miss_mm, without->miss_mm) << weapon::name(w) << " at " << ahead_mm << " mm";
}

TEST(BallisticAimWorldTest, EveryLargeCarrierGravityWeaponLandsOnTheLaseredFloor) {
    GameMap const map = vastFlatFloor();
    for (WeaponType const w : k_large_gravity) {
        expectLandsOnTheMark(heavyWith(w), w, 30'000.0, map);
    }
    expectLandsOnTheMark(heavyWithMediumOnLarge(WeaponType::k_grenade_launcher_m),
                         WeaponType::k_grenade_launcher_m, 30'000.0, map);
}

TEST(BallisticAimWorldTest, TheMortarLandsOnTheMarkAtSeveralTensOfMetres) {
    GameMap const map = vastFlatFloor();
    for (double const ahead : {20'000.0, 45'000.0, 70'000.0}) {
        expectLandsOnTheMark(heavyWith(WeaponType::k_mortar), WeaponType::k_mortar, ahead, map);
    }
}

TEST(BallisticAimWorldTest, AClampedSessionOrASkyLaserLaunchesTowardThePlainAimPoint) {
    GameMap const map = vastFlatFloor();
    PlayerState const shooter = heavyWith(WeaponType::k_mortar);
    Vec3Point<ExactLength> const plain{30'000 * mm, 0 * mm, 0 * mm};
    struct Case {
        std::string name;
        bool clamped;
        std::int16_t pitch;
    };
    for (Case const& c : {Case{"clamped", true, pitchOnFloorAhead(shooter, 30'000.0)},
                          Case{"sky", false, pitchToQuantum(25.0 * k_deg)}}) {
        WorldState const w0 = sceneFor(shooter, c.clamped);
        std::optional<Shot> const shot = fireOnce(w0, map, fireAt(w0, c.pitch, plain));
        ASSERT_TRUE(shot.has_value()) << c.name;
        LaunchBasis const expected =
            fireLaunchBasis(shot->author, plain, shot->action.first_projectile_id);
        EXPECT_TRUE(samePoint(shot->action.basis.aim_target, plain)) << c.name;
        EXPECT_TRUE(samePoint(shot->action.basis.origin, expected.origin)) << c.name;
    }
}

TEST(BallisticAimWorldTest, AFreeHeadingFloorLaserLaunchesTowardTheLiftedAimPoint) {
    GameMap const map = vastFlatFloor();
    PlayerState const shooter = heavyWith(WeaponType::k_mortar);
    Vec3Point<ExactLength> const plain{30'000 * mm, 0 * mm, 0 * mm};
    WorldState const w0 = sceneFor(shooter, false);
    std::optional<Shot> const shot =
        fireOnce(w0, map, fireAt(w0, pitchOnFloorAhead(shooter, 30'000.0), plain));
    ASSERT_TRUE(shot.has_value());
    Vec3Point<ExactLength> const lifted =
        ballisticAimTarget(shot->world.agents, map, freeHeading(), shot->author, slotOf(k_w4),
                           plain, shot->action.first_projectile_id);
    EXPECT_FALSE(samePoint(lifted, plain));
    EXPECT_TRUE(samePoint(shot->action.basis.aim_target, lifted));
}

// --- The guided latch: the latch, ballisticLaunch, and stepWorld ---

TEST(BallisticAimAppliesTest, UnguidedSwitchesItOff) {
    for (WeaponType const w : k_large_gravity) {
        PlayerState p = heavyWith(w);
        ASSERT_TRUE(ballisticAimApplies(p, slotOf(k_w4), freeHeading())) << weapon::name(w);
        p.live.look.guided = false;
        EXPECT_FALSE(ballisticAimApplies(p, slotOf(k_w4), freeHeading())) << weapon::name(w);
    }
}

// The lob needs a warm laser; one tick short of the warm-up is still unguided.
TEST(BallisticAimAppliesTest, AnUnwarmedLaserSwitchesItOff) {
    for (WeaponType const w : k_large_gravity) {
        PlayerState p = heavyWith(w);
        ASSERT_TRUE(ballisticAimApplies(p, slotOf(k_w4), freeHeading())) << weapon::name(w);
        p.live.look.laser_warmup_ns = k_laser_warmup_ns - k_physics_tick_ns * ns;
        EXPECT_FALSE(ballisticAimApplies(p, slotOf(k_w4), freeHeading())) << weapon::name(w);
        p.live.look.laser_warmup_ns = 0 * ns;
        EXPECT_FALSE(ballisticAimApplies(p, slotOf(k_w4), freeHeading())) << weapon::name(w);
    }
}

TEST(NextGuidedTest, APressOnTheLargeCarrierFlipsTheLatch) {
    for (bool const guided : {false, true}) {
        PlayerState p = heavyWith(WeaponType::k_mortar);
        p.live.look.laser_on = false;
        p.live.look.guided = guided;
        EXPECT_EQ(nextGuided(p, slotOf(k_w4), true), !guided);
    }
}

TEST(NextGuidedTest, NoPressHeldKeyOrReleaseKeepsTheLatch) {
    for (bool const guided : {false, true}) {
        PlayerState p = heavyWith(WeaponType::k_mortar);
        p.live.look.guided = guided;
        for (bool const was_on : {false, true}) {
            p.live.look.laser_on = was_on;
            EXPECT_EQ(nextGuided(p, slotOf(k_w4), false), guided) << was_on;
        }
        p.live.look.laser_on = true;
        EXPECT_EQ(nextGuided(p, slotOf(k_w4), true), guided);
    }
}

TEST(NextGuidedTest, APressOnAnyOtherSlotKeepsTheLatch) {
    PlayerState p = heavyWith(WeaponType::k_mortar);
    putInSlot(p, k_w3, WeaponType::k_chaingun_m);
    ASSERT_NE(carrierClass(p.spawn.suit_type, p.spawn.loadout.weapons, k_w3),
              weapon::WeaponCategoryType::k_large);
    ASSERT_NE(p.live.arm.item, ArmItem::k_weapon);
    for (bool const guided : {false, true}) {
        p.live.look.guided = guided;
        p.live.look.laser_on = false;
        for (InventorySlot const s : {k_w3, InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                      InventorySlot::k_arm, InventorySlot::k_melee}) {
            EXPECT_EQ(nextGuided(p, slotOf(s), true), guided) << static_cast<int>(s);
        }
    }
}

TEST(NextGuidedTest, TheCurrentSlotAfterTheSwitchDecidesNotThePrevious) {
    PlayerState p = heavyWith(WeaponType::k_mortar);
    p.live.look.guided = false;
    putInSlot(p, k_w3, WeaponType::k_chaingun_m);
    select(p, k_w3);
    EXPECT_TRUE(nextGuided(p, slotOf(k_w4), true));
    select(p, k_w4);
    EXPECT_FALSE(nextGuided(p, slotOf(k_w3), true));
}

TEST(NextGuidedTest, AFreshStateStartsUnguided) {
    EXPECT_FALSE(PlayerState{}.live.look.guided);
    EXPECT_FALSE(AgentLook{}.guided);
}

TEST(BallisticLaunchTest, NulloptExactlyWhereTheAimTargetIsUnchanged) {
    GameMap const map = vastFlatFloor();
    struct Case {
        std::string name;
        std::int16_t pitch;
        bool off;
    };
    PlayerState const base = heavyWith(WeaponType::k_mortar);
    for (Case const& c : {Case{"sky", pitchToQuantum(20.0 * k_deg), false},
                          Case{"latched", pitchOnFloorAhead(base, 30'000.0), true}}) {
        PlayerState p = base;
        p.live.look.view_pitch = c.pitch;
        p.live.look.guided = !c.off;
        std::vector<PlayerState> const agents{p};
        EXPECT_FALSE(
            ballisticLaunch(agents, map, freeHeading(), p, slotOf(k_w4), firstId(p)).has_value())
            << c.name;
        EXPECT_TRUE(samePoint(ballisticAimTarget(agents, map, freeHeading(), p, slotOf(k_w4),
                                                 k_plain_aim, firstId(p)),
                              k_plain_aim))
            << c.name;
    }
}

TEST(BallisticLaunchTest, OnTheFloorItIsTheAimTargetAndTiltsAboveTheMarksLineOfSight) {
    GameMap const map = vastFlatFloor();
    for (WeaponType const w : k_large_gravity) {
        PlayerState p = heavyWith(w);
        p.live.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
        std::vector<PlayerState> const agents{p};
        std::optional<BallisticLaunch> const launch =
            ballisticLaunch(agents, map, freeHeading(), p, slotOf(k_w4), firstId(p));
        ASSERT_TRUE(launch.has_value()) << weapon::name(w);
        EXPECT_TRUE(
            samePoint(launch->aim_point, ballisticAimTarget(agents, map, freeHeading(), p,
                                                            slotOf(k_w4), k_plain_aim, firstId(p))))
            << weapon::name(w);
        EXPECT_GT(launch->elevation_rad, -std::numbers::pi / 2.0);
        EXPECT_LT(launch->elevation_rad, std::numbers::pi / 2.0);
        Vec3<Length> const mark = markOf(laserOf(agents, map, p), w);
        Vec3<Length> const muzzle =
            asLength(fireLaunchBasis(p, launch->aim_point, firstId(p)).origin);
        EXPECT_GT(launch->elevation_rad, elevationOf(mark - muzzle)) << weapon::name(w);
        // The elevation is the aim point's elevation from the muzzle, to within the mm rounding
        // of the aim point and the real muzzle's shift from O2.
        EXPECT_NEAR(launch->elevation_rad, elevationOf(asLength(launch->aim_point) - muzzle),
                    1.0 * k_deg)
            << weapon::name(w);
    }
}

TEST(BallisticLaunchTest, AFartherMarkNeedsAHigherLaunch) {
    GameMap const map = vastFlatFloor();
    double prev = -std::numbers::pi;
    for (double const ahead : {15'000.0, 30'000.0, 50'000.0}) {
        PlayerState p = heavyWith(WeaponType::k_mortar);
        p.live.look.view_pitch = pitchOnFloorAhead(p, ahead);
        std::vector<PlayerState> const agents{p};
        std::optional<BallisticLaunch> const launch =
            ballisticLaunch(agents, map, freeHeading(), p, slotOf(k_w4), firstId(p));
        ASSERT_TRUE(launch.has_value()) << ahead;
        EXPECT_GT(launch->elevation_rad, prev) << ahead;
        prev = launch->elevation_rad;
    }
}

WorldState stepOnce(WorldState const& w, GameMap const& map, PlayerInputState const& in) {
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(in));
    WorldStepEvents events;
    return stepWorld(w, wi, map, nullptr, &events);
}

PlayerInputState idleAt(WorldState const& w, std::int16_t pitch, bool laser) {
    PlayerInputState in;
    in.controls.tick = w.tick + k_physics_tick_ns * ns;
    in.controls.view_pitch = pitch;
    in.controls.laser_held = laser;
    return in;
}

PlayerState shooterIn(WorldState const& w) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == k_shooter) return a;
    }
    ADD_FAILURE() << "no shooter";
    return PlayerState{};
}

// A laser-key tap on the large carrier switches a guided shooter to unguided, and the next shot
// fires along the crosshair; a second tap brings the ballistic aim back.
TEST(BallisticAimWorldTest, ALaserTapOnTheLargeCarrierMakesTheNextShotFireAlongTheCrosshair) {
    GameMap const map = vastFlatFloor();
    PlayerState const shooter = heavyWith(WeaponType::k_mortar);
    std::int16_t const pitch = pitchOnFloorAhead(shooter, 30'000.0);
    Vec3Point<ExactLength> const plain{30'000 * mm, 0 * mm, 0 * mm};
    WorldState w = sceneFor(shooter, false);
    w = stepOnce(w, map, idleAt(w, pitch, true));
    ASSERT_FALSE(shooterIn(w).live.look.guided);
    w = stepOnce(w, map, idleAt(w, pitch, false));
    ASSERT_FALSE(shooterIn(w).live.look.guided);
    std::optional<Shot> const unguided = fireOnce(w, map, fireAt(w, pitch, plain));
    ASSERT_TRUE(unguided.has_value());
    EXPECT_TRUE(samePoint(unguided->action.basis.aim_target, plain));

    WorldState w2 = unguided->world;
    w2 = stepOnce(w2, map, idleAt(w2, pitch, true));
    ASSERT_TRUE(shooterIn(w2).live.look.guided);
    w2 = stepOnce(w2, map, idleAt(w2, pitch, false));
    // Wait out the refire interval before the aimed shot.
    std::optional<Shot> aimed;
    for (int t = 0; t < 2000 && !aimed; ++t) {
        aimed = fireOnce(w2, map, fireAt(w2, pitch, plain));
        if (!aimed) w2 = stepOnce(w2, map, idleAt(w2, pitch, false));
    }
    ASSERT_TRUE(aimed.has_value());
    EXPECT_FALSE(samePoint(aimed->action.basis.aim_target, plain));
}

TEST(BallisticAimWorldTest, TheLatchSurvivesSlotSwitchesAndPressesOnOtherSlots) {
    GameMap const map = vastFlatFloor();
    PlayerState shooter = heavyWith(WeaponType::k_mortar);
    putInSlot(shooter, k_w3, WeaponType::k_chaingun_m);
    shooter.live.look.guided = false;
    WorldState w = sceneFor(shooter, false);
    PlayerInputState in = idleAt(w, 0, false);
    in.intents.select_slot = slotOf(k_w3);
    w = stepOnce(w, map, in);
    ASSERT_EQ(shooterIn(w).live.slots.current, slotOf(k_w3));
    EXPECT_FALSE(shooterIn(w).live.look.guided);
    for (int t = 0; t < 20; ++t) w = stepOnce(w, map, idleAt(w, 0, t % 2 == 0));
    EXPECT_FALSE(shooterIn(w).live.look.guided);
}

// --- ballisticMark, BallisticLaunch::mark / muzzle ---

TEST(BallisticMarkTest, OnTheFloorItIsTheLiftedRayEndInWholeMm) {
    GameMap const map = vastFlatFloor();
    for (WeaponType const w : k_large_gravity) {
        PlayerState p = heavyWith(w);
        p.live.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
        std::vector<PlayerState> const agents{p};
        std::optional<Vec3Point<ExactLength>> const q =
            ballisticMark(agents, map, freeHeading(), p, slotOf(k_w4));
        ASSERT_TRUE(q.has_value()) << weapon::name(w);
        Vec3<Length> const expected = markOf(laserOf(agents, map, p), w);
        EXPECT_NEAR(static_cast<double>(q->x.numerical_value_in(mm)),
                    expected.x.numerical_value_in(mm), 0.5)
            << weapon::name(w);
        EXPECT_NEAR(static_cast<double>(q->y.numerical_value_in(mm)),
                    expected.y.numerical_value_in(mm), 0.5)
            << weapon::name(w);
        EXPECT_NEAR(static_cast<double>(q->z.numerical_value_in(mm)),
                    expected.z.numerical_value_in(mm), 0.5)
            << weapon::name(w);
    }
}

TEST(BallisticMarkTest, NulloptWhenTheAimDoesNotApplyOrTheLaserHitsNothing) {
    GameMap const map = vastFlatFloor();
    PlayerState const base = heavyWith(WeaponType::k_mortar);
    PlayerState sky = base;
    sky.live.look.view_pitch = pitchToQuantum(20.0 * k_deg);
    PlayerState latched = base;
    latched.live.look.view_pitch = pitchOnFloorAhead(base, 30'000.0);
    latched.live.look.guided = false;
    PlayerState floor = base;
    floor.live.look.view_pitch = pitchOnFloorAhead(base, 30'000.0);
    EXPECT_FALSE(ballisticMark(std::vector<PlayerState>{sky}, map, freeHeading(), sky, slotOf(k_w4))
                     .has_value());
    EXPECT_FALSE(
        ballisticMark(std::vector<PlayerState>{latched}, map, freeHeading(), latched, slotOf(k_w4))
            .has_value());
    EXPECT_FALSE(
        ballisticMark(std::vector<PlayerState>{floor}, map, clampedTo(Slice{}), floor, slotOf(k_w4))
            .has_value());
}

TEST(BallisticMarkTest, HasAValueExactlyWhereTheLaunchDoesAndIsItsMark) {
    GameMap const map = vastFlatFloor();
    PlayerState const base = heavyWith(WeaponType::k_mortar);
    for (double const pitch_ahead : {10'000.0, 30'000.0, -1.0}) {
        PlayerState p = base;
        p.live.look.view_pitch =
            pitch_ahead > 0.0 ? pitchOnFloorAhead(base, pitch_ahead) : pitchToQuantum(20.0 * k_deg);
        std::vector<PlayerState> const agents{p};
        std::optional<Vec3Point<ExactLength>> const q =
            ballisticMark(agents, map, freeHeading(), p, slotOf(k_w4));
        std::optional<BallisticLaunch> const launch =
            ballisticLaunch(agents, map, freeHeading(), p, slotOf(k_w4), firstId(p));
        ASSERT_EQ(q.has_value(), launch.has_value()) << pitch_ahead;
        if (q.has_value()) {
            EXPECT_TRUE(samePoint(*q, launch->mark)) << pitch_ahead;
        }
    }
}

TEST(BallisticLaunchTest, TheMuzzleIsNearTheRealFiringPointTowardTheAimPoint) {
    GameMap const map = vastFlatFloor();
    PlayerState p = heavyWith(WeaponType::k_mortar);
    p.live.look.view_pitch = pitchOnFloorAhead(p, 30'000.0);
    std::vector<PlayerState> const agents{p};
    std::optional<BallisticLaunch> const launch =
        ballisticLaunch(agents, map, freeHeading(), p, slotOf(k_w4), firstId(p));
    ASSERT_TRUE(launch.has_value());
    Vec3<Length> const real =
        asLength(tickStartLaunchBasis(p, fireLaunchBasis(p, launch->aim_point, firstId(p))).origin);
    Vec3<Length> const first_pass =
        asLength(tickStartLaunchBasis(p, fireLaunchBasis(p, launch->mark, firstId(p))).origin);
    auto const length_mm = [](Vec3<Length> const& d) {
        return std::hypot(horizontalMm(d), d.z.numerical_value_in(mm));
    };
    double const first_gap_mm = length_mm(first_pass - real);
    ASSERT_GT(first_gap_mm, 4.0) << "fixture: the arc must turn the barrel off the mark's line";
    // O2 is the muzzle for the first-pass aim point T1; the real one is for the final aim point.
    // The second pass corrects the first: O2 lies at least four times closer to the real muzzle
    // than the first-pass muzzle O1 (aimed straight at the mark) does, within the 1 mm rounding.
    EXPECT_LE(length_mm(asLength(launch->muzzle) - real), first_gap_mm / 4.0 + 1.0);
}

// --- the guided arm slot ---

// `suit` whose arm fires `w` (grenade launcher S unless said otherwise), the arm slot selected;
// guided and warm like every `suitAt` agent.
PlayerState armShooter(suit::SuitType suit, WeaponType w = WeaponType::k_grenade_launcher_s) {
    PlayerState p = suitAt(k_shooter, suit, Vec3Point<ExactLength>{});
    putInSlot(p, InventorySlot::k_arm, w);
    p.live.arm.item = ArmItem::k_weapon;
    select(p, InventorySlot::k_arm);
    return p;
}

constexpr std::array<suit::SuitType, 3> k_all_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

TEST(BallisticAimAppliesTest, AGravityWeaponOnTheArmAppliesOnEverySuit) {
    for (suit::SuitType const suit : k_all_suits) {
        PlayerState const p = armShooter(suit);
        ASSERT_TRUE(hasBallisticAim(WeaponType::k_grenade_launcher_s));
        EXPECT_TRUE(ballisticAimApplies(p, slotOf(InventorySlot::k_arm), freeHeading()))
            << suit::name(suit);
    }
}

TEST(BallisticAimAppliesTest, OnTheArmEachGateAloneSwitchesItOff) {
    for (suit::SuitType const suit : k_all_suits) {
        auto const applies = [](PlayerState const& p, MovementConstraint const& c) {
            return ballisticAimApplies(p, slotOf(InventorySlot::k_arm), c);
        };
        PlayerState unguided = armShooter(suit);
        unguided.live.look.guided = false;
        EXPECT_FALSE(applies(unguided, freeHeading())) << suit::name(suit) << " unguided";
        PlayerState cold = armShooter(suit);
        cold.live.look.laser_warmup_ns = k_laser_warmup_ns - k_physics_tick_ns * ns;
        EXPECT_FALSE(applies(cold, freeHeading())) << suit::name(suit) << " cold";
        EXPECT_FALSE(applies(armShooter(suit), clampedTo(Slice{}))) << suit::name(suit);
        EXPECT_FALSE(applies(armShooter(suit, WeaponType::k_railgun), freeHeading()))
            << suit::name(suit) << " railgun";
        for (ArmItem const item :
             {ArmItem::k_grenade, ArmItem::k_grapple, ArmItem::k_protector_turret,
              ArmItem::k_marker_turret, ArmItem::k_flag}) {
            PlayerState p = armShooter(suit);
            p.live.arm.item = item;
            EXPECT_FALSE(applies(p, freeHeading()))
                << suit::name(suit) << " item " << static_cast<int>(item);
        }
    }
}

TEST(BallisticAimAppliesTest, AGravityWeaponInAHandIsNotGuidedEvenWhenGuided) {
    for (suit::SuitType const suit : k_all_suits) {
        PlayerState p = suitAt(k_shooter, suit, Vec3Point<ExactLength>{});
        putInSlot(p, InventorySlot::k_weapon_1, WeaponType::k_grenade_launcher_s);
        select(p, InventorySlot::k_weapon_1);
        ASSERT_TRUE(capacityHolds(p.spawn.suit_type, p.spawn.loadout.weapons));
        EXPECT_FALSE(ballisticAimApplies(p, slotOf(InventorySlot::k_weapon_1), freeHeading()))
            << suit::name(suit);
    }
}

// --- nextGuided on the arm slot ---

TEST(NextGuidedTest, APressOnAnArmFiringAWeaponFlipsTheLatch) {
    for (suit::SuitType const suit : k_all_suits) {
        for (WeaponType const w : {WeaponType::k_grenade_launcher_s, WeaponType::k_railgun}) {
            for (bool const guided : {false, true}) {
                PlayerState p = armShooter(suit, w);
                p.live.look.laser_on = false;
                p.live.look.guided = guided;
                EXPECT_EQ(nextGuided(p, slotOf(InventorySlot::k_arm), true), !guided)
                    << suit::name(suit) << " " << weapon::name(w);
                EXPECT_EQ(nextGuided(p, slotOf(InventorySlot::k_arm), false), guided);
                p.live.look.laser_on = true;
                EXPECT_EQ(nextGuided(p, slotOf(InventorySlot::k_arm), true), guided);
                EXPECT_EQ(nextGuided(p, slotOf(InventorySlot::k_arm), false), guided);
            }
        }
    }
}

TEST(NextGuidedTest, APressOnAnArmHoldingANonWeaponItemKeepsTheLatch) {
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_grapple, ArmItem::k_protector_turret,
                               ArmItem::k_marker_turret, ArmItem::k_flag}) {
        for (bool const guided : {false, true}) {
            PlayerState p = armShooter(suit::SuitType::k_light);
            p.live.arm.item = item;
            p.live.look.laser_on = false;
            p.live.look.guided = guided;
            EXPECT_EQ(nextGuided(p, slotOf(InventorySlot::k_arm), true), guided)
                << static_cast<int>(item);
        }
    }
}

TEST(NextGuidedTest, ASwitchOntoTheArmDecidesNotThePreviousHandSlot) {
    PlayerState p = armShooter(suit::SuitType::k_medium);
    putInSlot(p, InventorySlot::k_weapon_1, WeaponType::k_pistol);
    select(p, InventorySlot::k_weapon_1);
    p.live.look.guided = false;
    p.live.look.laser_on = false;
    EXPECT_TRUE(nextGuided(p, slotOf(InventorySlot::k_arm), true));
    select(p, InventorySlot::k_arm);
    EXPECT_FALSE(nextGuided(p, slotOf(InventorySlot::k_weapon_1), true));
}

// A heavy with a mortar on its large carrier and grenade launcher S on its arm, the arm current,
// unguided.
PlayerState heavyWithTwoShoulders() {
    PlayerState p = heavyWith(WeaponType::k_mortar);
    putInSlot(p, InventorySlot::k_arm, WeaponType::k_grenade_launcher_s);
    p.live.arm.item = ArmItem::k_weapon;
    select(p, InventorySlot::k_arm);
    p.live.look.guided = false;
    return p;
}

// Through stepWorld: a press on the arm sets the latch, a switch to the large slot keeps it, and a
// press there clears it for both.
TEST(BallisticAimWorldTest, TheLatchIsSharedByTheArmAndTheLargeSlot) {
    GameMap const map = vastFlatFloor();
    WorldState w = sceneFor(heavyWithTwoShoulders(), false);
    w = stepOnce(w, map, idleAt(w, 0, true));
    ASSERT_TRUE(shooterIn(w).live.look.guided);
    w = stepOnce(w, map, idleAt(w, 0, false));
    PlayerInputState in = idleAt(w, 0, false);
    in.intents.select_slot = slotOf(k_w4);
    w = stepOnce(w, map, in);
    ASSERT_EQ(shooterIn(w).live.slots.current, slotOf(k_w4));
    EXPECT_TRUE(shooterIn(w).live.look.guided);
    for (int t = 0; t < 5; ++t) w = stepOnce(w, map, idleAt(w, 0, false));
    EXPECT_TRUE(shooterIn(w).live.look.guided);
    w = stepOnce(w, map, idleAt(w, 0, true));
    EXPECT_FALSE(shooterIn(w).live.look.guided);
    in = idleAt(w, 0, false);
    in.intents.select_slot = slotOf(InventorySlot::k_arm);
    w = stepOnce(w, map, in);
    ASSERT_EQ(shooterIn(w).live.slots.current, slotOf(InventorySlot::k_arm));
    EXPECT_FALSE(shooterIn(w).live.look.guided);
}

TEST(BallisticAimWorldTest, APressDuringTheSpawnHoldTogglesTheLatch) {
    GameMap const map = vastFlatFloor();
    PlayerState held = heavyWithTwoShoulders();
    held.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    WorldState w = sceneFor(held, false);
    w = stepOnce(w, map, idleAt(w, 0, true));
    ASSERT_GT(shooterIn(w).live.vitals.spawn_hold_remaining_ns, 0 * ns);
    EXPECT_TRUE(shooterIn(w).live.look.guided);
    w = stepOnce(w, map, idleAt(w, 0, false));
    w = stepOnce(w, map, idleAt(w, 0, true));
    ASSERT_GT(shooterIn(w).live.vitals.spawn_hold_remaining_ns, 0 * ns);
    EXPECT_FALSE(shooterIn(w).live.look.guided);
}

// --- smoke: the guided toggle on a light's arm, end to end through stepWorld ---

// Steps idle (laser key per `laser`) until a fire input yields a shot of the shooter, at most
// `max_ticks` ticks; the world is advanced past the shot.
std::optional<Shot> fireWhenReady(WorldState* w, GameMap const& map, std::int16_t pitch,
                                  Vec3Point<ExactLength> aim, int max_ticks) {
    for (int t = 0; t < max_ticks; ++t) {
        std::optional<Shot> shot = fireOnce(*w, map, fireAt(*w, pitch, aim));
        if (shot) {
            *w = shot->world;
            return shot;
        }
        *w = stepOnce(*w, map, idleAt(*w, pitch, false));
    }
    return std::nullopt;
}

// How close the free flight of `shot`'s round, launched from its origin toward its aim target,
// passes `mark`.
double closestPass(Shot const& shot, Vec3<Length> const& mark, WeaponType w) {
    Vec3<Length> const origin = asLength(shot.action.basis.origin);
    Vec3<ExactSpeed> const sv = shot.author.live.body.velocity;
    Vec3<Speed> const shooter_v{Speed{sv.x}, Speed{sv.y}, Speed{sv.z}};
    double const e = elevationOf(asLength(shot.action.basis.aim_target) - origin);
    return ballisticFlight(origin, mark, shooter_v, weapon::describe(w).launch_speed,
                           weapon::projectile(w), e, k_ballistic_max_ticks)
        .closest_mm;
}

TEST(GuidedToggleSmokeTest, ALightsArmGrenadeLauncherFiresAlongTheCrosshairUntilGuided) {
    GameMap const map = vastFlatFloor();
    WeaponType const gl = WeaponType::k_grenade_launcher_s;
    PlayerState shooter = suitAt(k_shooter, suit::SuitType::k_light, Vec3Point<ExactLength>{});
    shooter.live.look.guided = false;
    shooter.live.look.laser_warmup_ns = 0 * ns;
    putInSlot(shooter, InventorySlot::k_arm, gl);
    shooter.live.arm.item = ArmItem::k_weapon;
    putInSlot(shooter, InventorySlot::k_weapon_1, WeaponType::k_pistol);
    select(shooter, InventorySlot::k_weapon_1);
    std::int16_t const pitch = pitchOnFloorAhead(shooter, 40'000.0);
    Vec3Point<ExactLength> const plain{40'000 * mm, 0 * mm, 0 * mm};

    WorldState w = sceneFor(shooter, false);
    PlayerInputState in = idleAt(w, pitch, false);
    in.intents.select_slot = slotOf(InventorySlot::k_arm);
    w = stepOnce(w, map, in);
    ASSERT_EQ(shooterIn(w).live.slots.current, slotOf(InventorySlot::k_arm));

    // 1. Unguided: the round leaves along the crosshair.
    std::optional<Shot> const first = fireWhenReady(&w, map, pitch, plain, 500);
    ASSERT_TRUE(first.has_value());
    EXPECT_FALSE(first->author.live.look.guided);
    EXPECT_TRUE(samePoint(first->action.basis.aim_target, plain));
    LaunchBasis const along =
        fireLaunchBasis(first->author, plain, first->action.first_projectile_id);
    EXPECT_TRUE(samePoint(first->action.basis.origin, along.origin));
    Vec3<Length> const mark = markOf(laserOf(first->world.agents, map, first->author), gl);
    ASSERT_LT(mark.z.numerical_value_in(mm), eyePoint(first->author).z.numerical_value_in(mm));

    // 2. One press, then wait out the warm-up: the next shot is re-aimed above the view pitch and
    // its free flight passes the mark closer.
    w = stepOnce(w, map, idleAt(w, pitch, true));
    ASSERT_TRUE(shooterIn(w).live.look.guided);
    for (int t = 0; t < 200 && !laserShown(shooterIn(w)); ++t) {
        w = stepOnce(w, map, idleAt(w, pitch, false));
    }
    ASSERT_TRUE(laserShown(shooterIn(w)));
    std::optional<Shot> const second = fireWhenReady(&w, map, pitch, plain, 500);
    ASSERT_TRUE(second.has_value());
    EXPECT_TRUE(second->author.live.look.guided);
    EXPECT_FALSE(samePoint(second->action.basis.aim_target, plain));
    double const elevation = elevationOf(asLength(second->action.basis.aim_target) -
                                         asLength(second->action.basis.origin));
    EXPECT_GT(elevation, pitchFromQuantum(pitch));
    EXPECT_LT(closestPass(*second, mark, gl), closestPass(*first, mark, gl));

    // 3. Press again: the shot after the warm-up interval is unguided again.
    w = stepOnce(w, map, idleAt(w, pitch, true));
    ASSERT_FALSE(shooterIn(w).live.look.guided);
    EXPECT_FALSE(laserShown(shooterIn(w)));
    for (std::int64_t t = 0; t < toNanos(k_laser_warmup_ns) / k_physics_tick_ns; ++t) {
        w = stepOnce(w, map, idleAt(w, pitch, false));
    }
    std::optional<Shot> const third = fireWhenReady(&w, map, pitch, plain, 500);
    ASSERT_TRUE(third.has_value());
    EXPECT_FALSE(third->author.live.look.guided);
    EXPECT_TRUE(samePoint(third->action.basis.aim_target, plain));
}

// --- guided reach: range_mm, the out-of-reach pick, the flight cap, the level max range ---

// The highest point over the ticks of a flight stepped as `ballisticFlight` documents (start point
// included), along the bearing, for a shooter at rest.
double apexMm(Vec3<Length> const& origin, Speed launch_speed, ProjectileType body, double e,
              int max_ticks) {
    double const v0 = launch_speed.numerical_value_in(mm / s);
    double const g = weapon::describe(body).affected_by_gravity
                         ? k_gravity.numerical_value_in(mm / (s * s))
                         : 0.0;
    double const drag =
        (weapon::describe(body).air_drag * (1.0 * mm)).numerical_value_in(mp_units::one);
    double const dt = k_physics_tick.numerical_value_in(s);
    double vx = v0 * std::cos(e);
    double vz = v0 * std::sin(e);
    double z = origin.z.numerical_value_in(mm);
    double apex = z;
    for (int k = 0; k < max_ticks; ++k) {
        double const speed = std::hypot(vx, vz);
        double const ax = vx * (-drag * speed);
        double const az = -g + vz * (-drag * speed);
        vx += ax * dt;
        vz += az * dt;
        z += vz * dt;
        apex = std::max(apex, z);
    }
    return apex;
}

TEST(BallisticFlightRangeTest, OnLevelGroundTheRangeIsWhereTheRoundComesBackDown) {
    Vec3<Length> const origin = at(0, 0, 0);
    Speed const v = speedOf(30'000.0);
    ProjectileType const body = ProjectileType::k_mortar_shell;
    BallisticFlight const f =
        ballisticFlight(origin, at(1e9, 0, 0), k_at_rest, v, body, 45.0 * k_deg, 1000);
    ASSERT_TRUE(f.range_mm.has_value());
    EXPECT_GT(*f.range_mm, 0.0);
    // A target at that range on the same plane is reached level with it.
    BallisticFlight const there =
        ballisticFlight(origin, at(*f.range_mm, 0, 0), k_at_rest, v, body, 45.0 * k_deg, 1000);
    ASSERT_TRUE(there.reaches);
    EXPECT_LT(std::abs(there.height_error_mm), 1.0);
}

TEST(BallisticFlightRangeTest, ATargetAboveTheApexOfAFlatShotHasNoRange) {
    BallisticFlight const f =
        ballisticFlight(at(0, 0, 0), at(1e9, 0, 5000), k_at_rest, speedOf(30'000.0),
                        ProjectileType::k_mortar_shell, 0.0, 1000);
    EXPECT_FALSE(f.range_mm.has_value());
}

TEST(BallisticFlightRangeTest, LaunchedDownFromAboveTheRangeIsTheCrossingOfTheTargetsHeight) {
    Vec3<Length> const origin = at(0, 0, 20'000);
    Speed const v = speedOf(30'000.0);
    ProjectileType const body = ProjectileType::k_mortar_shell;
    double const e = -30.0 * k_deg;
    BallisticFlight const f = ballisticFlight(origin, at(0, 1e9, 0), k_at_rest, v, body, e, 1000);
    ASSERT_TRUE(f.range_mm.has_value());
    EXPECT_GT(*f.range_mm, 0.0);
    BallisticFlight const there =
        ballisticFlight(origin, at(0, *f.range_mm, 0), k_at_rest, v, body, e, 1000);
    ASSERT_TRUE(there.reaches);
    EXPECT_LT(std::abs(there.height_error_mm), 1.0);
}

TEST(BallisticFlightRangeTest, AFlightOutOfTicksAboveTheTargetsHeightRangesToItsLastPoint) {
    Vec3<Length> const origin = at(0, 0, 0);
    Vec3<Length> const far = at(1e9, 0, 0);
    Speed const v = speedOf(30'000.0);
    ProjectileType const body = ProjectileType::k_mortar_shell;
    double const e = 45.0 * k_deg;
    BallisticFlight const capped = ballisticFlight(origin, far, k_at_rest, v, body, e, 50);
    BallisticFlight const longer = ballisticFlight(origin, far, k_at_rest, v, body, e, 60);
    BallisticFlight const landed = ballisticFlight(origin, far, k_at_rest, v, body, e, 1000);
    ASSERT_TRUE(capped.range_mm.has_value());
    ASSERT_TRUE(longer.range_mm.has_value());
    ASSERT_TRUE(landed.range_mm.has_value());
    EXPECT_GT(*capped.range_mm, 0.0);
    EXPECT_LT(*capped.range_mm, *longer.range_mm);
    EXPECT_LT(*longer.range_mm, *landed.range_mm);
    // The last point's `s` is where the capped flight ends: a target there is reached, below it.
    BallisticFlight const there =
        ballisticFlight(origin, at(*capped.range_mm, 0, 0), k_at_rest, v, body, e, 50);
    ASSERT_TRUE(there.reaches);
    EXPECT_GT(there.height_error_mm, 0.0);
}

TEST(BallisticFlightRangeTest, AFlightReachingTheTargetBelowItHasNoRange) {
    BallisticFlight const f =
        ballisticFlight(at(0, 0, 0), at(20'000, 0, 5000), k_at_rest, speedOf(30'000.0),
                        ProjectileType::k_mortar_shell, 0.0, 1000);
    ASSERT_TRUE(f.reaches);
    ASSERT_LT(f.height_error_mm, 0.0);
    EXPECT_FALSE(f.range_mm.has_value());
}

TEST(BallisticFlightRangeTest, ATargetJustBelowTheApexHasARangeAndJustAboveItHasNone) {
    Vec3<Length> const origin = at(0, 0, 0);
    Speed const v = speedOf(30'000.0);
    ProjectileType const body = ProjectileType::k_mortar_shell;
    double const e = 40.0 * k_deg;
    double const apex = apexMm(origin, v, body, e, 1000);
    ASSERT_GT(apex, 1000.0);
    BallisticFlight const below =
        ballisticFlight(origin, at(1e9, 0, apex - 1.0), k_at_rest, v, body, e, 1000);
    BallisticFlight const above =
        ballisticFlight(origin, at(1e9, 0, apex + 1.0), k_at_rest, v, body, e, 1000);
    EXPECT_TRUE(below.range_mm.has_value());
    EXPECT_FALSE(above.range_mm.has_value());
}

TEST(BallisticLaunchDirectionTest, InReachItReportsReachesAndPassesAtOrAboveTheTarget) {
    Vec3<Length> const origin = at(0, 0, 1500);
    Vec3<Length> const target = at(40'000, 0, 0);
    Speed const v = speedOf(40'000.0);
    BallisticDirection const solved = ballisticLaunchDirection(
        origin, target, k_at_rest, v, ProjectileType::k_grenade, k_ballistic_max_ticks);
    EXPECT_TRUE(solved.reaches);
    BallisticFlight const f =
        ballisticFlight(origin, target, k_at_rest, v, ProjectileType::k_grenade,
                        elevationOf(solved.direction), k_ballistic_max_ticks);
    ASSERT_TRUE(f.reaches);
    EXPECT_GE(f.height_error_mm, 0.0);
}

TEST(BallisticLaunchDirectionTest, AStraightFlyingBodyFromRestReaches) {
    BallisticDirection const solved =
        ballisticLaunchDirection(at(0, 0, 1000), at(40'000, 30'000, 6000), k_at_rest,
                                 speedOf(100'000.0), ProjectileType::k_rail_slug, 1000);
    EXPECT_TRUE(solved.reaches);
}

TEST(BallisticLaunchDirectionTest, OutOfReachOnLevelGroundThrowsAtLeastAsFarAsAnyCandidate) {
    WeaponType const gl = WeaponType::k_grenade_launcher_l;
    Vec3<Length> const origin = at(0, 0, 0);
    Vec3<Length> const target = at(0, 300'000, 0);
    Speed const v = weapon::describe(gl).launch_speed;
    ProjectileType const body = weapon::projectile(gl);
    int const ticks = ballisticFlightTicks(gl);
    BallisticDirection const solved =
        ballisticLaunchDirection(origin, target, k_at_rest, v, body, ticks);
    ASSERT_FALSE(solved.reaches);
    BallisticFlight const chosen =
        ballisticFlight(origin, target, k_at_rest, v, body, elevationOf(solved.direction), ticks);
    ASSERT_TRUE(chosen.range_mm.has_value());
    for (int deg = -k_ballistic_scan_limit_deg; deg <= k_ballistic_scan_limit_deg;
         deg += k_ballistic_scan_step_deg) {
        BallisticFlight const c =
            ballisticFlight(origin, target, k_at_rest, v, body, deg * k_deg, ticks);
        EXPECT_GE(*chosen.range_mm, c.range_mm.value_or(0.0) - 1e-6) << "candidate " << deg;
    }
}

TEST(BallisticLaunchDirectionTest, AMarkHigherThanAnyArcFallsBackToTheNearestApproach) {
    Vec3<Length> const origin = at(0, 0, 0);
    Vec3<Length> const target = at(50'000, 0, 200'000);
    Speed const v = speedOf(30'000.0);
    ProjectileType const body = ProjectileType::k_mortar_shell;
    double nearest = 1e300;
    for (int deg = -k_ballistic_scan_limit_deg; deg <= k_ballistic_scan_limit_deg;
         deg += k_ballistic_scan_step_deg) {
        BallisticFlight const c =
            ballisticFlight(origin, target, k_at_rest, v, body, deg * k_deg, 1000);
        ASSERT_FALSE(c.range_mm.has_value()) << "candidate " << deg;
        nearest = std::min(nearest, c.closest_mm);
    }
    BallisticDirection const solved =
        ballisticLaunchDirection(origin, target, k_at_rest, v, body, 1000);
    EXPECT_FALSE(solved.reaches);
    BallisticFlight const chosen =
        ballisticFlight(origin, target, k_at_rest, v, body, elevationOf(solved.direction), 1000);
    EXPECT_NEAR(chosen.closest_mm, nearest, 1e-6);
}

TEST(BallisticLaunchDirectionTest, EqualInputsGiveEqualBits) {
    for (double const dist : {40'000.0, 400'000.0}) {
        Vec3<Length> const origin = at(100, -200, 1700);
        Vec3<Length> const target = at(dist, 3000, 0);
        Vec3<Speed> const sv{1000.0 * mm / s, -500.0 * mm / s, 200.0 * mm / s};
        BallisticDirection const a = ballisticLaunchDirection(origin, target, sv, speedOf(40'000.0),
                                                              ProjectileType::k_grenade, 200);
        BallisticDirection const b = ballisticLaunchDirection(origin, target, sv, speedOf(40'000.0),
                                                              ProjectileType::k_grenade, 200);
        EXPECT_EQ(a.reaches, b.reaches) << dist;
        EXPECT_EQ(a.direction.x, b.direction.x) << dist;
        EXPECT_EQ(a.direction.y, b.direction.y) << dist;
        EXPECT_EQ(a.direction.z, b.direction.z) << dist;
    }
}

// --- the stored flight (FlightRounding) ---

Vec3Point<ExactLength> storedPoint(Vec3<Length> const& p) {
    auto const whole = [](Length c) {
        return exactLengthFromMm(std::llround(c.numerical_value_in(mm)));
    };
    return {whole(p.x), whole(p.y), whole(p.z)};
}

Vec3<ExactSpeed> storedVelocity(Vec3<Speed> const& v) {
    auto const whole = [](Speed c) -> ExactSpeed {
        return static_cast<std::int64_t>(std::llround(c.numerical_value_in(mm / s))) * mm / s;
    };
    return {whole(v.x), whole(v.y), whole(v.z)};
}

// The height above `target` at which repeated storedFlightStep calls bring the round level with
// it, mm; empty when they do not within `max_ticks`.
std::optional<double> storedCrossingMm(Vec3<Length> const& origin, Vec3<Length> const& target,
                                       Vec3<Speed> const& shooter, Speed launch_speed,
                                       ProjectileType body, double elevation_rad, int max_ticks) {
    Vec3<Length> const to = target - origin;
    double const distance = horizontalMm(to);
    double const ax = to.x.numerical_value_in(mm) / distance;
    double const ay = to.y.numerical_value_in(mm) / distance;
    double const c = std::cos(elevation_rad);
    Vec3<double> const direction{ax * c, ay * c, std::sin(elevation_rad)};
    StoredFlightPoint point{storedPoint(origin),
                            storedVelocity(shooter + direction * launch_speed)};
    auto const along = [&] {
        Vec3<Length> const d = asLength(point.position) - origin;
        return d.x.numerical_value_in(mm) * ax + d.y.numerical_value_in(mm) * ay;
    };
    auto const above = [&] { return (asLength(point.position) - target).z.numerical_value_in(mm); };
    for (int t = 0; t < max_ticks; ++t) {
        double const s0 = along();
        double const z0 = above();
        point = storedFlightStep(point, weapon::describe(body));
        if (along() >= distance) {
            return z0 + (above() - z0) * (distance - s0) / (along() - s0);
        }
    }
    return std::nullopt;
}

TEST(BallisticFlightTest, TheStoredFlightCrossesTheTargetWhereRepeatedStoredStepsDo) {
    // A launch point and a shooter velocity off the whole-mm grid.
    Vec3<Length> const origin = at(100.37, -200.61, 30'000.28);
    Vec3<Speed> const moving{7123.4 * mm / s, -2345.6 * mm / s, 1234.7 * mm / s};
    Speed const v = speedOf(80'000.0);
    for (ProjectileType const body : {ProjectileType::k_mortar_shell,
                                      ProjectileType::k_launcher_grenade, ProjectileType::k_disc}) {
        for (Vec3<Speed> const& shooter : {k_at_rest, moving}) {
            for (Vec3<Length> const& target :
                 {at(20'000, 5000, 30'000), at(-60'000, 90'000, 25'000), at(0, -150'000, 45'000)}) {
                for (double const deg : {-5.0, 11.0, 33.0}) {
                    SCOPED_TRACE(::testing::Message()
                                 << "body " << static_cast<int>(body) << " D "
                                 << horizontalMm(target - origin) << " elevation " << deg);
                    BallisticFlight const f =
                        ballisticFlight(origin, target, shooter, v, body, deg * k_deg,
                                        k_ballistic_max_ticks, FlightRounding::k_stored);
                    std::optional<double> const expected = storedCrossingMm(
                        origin, target, shooter, v, body, deg * k_deg, k_ballistic_max_ticks);
                    ASSERT_TRUE(expected.has_value());
                    ASSERT_TRUE(f.reaches);
                    EXPECT_NEAR(f.height_error_mm, *expected, 1e-6);
                }
            }
        }
    }
}

// ballisticFlight's documented results, read off a loop of freeFlightStep or storedFlightStep.
BallisticFlight flightReadOffSteps(Vec3<Length> const& origin, Vec3<Length> const& target,
                                   Vec3<Speed> const& shooter, Speed launch_speed,
                                   ProjectileType body, double elevation_rad, int max_ticks,
                                   FlightRounding rounding) {
    Vec3<Length> const to = target - origin;
    double const distance = horizontalMm(to);
    double const ax = to.x.numerical_value_in(mm) / distance;
    double const ay = to.y.numerical_value_in(mm) / distance;
    double const c = std::cos(elevation_rad);
    Vec3<double> const direction{ax * c, ay * c, std::sin(elevation_rad)};
    Vec3<Speed> const launch = shooter + direction * launch_speed;
    FlightPoint unrounded{origin, launch};
    StoredFlightPoint stored{storedPoint(origin), storedVelocity(launch)};
    bool const is_stored = rounding == FlightRounding::k_stored;
    auto const position = [&] {
        return is_stored ? asLength(stored.position) : unrounded.position;
    };
    auto const along = [&] {
        Vec3<Length> const d = position() - origin;
        return d.x.numerical_value_in(mm) * ax + d.y.numerical_value_in(mm) * ay;
    };
    auto const above = [&] { return (position() - target).z.numerical_value_in(mm); };
    auto const falls = [&] {
        return is_stored ? stored.velocity.z < 0 * mm / s : unrounded.velocity.z < 0.0 * mm / s;
    };

    BallisticFlight flight;
    flight.closest_mm = std::hypot(along() - distance, above());
    for (int t = 0; t < max_ticks; ++t) {
        double const s0 = along();
        double const z0 = above();
        if (is_stored) {
            stored = storedFlightStep(stored, weapon::describe(body));
        } else {
            unrounded =
                freeFlightStep(unrounded.position, unrounded.velocity, weapon::describe(body));
        }
        double const s1 = along();
        double const z1 = above();
        flight.closest_mm = std::min(flight.closest_mm, std::hypot(s1 - distance, z1));
        if (!flight.range_mm && z0 >= 0.0 && z1 < 0.0 && falls()) {
            flight.range_mm = s0 + (s1 - s0) * z0 / (z0 - z1);
        }
        if (s1 >= distance) {
            flight.reaches = true;
            flight.height_error_mm = z0 + (z1 - z0) * (distance - s0) / (s1 - s0);
            flight.closest_mm = std::min(flight.closest_mm, std::abs(flight.height_error_mm));
            break;
        }
        if (falls() && z1 < -distance) break;
    }
    if (!flight.range_mm && above() >= 0.0) flight.range_mm = along();
    return flight;
}

// Launches off the whole-mm grid at marks in and out of reach, for the comparisons with
// flightReadOffSteps.
struct FlightCase {
    Vec3<Length> origin = at(100.37, -200.61, 30'000.28);
    Vec3<Length> target;
    Vec3<Speed> shooter;
    double elevation_rad = 0.0;
};

std::vector<FlightCase> flightCases() {
    Vec3<Speed> const moving{7123.4 * mm / s, -2345.6 * mm / s, 1234.7 * mm / s};
    std::vector<FlightCase> cases;
    for (Vec3<Speed> const& shooter : {k_at_rest, moving}) {
        for (Vec3<Length> const& target : {at(20'000, 5000, 30'000), at(-60'000, 90'000, 25'000),
                                           at(0, -150'000, 45'000), at(1'500'000, 0, 0)}) {
            for (double const deg : {-20.0, -5.0, 11.0, 33.0, 60.0}) {
                cases.push_back(
                    {.target = target, .shooter = shooter, .elevation_rad = deg * k_deg});
            }
        }
    }
    return cases;
}

TEST(BallisticFlightTest, TheUnroundedFlightPassesTheTargetAsRepeatedFreeFlightStepsDo) {
    constexpr double k_tolerance_mm = 1e-3;
    Speed const v = speedOf(80'000.0);
    ASSERT_TRUE(weapon::describe(ProjectileType::k_mortar_shell).affected_by_gravity);
    ASSERT_GT(weapon::describe(ProjectileType::k_mortar_shell).air_drag, 0.0 / mm);
    ASSERT_FALSE(weapon::describe(ProjectileType::k_rail_slug).affected_by_gravity);
    ASSERT_EQ(weapon::describe(ProjectileType::k_rail_slug).air_drag, 0.0 / mm);
    for (ProjectileType const body :
         {ProjectileType::k_mortar_shell, ProjectileType::k_rail_slug}) {
        int reached = 0;
        int missed = 0;
        for (FlightCase const& c : flightCases()) {
            SCOPED_TRACE(::testing::Message()
                         << "body " << static_cast<int>(body) << " D "
                         << horizontalMm(c.target - c.origin) << " elevation " << c.elevation_rad);
            BallisticFlight const f =
                ballisticFlight(c.origin, c.target, c.shooter, v, body, c.elevation_rad,
                                k_ballistic_max_ticks, FlightRounding::k_none);
            BallisticFlight const expected =
                flightReadOffSteps(c.origin, c.target, c.shooter, v, body, c.elevation_rad,
                                   k_ballistic_max_ticks, FlightRounding::k_none);
            EXPECT_EQ(f.reaches, expected.reaches);
            EXPECT_NEAR(f.closest_mm, expected.closest_mm, k_tolerance_mm);
            EXPECT_NEAR(f.height_error_mm, expected.height_error_mm, k_tolerance_mm);
            ++(expected.reaches ? reached : missed);
        }
        EXPECT_GT(reached, 0);
        EXPECT_GT(missed, 0);
    }
}

TEST(BallisticFlightTest, TheStoredFlightsClosestAndRangeAreThoseOfRepeatedStoredSteps) {
    constexpr double k_tolerance_mm = 1e-6;
    Speed const v = speedOf(80'000.0);
    int reached = 0;
    int missed = 0;
    int without_range = 0;
    for (ProjectileType const body : {ProjectileType::k_mortar_shell,
                                      ProjectileType::k_launcher_grenade, ProjectileType::k_disc}) {
        for (FlightCase const& c : flightCases()) {
            SCOPED_TRACE(::testing::Message()
                         << "body " << static_cast<int>(body) << " D "
                         << horizontalMm(c.target - c.origin) << " elevation " << c.elevation_rad);
            BallisticFlight const f =
                ballisticFlight(c.origin, c.target, c.shooter, v, body, c.elevation_rad,
                                k_ballistic_max_ticks, FlightRounding::k_stored);
            BallisticFlight const expected =
                flightReadOffSteps(c.origin, c.target, c.shooter, v, body, c.elevation_rad,
                                   k_ballistic_max_ticks, FlightRounding::k_stored);
            EXPECT_EQ(f.reaches, expected.reaches);
            EXPECT_NEAR(f.closest_mm, expected.closest_mm, k_tolerance_mm);
            ASSERT_EQ(f.range_mm.has_value(), expected.range_mm.has_value());
            if (expected.range_mm) {
                EXPECT_NEAR(*f.range_mm, *expected.range_mm, k_tolerance_mm);
            } else {
                ++without_range;
            }
            ++(expected.reaches ? reached : missed);
        }
    }
    EXPECT_GT(reached, 0);
    EXPECT_GT(missed, 0);
    EXPECT_GT(without_range, 0);
}

TEST(BallisticFlightTest, AStoredFlightOutOfTicksDoesNotReach) {
    BallisticFlight const f =
        ballisticFlight(at(0, 0, 1500), at(100'000, 0, 0), k_at_rest, speedOf(50'000.0),
                        ProjectileType::k_mortar_shell, 0.0, 1, FlightRounding::k_stored);
    EXPECT_FALSE(f.reaches);
    EXPECT_EQ(f.height_error_mm, 0.0);
}

TEST(BallisticFlightTest, TheUnroundedFlightIsTheDefault) {
    Vec3<Length> const origin = at(100.37, -200.61, 1700.28);
    Vec3<Speed> const shooter{7123.4 * mm / s, -2345.6 * mm / s, 1234.7 * mm / s};
    // Reached, and out of reach.
    for (Vec3<Length> const& target : {at(60'000, 20'000, 1000), at(900'000, 0, 0)}) {
        for (double const deg : {-20.0, 15.0, 60.0}) {
            BallisticFlight const a =
                ballisticFlight(origin, target, shooter, speedOf(60'000.0),
                                ProjectileType::k_mortar_shell, deg * k_deg, k_ballistic_max_ticks);
            BallisticFlight const b = ballisticFlight(
                origin, target, shooter, speedOf(60'000.0), ProjectileType::k_mortar_shell,
                deg * k_deg, k_ballistic_max_ticks, FlightRounding::k_none);
            EXPECT_EQ(a.reaches, b.reaches) << deg;
            EXPECT_EQ(a.height_error_mm, b.height_error_mm) << deg;
            EXPECT_EQ(a.closest_mm, b.closest_mm) << deg;
            EXPECT_EQ(a.range_mm, b.range_mm) << deg;
        }
    }
}

TEST(BallisticLaunchDirectionTest, TheStoredMortarShellPassesAReachableMarkWithinCentimetres) {
    constexpr double k_height_bound_mm = 25.0;
    WeaponType const w = WeaponType::k_mortar;
    Speed const v = weapon::describe(w).launch_speed;
    ProjectileType const body = weapon::projectile(w);
    int const ticks = ballisticFlightTicks(w);
    Vec3<Length> const origin = at(100, -200, 30'000);
    for (Vec3<Speed> const& shooter :
         {k_at_rest, Vec3<Speed>{12'000.0 * mm / s, -5000.0 * mm / s, 3000.0 * mm / s},
          Vec3<Speed>{-9000.0 * mm / s, 4000.0 * mm / s, -6000.0 * mm / s}}) {
        for (double const height : {-10'000.0, 0.0, 10'000.0}) {
            for (double dist = 20'000.0; dist <= 200'000.0; dist += 7500.0) {
                SCOPED_TRACE(::testing::Message() << "D " << dist << " height " << height);
                Vec3<Length> const target = origin + at(0.6 * dist, 0.8 * dist, height);
                BallisticDirection const solved =
                    ballisticLaunchDirection(origin, target, shooter, v, body, ticks);
                ASSERT_TRUE(solved.reaches);
                BallisticFlight const f =
                    ballisticFlight(origin, target, shooter, v, body, elevationOf(solved.direction),
                                    ticks, FlightRounding::k_stored);
                ASSERT_TRUE(f.reaches);
                EXPECT_LE(std::abs(f.height_error_mm), k_height_bound_mm);
            }
        }
    }
}

TEST(BallisticLaunchDirectionTest, OutOfReachTheDirectionIsTheUnroundedScansBestCandidate) {
    Vec3<Length> const origin = at(0, 0, 1500);
    Speed const v = speedOf(30'000.0);
    ProjectileType const body = ProjectileType::k_mortar_shell;
    // Too far (the largest range decides), and higher than any arc (the nearest approach does).
    for (Vec3<Length> const& target : {at(300'000, 0, 0), at(50'000, 0, 200'000)}) {
        std::optional<double> farthest;
        double farthest_deg = 0.0;
        double nearest = 1e300;
        double nearest_deg = 0.0;
        for (int deg = -k_ballistic_scan_limit_deg; deg <= k_ballistic_scan_limit_deg;
             deg += k_ballistic_scan_step_deg) {
            BallisticFlight const c =
                ballisticFlight(origin, target, k_at_rest, v, body, deg * k_deg,
                                k_ballistic_max_ticks, FlightRounding::k_none);
            ASSERT_FALSE(c.reaches && c.height_error_mm >= 0.0) << "candidate " << deg;
            if (c.range_mm && (!farthest || *c.range_mm > *farthest)) {
                farthest = c.range_mm;
                farthest_deg = deg;
            }
            if (c.closest_mm < nearest) {
                nearest = c.closest_mm;
                nearest_deg = deg;
            }
        }
        BallisticDirection const solved =
            ballisticLaunchDirection(origin, target, k_at_rest, v, body, k_ballistic_max_ticks);
        EXPECT_FALSE(solved.reaches);
        EXPECT_NEAR(elevationOf(solved.direction), (farthest ? farthest_deg : nearest_deg) * k_deg,
                    1e-9);
    }
}

// The flight cap ballisticFlightTicks documents, derived from the fuse and weapon tables.
int expectedFlightTicks(WeaponType w) {
    std::int64_t cap = k_ballistic_max_ticks;
    weapon::Fuse const* f = extension<weapon::Fuse>(w);
    if (f != nullptr && f->hard_fuse > 0 * ns) {
        cap = std::min(cap, f->hard_fuse.numerical_value_in(ns) / k_physics_tick_ns);
    }
    if (weapon::describe(w).lifetime > 0 * ns) {
        cap =
            std::min(cap, weapon::describe(w).lifetime.numerical_value_in(ns) / k_physics_tick_ns);
    }
    return static_cast<int>(cap);
}

TEST(BallisticFlightTicksTest, AGrenadeLauncherIsCappedByItsHardFuse) {
    for (WeaponType const w : {WeaponType::k_grenade_launcher_s, WeaponType::k_grenade_launcher_m,
                               WeaponType::k_grenade_launcher_l}) {
        weapon::Fuse const* f = extension<weapon::Fuse>(w);
        ASSERT_NE(f, nullptr) << weapon::name(w);
        ASSERT_GT(f->hard_fuse, 0 * ns) << weapon::name(w);
        EXPECT_EQ(ballisticFlightTicks(w), expectedFlightTicks(w)) << weapon::name(w);
        EXPECT_LT(ballisticFlightTicks(w), k_ballistic_max_ticks) << weapon::name(w);
    }
}

TEST(BallisticFlightTicksTest, AnUnfusedWeaponIsCappedByItsLifetime) {
    WeaponType const w = WeaponType::k_chaingun_l;
    ASSERT_EQ(extension<weapon::Fuse>(w), nullptr);
    ASSERT_GT(weapon::describe(w).lifetime, 0 * ns);
    EXPECT_EQ(ballisticFlightTicks(w), expectedFlightTicks(w));
}

TEST(BallisticFlightTicksTest, TheMortarsLongFuseLeavesTheCapAtTheLongestFlight) {
    ASSERT_EQ(expectedFlightTicks(WeaponType::k_mortar), k_ballistic_max_ticks);
    EXPECT_EQ(ballisticFlightTicks(WeaponType::k_mortar), k_ballistic_max_ticks);
}

TEST(BallisticFlightTicksTest, EveryLargeCarrierGravityWeaponFollowsTheRuleAndIsPositive) {
    for (WeaponType const w : k_large_gravity) {
        EXPECT_EQ(ballisticFlightTicks(w), expectedFlightTicks(w)) << weapon::name(w);
        EXPECT_GE(ballisticFlightTicks(w), 1) << weapon::name(w);
    }
}

// `R(e)` of levelMaxRangeElevation's Doxygen.
double levelRange(WeaponType w, double e) {
    return ballisticFlight(at(0, 0, 0), at(1e9, 0, 0), k_at_rest, weapon::describe(w).launch_speed,
                           weapon::projectile(w), e, ballisticFlightTicks(w))
        .range_mm.value_or(0.0);
}

TEST(LevelMaxRangeElevationTest, TheResultThrowsAtLeastAsFarAsItsNeighbours) {
    double const limit = k_ballistic_scan_limit_deg * k_deg;
    for (WeaponType const w : {WeaponType::k_grenade_launcher_l, WeaponType::k_mortar}) {
        double const e = levelMaxRangeElevation(w);
        EXPECT_GE(e, 0.0) << weapon::name(w);
        EXPECT_LE(e, limit) << weapon::name(w);
        double const r = levelRange(w, e);
        EXPECT_GT(r, 0.0) << weapon::name(w);
        for (double const off : {-5.0, -1.0, 1.0, 5.0}) {
            double const n = std::clamp(e + off * k_deg, 0.0, limit);
            EXPECT_GE(r, levelRange(w, n)) << weapon::name(w) << " offset " << off;
        }
        EXPECT_EQ(levelMaxRangeElevation(w), e) << weapon::name(w);
    }
}

// A heavy with `w` on the large carrier, guided and warm, its view on the floor `ahead_mm` out.
PlayerState heavyLookingAhead(WeaponType w, double ahead_mm) {
    PlayerState p = heavyWith(w);
    p.live.look.view_pitch = pitchOnFloorAhead(p, ahead_mm);
    return p;
}

Vec3<Speed> velocityOf(PlayerState const& p) {
    Vec3<ExactSpeed> const sv = p.live.body.velocity;
    return Vec3<Speed>{Speed{sv.x}, Speed{sv.y}, Speed{sv.z}};
}

TEST(BallisticLaunchTest, AGrenadeLauncherReachesAMarkAt80MetresButNotAt200) {
    GameMap const map = kilometreFlatFloor();
    WeaponType const gl = WeaponType::k_grenade_launcher_l;
    for (auto const& [ahead, reaches] : {std::pair{80'000.0, true}, std::pair{200'000.0, false}}) {
        PlayerState const p = heavyLookingAhead(gl, ahead);
        std::vector<PlayerState> const agents{p};
        std::optional<BallisticLaunch> const launch =
            ballisticLaunch(agents, map, freeHeading(), p, slotOf(k_w4), firstId(p));
        ASSERT_TRUE(launch.has_value()) << ahead;
        EXPECT_EQ(launch->reaches, reaches) << ahead;
        // In or out of reach, the mark is the laser mark.
        std::optional<Vec3Point<ExactLength>> const mark =
            ballisticMark(agents, map, freeHeading(), p, slotOf(k_w4));
        ASSERT_TRUE(mark.has_value()) << ahead;
        EXPECT_TRUE(samePoint(launch->mark, *mark)) << ahead;
    }
}

TEST(BallisticLaunchTest, OutOfReachOnLevelGroundTheElevationIsNearTheLevelMaxRange) {
    GameMap const map = kilometreFlatFloor();
    WeaponType const gl = WeaponType::k_grenade_launcher_l;
    for (double const ahead : {200'000.0, 300'000.0}) {
        PlayerState const p = heavyLookingAhead(gl, ahead);
        std::vector<PlayerState> const agents{p};
        std::optional<BallisticLaunch> const launch =
            ballisticLaunch(agents, map, freeHeading(), p, slotOf(k_w4), firstId(p));
        ASSERT_TRUE(launch.has_value()) << ahead;
        ASSERT_FALSE(launch->reaches) << ahead;
        EXPECT_NEAR(launch->elevation_rad, levelMaxRangeElevation(gl), 4.0 * k_deg) << ahead;
    }
}

TEST(BallisticLaunchTest, ReachesAndTheElevationAreTheSecondPassFromTheMuzzleToTheMark) {
    GameMap const map = kilometreFlatFloor();
    for (WeaponType const w : {WeaponType::k_grenade_launcher_l, WeaponType::k_mortar}) {
        for (double const ahead : {30'000.0, 80'000.0, 200'000.0, 350'000.0}) {
            PlayerState const p = heavyLookingAhead(w, ahead);
            std::vector<PlayerState> const agents{p};
            std::optional<BallisticLaunch> const launch =
                ballisticLaunch(agents, map, freeHeading(), p, slotOf(k_w4), firstId(p));
            ASSERT_TRUE(launch.has_value()) << weapon::name(w) << " " << ahead;
            BallisticDirection const second = ballisticLaunchDirection(
                asLength(launch->muzzle), asLength(launch->mark), velocityOf(p),
                weapon::describe(w).launch_speed, weapon::projectile(w), ballisticFlightTicks(w));
            EXPECT_EQ(launch->reaches, second.reaches) << weapon::name(w) << " " << ahead;
            EXPECT_DOUBLE_EQ(launch->elevation_rad, std::asin(second.direction.z))
                << weapon::name(w) << " " << ahead;
        }
    }
}

TEST(BallisticLaunchTest, AMortarMarkInReachIsSolvedAsWithTheUncappedFlight) {
    GameMap const map = kilometreFlatFloor();
    WeaponType const w = WeaponType::k_mortar;
    PlayerState const p = heavyLookingAhead(w, 150'000.0);
    std::vector<PlayerState> const agents{p};
    std::optional<BallisticLaunch> const launch =
        ballisticLaunch(agents, map, freeHeading(), p, slotOf(k_w4), firstId(p));
    ASSERT_TRUE(launch.has_value());
    EXPECT_TRUE(launch->reaches);
    BallisticDirection const uncapped = ballisticLaunchDirection(
        asLength(launch->muzzle), asLength(launch->mark), velocityOf(p),
        weapon::describe(w).launch_speed, weapon::projectile(w), k_ballistic_max_ticks);
    EXPECT_TRUE(uncapped.reaches);
    EXPECT_DOUBLE_EQ(launch->elevation_rad, std::asin(uncapped.direction.z));
}

// --- smoke: an out-of-reach grenade launcher holds the max-range elevation, through stepWorld ---

TEST(GuidedReachSmokeTest, AGrenadeLauncherBeyondReachFiresAtMaxRangeAndBurstsShortOfTheMark) {
    GameMap const map = kilometreFlatFloor();
    WeaponType const gl = WeaponType::k_grenade_launcher_l;
    PlayerState const shooter = heavyWith(gl);
    std::int16_t const pitch = pitchOnFloorAhead(shooter, 250'000.0);
    Vec3Point<ExactLength> const plain{250'000 * mm, 0 * mm, 0 * mm};

    // 1-2. The shot leaves near the level max-range elevation.
    WorldState w = sceneFor(shooter, false);
    std::optional<Shot> const shot = fireWhenReady(&w, map, pitch, plain, 500);
    ASSERT_TRUE(shot.has_value());
    double const elevation =
        elevationOf(asLength(shot->action.basis.aim_target) - asLength(shot->action.basis.origin));
    EXPECT_NEAR(elevation, levelMaxRangeElevation(gl), 4.0 * k_deg);

    // 4. The launch solve reports the mark out of reach, and a mark 60 m out in reach.
    std::vector<PlayerState> const far_agents{shot->author};
    std::optional<BallisticLaunch> const far =
        ballisticLaunch(far_agents, map, freeHeading(), shot->author, slotOf(k_w4),
                        shot->action.first_projectile_id);
    ASSERT_TRUE(far.has_value());
    EXPECT_FALSE(far->reaches);
    PlayerState near_shooter = shot->author;
    near_shooter.live.look.view_pitch = pitchOnFloorAhead(near_shooter, 60'000.0);
    std::vector<PlayerState> const near_agents{near_shooter};
    std::optional<BallisticLaunch> const near =
        ballisticLaunch(near_agents, map, freeHeading(), near_shooter, slotOf(k_w4),
                        shot->action.first_projectile_id);
    ASSERT_TRUE(near.has_value());
    EXPECT_TRUE(near->reaches);

    // 3. The grenade bursts by its hard fuse, short of the mark.
    Vec3<Length> const mark = asLength(far->mark);
    Vec3<Length> const eye = eyePoint(shot->author);
    weapon::Fuse const* fuse = extension<weapon::Fuse>(gl);
    ASSERT_NE(fuse, nullptr);
    std::int64_t const fuse_ticks = fuse->hard_fuse.numerical_value_in(ns) / k_physics_tick_ns;
    std::optional<Vec3<Length>> burst;
    for (std::int64_t t = 0; t <= fuse_ticks + 1 && !burst; ++t) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        w = stepWorld(w, wi, map, nullptr, &events);
        for (DespawnEvent const& d : events.despawns) {
            if (d.projectile_id == shot->action.first_projectile_id) burst = asLength(d.position);
        }
    }
    ASSERT_TRUE(burst.has_value()) << "no burst within the hard fuse";
    EXPECT_LT(horizontalMm(*burst - eye), horizontalMm(mark - eye));
}

}  // namespace
}  // namespace unbound
