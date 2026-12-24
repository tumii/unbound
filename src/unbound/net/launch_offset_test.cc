/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/launch_offset.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <random>
#include <utility>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// endPosition and launchOffset: a round's end relative to the straight line of its k_fire.
namespace unbound {
namespace {

constexpr std::uint64_t k_round = (std::uint64_t{3} << 32) | 17;
constexpr std::int64_t k_fire_tick = 100;

Vec3Point<ExactLength> at(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}
Vec3<ExactLength> by(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}
Vec3<ExactSpeed> speed(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3<ExactSpeed>{x * (mm / s), y * (mm / s), z * (mm / s)};
}
TickPoint tickAt(std::int64_t n) { return tickFromNanos(n * k_physics_tick_ns); }

NetGameEvent fireOf(Vec3Point<ExactLength> const& position, Vec3<ExactSpeed> const& velocity) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tickAt(k_fire_tick);
    e.owner = 3;
    e.projectile_id = k_round;
    e.weapon = weapon::WeaponType::k_pistol;
    e.position = position;
    e.velocity = velocity;
    return e;
}

// The round's despawn `later` ticks after its fire tick, at an absolute position.
NetGameEvent despawnAt(std::int64_t later, Vec3Point<ExactLength> const& position) {
    NetGameEvent e;
    e.kind = NetEventKind::k_despawn;
    e.tick = tickAt(k_fire_tick + later);
    e.owner = 3;
    e.projectile_id = k_round;
    e.weapon = weapon::WeaponType::k_pistol;
    e.position = position;
    return e;
}

NetGameEvent despawnFromLaunch(std::int64_t later, std::int64_t back_off,
                               Vec3<ExactLength> const& residual = {}) {
    NetGameEvent e = despawnAt(later, {});
    e.from_launch = LaunchOffset{static_cast<std::uint32_t>(back_off), residual};
    return e;
}

// `end` as it is sent with `offset`.
NetGameEvent sentWith(NetGameEvent end, LaunchOffset const& offset) {
    end.position = {};
    end.from_launch = offset;
    return end;
}

void expectPoint(std::optional<Vec3Point<ExactLength>> const& got,
                 Vec3Point<ExactLength> const& want) {
    ASSERT_TRUE(got.has_value());
    EXPECT_QUANTITY_EQ(got->x, want.x);
    EXPECT_QUANTITY_EQ(got->y, want.y);
    EXPECT_QUANTITY_EQ(got->z, want.z);
}

// ---- endPosition ----------------------------------------------------------------------

TEST(EndPositionTest, ARoundStepsOnceInItsFireTickAndOnceInEveryLaterOne) {
    NetGameEvent const fire = fireOf(at(0, 0, 0), speed(800'000, 0, 0));
    expectPoint(endPosition(despawnFromLaunch(0, 0), fire), at(8'000, 0, 0));
    expectPoint(endPosition(despawnFromLaunch(1, 0), fire), at(16'000, 0, 0));
    // One tick of back-off is the place one tick earlier.
    expectPoint(endPosition(despawnFromLaunch(1, k_launch_units_per_tick), fire), at(8'000, 0, 0));
}

TEST(EndPositionTest, TheMuzzleAndTheResidualAreAddedPerAxis) {
    NetGameEvent const fire = fireOf(at(1'000, -2'000, 3'000), speed(10'000, -20'000, 30'000));
    expectPoint(endPosition(despawnFromLaunch(9, 0, by(1, 2, -3)), fire),
                at(1'000 + 1'000 + 1, -2'000 - 2'000 + 2, 3'000 + 3'000 - 3));
}

TEST(EndPositionTest, TheFlownPartIsTruncatedTowardZero) {
    // One tick at 199 mm/s is 1.99 mm of flight.
    NetGameEvent const fire = fireOf(at(10, 10, 10), speed(199, -199, 99));
    expectPoint(endPosition(despawnFromLaunch(0, 0), fire), at(11, 9, 10));
}

TEST(EndPositionTest, AnEndWithoutAnOffsetGivesItsOwnPositionForAnyFire) {
    NetGameEvent const end = despawnAt(4, at(5, -6, 7));
    NetGameEvent other_id = fireOf(at(1, 2, 3), speed(4, 5, 6));
    ++other_id.projectile_id;
    NetGameEvent no_fire = fireOf(at(1, 2, 3), speed(4, 5, 6));
    no_fire.kind = NetEventKind::k_bounce;
    NetGameEvent later = fireOf(at(1, 2, 3), speed(4, 5, 6));
    later.tick = tickFromNanos(INT64_MAX);
    for (NetGameEvent const& fire : {NetGameEvent{}, other_id, no_fire, later}) {
        expectPoint(endPosition(end, fire), at(5, -6, 7));
        NetGameEvent blast = end;
        blast.kind = NetEventKind::k_explosion;
        expectPoint(endPosition(blast, fire), at(5, -6, 7));
    }
}

TEST(EndPositionTest, OnlyTheRoundsOwnFireCounts) {
    NetGameEvent const end = despawnFromLaunch(4, 0);
    NetGameEvent const fire = fireOf(at(0, 0, 0), speed(1'000, 0, 0));
    ASSERT_TRUE(endPosition(end, fire).has_value());
    NetGameEvent other_id = fire;
    ++other_id.projectile_id;
    EXPECT_FALSE(endPosition(end, other_id).has_value());
    for (NetEventKind const kind :
         {NetEventKind::k_explosion, NetEventKind::k_despawn, NetEventKind::k_attach,
          NetEventKind::k_bounce, NetEventKind::k_melee_swing}) {
        NetGameEvent no_fire = fire;
        no_fire.kind = kind;
        EXPECT_FALSE(endPosition(end, no_fire).has_value()) << static_cast<int>(kind);
    }
}

TEST(EndPositionTest, TheEndMustLieAWholeNumberOfTicksAtOrAfterTheFire) {
    NetGameEvent const fire = fireOf(at(0, 0, 0), speed(1'000, 0, 0));
    EXPECT_TRUE(endPosition(despawnFromLaunch(0, 0), fire).has_value());
    EXPECT_FALSE(endPosition(despawnFromLaunch(-1, 0), fire).has_value());
    for (std::int64_t const off_ns : {std::int64_t{1}, std::int64_t{-1}, k_physics_tick_ns / 2}) {
        NetGameEvent between = despawnFromLaunch(3, 0);
        between.tick = between.tick + off_ns * ns;
        EXPECT_FALSE(endPosition(between, fire).has_value()) << off_ns;
        // Only the difference counts, not whether each time is a whole tick.
        NetGameEvent shifted = fire;
        shifted.tick = shifted.tick + off_ns * ns;
        EXPECT_TRUE(endPosition(between, shifted).has_value()) << off_ns;
    }
}

TEST(EndPositionTest, TheFlightIsBounded) {
    NetGameEvent const fire = fireOf(at(0, 0, 0), speed(100, 0, 0));
    expectPoint(endPosition(despawnFromLaunch(k_max_launch_flight_ticks - 1, 0), fire),
                at(k_max_launch_flight_ticks, 0, 0));
    EXPECT_FALSE(endPosition(despawnFromLaunch(k_max_launch_flight_ticks, 0), fire).has_value());
}

TEST(EndPositionTest, TheBackOffReachesTheMuzzleAndNoFurther) {
    NetGameEvent const fire = fireOf(at(7, 8, 9), speed(500'000, 1, -1));
    for (std::int64_t const later : {0, 1, 49}) {
        std::int64_t const whole = k_launch_units_per_tick * (later + 1);
        expectPoint(endPosition(despawnFromLaunch(later, whole), fire), at(7, 8, 9));
        EXPECT_FALSE(endPosition(despawnFromLaunch(later, whole + 1), fire).has_value()) << later;
    }
    EXPECT_FALSE(endPosition(despawnFromLaunch(0, UINT32_MAX), fire).has_value());
}

// Writes `v` to one axis.
template <typename Vector, typename Quantity>
void setAxis(Vector& vector, int axis, Quantity v) {
    (axis == 0 ? vector.x : axis == 1 ? vector.y : vector.z) = v;
}

TEST(EndPositionTest, EveryComponentIsBounded) {
    constexpr std::int64_t k_c = k_max_wire_coordinate_mm;
    constexpr std::int64_t k_v = k_max_wire_speed_mm_s;
    for (int axis = 0; axis < 3; ++axis) {
        for (std::int64_t const sign : {1, -1}) {
            SCOPED_TRACE(::testing::Message() << "axis " << axis << " sign " << sign);
            // The end of a round of zero velocity that started at `from` on the axis.
            auto const ends = [&](std::int64_t from, std::int64_t residual) {
                NetGameEvent fire = fireOf(at(0, 0, 0), speed(0, 0, 0));
                setAxis(fire.position, axis, sign * from * mm);
                NetGameEvent end = despawnFromLaunch(0, 0);
                setAxis(end.from_launch->residual, axis, sign * residual * mm);
                return endPosition(end, fire).has_value();
            };
            EXPECT_TRUE(ends(k_c, 0));
            EXPECT_FALSE(ends(k_c + 1, -10)) << "the muzzle, the result inside";
            EXPECT_TRUE(ends(0, k_c));
            EXPECT_FALSE(ends(-10, k_c + 1)) << "the residual, the result inside";
            EXPECT_TRUE(ends(k_c - 5, 5));
            EXPECT_FALSE(ends(k_c - 5, 6)) << "the result, both parts inside";
            EXPECT_FALSE(ends(INT64_MAX, 0));
            EXPECT_FALSE(ends(0, INT64_MAX));

            auto const ends_at_speed = [&](std::int64_t v) {
                NetGameEvent fire = fireOf(at(0, 0, 0), speed(0, 0, 0));
                setAxis(fire.velocity, axis, sign * v * (mm / s));
                return endPosition(despawnFromLaunch(0, 0), fire).has_value();
            };
            EXPECT_TRUE(ends_at_speed(k_v));
            EXPECT_FALSE(ends_at_speed(k_v + 1));
            EXPECT_FALSE(ends_at_speed(INT64_MAX));
        }
    }
}

TEST(EndPositionTest, TheExtremeTicksAreDefined) {
    auto const ends = [](std::int64_t end_ns, std::int64_t fire_ns) {
        NetGameEvent fire = fireOf(at(1, 2, 3), speed(0, 0, 0));
        fire.tick = tickFromNanos(fire_ns);
        NetGameEvent end = despawnFromLaunch(0, 0);
        end.tick = tickFromNanos(end_ns);
        return endPosition(end, fire).has_value();
    };
    EXPECT_FALSE(ends(INT64_MAX, INT64_MIN));
    EXPECT_FALSE(ends(INT64_MIN, INT64_MAX));
    EXPECT_FALSE(ends(INT64_MAX, 0));
    EXPECT_FALSE(ends(0, INT64_MIN));
    EXPECT_TRUE(ends(INT64_MIN, INT64_MIN));
    EXPECT_TRUE(ends(INT64_MAX, INT64_MAX));
}

// ---- launchOffset -----------------------------------------------------------------------

// What launchOffset promises for one pair: an offset gives the exact position and a smaller entry.
void expectExactAndSmaller(NetGameEvent const& end, NetGameEvent const& fire,
                           LaunchOffset const& offset) {
    NetGameEvent const sent = sentWith(end, offset);
    expectPoint(endPosition(sent, fire), end.position);
    std::vector<std::byte> const dg = encodeGameEvents({sent});
    EXPECT_LT(dg.size(), encodeGameEvents({end}).size());
    std::vector<NetGameEvent> const received = decodeGameEvents(dg);
    ASSERT_EQ(received.size(), 1U);
    expectPoint(endPosition(received[0], fire), end.position);
}

TEST(LaunchOffsetTest, AnOffsetGivesTheExactPositionForManyFiresAndEnds) {
    std::mt19937_64 rng(20'261'224);  // NOLINT(cert-msc32-c,cert-msc51-cpp): a repeatable sweep
    auto const within = [&rng](std::int64_t most) {
        return static_cast<std::int64_t>(rng() % static_cast<std::uint64_t>(2 * most + 1)) - most;
    };
    int offsets = 0;
    int plain = 0;
    for (std::int64_t const v :
         {std::int64_t{0}, std::int64_t{1}, std::int64_t{900}, std::int64_t{60'000},
          std::int64_t{833'000}, std::int64_t{5'000'000}, k_max_wire_speed_mm_s}) {
        for (std::int64_t const flight : {1, 2, 50}) {
            for (std::int64_t const off_line : {0, 1, 30, 5'000, 300'000, 2'000'000'000}) {
                for (int repeat = 0; repeat < 40; ++repeat) {
                    NetGameEvent const fire =
                        fireOf(at(within(500'000), within(500'000), within(500'000)),
                               speed(within(v), within(v), within(v)));
                    // A point of the line, up to a tick before its end, moved off it.
                    std::int64_t const step_ms =
                        10 * flight - static_cast<std::int64_t>(rng() % 11);
                    auto const along = [&](ExactLength from, ExactSpeed vel) {
                        std::int64_t const mm_flown =
                            vel.numerical_value_in(mm / s) * step_ms / 1'000;
                        return std::clamp(toMillimeters(from) + mm_flown + within(off_line),
                                          -k_max_wire_coordinate_mm, k_max_wire_coordinate_mm);
                    };
                    NetGameEvent const end =
                        despawnAt(flight - 1, at(along(fire.position.x, fire.velocity.x),
                                                 along(fire.position.y, fire.velocity.y),
                                                 along(fire.position.z, fire.velocity.z)));
                    std::optional<LaunchOffset> const offset = launchOffset(end, fire);
                    ++(offset ? offsets : plain);
                    if (!offset) continue;
                    SCOPED_TRACE(::testing::Message() << "speed " << v << " flight " << flight
                                                      << " off line " << off_line);
                    expectExactAndSmaller(end, fire, *offset);
                }
            }
        }
    }
    EXPECT_GT(offsets, 0) << "test setup";
    EXPECT_GT(plain, 0) << "test setup";
}

TEST(LaunchOffsetTest, ARoundThatEndsOnItsLineFarFromTheOriginIsShortened) {
    NetGameEvent const fire = fireOf(at(90'000, -70'000, 40'000), speed(600'000, -500'000, 0));
    for (std::int64_t const flight : {1, 2, 50}) {
        for (std::int64_t const back_mm : {0, 1'234}) {  // on the line at its tick's end, and short
            NetGameEvent const end =
                despawnAt(flight - 1, at(90'000 + 6'000 * flight - back_mm,
                                         -70'000 - 5'000 * flight + back_mm * 5 / 6, 40'000));
            std::optional<LaunchOffset> const offset = launchOffset(end, fire);
            ASSERT_TRUE(offset.has_value()) << flight << " ticks, " << back_mm << " mm short";
            expectExactAndSmaller(end, fire, *offset);
        }
    }
}

TEST(LaunchOffsetTest, AnEndNearTheOriginStaysPlain) {
    NetGameEvent const fire = fireOf(at(-8'000, 0, 0), speed(800'000, 0, 0));
    EXPECT_FALSE(launchOffset(despawnAt(0, at(0, 0, 0)), fire).has_value());
}

// A pair that is shortened, and what stops it one by one.
TEST(LaunchOffsetTest, WhatEndPositionWouldRefuseGivesNoOffset) {
    NetGameEvent const fire = fireOf(at(100'000, 100'000, 100'000), speed(800'000, 0, 0));
    NetGameEvent const end = despawnAt(1, at(116'000, 100'000, 100'000));
    ASSERT_TRUE(launchOffset(end, fire).has_value());

    NetGameEvent blast = end;
    blast.kind = NetEventKind::k_explosion;
    EXPECT_FALSE(launchOffset(blast, fire).has_value()) << "no despawn";
    EXPECT_FALSE(launchOffset(sentWith(end, *launchOffset(end, fire)), fire).has_value())
        << "already relative";

    NetGameEvent other_id = fire;
    ++other_id.projectile_id;
    EXPECT_FALSE(launchOffset(end, other_id).has_value());
    NetGameEvent bounce = fire;
    bounce.kind = NetEventKind::k_bounce;
    EXPECT_FALSE(launchOffset(end, bounce).has_value());

    for (TickPoint const tick : {tickAt(k_fire_tick - 1), tickAt(k_fire_tick + 1) + 1 * ns,
                                 tickAt(k_fire_tick + k_max_launch_flight_ticks),
                                 tickFromNanos(INT64_MIN), tickFromNanos(INT64_MAX)}) {
        NetGameEvent other_time = end;
        other_time.tick = tick;
        EXPECT_FALSE(launchOffset(other_time, fire).has_value()) << toNanos(tick);
    }

    NetGameEvent too_fast = fire;
    too_fast.velocity.y = (k_max_wire_speed_mm_s + 1) * (mm / s);
    EXPECT_FALSE(launchOffset(end, too_fast).has_value());
    NetGameEvent too_far = fire;
    too_far.position.z = (k_max_wire_coordinate_mm + 1) * mm;
    EXPECT_FALSE(launchOffset(end, too_far).has_value());

    NetGameEvent const one_edge = fireOf(at(-k_max_wire_coordinate_mm, 0, 0), speed(0, 0, 0));
    NetGameEvent const other_edge = despawnAt(0, at(k_max_wire_coordinate_mm, 0, 0));
    EXPECT_FALSE(launchOffset(other_edge, one_edge).has_value()) << "the residual is too large";
}

}  // namespace
}  // namespace unbound
