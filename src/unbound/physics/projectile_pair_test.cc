/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// triggersOnProjectileContact, the ball-vs-ball pass of
// resolveProjectileCollisions (one test per pair class of its \detail), the coincident/overlap
// separation, and two stepWorld smokes (a ball under protector fire, a disc hitting a flying flag).
// Weapons are picked by behavior where a class quantifies over them; masses, radii and
// restitutions are read from weapon::describe, never written as literals.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/events.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::ImpactBehavior;
using weapon::WeaponType;

constexpr std::int64_t k_tick = k_physics_tick_ns;
constexpr std::int64_t k_height_mm = 5000;

TickPoint at(std::int64_t ns_since_origin) { return tickFromNanos(ns_since_origin); }

std::int64_t nanos(NanosecondI64 d) { return d.numerical_value_in(ns); }

double radiusMm(WeaponType w) {
    return weapon::describe(weapon::projectile(w)).radius.numerical_value_in(mm);
}
double massKg(ProjectileState const& p) {
    return weapon::describe(projectileBody(p)).mass.numerical_value_in(kg);
}
double restitutionOf(ProjectileState const& p) {
    return weapon::describe(projectileBody(p)).restitution;
}
double vx(ProjectileState const& p) {
    return static_cast<double>(p.live.velocity.x.numerical_value_in(mm / s));
}
std::int64_t xMm(ProjectileState const& p) { return toMillimeters(p.live.position.x); }

ProjectileState round(WeaponType w, std::uint64_t owner) {
    ProjectileState p;
    p.spawn.weapon = w;
    p.spawn.owner = owner;
    p.spawn.id = owner;
    p.spawn.spawn_timestamp = at(0);
    return p;
}

void expectSamePosition(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    EXPECT_EQ(toMillimeters(a.x - b.x), 0);
    EXPECT_EQ(toMillimeters(a.y - b.y), 0);
    EXPECT_EQ(toMillimeters(a.z - b.z), 0);
}

void expectUnchanged(ProjectileState const& before, ProjectileState const& after) {
    expectSamePosition(before.live.position, after.live.position);
    EXPECT_QUANTITY_EQ(before.live.velocity.x, after.live.velocity.x);
    EXPECT_QUANTITY_EQ(before.live.velocity.y, after.live.velocity.y);
    EXPECT_QUANTITY_EQ(before.live.velocity.z, after.live.velocity.z);
    EXPECT_EQ(before.live.should_despawn, after.live.should_despawn);
    EXPECT_EQ(before.live.motion, after.live.motion);
}

// Round 0 flies +x, round 1 flies -x along the same line, both high above everything. With R the
// sum of their radii, each moves 5R this tick from a 6R gap: their swept spheres meet mid-tick
// (distance R at t = 0.5) and their end positions are 4R apart (no end-of-tick overlap).
std::vector<ProjectileState> headOn(WeaponType a, WeaponType b) {
    double const r = radiusMm(a) + radiusMm(b);
    auto const mm_of = [](double v) { return static_cast<Millimeters>(std::lround(v)) * mm; };
    auto const speed = static_cast<std::int64_t>(std::lround(5.0 * r * 1e9 / k_tick));
    ProjectileState pa = round(a, 1);
    pa.live.prev_position = Vec3Point<ExactLength>{mm_of(-3.0 * r), 0 * mm, k_height_mm * mm};
    pa.live.position = Vec3Point<ExactLength>{mm_of(2.0 * r), 0 * mm, k_height_mm * mm};
    pa.live.velocity = Vec3<ExactSpeed>{speed * mm / s, 0 * mm / s, 0 * mm / s};
    ProjectileState pb = round(b, 2);
    pb.live.prev_position = Vec3Point<ExactLength>{mm_of(3.0 * r), 0 * mm, k_height_mm * mm};
    pb.live.position = Vec3Point<ExactLength>{mm_of(-2.0 * r), 0 * mm, k_height_mm * mm};
    pb.live.velocity = Vec3<ExactSpeed>{-speed * mm / s, 0 * mm / s, 0 * mm / s};
    return {pa, pb};
}

void resolve(std::vector<ProjectileState>* rounds, TickPoint now = at(0)) {
    std::vector<PlayerState> agents;
    resolveProjectileCollisions(&agents, now, rounds);
}

// A triggering round ends at its hit_t position: strictly inside its own segment.
void expectEndedMidSegment(ProjectileState const& before, ProjectileState const& after) {
    EXPECT_TRUE(after.live.should_despawn);
    std::int64_t const lo = std::min(toMillimeters(before.live.prev_position.x), xMm(before));
    std::int64_t const hi = std::max(toMillimeters(before.live.prev_position.x), xMm(before));
    EXPECT_GT(xMm(after), lo);
    EXPECT_LT(xMm(after), hi);
}

