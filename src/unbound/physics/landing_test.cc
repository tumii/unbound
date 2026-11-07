#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// resolveLandingVelocity / resolveLandingWallVelocity against their
// Doxygen, and step()'s landing relations through stepWorld on flatFloor.
// No post-landing speed or hitpoint amount is pinned; surfaceLethalClosingSpeed appears only as a
// multiple.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::uint64_t k_id = 9;

Vec3<Speed> vel(double x, double y, double z) {
    return Vec3<Speed>{x * m / s, y * m / s, z * m / s};
}

SpeedSquaredF64 squared(Vec3<Speed> const& v) { return dot(v, v); }

SpeedSquaredF64 relTol(SpeedSquaredF64 v) {
    return std::abs(v.numerical_value_in(m * m / (s * s))) * 1e-9 * (m * m / (s * s)) +
           SpeedSquaredF64{1e-12 * m * m / (s * s)};
}

// A velocity of `speed` approaching the surface of unit normal `n` at sine `sin_a`, its
// tangential part along the unit `t` (orthogonal to `n`).
Vec3<Speed> approach(Vec3<double> const& n, Vec3<double> const& t, double sin_a, double speed) {
    double const cos_a = std::sqrt(1.0 - sin_a * sin_a);
    return Vec3<Speed>{(t.x * cos_a - n.x * sin_a) * speed * m / s,
                       (t.y * cos_a - n.y * sin_a) * speed * m / s,
                       (t.z * cos_a - n.z * sin_a) * speed * m / s};
}

struct Frame {
    Vec3<double> n;
    Vec3<double> t;
};

std::array<Frame, 3> frames() {
    double const r = std::numbers::sqrt2 / 2.0;
    return {Frame{{0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}},    // flat ground
            Frame{{r, 0.0, r}, {r, 0.0, -r}},           // 45 degree slope
            Frame{{-1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}}};  // a wall
}

// --- resolveLandingVelocity ---

TEST(ResolveLandingVelocityTest, SeparatingOrTangentialVelocityIsUnchanged) {
    for (Frame const& f : frames()) {
        for (Vec3<Speed> const& v : {approach(f.n, f.t, 0.0, 20.0), approach(f.n, f.t, -0.4, 20.0),
                                     approach(f.n, f.t, -1.0, 7.0)}) {
            Vec3<Speed> const out = resolveLandingVelocity(v, f.n);
            EXPECT_EQ(out.x, v.x);
            EXPECT_EQ(out.y, v.y);
            EXPECT_EQ(out.z, v.z);
        }
    }
}

TEST(ResolveLandingVelocityTest, ZeroVelocityStaysZero) {
    for (Frame const& f : frames()) {
        Vec3<Speed> const out = resolveLandingVelocity(vel(0, 0, 0), f.n);
        EXPECT_QUANTITY_EQ(out.x, 0.0 * m / s);
        EXPECT_QUANTITY_EQ(out.y, 0.0 * m / s);
        EXPECT_QUANTITY_EQ(out.z, 0.0 * m / s);
    }
}

TEST(ResolveLandingVelocityTest, GrazingKeepsDirectionAndNearlyAllSpeed) {
    for (Frame const& f : frames()) {
        for (double sin_a : {0.01, 0.05, 0.1}) {
            Vec3<Speed> const v = approach(f.n, f.t, sin_a, 30.0);
            Vec3<Speed> const out = resolveLandingVelocity(v, f.n);
            EXPECT_QUANTITY_NEAR(magnitude(out), magnitude(v), 1e-4 * magnitude(v));
            // Direction within 1 degree of the tangential direction.
            Speed const along_t = dot(out, f.t);
            double const cos_dev = (along_t / magnitude(out)).numerical_value_in(mp_units::one);
            EXPECT_GT(cos_dev, std::cos(std::numbers::pi / 180.0)) << sin_a;
        }
    }
}

TEST(ResolveLandingVelocityTest, ObliqueKeepsTheDocumentedEnergyShareAndBounce) {
    for (Frame const& f : frames()) {
        for (double sin_a : {0.5, std::numbers::sqrt2 / 2.0, std::sqrt(3.0) / 2.0}) {
            for (double speed : {10.0, 40.0}) {
                Vec3<Speed> const v = approach(f.n, f.t, sin_a, speed);
                Vec3<Speed> const out = resolveLandingVelocity(v, f.n);
                double const s_eff = std::clamp(
                    (-dot(v, f.n) / magnitude(v)).numerical_value_in(mp_units::one), 0.0, 1.0);
                SpeedSquaredF64 const expected = squared(v) * landingKeptEnergyFraction(s_eff);
                EXPECT_QUANTITY_NEAR(squared(out), expected, relTol(expected));
                Speed const w = -dot(v, f.n);
                Speed const bounce = k_impact_bounce_fraction * s_eff * w;
                EXPECT_QUANTITY_NEAR(dot(out, f.n), bounce, 1e-9 * m / s);
            }
        }
    }
}

