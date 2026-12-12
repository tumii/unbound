/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/controls_batch.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr std::int64_t k_wire = k_max_wire_coordinate_mm;
constexpr std::int16_t k_pitch = k_pitch_quarter_turn_units;
constexpr std::int64_t k_max_tick_count =
    std::numeric_limits<std::int64_t>::max() / k_physics_tick_ns;

void expectControlsEq(PlayerControls const& got, PlayerControls const& want) {
    EXPECT_EQ(toNanos(got.tick), toNanos(want.tick));
    EXPECT_EQ(got.move_left, want.move_left);
    EXPECT_EQ(got.move_right, want.move_right);
    EXPECT_EQ(got.move_forward, want.move_forward);
    EXPECT_EQ(got.move_back, want.move_back);
    EXPECT_EQ(got.jet_held, want.jet_held);
    EXPECT_EQ(got.thrust_z, want.thrust_z);
    EXPECT_EQ(got.ski_held, want.ski_held);
    EXPECT_EQ(got.attach_held, want.attach_held);
    EXPECT_EQ(got.laser_held, want.laser_held);
    EXPECT_EQ(got.fire_held, want.fire_held);
    EXPECT_EQ(got.melee_held, want.melee_held);
    EXPECT_EQ(got.view_yaw, want.view_yaw);
    EXPECT_EQ(got.view_pitch, want.view_pitch);
    ASSERT_EQ(got.aim_target.has_value(), want.aim_target.has_value());
    if (want.aim_target) {
        EXPECT_EQ(got.aim_target->x, want.aim_target->x);
        EXPECT_EQ(got.aim_target->y, want.aim_target->y);
        EXPECT_EQ(got.aim_target->z, want.aim_target->z);
    }
}

void expectRoundTrip(std::vector<PlayerControls> const& in) {
    std::vector<PlayerControls> const got = decodeControlsBatch(encodeControlsBatch(in));
    ASSERT_EQ(got.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        SCOPED_TRACE(i);
        expectControlsEq(got[i], in[i]);
    }
}

PlayerControls atTick(std::int64_t tick_ns) {
    PlayerControls c;
    c.tick = tickFromNanos(tick_ns);
    return c;
}