// A continuing round is never moved back along its path.
void expectContinuedInPlace(ProjectileState const& before, ProjectileState const& after) {
    EXPECT_FALSE(after.live.should_despawn);
    EXPECT_EQ(after.live.motion, ProjectileMotion::k_free);
    expectSamePosition(before.live.position, after.live.position);
}

// v' of the continuing round in a perfectly inelastic pair along x.
double inelasticVx(ProjectileState const& a, ProjectileState const& b) {
    return (massKg(a) * vx(a) + massKg(b) * vx(b)) / (massKg(a) + massKg(b));
}

}  // namespace

// --- triggersOnProjectileContact ---

TEST(TriggersOnProjectileContactTest, EqualsNotBouncesForEveryFlyingRowAtSpawnAndAtTheWindow) {
    int checked = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.projectile == weapon::ProjectileType::k_none) continue;
        ProjectileState const p = round(d.type, 1);
        std::vector<std::int64_t> ages = {0};
        if (weapon::Fuse const* f = extension<weapon::Fuse>(d.type)) {
            ages.push_back(nanos(f->bounce_window));
        }
        for (std::int64_t age : ages) {
            EXPECT_EQ(triggersOnProjectileContact(p, at(age)), !contactRule(p, at(age)).bounces)
                << "weapon " << static_cast<int>(d.type) << " age " << age;
        }
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(TriggersOnProjectileContactTest, EachBehaviorClass) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.projectile == weapon::ProjectileType::k_none) continue;
        ProjectileState const p = round(d.type, 1);
        weapon::Fuse const* f = extension<weapon::Fuse>(d.type);
        int const w = static_cast<int>(d.type);
        switch (weapon::behavior(d.type)) {
            case ImpactBehavior::k_impact:
            case ImpactBehavior::k_sticky:
            case ImpactBehavior::k_placed:
                EXPECT_TRUE(triggersOnProjectileContact(p, at(0))) << w;
                break;
            case ImpactBehavior::k_hover:
            case ImpactBehavior::k_landing:
                EXPECT_FALSE(triggersOnProjectileContact(p, at(0))) << w;
                EXPECT_FALSE(triggersOnProjectileContact(p, at(1'000'000'000'000LL))) << w;
                break;
            case ImpactBehavior::k_bouncy:
                if (f == nullptr) {
                    EXPECT_FALSE(triggersOnProjectileContact(p, at(1'000'000'000'000LL))) << w;
                } else {
                    std::int64_t const window = nanos(f->bounce_window);
                    EXPECT_FALSE(triggersOnProjectileContact(p, at(0))) << w;
                    EXPECT_FALSE(triggersOnProjectileContact(p, at(window - 1))) << w;
                    EXPECT_TRUE(triggersOnProjectileContact(p, at(window))) << w;
                }
                break;
            default:
                break;
        }
    }
}

// --- resolveProjectileCollisions: pair classes ---

TEST(ProjectilePairTest, TwoImpactLargesBothEndAtTheirHitPoints) {
    WeaponType const disc = WeaponType::k_disc_launcher_s;
    ASSERT_EQ(weapon::behavior(disc), ImpactBehavior::k_impact);
    ASSERT_FALSE(isSmall(weapon::projectile(disc)));
    std::vector<ProjectileState> const before = headOn(disc, disc);
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);
    expectEndedMidSegment(before[0], rounds[0]);
    expectEndedMidSegment(before[1], rounds[1]);
}

TEST(ProjectilePairTest, ImpactRoundEndsAndPushesABouncyRoundInelastically) {
    WeaponType const disc = WeaponType::k_disc_launcher_s;
    WeaponType const grenade = WeaponType::k_grenade_launcher_s;
    ASSERT_EQ(weapon::behavior(grenade), ImpactBehavior::k_bouncy);
    ASSERT_FALSE(triggersOnProjectileContact(round(grenade, 1), at(0)));
    std::vector<ProjectileState> const before = headOn(disc, grenade);
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);

    expectEndedMidSegment(before[0], rounds[0]);
    expectContinuedInPlace(before[1], rounds[1]);
    EXPECT_GT(vx(rounds[1]), vx(before[1])) << "pushed along the impactor's direction (+x)";
    EXPECT_NEAR(vx(rounds[1]), inelasticVx(before[0], before[1]), 2.0);
    EXPECT_QUANTITY_EQ(before[0].live.velocity.x, rounds[0].live.velocity.x)
        << "only the continuing round's velocity is written";
}