TEST(ResolveLandingVelocityTest, HeadOnKeepsOnlyTheBounceAlongTheNormal) {
    for (Frame const& f : frames()) {
        Vec3<Speed> const v = approach(f.n, f.t, 1.0, 25.0);
        Vec3<Speed> const out = resolveLandingVelocity(v, f.n);
        Speed const bounce = k_impact_bounce_fraction * 25.0 * m / s;
        EXPECT_QUANTITY_NEAR(out.x, bounce * f.n.x, 1e-9 * m / s);
        EXPECT_QUANTITY_NEAR(out.y, bounce * f.n.y, 1e-9 * m / s);
        EXPECT_QUANTITY_NEAR(out.z, bounce * f.n.z, 1e-9 * m / s);
    }
}

TEST(ResolveLandingVelocityTest, SteeperApproachKeepsLessSpeed) {
    for (Frame const& f : frames()) {
        SpeedSquaredF64 previous =
            squared(resolveLandingVelocity(approach(f.n, f.t, 0.05, 30.0), f.n));
        for (int i = 2; i <= 20; ++i) {
            SpeedSquaredF64 const now =
                squared(resolveLandingVelocity(approach(f.n, f.t, i * 0.05, 30.0), f.n));
            EXPECT_LT(now, previous) << i;
            previous = now;
        }
    }
}

TEST(ResolveLandingVelocityTest, SpeedNeverIncreases) {
    for (Frame const& f : frames()) {
        for (int i = 0; i < 20; ++i) {
            double const sin_a = -0.2 + 1.2 * i / 19.0;  // includes separating approaches
            for (double speed : {0.5, 12.0, 70.0}) {
                Vec3<Speed> const v = approach(f.n, f.t, std::min(sin_a, 1.0), speed);
                Vec3<Speed> const out = resolveLandingVelocity(v, f.n);
                EXPECT_LE(squared(out), squared(v) + relTol(squared(v))) << sin_a << " " << speed;
            }
        }
    }
}

// --- resolveLandingWallVelocity ---

TEST(ResolveLandingWallVelocityTest, PreservesTheVerticalSpeedExactly) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    for (double z : {-40.0, -3.0, 0.0, 12.0}) {
        for (Vec3<Speed> const& v : {vel(20, 5, z), vel(20, 0, z), vel(-5, 3, z), vel(0, 0, z)}) {
            Vec3<Speed> const out = resolveLandingWallVelocity(v, n);
            EXPECT_EQ(out.z, v.z);
        }
    }
}

TEST(ResolveLandingWallVelocityTest, HorizontalPartFollowsTheLandingRule) {
    double const r = std::numbers::sqrt2 / 2.0;
    for (Vec3<double> const& n : {Vec3<double>{-1.0, 0.0, 0.0}, Vec3<double>{-r, r, 0.0}}) {
        for (Vec3<Speed> const& v : {vel(20, 5, -30), vel(14, -9, 8), vel(3, 0, -50)}) {
            Vec3<Speed> const out = resolveLandingWallVelocity(v, n);
            Vec3<Speed> const flat = resolveLandingVelocity(Vec3<Speed>{v.x, v.y, 0.0 * m / s}, n);
            EXPECT_QUANTITY_NEAR(out.x, flat.x, 1e-9 * m / s);
            EXPECT_QUANTITY_NEAR(out.y, flat.y, 1e-9 * m / s);
        }
    }
}

// --- resolveContactVelocity ---

Speed normalPart(Vec3<Speed> const& v, Vec3<double> const& n) { return dot(v, n); }

Vec3<Speed> tangentialPart(Vec3<Speed> const& v, Vec3<double> const& n) {
    Speed const vn = dot(v, n);
    return v - Vec3<Speed>{n.x * vn, n.y * vn, n.z * vn};
}

constexpr auto k_cv_tol = 1e-9 * m / s;

void expectSameVelocity(Vec3<Speed> const& want, Vec3<Speed> const& got) {
    EXPECT_QUANTITY_EQ(want.x, got.x);
    EXPECT_QUANTITY_EQ(want.y, got.y);
    EXPECT_QUANTITY_EQ(want.z, got.z);
}

