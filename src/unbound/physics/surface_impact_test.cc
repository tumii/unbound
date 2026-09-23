#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"

// PLAN-physical-damage's step()/stepWorld surface-impact contract (acceptance 1, 2, 4, 5, 11),
// driven through stepWorld on the testing/map_fixtures.hpp builders. Relations only: no hitpoint
// amount is pinned, and the k_impact_* speeds appear only as the plan's acceptance multiples.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<SuitType, 3> k_suits = {SuitType::k_light, SuitType::k_medium,
                                             SuitType::k_heavy};
constexpr std::uint64_t k_id = 5;

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

Vec3<ExactSpeed> velocityMs(double x, double y, double z) {
    auto mms = [](double v) {
        return static_cast<std::int64_t>(std::llround(v * 1000.0)) * mm / s;
    };
    return Vec3<ExactSpeed>{mms(x), mms(y), mms(z)};
}

PlayerState bodyAt(SuitType suit, double x_mm, double y_mm, double z_mm, Vec3<ExactSpeed> v) {
    PlayerState p;
    p.agent_id = k_id;
    p.suit_type = suit;
    p.armor = suitArmorMax(suit);
    p.position = pointAt(x_mm, y_mm, z_mm);
    p.prev_position = p.position;
    p.velocity = v;
    return p;
}

// flatFloor plus a tall box whose -x face stands at x = 5500 mm, spanning the map in y.
GameMap floorWithWall() {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 6500.0;
    wall.center_y_mm = 0.0;
    wall.center_z_mm = 3000.0;
    wall.half_x_mm = 1000.0;
    wall.half_y_mm = 9000.0;
    wall.half_z_mm = 3000.0;
    map.structures.push_back(wall);
    return map;
}
constexpr double k_wall_face_x_mm = 5500.0;

// A plane descending along +x (height = -x/2), its baked normal the plane's own.
constexpr double k_slope = -0.5;
GameMap slopeDownX() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, k_slope, 0.0, [](double x, double) { return k_slope * x; }));
    buildRegionIndex(&map);
    return map;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.agent_id == id) return &a;
    }
    return nullptr;
}

struct ImpactRun {
    WorldState world;
    std::vector<DamageEvent> damage;
    std::vector<DeathEvent> deaths;
    int death_tick = -1;
    int first_event_tick = -1;
    std::int32_t demand_on_first_event_tick = 0;
};

template <typename InputFn>
ImpactRun runTicks(WorldState world, GameMap const& map, int ticks, InputFn input_for) {
    ImpactRun run;
    for (int t = 0; t < ticks; ++t) {
        WorldInput input;
        for (std::size_t i = 0; i < world.agents.size(); ++i) {
            input.agent_inputs.push_back(input_for(t));
        }
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        for (DamageEvent const& e : events.damage) {
            if (run.first_event_tick < 0 && e.target_agent == k_id) {
                run.first_event_tick = t;
                if (PlayerState const* a = findAgent(world, k_id)) {
                    run.demand_on_first_event_tick = a->impact_hitpoints_this_tick;
                }
            }
            run.damage.push_back(e);
        }
        for (DeathEvent const& d : events.deaths) {
            if (run.death_tick < 0 && d.victim == k_id) run.death_tick = t;
            run.deaths.push_back(d);
        }
        if (findAgent(world, k_id) == nullptr) break;
    }
    run.world = world;
    return run;
}

ImpactRun runIdle(WorldState world, GameMap const& map, int ticks) {
    return runTicks(std::move(world), map, ticks, [](int) { return PlayerInputState{}; });
}

WorldState worldWith(PlayerState body) {
    WorldState w;
    w.agents = {body};
    return w;
}

double fractionLost(SuitType suit, ImpactRun const& run) {
    PlayerState const* a = findAgent(run.world, k_id);
    std::int32_t const armor = a != nullptr ? a->armor : 0;
    return static_cast<double>(suitArmorMax(suit) - armor) / suitArmorMax(suit);
}