TEST(ProjectilePairTest, TwoBouncyRoundsExchangeVelocityAtTheLesserRestitution) {
    WeaponType const grenade = WeaponType::k_grenade_launcher_s;
    WeaponType const ball = WeaponType::k_ball_launcher;
    ASSERT_EQ(weapon::behavior(ball), ImpactBehavior::k_bouncy);
    std::vector<ProjectileState> const before = headOn(grenade, ball);
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);

    // They met mid-tick (hit_t > 0): each rebounds from its contact point, so each ends on its own
    // side, behind its entry position and never past the other.
    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_FALSE(rounds[1].live.should_despawn);
    EXPECT_LT(xMm(rounds[0]), xMm(rounds[1])) << "never past each other";
    EXPECT_LT(xMm(rounds[0]), xMm(before[0]));
    EXPECT_GT(xMm(rounds[1]), xMm(before[1]));
    double const e = std::min(restitutionOf(before[0]), restitutionOf(before[1]));
    double const closing = vx(before[0]) - vx(before[1]);
    EXPECT_NEAR(vx(rounds[0]) - vx(rounds[1]), -e * closing, 3.0);
    EXPECT_NEAR(massKg(rounds[0]) * vx(rounds[0]) + massKg(rounds[1]) * vx(rounds[1]),
                massKg(before[0]) * vx(before[0]) + massKg(before[1]) * vx(before[1]),
                (massKg(before[0]) + massKg(before[1])) * 2.0)
        << "an exchange conserves momentum";
}

TEST(ProjectilePairTest, BouncyRoundPastItsWindowEndsAgainstOneInsideItsWindow) {
    WeaponType const grenade = WeaponType::k_grenade_launcher_s;
    std::int64_t const window = nanos(extension<weapon::Fuse>(grenade)->bounce_window);
    TickPoint const now = at(window);
    std::vector<ProjectileState> before = headOn(grenade, grenade);
    before[1].spawn.spawn_timestamp = now;  // fresh: inside its window
    ASSERT_TRUE(triggersOnProjectileContact(before[0], now));
    ASSERT_FALSE(triggersOnProjectileContact(before[1], now));
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds, now);

    expectEndedMidSegment(before[0], rounds[0]);
    expectContinuedInPlace(before[1], rounds[1]);
}

TEST(ProjectilePairTest, StickyBoltEndsOnAMortarShellWithoutStickingAndTheShellFliesOn) {
    WeaponType const bolt = WeaponType::k_imploder_s;
    WeaponType const mortar = WeaponType::k_mortar;
    ASSERT_EQ(weapon::behavior(bolt), ImpactBehavior::k_sticky);
    ASSERT_EQ(weapon::behavior(mortar), ImpactBehavior::k_bouncy);
    std::vector<ProjectileState> const before = headOn(bolt, mortar);
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);

    expectEndedMidSegment(before[0], rounds[0]);
    EXPECT_NE(rounds[0].live.motion, ProjectileMotion::k_stuck);
    expectContinuedInPlace(before[1], rounds[1]);
    EXPECT_GT(vx(rounds[1]), vx(before[1]));
}

TEST(ProjectilePairTest, DiscEndsOnAFlyingFlagAndTheFlagContinues) {
    WeaponType const flag = WeaponType::k_flag_throw;
    ASSERT_EQ(weapon::behavior(flag), ImpactBehavior::k_landing);
    std::vector<ProjectileState> const before = headOn(WeaponType::k_disc_launcher_s, flag);
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);

    expectEndedMidSegment(before[0], rounds[0]);
    expectContinuedInPlace(before[1], rounds[1]);
    EXPECT_GT(vx(rounds[1]), vx(before[1]));
}

TEST(ProjectilePairTest, BulletEndsOnANonExplosiveLargeThatFliesOnPushed) {
    WeaponType const bullet = WeaponType::k_chaingun_s;
    WeaponType const ball = WeaponType::k_ball_launcher;
    ASSERT_TRUE(isSmall(weapon::projectile(bullet)));
    ASSERT_FALSE(yieldPropertiesForWeapon(ball).has_explosion);
    std::vector<ProjectileState> const before = headOn(bullet, ball);
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);

    EXPECT_TRUE(rounds[0].live.should_despawn);
    expectContinuedInPlace(before[1], rounds[1]);
    EXPECT_GT(vx(rounds[1]), vx(before[1])) << "pushed along the bullet's direction";
    EXPECT_LT(vx(rounds[1]) - vx(before[1]), (vx(before[0]) - vx(before[1])) / 2.0)
        << "a lighter bullet moves the ball by less than half the closing speed";
}