TEST(ResolveContactVelocityTest, MovingAwayOrTangentialIsUnchangedExactly) {
    for (Frame const& f : frames()) {
        for (double const e : {0.0, 0.3, 1.0}) {
            Vec3<Speed> const away = approach(f.n, f.t, -0.4, 20.0);
            expectSameVelocity(away, resolveContactVelocity(away, f.n, e));
            Vec3<Speed> const along = approach(f.n, f.t, 0.0, 20.0);
            expectSameVelocity(along, resolveContactVelocity(along, f.n, e));
        }
    }
}

TEST(ResolveContactVelocityTest, ZeroVelocityIsUnchanged) {
    for (Frame const& f : frames()) {
        expectSameVelocity(vel(0, 0, 0), resolveContactVelocity(vel(0, 0, 0), f.n, 0.5));
    }
}

TEST(ResolveContactVelocityTest, ApproachKeepsTheTangentAndReturnsRestitutionTimesClosing) {
    for (Frame const& f : frames()) {
        for (double const e : {0.0, 0.05, 0.5, 1.0}) {
            for (double const sin_a : {0.1, 0.5, 0.9}) {
                Vec3<Speed> const v = approach(f.n, f.t, sin_a, 40.0);
                Speed const w = -normalPart(v, f.n);
                Vec3<Speed> const r = resolveContactVelocity(v, f.n, e);
                EXPECT_QUANTITY_NEAR(e * w, normalPart(r, f.n), k_cv_tol) << e << " " << sin_a;
                Vec3<Speed> const tv = tangentialPart(v, f.n);
                Vec3<Speed> const tr = tangentialPart(r, f.n);
                EXPECT_QUANTITY_NEAR(tv.x, tr.x, k_cv_tol);
                EXPECT_QUANTITY_NEAR(tv.y, tr.y, k_cv_tol);
                EXPECT_QUANTITY_NEAR(tv.z, tr.z, k_cv_tol);
                EXPECT_LE(squared(r), squared(v) + relTol(squared(v)));
            }
        }
    }
}

TEST(ResolveContactVelocityTest, HeadOnReturnsTheNormalTimesRestitutionTimesClosing) {
    for (Frame const& f : frames()) {
        for (double const e : {0.0, 0.05, 1.0}) {
            Vec3<Speed> const r = resolveContactVelocity(approach(f.n, f.t, 1.0, 30.0), f.n, e);
            EXPECT_QUANTITY_NEAR(f.n.x * e * 30.0 * m / s, r.x, k_cv_tol);
            EXPECT_QUANTITY_NEAR(f.n.y * e * 30.0 * m / s, r.y, k_cv_tol);
            EXPECT_QUANTITY_NEAR(f.n.z * e * 30.0 * m / s, r.z, k_cv_tol);
        }
    }
}

TEST(ResolveContactVelocityTest, ZeroRestitutionLeavesNoNormalPart) {
    for (Frame const& f : frames()) {
        Vec3<Speed> const r = resolveContactVelocity(approach(f.n, f.t, 0.6, 25.0), f.n, 0.0);
        EXPECT_QUANTITY_NEAR(0.0 * m / s, normalPart(r, f.n), k_cv_tol);
    }
}

TEST(ResolveContactVelocityTest, FullRestitutionMirrorsAndKeepsTheSpeed) {
    for (Frame const& f : frames()) {
        Vec3<Speed> const v = approach(f.n, f.t, 0.6, 25.0);
        Vec3<Speed> const r = resolveContactVelocity(v, f.n, 1.0);
        EXPECT_QUANTITY_NEAR(squared(v), squared(r), relTol(squared(v)));
        EXPECT_QUANTITY_NEAR(-normalPart(v, f.n), normalPart(r, f.n), k_cv_tol);
    }
}

TEST(ResolveContactVelocityTest, HorizontalNormalLeavesZExactlyUnchanged) {
    double const r2 = std::numbers::sqrt2 / 2.0;
    for (Vec3<double> const n : {Vec3<double>{-1.0, 0.0, 0.0}, Vec3<double>{r2, -r2, 0.0}}) {
        for (double const e : {0.0, 0.05, 1.0}) {
            Vec3<Speed> const v = vel(-12.0, 9.0, -37.25);
            EXPECT_QUANTITY_EQ(v.z, resolveContactVelocity(v, n, e).z);
        }
    }
}