// Every surface-impact event on the body is a self-sourced k_environment report with no
// impactor mass, and their amounts sum to the armor it lost.
void expectEnvironmentEventsMatch(SuitType suit, ImpactRun const& run) {
    std::int32_t total = 0;
    for (DamageEvent const& e : run.damage) {
        if (e.target_agent != k_id) continue;
        EXPECT_EQ(e.source, DamageSource::k_environment);
        EXPECT_EQ(e.source_owner, k_id);
        EXPECT_GT(e.amount, 0);
        EXPECT_QUANTITY_EQ(0.0 * kg, e.impactor_mass);
        total += e.amount;
    }
    PlayerState const* a = findAgent(run.world, k_id);
    std::int32_t const armor = a != nullptr ? a->armor : 0;
    EXPECT_EQ(total, suitArmorMax(suit) - armor);
}

double safeMs() { return k_impact_safe_speed.numerical_value_in(m / s); }

// --- Acceptance 1 ---

TEST(SurfaceImpactTest, SlowStraightDropCostsNoArmorOrShield) {
    for (SuitType suit : k_suits) {
        PlayerState const body = bodyAt(suit, 0, 0, 100, velocityMs(0, 0, -0.9 * safeMs()));
        ImpactRun const run = runIdle(worldWith(body), flatFloor(), 40);
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->armor, body.armor);
        EXPECT_EQ(a->shield, body.shield);
        EXPECT_TRUE(run.damage.empty());
    }
}

TEST(SurfaceImpactTest, FastStraightDropKillsThatTickAsAnEnvironmentSelfKill) {
    for (SuitType suit : k_suits) {
        // 47 m/s covers 470 mm in the tick: the body meets the floor on the first tick.
        PlayerState const body = bodyAt(suit, 0, 0, 300, velocityMs(0, 0, -47.0));
        ImpactRun const run = runIdle(worldWith(body), flatFloor(), 5);
        EXPECT_EQ(run.death_tick, 0);
        EXPECT_EQ(findAgent(run.world, k_id), nullptr);
        ASSERT_EQ(run.deaths.size(), 1U);
        EXPECT_EQ(run.deaths[0].victim, k_id);
        EXPECT_EQ(run.deaths[0].killer, k_id);
        EXPECT_EQ(run.deaths[0].cause, DamageSource::k_environment);
        expectEnvironmentEventsMatch(suit, run);
        ASSERT_FALSE(run.damage.empty());
    }
}

// --- Acceptance 2 and 3 ---

TEST(SurfaceImpactTest, StraightDownCostsAtLeastAsMuchAsFortyFiveDegrees) {
    for (SuitType suit : k_suits) {
        double const v = 30.0;
        double const c = v * std::numbers::sqrt2 / 2.0;
        ImpactRun const straight =
            runIdle(worldWith(bodyAt(suit, 0, 0, 100, velocityMs(0, 0, -v))), flatFloor(), 10);
        ImpactRun const angled =
            runIdle(worldWith(bodyAt(suit, -3000, 0, 100, velocityMs(c, 0, -c))), flatFloor(), 10);
        double const straight_lost = fractionLost(suit, straight);
        EXPECT_GT(straight_lost, 0.0);
        EXPECT_GE(straight_lost, fractionLost(suit, angled));
        for (ImpactRun const* run : {&straight, &angled}) {
            PlayerState const* a = findAgent(run->world, k_id);
            ASSERT_NE(a, nullptr);
            EXPECT_EQ(a->shield, PlayerState{}.shield);  // acceptance 3: shield never reduced
            expectEnvironmentEventsMatch(suit, *run);
        }
    }
}

TEST(SurfaceImpactTest, ArrivingTangentToASlopeCostsNothing) {
    GameMap const map = slopeDownX();
    double const len = std::sqrt(1.0 + k_slope * k_slope);
    for (SuitType suit : k_suits) {
        double const x0 = -4000.0;
        PlayerState const body =
            bodyAt(suit, x0, 0, k_slope * x0, velocityMs(30.0 / len, 0, 30.0 * k_slope / len));
        ImpactRun const run = runTicks(worldWith(body), map, 15, [](int) {
            PlayerInputState in;
            in.ski_held = true;
            return in;
        });
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->armor, body.armor);
        EXPECT_TRUE(run.damage.empty());
        // It really did travel down the slope at speed.
        EXPECT_GT(a->position.x, pointAt(x0 + 2000.0, 0, 0).x);
    }
}