Vec3Point<ExactLength> aim(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

PlayerControls allLevels(std::int8_t thrust) {
    PlayerControls c = atTick(k_physics_tick_ns);
    c.move_left = c.move_right = c.move_forward = c.move_back = true;
    c.jet_held = c.ski_held = c.attach_held = c.laser_held = c.fire_held = c.melee_held = true;
    c.thrust_z = thrust;
    return c;
}

std::size_t varintLength(std::uint64_t v) {
    Bytes b;
    appendVarint(b, v);
    return b.size();
}

// A batch header: n.
Bytes header(std::uint64_t n) {
    Bytes b;
    appendVarint(b, n);
    return b;
}

void push(Bytes& b, unsigned v) { b.push_back(static_cast<std::byte>(v)); }

// --- Round trips -------------------------------------------------------------------------------

TEST(ControlsBatchTest, EmptyBatchRoundTrips) { expectRoundTrip({}); }

TEST(ControlsBatchTest, DefaultControlRoundTrips) { expectRoundTrip({PlayerControls{}}); }

TEST(ControlsBatchTest, EveryLevelWithEachThrustRoundTrips) {
    for (std::int8_t thrust : {std::int8_t{-1}, std::int8_t{0}, std::int8_t{1}}) {
        SCOPED_TRACE(thrust);
        expectRoundTrip({allLevels(thrust)});
    }
}

TEST(ControlsBatchTest, YawAndPitchExtremesRoundTrip) {
    for (std::uint16_t yaw : {std::uint16_t{0}, std::uint16_t{65535}}) {
        for (std::int16_t pitch : {static_cast<std::int16_t>(-k_pitch), std::int16_t{0}, k_pitch}) {
            PlayerControls c = allLevels(1);
            c.view_yaw = yaw;
            c.view_pitch = pitch;
            SCOPED_TRACE(testing::Message() << yaw << " " << pitch);
            expectRoundTrip({c});
        }
    }
}

TEST(ControlsBatchTest, AbsentAimRoundTrips) {
    PlayerControls c = atTick(5 * k_physics_tick_ns);
    c.aim_target = std::nullopt;
    expectRoundTrip({c});
}

TEST(ControlsBatchTest, AimAtOriginRoundTripsAsPresent) {
    PlayerControls c = atTick(k_physics_tick_ns);
    c.aim_target = aim(0, 0, 0);
    expectRoundTrip({c});
}

TEST(ControlsBatchTest, AimComponentAtEitherWireBoundRoundTrips) {
    for (int axis = 0; axis < 3; ++axis) {
        for (std::int64_t v : {-k_wire, k_wire}) {
            PlayerControls c = atTick(k_physics_tick_ns);
            c.aim_target = aim(axis == 0 ? v : 7, axis == 1 ? v : -7, axis == 2 ? v : 0);
            SCOPED_TRACE(testing::Message() << axis << " " << v);
            expectRoundTrip({c});
        }
    }
}

// --- Sequences ---------------------------------------------------------------------------------

TEST(ControlsBatchTest, ConsecutiveTicksRoundTrip) {
    std::vector<PlayerControls> in;
    for (int i = 0; i < 20; ++i) in.push_back(atTick((100 + i) * k_physics_tick_ns));
    expectRoundTrip(in);
}

TEST(ControlsBatchTest, GapEqualAndBackwardTicksRoundTrip) {
    expectRoundTrip({atTick(10 * k_physics_tick_ns), atTick(17 * k_physics_tick_ns),
                     atTick(17 * k_physics_tick_ns), atTick(3 * k_physics_tick_ns),
                     atTick(4 * k_physics_tick_ns)});
}

TEST(ControlsBatchTest, TicksAtTheCountExtremesRoundTripNextToEachOther) {
    constexpr std::int64_t k_max = k_max_tick_count * k_physics_tick_ns;
    expectRoundTrip({atTick(0), atTick(k_physics_tick_ns), atTick(k_max), atTick(0), atTick(k_max),
                     atTick(k_max), atTick(k_physics_tick_ns)});
}

TEST(ControlsBatchTest, YawWrappingBackAndForthRoundTrips) {
    std::vector<PlayerControls> in;
    for (std::uint16_t yaw : {std::uint16_t{65535}, std::uint16_t{0}, std::uint16_t{65535},
                              std::uint16_t{32768}, std::uint16_t{0}}) {
        PlayerControls c = atTick(static_cast<std::int64_t>(in.size() + 1) * k_physics_tick_ns);
        c.view_yaw = yaw;
        in.push_back(c);
    }
    expectRoundTrip(in);
}

TEST(ControlsBatchTest, PitchFromBoundToBoundRoundTrips) {
    PlayerControls a = atTick(k_physics_tick_ns);
    a.view_pitch = static_cast<std::int16_t>(-k_pitch);
    PlayerControls b = atTick(2 * k_physics_tick_ns);
    b.view_pitch = k_pitch;
    PlayerControls c = atTick(3 * k_physics_tick_ns);
    c.view_pitch = static_cast<std::int16_t>(-k_pitch);
    expectRoundTrip({a, b, c});
}

TEST(ControlsBatchTest, AimAbsentPresentAbsentRoundTrips) {
    PlayerControls a = atTick(k_physics_tick_ns);
    PlayerControls b = atTick(2 * k_physics_tick_ns);
    b.aim_target = aim(1234, -5678, 90);
    PlayerControls c = atTick(3 * k_physics_tick_ns);
    PlayerControls d = atTick(4 * k_physics_tick_ns);
    d.aim_target = aim(1234, -5678, 90);
    expectRoundTrip({a, b, c, d});
}

TEST(ControlsBatchTest, AimFromLowerToUpperWireBoundOnOneAxisRoundTrips) {
    for (int axis = 0; axis < 3; ++axis) {
        PlayerControls a = atTick(k_physics_tick_ns);
        a.aim_target =
            aim(axis == 0 ? -k_wire : 1, axis == 1 ? -k_wire : 2, axis == 2 ? -k_wire : 3);
        PlayerControls b = atTick(2 * k_physics_tick_ns);
        b.aim_target = aim(axis == 0 ? k_wire : 1, axis == 1 ? k_wire : 2, axis == 2 ? k_wire : 3);
        SCOPED_TRACE(axis);
        expectRoundTrip({a, b, a});
    }
}

TEST(ControlsBatchTest, EachLevelTogglingAloneRoundTrips) {
    std::vector<PlayerControls> in;
    PlayerControls c = atTick(0);
    auto next = [&](auto mutate) {
        c.tick = tickFromNanos(toNanos(c.tick) + k_physics_tick_ns);
        mutate(c);
        in.push_back(c);
    };
    for (int round = 0; round < 2; ++round) {
        next([](PlayerControls& x) { x.move_left = !x.move_left; });
        next([](PlayerControls& x) { x.move_right = !x.move_right; });
        next([](PlayerControls& x) { x.move_forward = !x.move_forward; });
        next([](PlayerControls& x) { x.move_back = !x.move_back; });
        next([](PlayerControls& x) { x.jet_held = !x.jet_held; });
        next([](PlayerControls& x) { x.ski_held = !x.ski_held; });
        next([](PlayerControls& x) { x.attach_held = !x.attach_held; });
        next([](PlayerControls& x) { x.laser_held = !x.laser_held; });
        next([](PlayerControls& x) { x.fire_held = !x.fire_held; });
        next([](PlayerControls& x) { x.melee_held = !x.melee_held; });
        next([](PlayerControls& x) { x.thrust_z = 1; });
        next([](PlayerControls& x) { x.thrust_z = -1; });
        next([](PlayerControls& x) { x.thrust_z = 0; });
    }
    expectRoundTrip(in);
}

// --- Sizes -------------------------------------------------------------------------------------

TEST(ControlsBatchTest, AppendingTheNextTicksUnchangedControlGrowsTheBatchByOneByte) {
    PlayerControls a = allLevels(-1);
    a.view_yaw = 4000;
    a.view_pitch = -300;
    a.aim_target = aim(10, 20, 30);
    std::vector<PlayerControls> in{atTick(0), a};
    for (int i = 0; i < 100; ++i) {
        std::size_t const before = encodeControlsBatch(in).size();
        PlayerControls next = in.back();
        next.tick = tickFromNanos(toNanos(next.tick) + k_physics_tick_ns);
        in.push_back(next);
        ASSERT_EQ(encodeControlsBatch(in).size(), before + 1) << "n = " << in.size();
    }
}

TEST(ControlsBatchTest, OneControlAtTheRangeMaximaFitsTheEntryBound) {
    PlayerControls c = allLevels(-1);
    c.tick = tickFromNanos(k_max_tick_count * k_physics_tick_ns);
    c.view_yaw = 32768;
    c.view_pitch = static_cast<std::int16_t>(-k_pitch);
    c.aim_target = aim(-k_wire, k_wire, -k_wire);
    EXPECT_LE(encodeControlsBatch(std::vector<PlayerControls>{c}).size(),
              1 + k_max_controls_entry_bytes);
}

TEST(ControlsBatchTest, AControlAtTheMaximaAfterTheOppositeMaximaFitsTheEntryBound) {
    PlayerControls a = allLevels(-1);
    a.tick = tickFromNanos(k_max_tick_count * k_physics_tick_ns);
    a.view_yaw = 0;
    a.view_pitch = k_pitch;
    a.aim_target = aim(k_wire, -k_wire, k_wire);
    PlayerControls b;
    b.tick = tickFromNanos(0);
    b.view_yaw = 32768;
    b.view_pitch = static_cast<std::int16_t>(-k_pitch);
    b.aim_target = aim(-k_wire, k_wire, -k_wire);
    std::size_t const one = encodeControlsBatch(std::vector<PlayerControls>{a}).size();
    std::size_t const two = encodeControlsBatch(std::vector<PlayerControls>{a, b}).size();
    EXPECT_LE(two - one, k_max_controls_entry_bytes);
}

TEST(ControlsBatchTest, RandomValidBatchesRoundTripWithinTheSizeBound) {
    std::mt19937_64 rng(0xC0417);
    auto bit = [&] { return (rng() & 1U) != 0; };
    for (int trial = 0; trial < 300; ++trial) {
        std::size_t const n = rng() % 200;
        std::vector<PlayerControls> in;
        for (std::size_t i = 0; i < n; ++i) {
            PlayerControls c;
            c.tick = tickFromNanos(static_cast<std::int64_t>(
                                       rng() % static_cast<std::uint64_t>(k_max_tick_count + 1)) *
                                   k_physics_tick_ns);
            c.move_left = bit();
            c.move_right = bit();
            c.move_forward = bit();
            c.move_back = bit();
            c.jet_held = bit();
            c.ski_held = bit();
            c.attach_held = bit();
            c.laser_held = bit();
            c.fire_held = bit();
            c.melee_held = bit();
            c.thrust_z = static_cast<std::int8_t>(static_cast<int>(rng() % 3) - 1);
            c.view_yaw = static_cast<std::uint16_t>(rng());
            c.view_pitch = static_cast<std::int16_t>(
                static_cast<std::int64_t>(rng() % (2 * k_pitch + 1)) - k_pitch);
            if (bit()) {
                auto coord = [&] {
                    return static_cast<std::int64_t>(rng() % (2 * k_wire + 1)) - k_wire;
                };
                c.aim_target = aim(coord(), coord(), coord());
            }
            in.push_back(c);
        }
        SCOPED_TRACE(trial);
        Bytes const b = encodeControlsBatch(in);
        EXPECT_LE(b.size(), varintLength(n) + k_max_controls_entry_bytes * n);
        EXPECT_EQ(encodeControlsBatch(in), b) << "deterministic";
        expectRoundTrip(in);
    }
}

// --- Rejections, each next to its accepted twin ------------------------------------------------

TEST(ControlsBatchTest, EmptyBytesAreRejected) {
    EXPECT_THROW((void)decodeControlsBatch(Bytes{}), std::runtime_error);
}

TEST(ControlsBatchTest, CountAboveTheRemainingBytesIsRejected) {
    Bytes bad = header(5);
    for (int i = 0; i < 4; ++i) push(bad, 0);
    EXPECT_THROW((void)decodeControlsBatch(bad), std::runtime_error);

    Bytes good = header(4);
    for (int i = 0; i < 4; ++i) push(good, 0);
    std::vector<PlayerControls> const got = decodeControlsBatch(good);
    ASSERT_EQ(got.size(), 4U);
    for (std::size_t i = 0; i < 4; ++i) {
        SCOPED_TRACE(i);
        expectControlsEq(got[i], atTick(static_cast<std::int64_t>(i + 1) * k_physics_tick_ns));
    }
}

TEST(ControlsBatchTest, AHugeCountIsRejected) {
    Bytes bad = header(std::numeric_limits<std::uint64_t>::max());
    push(bad, 0);
    EXPECT_THROW((void)decodeControlsBatch(bad), std::runtime_error);
}

TEST(ControlsBatchTest, EachReservedFlagBitIsRejected) {
    Bytes good = header(1);
    push(good, 0x00);
    EXPECT_NO_THROW((void)decodeControlsBatch(good));
    for (unsigned flag : {0x10U, 0x20U, 0x40U, 0x80U}) {
        Bytes bad = header(1);
        push(bad, flag);
        EXPECT_THROW((void)decodeControlsBatch(bad), std::runtime_error) << flag;
    }
}

Bytes levelsEntry(std::uint64_t levels) {
    Bytes b = header(1);
    push(b, 0x02);
    appendVarint(b, levels);
    return b;
}

TEST(ControlsBatchTest, LevelsWithABitAboveTwelveAreRejected) {
    std::vector<PlayerControls> const got = decodeControlsBatch(levelsEntry(0x3FF));
    ASSERT_EQ(got.size(), 1U);
    PlayerControls want = allLevels(0);
    expectControlsEq(got[0], want);
    EXPECT_THROW((void)decodeControlsBatch(levelsEntry(1U << 13)), std::runtime_error);
}

TEST(ControlsBatchTest, LevelsBitTwelveAloneMeansAnAimAtTheOrigin) {
    std::vector<PlayerControls> const got = decodeControlsBatch(levelsEntry(1U << 12));
    ASSERT_EQ(got.size(), 1U);
    PlayerControls want = atTick(k_physics_tick_ns);
    want.aim_target = aim(0, 0, 0);
    expectControlsEq(got[0], want);
}

TEST(ControlsBatchTest, ThrustCodeThreeIsRejected) {
    std::vector<PlayerControls> const plus = decodeControlsBatch(levelsEntry(1U << 10));
    std::vector<PlayerControls> const minus = decodeControlsBatch(levelsEntry(2U << 10));
    ASSERT_EQ(plus.size(), 1U);
    ASSERT_EQ(minus.size(), 1U);
    EXPECT_EQ(plus[0].thrust_z, 1);
    EXPECT_EQ(minus[0].thrust_z, -1);
    EXPECT_THROW((void)decodeControlsBatch(levelsEntry(3U << 10)), std::runtime_error);
}

Bytes aimEntry(std::uint64_t levels, std::int64_t x, std::int64_t y, std::int64_t z) {
    Bytes b = header(1);
    push(b, 0x0A);
    appendVarint(b, levels);
    appendZigzagVarint(b, x);
    appendZigzagVarint(b, y);
    appendZigzagVarint(b, z);
    return b;
}

TEST(ControlsBatchTest, AimFlagWithoutAnAimIsRejected) {
    std::vector<PlayerControls> const got = decodeControlsBatch(aimEntry(1U << 12, 5, -6, 7));
    ASSERT_EQ(got.size(), 1U);
    PlayerControls want = atTick(k_physics_tick_ns);
    want.aim_target = aim(5, -6, 7);
    expectControlsEq(got[0], want);
    EXPECT_THROW((void)decodeControlsBatch(aimEntry(0, 5, -6, 7)), std::runtime_error);

    // The aim flag alone, against a predecessor without an aim.
    Bytes alone = header(1);
    push(alone, 0x08);
    appendZigzagVarint(alone, 5);
    appendZigzagVarint(alone, -6);
    appendZigzagVarint(alone, 7);
    EXPECT_THROW((void)decodeControlsBatch(alone), std::runtime_error);
}

TEST(ControlsBatchTest, AimComponentsPastTheWireBoundAreRejected) {
    for (int axis = 0; axis < 3; ++axis) {
        for (std::int64_t v : {k_wire, -k_wire}) {
            auto entry = [&](std::int64_t c) {
                return aimEntry(1U << 12, axis == 0 ? c : 0, axis == 1 ? c : 0, axis == 2 ? c : 0);
            };
            SCOPED_TRACE(testing::Message() << axis << " " << v);
            EXPECT_NO_THROW((void)decodeControlsBatch(entry(v)));
            EXPECT_THROW((void)decodeControlsBatch(entry(v > 0 ? v + 1 : v - 1)),
                         std::runtime_error);
        }
    }
}

Bytes viewEntry(std::int64_t d_yaw, std::int64_t d_pitch) {
    Bytes b = header(1);
    push(b, 0x04);
    appendZigzagVarint(b, d_yaw);
    appendZigzagVarint(b, d_pitch);
    return b;
}

TEST(ControlsBatchTest, YawDifferenceOutsideI16IsRejected) {
    std::vector<PlayerControls> const up = decodeControlsBatch(viewEntry(32767, 0));
    std::vector<PlayerControls> const down = decodeControlsBatch(viewEntry(-32768, 0));
    ASSERT_EQ(up.size(), 1U);
    ASSERT_EQ(down.size(), 1U);
    EXPECT_EQ(up[0].view_yaw, 32767);
    EXPECT_EQ(down[0].view_yaw, 32768);  // -32768 mod 2^16
    EXPECT_THROW((void)decodeControlsBatch(viewEntry(32768, 0)), std::runtime_error);
    EXPECT_THROW((void)decodeControlsBatch(viewEntry(-32769, 0)), std::runtime_error);
}

TEST(ControlsBatchTest, PitchPastTheQuarterTurnAfterTheDeltaIsRejected) {
    std::vector<PlayerControls> const up = decodeControlsBatch(viewEntry(0, k_pitch));
    std::vector<PlayerControls> const down = decodeControlsBatch(viewEntry(0, -k_pitch));
    ASSERT_EQ(up.size(), 1U);
    ASSERT_EQ(down.size(), 1U);
    EXPECT_EQ(up[0].view_pitch, k_pitch);
    EXPECT_EQ(down[0].view_pitch, -k_pitch);
    EXPECT_THROW((void)decodeControlsBatch(viewEntry(0, k_pitch + 1)), std::runtime_error);
    EXPECT_THROW((void)decodeControlsBatch(viewEntry(0, -k_pitch - 1)), std::runtime_error);

    // Against a predecessor at the bound: the full swing is accepted, one more is not.
    auto pair = [](std::int64_t second_d) {
        Bytes b = header(2);
        push(b, 0x04);
        appendZigzagVarint(b, 0);
        appendZigzagVarint(b, k_pitch);
        push(b, 0x04);
        appendZigzagVarint(b, 0);
        appendZigzagVarint(b, second_d);
        return b;
    };
    std::vector<PlayerControls> const swing = decodeControlsBatch(pair(-2 * k_pitch));
    ASSERT_EQ(swing.size(), 2U);
    EXPECT_EQ(swing[1].view_pitch, -k_pitch);
    EXPECT_THROW((void)decodeControlsBatch(pair(1)), std::runtime_error);
    EXPECT_THROW((void)decodeControlsBatch(pair(-2 * k_pitch - 1)), std::runtime_error);
}

TEST(ControlsBatchTest, PitchOrAimOutOfRangeOnEncodeIsRejectedOnDecode) {
    PlayerControls pitch = atTick(k_physics_tick_ns);
    pitch.view_pitch = static_cast<std::int16_t>(k_pitch + 1);
    EXPECT_THROW((void)decodeControlsBatch(encodeControlsBatch(std::vector<PlayerControls>{pitch})),
                 std::runtime_error);
    PlayerControls far = atTick(k_physics_tick_ns);
    far.aim_target = aim(0, -k_wire - 1, 0);
    EXPECT_THROW((void)decodeControlsBatch(encodeControlsBatch(std::vector<PlayerControls>{far})),
                 std::runtime_error);
}

TEST(ControlsBatchTest, ABatchCutOneByteShortIsRejected) {
    PlayerControls c = allLevels(-1);
    c.view_yaw = 900;
    c.aim_target = aim(100000, -2, 3);
    Bytes const good = encodeControlsBatch(std::vector<PlayerControls>{atTick(0), c});
    EXPECT_NO_THROW((void)decodeControlsBatch(good));
    Bytes const cut(good.begin(), good.end() - 1);
    EXPECT_THROW((void)decodeControlsBatch(cut), std::runtime_error);
}

TEST(ControlsBatchTest, OneTrailingByteIsRejected) {
    Bytes bad = encodeControlsBatch(std::vector<PlayerControls>{allLevels(0)});
    push(bad, 0);
    EXPECT_THROW((void)decodeControlsBatch(bad), std::runtime_error);
}

TEST(ControlsBatchTest, AnElevenByteVarintIsRejected) {
    Bytes good = header(1);
    push(good, 0x01);
    push(good, 0x86);
    for (int i = 0; i < 8; ++i) push(good, 0x80);
    push(good, 0x00);  // 10 bytes, non-canonical: zigzag 6, a d of 3 ticks
    std::vector<PlayerControls> const got = decodeControlsBatch(good);
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(toNanos(got[0].tick), 3 * k_physics_tick_ns);

    Bytes bad = header(1);
    push(bad, 0x01);
    for (int i = 0; i < 10; ++i) push(bad, 0x80);
    push(bad, 0x00);
    EXPECT_THROW((void)decodeControlsBatch(bad), std::runtime_error);
}

// A one-entry batch whose tick field is zigzag `d` (a tick count, entry 0 against count 0).
Bytes tickEntry(std::int64_t d) {
    Bytes b = header(1);
    push(b, 0x01);
    appendZigzagVarint(b, d);
    return b;
}

TEST(ControlsBatchTest, ADecodedTickCountOfMinusOneIsRejected) {
    std::vector<PlayerControls> const got = decodeControlsBatch(tickEntry(0));
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(toNanos(got[0].tick), 0);
    EXPECT_THROW((void)decodeControlsBatch(tickEntry(-1)), std::runtime_error);

    // The same count reached backwards from a valid predecessor.
    Bytes back = header(2);
    push(back, 0x01);
    appendZigzagVarint(back, 5);
    push(back, 0x01);
    appendZigzagVarint(back, -5);
    EXPECT_NO_THROW((void)decodeControlsBatch(back));
    Bytes past = header(2);
    push(past, 0x01);
    appendZigzagVarint(past, 5);
    push(past, 0x01);
    appendZigzagVarint(past, -6);
    EXPECT_THROW((void)decodeControlsBatch(past), std::runtime_error);
}

TEST(ControlsBatchTest, ADecodedTickCountAboveTheLargestIsRejected) {
    std::vector<PlayerControls> const got = decodeControlsBatch(tickEntry(k_max_tick_count));
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(toNanos(got[0].tick), k_max_tick_count * k_physics_tick_ns);
    EXPECT_THROW((void)decodeControlsBatch(tickEntry(k_max_tick_count + 1)), std::runtime_error);

    // One implicit tick after the largest count.
    Bytes implicit = tickEntry(k_max_tick_count);
    implicit[0] = std::byte{2};
    push(implicit, 0x00);
    EXPECT_THROW((void)decodeControlsBatch(implicit), std::runtime_error);
}

TEST(ControlsBatchTest, ExtremeTicksEncodeAsTheDocumentedTickField) {
    Bytes const low = encodeControlsBatch(std::vector<PlayerControls>{atTick(0)});
    EXPECT_EQ(low, tickEntry(0)) << "the layout the mutations below start from";
    Bytes const high = encodeControlsBatch(
        std::vector<PlayerControls>{atTick(k_max_tick_count * k_physics_tick_ns)});
    EXPECT_EQ(high, tickEntry(k_max_tick_count));
}

// --- Non-canonical entries ---------------------------------------------------------------------

TEST(ControlsBatchTest, AViewFlagWithZeroDifferencesKeepsThePredecessorsView) {
    Bytes b = header(2);
    push(b, 0x04);
    appendZigzagVarint(b, 100);
    appendZigzagVarint(b, -50);
    push(b, 0x04);
    appendZigzagVarint(b, 0);
    appendZigzagVarint(b, 0);
    std::vector<PlayerControls> const got = decodeControlsBatch(b);
    ASSERT_EQ(got.size(), 2U);
    PlayerControls want = atTick(2 * k_physics_tick_ns);
    want.view_yaw = 100;
    want.view_pitch = -50;
    expectControlsEq(got[1], want);
}

}  // namespace
}  // namespace unbound