TEST(ResolveContactVelocityTest, ClosingSpeedOfOneMillimetrePerSecondEitherSideOfZero) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<Speed> const away = vel(3.0, 0.0, 0.001);
    expectSameVelocity(away, resolveContactVelocity(away, up, 0.5));
    Vec3<Speed> const into = vel(3.0, 0.0, -0.001);
    Vec3<Speed> const r = resolveContactVelocity(into, up, 0.5);
    EXPECT_QUANTITY_EQ(into.x, r.x);
    EXPECT_QUANTITY_NEAR(0.0005 * m / s, r.z, k_cv_tol);
}

// --- step() through stepWorld on flatFloor ---

PlayerState bodyAt(suit::SuitType suit, double x_mm, double z_mm, double vx, double vz) {
    auto mms = [](double v) {
        return static_cast<std::int64_t>(std::llround(v * 1000.0)) * mm / s;
    };
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = suit;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), exactLengthFromMm(0),
                               exactLengthFromMm(std::llround(z_mm))};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.velocity = Vec3<ExactSpeed>{mms(vx), mms(0.0), mms(vz)};
    return p;
}

// The share of its armor the body lost after `ticks` idle ticks (1 when it died).
double armorShareLost(PlayerState const& body, int ticks = 10) {
    WorldState world;
    world.agents = {body};
    GameMap const map = flatFloor();
    for (int t = 0; t < ticks; ++t) {
        WorldInput input;
        input.agent_inputs.push_back(PlayerInputState{});
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
    }
    std::int32_t const full = suit::describe(body.spawn.suit_type).armor;
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_id) return static_cast<double>(full - a.live.vitals.armor) / full;
    }
    return 1.0;
}

double lethalMs() {
    return surfaceLethalClosingSpeed(suit::SuitType::k_light, k_impact_bounce_fraction)
        .numerical_value_in(m / s);
}

// Lands at `speed` and approach angle `deg` from the horizontal on flat ground.
double landingShare(suit::SuitType suit, double speed, double deg) {
    double const a = deg * std::numbers::pi / 180.0;
    return armorShareLost(bodyAt(suit, -3000.0, 100.0, speed * std::cos(a), -speed * std::sin(a)));
}

TEST(LandingStepTest, EverySuitLosesTheSameArmorShareForTheSameLanding) {
    for (auto const [speed_share, deg] : {std::pair{0.7, 90.0}, std::pair{0.9, 60.0}}) {
        double const speed = speed_share * lethalMs();
        double const light = landingShare(suit::SuitType::k_light, speed, deg);
        EXPECT_GT(light, 0.0);
        EXPECT_LT(light, 1.0);
        for (suit::SuitType t : k_suits) {
            double const one_hp = 1.0 / suit::describe(t).armor;
            EXPECT_NEAR(landingShare(t, speed, deg), light,
                        one_hp + 1.0 / suit::describe(suit::SuitType::k_light).armor)
                << static_cast<int>(t) << " " << deg;
        }
    }
}

TEST(LandingStepTest, StraightLandingJustAboveLethalSpeedEmptiesTheArmor) {
    for (suit::SuitType t : k_suits) {
        EXPECT_DOUBLE_EQ(landingShare(t, 1.01 * lethalMs(), 90.0), 1.0) << static_cast<int>(t);
    }
}

// The contact demand of the normal closing speed, read as the body's velocity at the end of the
// tick before the contact tick plus that tick's gravity. The slack is 1 hp plus the demand of
// 0.01 m/s of closing speed: an empirical margin for the contact tick's drag and the mm/s rounding
// at this landing (narrowest for the heavy, by about 0.3 hp), not a bound the header states.
TEST(LandingStepTest, ThirtyDegreeLandingAtSixtyCostsTheDemandOfItsNormalClosingSpeed) {
    for (suit::SuitType t : k_suits) {
        double const a = 30.0 * std::numbers::pi / 180.0;
        PlayerState const body = bodyAt(t, -3000.0, 100.0, 60.0 * std::cos(a), -60.0 * std::sin(a));
        KilogramF64 const mass = suit::describe(t).mass;
        Speed const closing = 60.0 * std::sin(a) * m / s + k_gravity * k_physics_tick;
        double const demand = contactHitpoints(mass, k_impact_bounce_fraction, closing);
        double const slack = 1.0 + contactHitpoints(mass, k_impact_bounce_fraction,
                                                    k_contact_safe_speed + 0.01 * m / s);
        double const lost = armorShareLost(body) * suit::describe(t).armor;
        EXPECT_NEAR(lost, demand, slack) << static_cast<int>(t);
    }
}