TEST(ProjectilePairTest, BulletAndExplosiveLargeBothEndAtTheirHitPoints) {
    WeaponType const bullet = WeaponType::k_chaingun_s;
    WeaponType const disc = WeaponType::k_disc_launcher_s;
    ASSERT_TRUE(yieldPropertiesForWeapon(disc).has_explosion);
    std::vector<ProjectileState> const before = headOn(bullet, disc);
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);
    expectEndedMidSegment(before[0], rounds[0]);
    expectEndedMidSegment(before[1], rounds[1]);
}

TEST(ProjectilePairTest, TwoSmallRoundsLeaveEachOtherUnchanged) {
    WeaponType const bullet = WeaponType::k_chaingun_s;
    std::vector<ProjectileState> const before = headOn(bullet, bullet);
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);
    expectUnchanged(before[0], rounds[0]);
    expectUnchanged(before[1], rounds[1]);
}

TEST(ProjectilePairTest, ANonFreeOrCountingDownRoundMakesThePairANoOp) {
    struct Case {
        char const* name;
        void (*apply)(ProjectileState*);
    };
    Case const cases[] = {
        {"stuck", [](ProjectileState* p) { p->live.motion = ProjectileMotion::k_stuck; }},
        {"attached",
         [](ProjectileState* p) {
             p->live.motion = ProjectileMotion::k_attached;
             p->live.attached_agent = 77;
         }},
        {"loose", [](ProjectileState* p) { p->live.armed_remaining_ns = 500'000'000 * ns; }},
    };
    for (Case const& c : cases) {
        for (int which = 0; which < 2; ++which) {
            std::vector<ProjectileState> before =
                headOn(WeaponType::k_ball_launcher, WeaponType::k_disc_launcher_s);
            c.apply(&before[static_cast<std::size_t>(which)]);
            std::vector<ProjectileState> rounds = before;
            resolve(&rounds);
            SCOPED_TRACE(::testing::Message() << c.name << " round " << which);
            expectUnchanged(before[0], rounds[0]);
            expectUnchanged(before[1], rounds[1]);
        }
    }
}

// --- separation of non-triggering rounds ---

TEST(ProjectilePairTest, CoincidentBallsSplitWithTheLowerIndexUp) {
    ProjectileState a = round(WeaponType::k_ball_launcher, 1);
    a.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, k_height_mm * mm};
    a.live.prev_position = a.live.position;
    a.live.velocity = Vec3<ExactSpeed>{1000 * mm / s, 0 * mm / s, 0 * mm / s};
    ProjectileState b = a;
    b.spawn.owner = 2;
    b.spawn.id = 2;
    std::vector<ProjectileState> rounds = {a, b};
    resolve(&rounds);

    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_FALSE(rounds[1].live.should_despawn);
    EXPECT_GT(rounds[0].live.position.z, rounds[1].live.position.z);
}

TEST(ProjectilePairTest, OverlappingBallsArePushedApartBothMoving) {
    WeaponType const ball = WeaponType::k_ball_launcher;
    double const r = 2.0 * radiusMm(ball);
    auto const half_gap = static_cast<Millimeters>(std::lround(r / 4.0));
    ProjectileState a = round(ball, 1);
    a.live.position = Vec3Point<ExactLength>{-half_gap * mm, 0 * mm, k_height_mm * mm};
    a.live.prev_position = a.live.position;
    ProjectileState b = round(ball, 2);
    b.live.position = Vec3Point<ExactLength>{half_gap * mm, 0 * mm, k_height_mm * mm};
    b.live.prev_position = b.live.position;
    std::vector<ProjectileState> const before = {a, b};
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);

    double const dx = static_cast<double>(xMm(rounds[1]) - xMm(rounds[0]));
    double const dz =
        static_cast<double>(toMillimeters(rounds[1].live.position.z - rounds[0].live.position.z));
    EXPECT_GE(std::hypot(dx, dz), r - 2.0) << "no longer overlapping";
    EXPECT_LT(xMm(rounds[0]), xMm(before[0])) << "each moves away from the other";
    EXPECT_GT(xMm(rounds[1]), xMm(before[1]));
}

// A mid-tick non-triggering pair stops at its hit_t points: each on its own segment, at the same
// fraction of it, and the two just touching.
TEST(ProjectilePairTest, MidTickBouncyPairEndsAtItsHitPoints) {
    WeaponType const ball = WeaponType::k_ball_launcher;
    std::vector<ProjectileState> const before = headOn(ball, ball);
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);

    auto const fraction = [](ProjectileState const& in, ProjectileState const& out) {
        double const start = static_cast<double>(toMillimeters(in.live.prev_position.x));
        double const end = static_cast<double>(xMm(in));
        return (static_cast<double>(xMm(out)) - start) / (end - start);
    };
    for (int i = 0; i < 2; ++i) {
        auto const k = static_cast<std::size_t>(i);
        EXPECT_QUANTITY_EQ(before[k].live.position.y, rounds[k].live.position.y)
            << "on its own segment";
        EXPECT_QUANTITY_EQ(before[k].live.position.z, rounds[k].live.position.z)
            << "on its own segment";
        double const t = fraction(before[k], rounds[k]);
        EXPECT_GT(t, 0.0) << i;
        EXPECT_LT(t, 1.0) << i;
    }
    EXPECT_NEAR(fraction(before[0], rounds[0]), fraction(before[1], rounds[1]), 0.01)
        << "the same hit_t along both segments";
    EXPECT_NEAR(static_cast<double>(xMm(rounds[1]) - xMm(rounds[0])), 2.0 * radiusMm(ball), 2.0)
        << "the earliest contact: just touching";
}