// --- Acceptance 4 ---

PlayerInputState everydayMovement(int t) {
    PlayerInputState in;
    in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
    bool const right = (t / 150) % 2 == 0;
    in.move_right = right;
    in.move_left = !right;
    in.jump_pressed = (t % 7) == 0;  // repeated jumps, pressed as often as the cooldown allows
    in.ski_held = (t / 100) % 3 == 1;
    in.attach_held = in.ski_held;
    return in;
}

PlayerInputState intoTheWall(int t) {
    PlayerInputState in = everydayMovement(t);
    in.move_right = true;
    in.move_left = false;
    return in;
}

TEST(SurfaceImpactTest, TenSecondsOfEverydayMovementCostNoArmor) {
    for (SuitType suit : k_suits) {
        PlayerState const body = bodyAt(suit, 0, 0, 0, velocityMs(0, 0, 0));
        ImpactRun const flat = runTicks(worldWith(body), flatFloor(), 1000, everydayMovement);
        ImpactRun const wall = runTicks(worldWith(body), floorWithWall(), 1000, intoTheWall);
        for (ImpactRun const* run : {&flat, &wall}) {
            PlayerState const* a = findAgent(run->world, k_id);
            ASSERT_NE(a, nullptr);
            EXPECT_EQ(a->armor, body.armor) << static_cast<int>(suit);
            EXPECT_EQ(a->shield, body.shield);
            EXPECT_TRUE(run->damage.empty());
        }
        // The wall run did reach the wall.
        PlayerState const* at_wall = findAgent(wall.world, k_id);
        EXPECT_GT(at_wall->position.x, pointAt(k_wall_face_x_mm - 2000.0, 0, 0).x);
    }
}

TEST(SurfaceImpactTest, SkiGrabAtTheGrabSpeedCapCostsNoArmor) {
    for (SuitType suit : k_suits) {
        double const v = k_attach_grab_max_normal_speed.numerical_value_in(m / s);
        PlayerState const body = bodyAt(suit, k_wall_face_x_mm - 1500.0, 0, 0, velocityMs(v, 0, 0));
        ImpactRun const run = runTicks(worldWith(body), floorWithWall(), 100, [](int t) {
            PlayerInputState in;
            in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
            in.ski_held = true;
            in.attach_held = true;
            return in;
        });
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->armor, body.armor);
        EXPECT_TRUE(run.damage.empty());
    }
}

// --- Acceptance 5 ---

WorldState freeWorldWith(PlayerState body) {
    WorldState w = worldWith(body);
    w.constraint = freeHeading();
    return w;
}

PlayerInputState skiing(int t) {
    PlayerInputState in;
    in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
    in.ski_held = true;
    return in;
}

TEST(SurfaceImpactTest, HeadOnSkiIntoAWallAtThirtyCostsPartOfTheArmor) {
    for (SuitType suit : k_suits) {
        PlayerState const body =
            bodyAt(suit, k_wall_face_x_mm - 1500.0, 0, 0, velocityMs(30.0, 0, 0));
        ImpactRun const run = runTicks(freeWorldWith(body), floorWithWall(), 20, skiing);
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_LT(a->armor, body.armor);
        EXPECT_GT(a->armor, 0);
        EXPECT_EQ(a->shield, body.shield);
        ASSERT_GE(run.first_event_tick, 0);
        EXPECT_GE(run.demand_on_first_event_tick, 1);
        expectEnvironmentEventsMatch(suit, run);
    }
}

TEST(SurfaceImpactTest, SkiIntoAWallAtTwentyDegreesCostsNothing) {
    double const a20 = 20.0 * std::numbers::pi / 180.0;
    for (SuitType suit : k_suits) {
        PlayerState const body = bodyAt(suit, k_wall_face_x_mm - 1500.0, -6000.0, 0,
                                        velocityMs(30.0 * std::sin(a20), 30.0 * std::cos(a20), 0));
        ImpactRun const run = runTicks(freeWorldWith(body), floorWithWall(), 20, skiing);
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->armor, body.armor);
        EXPECT_TRUE(run.damage.empty());
        // It did reach the wall rather than slide short of it.
        EXPECT_GT(a->position.x, pointAt(k_wall_face_x_mm - 1000.0, 0, 0).x);
    }
}