// A head-on drop from 2 m: the armor lost on the contact tick, and the closing speed measured from
// the body's velocity at the end of the tick before plus the contact tick's gravity.
struct HeadOnLanding {
    std::int32_t lost = 0;
    Speed closing{};
    bool landed = false;
};

HeadOnLanding headOnLanding(suit::SuitType suit, double speed) {
    WorldState world;
    world.agents = {bodyAt(suit, 0.0, 2000.0, 0.0, -speed)};
    GameMap const map = flatFloor();
    HeadOnLanding out;
    for (int t = 0; t < 64; ++t) {
        PlayerState const before = world.agents.at(0);
        WorldInput input;
        input.agent_inputs.push_back(PlayerInputState{});
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        if (world.agents.empty()) {
            out.landed = true;
            out.lost = before.live.vitals.armor;
            out.closing = -Speed{before.live.body.velocity.z} + k_gravity * k_physics_tick;
            return out;
        }
        PlayerState const& after = world.agents.at(0);
        if (after.live.body.velocity.z >= 0 * mm / s) {
            out.landed = true;
            out.lost = before.live.vitals.armor - after.live.vitals.armor;
            out.closing = -Speed{before.live.body.velocity.z} + k_gravity * k_physics_tick;
            return out;
        }
    }
    return out;
}

TEST(LandingStepTest, HeadOnLandingLosesTheRoundedContactDemandOfItsClosingSpeed) {
    for (suit::SuitType t : k_suits) {
        KilogramF64 const mass = suit::describe(t).mass;
        for (double const share : {0.3, 0.6, 0.9}) {
            HeadOnLanding const l = headOnLanding(t, share * lethalMs());
            ASSERT_TRUE(l.landed) << static_cast<int>(t) << " " << share;
            std::int32_t const expected =
                contactArmorHitpoints(contactHitpoints(mass, k_impact_bounce_fraction, l.closing));
            // The contact tick's air drag only lowers the closing speed; 0.25 m/s is a margin over
            // one tick of drag at these speeds (about 0.1 m/s for a light at 0.9 x lethal).
            std::int32_t const with_drag = contactArmorHitpoints(
                contactHitpoints(mass, k_impact_bounce_fraction, l.closing - 0.25 * m / s));
            ASSERT_GT(with_drag, 0);
            EXPECT_LE(l.lost, expected + 1) << static_cast<int>(t) << " " << share;
            EXPECT_GE(l.lost, with_drag - 1) << static_cast<int>(t) << " " << share;
        }
    }
}

TEST(LandingStepTest, StraightLandingJustBelowLethalSpeedLeavesArmor) {
    for (suit::SuitType t : k_suits) {
        double const lost = landingShare(t, 0.99 * lethalMs(), 90.0);
        EXPECT_GT(lost, 0.0) << static_cast<int>(t);
        EXPECT_LT(lost, 1.0) << static_cast<int>(t);
    }
}

TEST(LandingStepTest, LandingClosingAtOrBelowTheSafeSpeedCostsNothing) {
    // The start speed plus one tick of gravity stays below the safe closing speed.
    double const below =
        (k_contact_safe_speed - k_gravity * k_physics_tick).numerical_value_in(m / s);
    for (suit::SuitType t : k_suits) {
        for (double const speed : {0.5 * below, below - 0.01}) {
            EXPECT_DOUBLE_EQ(landingShare(t, speed, 90.0), 0.0) << static_cast<int>(t) << speed;
            EXPECT_DOUBLE_EQ(landingShare(t, speed, 45.0), 0.0) << static_cast<int>(t) << speed;
        }
    }
}

TEST(LandingStepTest, EverySuitLosesTheSameArmorShareHeadOnWithinOnePercent) {
    for (double const share : {0.4, 0.8}) {
        double const light = landingShare(suit::SuitType::k_light, share * lethalMs(), 90.0);
        ASSERT_GT(light, 0.0);
        for (suit::SuitType t : k_suits) {
            EXPECT_NEAR(landingShare(t, share * lethalMs(), 90.0), light, 0.01)
                << static_cast<int>(t) << " " << share;
        }
    }
}

TEST(LandingStepTest, SteeperLandingCostsMore) {
    for (suit::SuitType t : k_suits) {
        double const speed = 0.8 * lethalMs();
        double const deg45 = landingShare(t, speed, 45.0);
        double const deg60 = landingShare(t, speed, 60.0);
        double const deg90 = landingShare(t, speed, 90.0);
        EXPECT_LT(deg45, deg60) << static_cast<int>(t);
        EXPECT_LT(deg60, deg90) << static_cast<int>(t);
    }
}

}  // namespace
}  // namespace unbound