// Two grenades head-on at 25 m/s each, 200 mm apart at tick start, close far more
// than one combined diameter per tick. They must rebound on their own sides.
TEST(ProjectilePairTest, FastBouncyPairReboundsInsteadOfPassingThrough) {
    WeaponType const grenade = WeaponType::k_grenade_launcher_s;
    ASSERT_FALSE(triggersOnProjectileContact(round(grenade, 1), at(0)));
    std::int64_t const step_mm = 25'000 * k_tick / 1'000'000'000;
    ASSERT_GT(2 * step_mm, 200) << "test setup: the pair must cross within one tick";
    ProjectileState a = round(grenade, 1);
    a.live.prev_position = Vec3Point<ExactLength>{-100 * mm, 0 * mm, k_height_mm * mm};
    a.live.position = a.live.prev_position + Vec3<ExactLength>{step_mm * mm, 0 * mm, 0 * mm};
    a.live.velocity = Vec3<ExactSpeed>{25'000 * mm / s, 0 * mm / s, 0 * mm / s};
    ProjectileState b = round(grenade, 2);
    b.live.prev_position = Vec3Point<ExactLength>{100 * mm, 0 * mm, k_height_mm * mm};
    b.live.position = b.live.prev_position + Vec3<ExactLength>{-step_mm * mm, 0 * mm, 0 * mm};
    b.live.velocity = Vec3<ExactSpeed>{-25'000 * mm / s, 0 * mm / s, 0 * mm / s};
    std::vector<ProjectileState> rounds = {a, b};
    resolve(&rounds);

    EXPECT_LT(xMm(rounds[0]), xMm(rounds[1])) << "never past each other";
    EXPECT_LT(xMm(rounds[0]), 0);
    EXPECT_GT(xMm(rounds[1]), 0);
    EXPECT_LT(vx(rounds[0]), 0.0) << "separating";
    EXPECT_GT(vx(rounds[1]), 0.0) << "separating";
}

// Two balls flying side by side along +x at equal velocity, overlapping at tick
// start (hit_t == 0) and not approaching: neither is set back along its path.
TEST(ProjectilePairTest, SideBySideOverlappingBallsKeepTheirXWhenPushedApart) {
    WeaponType const ball = WeaponType::k_ball_launcher;
    auto const half = static_cast<Millimeters>(std::lround(radiusMm(ball) / 2.0));
    std::int64_t const step_mm = 3000 * k_tick / 1'000'000'000;
    std::vector<ProjectileState> before;
    for (int i = 0; i < 2; ++i) {
        ProjectileState p = round(ball, static_cast<std::uint64_t>(i + 1));
        p.live.position =
            Vec3Point<ExactLength>{0 * mm, (i == 0 ? -half : half) * mm, k_height_mm * mm};
        p.live.prev_position = p.live.position + Vec3<ExactLength>{-step_mm * mm, 0 * mm, 0 * mm};
        p.live.velocity = Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, 0 * mm / s};
        before.push_back(p);
    }
    std::vector<ProjectileState> rounds = before;
    resolve(&rounds);
    EXPECT_QUANTITY_EQ(before[0].live.position.x, rounds[0].live.position.x);
    EXPECT_QUANTITY_EQ(before[1].live.position.x, rounds[1].live.position.x);
    EXPECT_LT(rounds[0].live.position.y, rounds[1].live.position.y);
}

// --- stepWorld ---

namespace {

GameMap openMap() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, 9, 9, 10'000.0);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(9, 9, 10'000.0, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

ProjectileState const* byId(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return toMillimeters(a.x - b.x) == 0 && toMillimeters(a.y - b.y) == 0 &&
           toMillimeters(a.z - b.z) == 0;
}

// Steps `world` up to `ticks` times and checks round `id` moves every tick it is k_free and
// clear of the ground. Returns the number of ticks checked.
int expectAdvancesWhileAirborne(WorldState* world, GameMap const& map, std::uint64_t id,
                                int ticks) {
    double const ground_clearance = radiusMm(WeaponType::k_ball_launcher) + 5.0;
    int checked = 0;
    for (int t = 0; t < ticks; ++t) {
        ProjectileState const* before = byId(*world, id);
        if (before == nullptr || before->live.motion != ProjectileMotion::k_free) break;
        Vec3Point<ExactLength> const prev = before->live.position;
        *world = stepWorld(*world, WorldInput{}, map);
        ProjectileState const* after = byId(*world, id);
        if (after == nullptr || after->live.motion != ProjectileMotion::k_free) break;
        if (static_cast<double>(toMillimeters(after->live.position.z)) <= ground_clearance) break;
        EXPECT_FALSE(samePoint(prev, after->live.position))
            << "round " << id << " hangs at tick " << t;
        ++checked;
    }
    return checked;
}

}  // namespace

TEST(ProjectilePairSmokeTest, CoincidentBallsBothKeepFlyingUnderStepWorld) {
    GameMap const map = openMap();
    WorldState world;
    ProjectileState a = round(WeaponType::k_ball_launcher, 1);
    a.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 3000 * mm};
    a.live.prev_position = a.live.position;
    a.live.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 4000 * mm / s};
    ProjectileState b = a;
    b.spawn.id = 2;
    b.spawn.owner = 2;
    world.projectiles = {a, b};
    WorldState copy = world;
    EXPECT_GT(expectAdvancesWhileAirborne(&world, map, 1, 120), 10);
    EXPECT_GT(expectAdvancesWhileAirborne(&copy, map, 2, 120), 10);
}