// --- Acceptance 11 ---

TEST(SurfaceImpactTest, SpawnHeldBodyTakesNoImpactDamage) {
    for (SuitType suit : k_suits) {
        PlayerState body = bodyAt(suit, 0, 0, 300, velocityMs(0, 0, -47.0));
        body.spawn_hold_remaining_ns = 1'000'000'000 * ns;
        ImpactRun const run = runIdle(worldWith(body), flatFloor(), 5);
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->armor, body.armor);
        EXPECT_EQ(a->impact_hitpoints_this_tick, 0);
        EXPECT_TRUE(run.damage.empty());
        EXPECT_TRUE(run.deaths.empty());
    }
}

// --- impact_hitpoints_this_tick and flags ---

TEST(SurfaceImpactTest, NoImpactDemandOnATickInMidAir) {
    for (SuitType suit : k_suits) {
        PlayerState const body = bodyAt(suit, 0, 0, 3000, velocityMs(20.0, 0, 0));
        ImpactRun const run = runIdle(worldWith(body), flatFloor(), 1);
        PlayerState const* a = findAgent(run.world, k_id);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->impact_hitpoints_this_tick, 0);
    }
}

// A k_flying flag touching the landing point is exactly what applyFlagHits kicks on a hit with
// impactor mass. The surface-impact event carries none, so the flag evolves exactly as it does
// next to the same body held (no impact, no event).
TEST(SurfaceImpactTest, SurfaceImpactDamageDoesNotKickATouchingFlyingFlag) {
    FlagState flag;
    flag.team_id = 2;
    flag.stand = pointAt(-6000, 0, 0);
    flag.position = pointAt(200, 0, 2500);  // airborne: stays k_flying through the tick
    flag.phase = FlagPhase::k_flying;
    flag.return_remaining_ns = 60'000'000'000 * ns;

    PlayerState body = bodyAt(SuitType::k_light, 0, 0, 100, velocityMs(0, 0, -30.0));
    body.arm_item = ArmItem::k_weapon;  // cannot handle a flag, so no touch interferes
    WorldState hurt = worldWith(body);
    hurt.flags = {flag};
    ImpactRun const run = runIdle(hurt, flatFloor(), 1);
    ASSERT_EQ(run.damage.size(), 1U);
    DamageEvent const& event = run.damage[0];
    ASSERT_EQ(event.source, DamageSource::k_environment);
    ASSERT_TRUE(flagTouches(flag, event.position));

    // The same event with a mass would kick this flag: the state is a live target.
    WorldState probe;
    probe.flags = {flag};
    DamageEvent massive = event;
    massive.impactor_mass = 50.0 * kg;
    massive.velocity = velocityMs(0, 0, -30.0);
    applyFlagHits(&probe, {massive}, {});
    ASSERT_NE(probe.flags[0].velocity.z, flag.velocity.z);

    body.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    WorldState held = worldWith(body);
    held.flags = {flag};
    ImpactRun const baseline = runIdle(held, flatFloor(), 1);
    ASSERT_TRUE(baseline.damage.empty());

    ASSERT_EQ(run.world.flags.size(), 1U);
    ASSERT_EQ(baseline.world.flags.size(), 1U);
    FlagState const& a = run.world.flags[0];
    FlagState const& b = baseline.world.flags[0];
    ASSERT_EQ(b.phase, FlagPhase::k_flying);  // still a direct-hit target this tick
    EXPECT_EQ(a.phase, b.phase);
    EXPECT_EQ(a.velocity.x, b.velocity.x);
    EXPECT_EQ(a.velocity.y, b.velocity.y);
    EXPECT_EQ(a.velocity.z, b.velocity.z);
    EXPECT_EQ(a.position.x, b.position.x);
    EXPECT_EQ(a.position.y, b.position.y);
    EXPECT_EQ(a.position.z, b.position.z);
}

}  // namespace
}  // namespace unbound