// A ball lobbed through a ring of four hostile protectors: every turret streams chaingun rounds
// into it, several hitting it in the same tick.
TEST(ProjectilePairSmokeTest, BallUnderProtectorFireKeepsFlying) {
    GameMap const map = openMap();
    WorldState world;
    PlayerState placer;
    placer.spawn.agent_id = 4;
    placer.spawn.team_id = 1;
    std::uint64_t id = 1;
    for (auto [x, y] :
         {std::pair{2500, 0}, std::pair{-2500, 0}, std::pair{0, 2500}, std::pair{0, -2500}}) {
        world.deployables.push_back(
            placedDeployable(DeployableKind::k_protector_turret, placer, 0,
                             Vec3Point<ExactLength>{x * mm, y * mm, 500 * mm}, id++));
    }
    ProjectileState ball = round(WeaponType::k_ball_launcher, 50);
    ball.spawn.owner_team = 2;
    ball.spawn.id = 500;
    ball.live.position = Vec3Point<ExactLength>{-1500 * mm, 500 * mm, 3000 * mm};
    ball.live.prev_position = ball.live.position;
    ball.live.velocity = Vec3<ExactSpeed>{1500 * mm / s, 0 * mm / s, 6000 * mm / s};
    world.projectiles = {ball};

    // Reference: the same ball without the turrets. A bullet must actually meet the ball.
    WorldState quiet = world;
    quiet.deployables.clear();
    WorldState loud = world;
    bool diverged = false;
    for (int t = 0; t < 120 && !diverged; ++t) {
        quiet = stepWorld(quiet, WorldInput{}, map);
        loud = stepWorld(loud, WorldInput{}, map);
        ProjectileState const* q = byId(quiet, 500);
        ProjectileState const* l = byId(loud, 500);
        if (q == nullptr || l == nullptr) break;
        diverged = !samePoint(q->live.position, l->live.position);
    }
    EXPECT_TRUE(diverged) << "test setup: protector fire must hit the ball";

    int const checked = expectAdvancesWhileAirborne(&world, map, 500, 300);
    EXPECT_GT(checked, 20) << "test setup: the ball must fly a while under fire";
    bool fired = false;
    for (DeployableState const& d : world.deployables) fired |= d.live.rounds_fired > 0;
    EXPECT_TRUE(fired) << "test setup: the turrets must fire";
}

TEST(ProjectilePairSmokeTest, DiscExplodesOnAFlyingFlagThatStaysFree) {
    GameMap const map = openMap();
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.live.phase = FlagPhase::k_home;
    world.flags = {flag};
    Vec3Point<ExactLength> const pole_base{0 * mm, 0 * mm, 6000 * mm};
    launchFlagProjectile(&world, 0, pole_base, Vec3<ExactSpeed>{}, 9);
    ASSERT_EQ(world.projectiles.size(), 1u);
    std::uint64_t const flag_id = world.projectiles[0].spawn.id;
    Vec3Point<ExactLength> const flag_centre = world.projectiles[0].live.position;

    WeaponType const disc = WeaponType::k_disc_launcher_s;
    ProjectileState d = round(disc, 3);
    d.spawn.id = 700;
    d.spawn.spawn_timestamp = world.tick;
    d.live.position = flag_centre + Vec3<ExactLength>{-2000 * mm, 0 * mm, 0 * mm};
    d.live.prev_position = d.live.position;
    d.live.velocity = Vec3<ExactSpeed>{40'000 * mm / s, 0 * mm / s, 0 * mm / s};
    world.projectiles.push_back(d);

    bool exploded = false;
    for (int t = 0; t < 60 && !exploded; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        for (ExplosionEvent const& e : events.explosions) {
            if (e.projectile_id != 700) continue;
            exploded = true;
            EXPECT_EQ(e.weapon, disc);
            ProjectileState const* f = byId(world, flag_id);
            ASSERT_NE(f, nullptr) << "the flag round is still present";
            EXPECT_EQ(f->live.motion, ProjectileMotion::k_free);
            EXPECT_GT(toMillimeters(f->live.position.z), 1000)
                << "explosion was mid-air, not at ground";
        }
    }
    EXPECT_TRUE(exploded);
}

namespace {

// Two rounds of `w` launched head-on at the row's launch speed, 1 m apart, 5 m up; steps until one
// is gone and checks round 1 never gets past round 2 and that they rebound.
void expectHeadOnPairNeverCrosses(WeaponType w) {
    GameMap const map = openMap();
    auto const speed =
        static_cast<std::int64_t>(weapon::describe(w).launch_speed.numerical_value_in(mm / s));
    ASSERT_GT(speed, 0);
    WorldState world;
    for (int i = 0; i < 2; ++i) {
        ProjectileState p = round(w, static_cast<std::uint64_t>(i + 1));
        p.spawn.spawn_timestamp = world.tick;
        p.live.position = Vec3Point<ExactLength>{(i == 0 ? -500 : 500) * mm, 0 * mm, 5000 * mm};
        p.live.prev_position = p.live.position;
        p.live.velocity =
            Vec3<ExactSpeed>{(i == 0 ? speed : -speed) * mm / s, 0 * mm / s, 0 * mm / s};
        world.projectiles.push_back(p);
    }
    bool rebounded = false;
    for (int t = 0; t < 60; ++t) {
        world = stepWorld(world, WorldInput{}, map);
        ProjectileState const* a = byId(world, 1);
        ProjectileState const* b = byId(world, 2);
        if (a == nullptr || b == nullptr) break;
        EXPECT_LT(xMm(*a), xMm(*b)) << "weapon " << static_cast<int>(w) << " crossed at tick " << t;
        if (vx(*a) < 0.0 && vx(*b) > 0.0) rebounded = true;
    }
    EXPECT_TRUE(rebounded) << "weapon " << static_cast<int>(w);
}

}  // namespace

TEST(ProjectilePairSmokeTest, BallsHeadOnAtLaunchSpeedReboundWithoutCrossing) {
    expectHeadOnPairNeverCrosses(WeaponType::k_ball_launcher);
}

TEST(ProjectilePairSmokeTest, GrenadesHeadOnAtLaunchSpeedReboundWithoutCrossing) {
    ASSERT_EQ(weapon::behavior(WeaponType::k_grenade_launcher_s), ImpactBehavior::k_bouncy);
    expectHeadOnPairNeverCrosses(WeaponType::k_grenade_launcher_s);
}

// Through stepWorld: side-by-side overlapping balls flying +x each advance in x every
// airborne tick.
TEST(ProjectilePairSmokeTest, SideBySideOverlappingBallsAdvanceEveryTick) {
    GameMap const map = openMap();
    WeaponType const ball = WeaponType::k_ball_launcher;
    auto const half = static_cast<Millimeters>(std::lround(radiusMm(ball) / 2.0));
    WorldState world;
    for (int i = 0; i < 2; ++i) {
        ProjectileState p = round(ball, static_cast<std::uint64_t>(i + 1));
        p.live.position = Vec3Point<ExactLength>{0 * mm, (i == 0 ? -half : half) * mm, 4000 * mm};
        p.live.prev_position = p.live.position;
        p.live.velocity = Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, 0 * mm / s};
        world.projectiles.push_back(p);
    }
    double const clearance = radiusMm(ball) + 5.0;
    int checked = 0;
    for (int t = 0; t < 120; ++t) {
        std::int64_t const x1 = xMm(*byId(world, 1));
        std::int64_t const x2 = xMm(*byId(world, 2));
        world = stepWorld(world, WorldInput{}, map);
        ProjectileState const* a = byId(world, 1);
        ProjectileState const* b = byId(world, 2);
        ASSERT_NE(a, nullptr);
        ASSERT_NE(b, nullptr);
        if (a->live.motion != ProjectileMotion::k_free ||
            b->live.motion != ProjectileMotion::k_free)
            break;
        if (static_cast<double>(toMillimeters(a->live.position.z)) <= clearance ||
            static_cast<double>(toMillimeters(b->live.position.z)) <= clearance) {
            break;
        }
        EXPECT_GT(xMm(*a), x1) << "tick " << t;
        EXPECT_GT(xMm(*b), x2) << "tick " << t;
        ++checked;
    }
    EXPECT_GT(checked, 10);
}

// A mortar shell inside its bounce window falls vertically at its launch speed onto
// a ball resting on the ground. The ball is never driven below the ground and never hangs.
namespace {

// The first-contact sink is pre-existing (the final half-overlap push has no map;
// ISSUE 26-09-26-02), so this pins only: no freeze, and the round is back on the surface within
// a few ticks and stays there.
void expectMortarOnRestingRoundNeverFreezesAndRecovers(WeaponType const resting_weapon) {
    GameMap const map = openMap();
    WeaponType const mortar = WeaponType::k_mortar;
    WeaponType const ball = resting_weapon;
    ASSERT_EQ(weapon::behavior(mortar), ImpactBehavior::k_bouncy);
    auto const speed =
        static_cast<std::int64_t>(weapon::describe(mortar).launch_speed.numerical_value_in(mm / s));
    ASSERT_GT(speed, 0);
    auto const r = static_cast<Millimeters>(std::lround(radiusMm(ball)));

    WorldState world;
    ProjectileState resting = round(ball, 1);
    resting.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, r * mm};
    resting.live.prev_position = resting.live.position;
    ProjectileState shell = round(mortar, 2);
    shell.spawn.spawn_timestamp = world.tick;
    shell.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, (r + 3000) * mm};
    shell.live.prev_position = shell.live.position;
    shell.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -speed * mm / s};
    world.projectiles = {resting, shell};
    ASSERT_FALSE(triggersOnProjectileContact(shell, world.tick));
    ASSERT_FALSE(triggersOnProjectileContact(resting, world.tick));

    constexpr int k_ticks = 120;
    constexpr int k_recovery_ticks = 10;
    bool moved = false;
    int last_below = -1;
    int last_tick = -1;
    std::string trace;
    for (int t = 0; t < k_ticks; ++t) {
        ProjectileState const* before = byId(world, 1);
        if (before == nullptr) break;
        Vec3Point<ExactLength> const prev = before->live.position;
        world = stepWorld(world, WorldInput{}, map);
        ProjectileState const* b = byId(world, 1);
        if (b == nullptr) break;
        last_tick = t;
        std::int64_t const z = toMillimeters(b->live.position.z);
        trace += " t" + std::to_string(t) + ":z=" + std::to_string(z);
        if (z < r - 2) last_below = t;
        moved |= !samePoint(prev, b->live.position);
        bool const airborne = toMillimeters(prev.z) > r + 5 && z > r + 5 &&
                              b->live.motion == ProjectileMotion::k_free;
        if (airborne) EXPECT_FALSE(samePoint(prev, b->live.position)) << "hangs at tick " << t;
    }
    SCOPED_TRACE(trace);
    EXPECT_TRUE(moved) << "test setup: the shell must hit the resting round";
    EXPECT_GE(last_tick, k_recovery_ticks) << "test setup: the resting round must stay in play";
    EXPECT_LT(last_below, k_recovery_ticks)
        << "the centre must be back at ground + radius within a few ticks and stay there";
}

}  // namespace

TEST(ProjectilePairSmokeTest, MortarFallingOnARestingBallNeverFreezesItAndItRecoversTheSurface) {
    expectMortarOnRestingRoundNeverFreezesAndRecovers(WeaponType::k_ball_launcher);
}

// The smallest bouncy round with a table row (chosen by property), resting inside its bounce
// window under a falling mortar shell.
TEST(ProjectilePairSmokeTest,
     MortarFallingOnTheSmallestRestingBouncyRoundNeverFreezesItAndItRecoversTheSurface) {
    std::optional<WeaponType> smallest;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.projectile == weapon::ProjectileType::k_none) continue;
        if (weapon::behavior(d.type) != ImpactBehavior::k_bouncy) continue;
        if (radiusMm(d.type) >= radiusMm(WeaponType::k_mortar)) continue;
        if (triggersOnProjectileContact(round(d.type, 1), at(0))) continue;
        if (!smallest || radiusMm(d.type) < radiusMm(*smallest)) smallest = d.type;
    }
    ASSERT_TRUE(smallest.has_value());
    SCOPED_TRACE(::testing::Message() << "resting weapon " << static_cast<int>(*smallest));
    expectMortarOnRestingRoundNeverFreezesAndRecovers(*smallest);
}

}  // namespace unbound
