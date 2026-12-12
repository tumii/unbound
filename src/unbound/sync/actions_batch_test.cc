/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/actions_batch.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The action part of k_inputs: wireActionFieldsValid, the batch codec and tickRuns.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr std::int64_t k_wire = k_max_wire_coordinate_mm;
constexpr std::int64_t k_speed = k_max_wire_speed_mm_s;
constexpr std::int16_t k_pitch = k_pitch_quarter_turn_units;
constexpr std::int64_t k_max_tick_count =
    std::numeric_limits<std::int64_t>::max() / k_physics_tick_ns;
constexpr std::uint64_t k_u64_max = std::numeric_limits<std::uint64_t>::max();

AgentAction act(ActionKind kind, std::int64_t tick_count, std::uint64_t seq) {
    AgentAction a;
    a.kind = kind;
    a.tick = tickFromNanos(tick_count * k_physics_tick_ns);
    a.seq = seq;
    return a;
}

Vec3Point<ExactLength> point(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

LaunchBasis basisOf(Vec3Point<ExactLength> origin, Vec3Point<ExactLength> aim,
                    std::array<std::int64_t, 3> v, std::uint16_t yaw, std::int16_t pitch) {
    LaunchBasis b;
    b.origin = origin;
    b.aim_target = aim;
    b.shooter_velocity = Vec3<ExactSpeed>{v[0] * mm / s, v[1] * mm / s, v[2] * mm / s};
    b.yaw = yaw;
    b.pitch = pitch;
    return b;
}

AgentAction fire(std::int64_t tick_count, std::uint64_t seq, std::uint64_t pid) {
    AgentAction a = act(ActionKind::k_fire, tick_count, seq);
    a.slot = 2;
    a.first_projectile_id = pid;
    a.basis = basisOf(point(1000, -2000, 3000), point(50000, 7, -9), {120, -340, 5}, 4000, -1200);
    return a;
}

void expectPointEq(Vec3Point<ExactLength> const& got, Vec3Point<ExactLength> const& want) {
    EXPECT_QUANTITY_EQ(want.x, got.x);
    EXPECT_QUANTITY_EQ(want.y, got.y);
    EXPECT_QUANTITY_EQ(want.z, got.z);
}

void expectActionEq(AgentAction const& got, AgentAction const& want) {
    EXPECT_EQ(got.kind, want.kind);
    EXPECT_EQ(toNanos(got.tick), toNanos(want.tick));
    EXPECT_EQ(got.seq, want.seq);
    EXPECT_EQ(got.slot, want.slot);
    EXPECT_EQ(got.first_projectile_id, want.first_projectile_id);
    expectPointEq(got.basis.origin, want.basis.origin);
    expectPointEq(got.basis.aim_target, want.basis.aim_target);
    EXPECT_QUANTITY_EQ(want.basis.shooter_velocity.x, got.basis.shooter_velocity.x);
    EXPECT_QUANTITY_EQ(want.basis.shooter_velocity.y, got.basis.shooter_velocity.y);
    EXPECT_QUANTITY_EQ(want.basis.shooter_velocity.z, got.basis.shooter_velocity.z);
    EXPECT_EQ(got.basis.yaw, want.basis.yaw);
    EXPECT_EQ(got.basis.pitch, want.basis.pitch);
    EXPECT_EQ(got.thrust, want.thrust);
}

void expectRoundTrip(std::vector<AgentAction> const& in, std::uint32_t generation) {
    Bytes const bytes = encodeActionsBatch(in, generation);
    EXPECT_EQ(encodeActionsBatch(in, generation), bytes) << "deterministic";
    ActionsBatch const got = decodeActionsBatch(bytes);
    EXPECT_EQ(got.map_generation, generation);
    ASSERT_EQ(got.actions.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        SCOPED_TRACE(i);
        expectActionEq(got.actions[i], in[i]);
    }
}

void push(Bytes& b, unsigned v) { b.push_back(static_cast<std::byte>(v)); }

// A hand-built batch, by the documented layout: generation, n, then the entries the caller adds.
Bytes header(std::uint64_t generation, std::uint64_t n) {
    Bytes b;
    appendVarint(b, generation);
    appendVarint(b, n);
    return b;
}

// One entry's fixed head: kind, dt, ds, slot, fields.
void entry(Bytes& b, unsigned kind, std::uint64_t dt, std::uint64_t ds, unsigned slot,
           unsigned fields) {
    push(b, kind);
    appendVarint(b, dt);
    appendVarint(b, ds);
    push(b, slot);
    push(b, fields);
}

// The bit-1 basis fields: origin, aim - origin, velocity, yaw, pitch.
void basisFields(Bytes& b, std::array<std::int64_t, 3> origin, std::array<std::int64_t, 3> d_aim,
                 std::array<std::int64_t, 3> v, std::uint64_t yaw, std::int64_t pitch) {
    for (std::int64_t c : origin) appendZigzagVarint(b, c);
    for (std::int64_t c : d_aim) appendZigzagVarint(b, c);
    for (std::int64_t c : v) appendZigzagVarint(b, c);
    appendVarint(b, yaw);
    appendZigzagVarint(b, pitch);
}

Bytes oneJump(std::uint64_t generation, unsigned kind, std::uint64_t dt, std::uint64_t ds,
              unsigned slot) {
    Bytes b = header(generation, 1);
    entry(b, kind, dt, ds, slot, 0);
    return b;
}

Bytes oneWithBasis(std::array<std::int64_t, 3> origin, std::uint64_t yaw, std::int64_t pitch) {
    Bytes b = header(0, 1);
    entry(b, static_cast<unsigned>(ActionKind::k_fire), 0, 1, 0, 0x02);
    basisFields(b, origin, {0, 0, 0}, {0, 0, 0}, yaw, pitch);
    return b;
}

Bytes oneWithThrust(unsigned code) {
    Bytes b = header(0, 1);
    entry(b, static_cast<unsigned>(ActionKind::k_jump), 0, 1, 0, 0x04);
    push(b, code);
    return b;
}

void expectDecodes(Bytes const& b) { EXPECT_NO_THROW((void)decodeActionsBatch(b)); }
void expectRejected(Bytes const& b) {
    EXPECT_THROW((void)decodeActionsBatch(b), std::runtime_error);
}

// --- wireActionFieldsValid ---------------------------------------------------------------------

TEST(WireActionFieldsValidTest, AValidActionOfEveryKindPasses) {
    for (std::size_t k = 0; k < k_action_kind_count; ++k) {
        AgentAction a = fire(3, 1, 9);
        a.kind = static_cast<ActionKind>(k);
        EXPECT_TRUE(wireActionFieldsValid(a)) << k;
    }
}

TEST(WireActionFieldsValidTest, SeqOneIsTheLowestValidSeq) {
    EXPECT_TRUE(wireActionFieldsValid(act(ActionKind::k_jump, 0, 1)));
    EXPECT_FALSE(wireActionFieldsValid(act(ActionKind::k_jump, 0, 0)));
}

TEST(WireActionFieldsValidTest, TheSlotMustLieBelowTheSlotCount) {
    AgentAction a = act(ActionKind::k_slot_switch, 0, 1);
    a.slot = static_cast<std::uint8_t>(k_inventory_slot_count - 1);
    EXPECT_TRUE(wireActionFieldsValid(a));
    a.slot = static_cast<std::uint8_t>(k_inventory_slot_count);
    EXPECT_FALSE(wireActionFieldsValid(a));
}

TEST(WireActionFieldsValidTest, TheKindMustLieBelowTheKindCount) {
    AgentAction a = act(ActionKind::k_jump, 0, 1);
    a.kind = static_cast<ActionKind>(k_action_kind_count - 1);
    EXPECT_TRUE(wireActionFieldsValid(a));
    a.kind = static_cast<ActionKind>(k_action_kind_count);
    EXPECT_FALSE(wireActionFieldsValid(a));
}

TEST(WireActionFieldsValidTest, PitchIsBoundedByTheQuarterTurnInclusive) {
    for (int sign : {-1, 1}) {
        AgentAction a = fire(0, 1, 1);
        a.basis.pitch = static_cast<std::int16_t>(sign * k_pitch);
        EXPECT_TRUE(wireActionFieldsValid(a)) << sign;
        a.basis.pitch = static_cast<std::int16_t>(sign * (k_pitch + 1));
        EXPECT_FALSE(wireActionFieldsValid(a)) << sign;
    }
}

TEST(WireActionFieldsValidTest, OriginAndAimComponentsAreBoundedByTheWireCoordinateInclusive) {
    for (int field = 0; field < 2; ++field) {
        for (int axis = 0; axis < 3; ++axis) {
            for (std::int64_t sign : {-1, 1}) {
                auto with = [&](std::int64_t v) {
                    AgentAction a = fire(0, 1, 1);
                    Vec3Point<ExactLength>& p = field == 0 ? a.basis.origin : a.basis.aim_target;
                    (axis == 0 ? p.x : axis == 1 ? p.y : p.z) = v * mm;
                    return a;
                };
                SCOPED_TRACE(::testing::Message() << field << " " << axis << " " << sign);
                EXPECT_TRUE(wireActionFieldsValid(with(sign * k_wire)));
                EXPECT_FALSE(wireActionFieldsValid(with(sign * (k_wire + 1))));
            }
        }
    }
}

TEST(WireActionFieldsValidTest, VelocityComponentsAreBoundedByTheWireSpeedInclusive) {
    for (int axis = 0; axis < 3; ++axis) {
        for (std::int64_t sign : {-1, 1}) {
            auto with = [&](std::int64_t v) {
                AgentAction a = fire(0, 1, 1);
                Vec3<ExactSpeed>& sv = a.basis.shooter_velocity;
                (axis == 0 ? sv.x : axis == 1 ? sv.y : sv.z) = v * mm / s;
                return a;
            };
            SCOPED_TRACE(::testing::Message() << axis << " " << sign);
            EXPECT_TRUE(wireActionFieldsValid(with(sign * k_speed)));
            EXPECT_FALSE(wireActionFieldsValid(with(sign * (k_speed + 1))));
        }
    }
}

TEST(WireActionFieldsValidTest, ThrustComponentsMustLieInMinusOneToOne) {
    for (int axis = 0; axis < 3; ++axis) {
        for (std::int8_t v : {std::int8_t{-1}, std::int8_t{0}, std::int8_t{1}}) {
            AgentAction a = act(ActionKind::k_dash, 0, 1);
            a.thrust[static_cast<std::size_t>(axis)] = v;
            EXPECT_TRUE(wireActionFieldsValid(a)) << axis << " " << int{v};
        }
        for (std::int8_t v : {std::int8_t{-2}, std::int8_t{2}}) {
            AgentAction a = act(ActionKind::k_dash, 0, 1);
            a.thrust[static_cast<std::size_t>(axis)] = v;
            EXPECT_FALSE(wireActionFieldsValid(a)) << axis << " " << int{v};
        }
    }
}

TEST(WireActionFieldsValidTest, TheTickIsNotChecked) {
    AgentAction a = act(ActionKind::k_jump, 0, 1);
    a.tick = tickFromNanos(-7);
    EXPECT_TRUE(wireActionFieldsValid(a));
}

// --- Round trips -------------------------------------------------------------------------------

TEST(ActionsBatchTest, NoActionsRoundTripWithTheGeneration) { expectRoundTrip({}, 3); }

TEST(ActionsBatchTest, OneActionOfEachKindRoundTrips) {
    for (std::size_t k = 0; k < k_action_kind_count; ++k) {
        AgentAction a = act(static_cast<ActionKind>(k), 12, 4);
        a.slot = 1;
        SCOPED_TRACE(k);
        expectRoundTrip({a}, 1);
    }
}

TEST(ActionsBatchTest, AFireWithPidAndBasisAndNoThrustRoundTrips) {
    expectRoundTrip({fire(100, 7, 0x1'0000'0005ULL)}, 2);
}

TEST(ActionsBatchTest, AJumpWithThrustOnlyRoundTrips) {
    for (std::array<std::int8_t, 3> t :
         {std::array<std::int8_t, 3>{1, 0, 0}, std::array<std::int8_t, 3>{0, -1, 1},
          std::array<std::int8_t, 3>{-1, -1, -1}}) {
        AgentAction a = act(ActionKind::k_jump, 5, 1);
        a.thrust = t;
        expectRoundTrip({a}, 0);
    }
}

TEST(ActionsBatchTest, ASlotSwitchWithNeitherPidBasisNorThrustRoundTrips) {
    AgentAction a = act(ActionKind::k_slot_switch, 9, 2);
    a.slot = static_cast<std::uint8_t>(k_inventory_slot_count - 1);
    expectRoundTrip({a}, 0);
}

TEST(ActionsBatchTest, SeveralActionsInOneTickRoundTrip) {
    AgentAction sw = act(ActionKind::k_slot_switch, 40, 10);
    sw.slot = 3;
    AgentAction j = act(ActionKind::k_jump, 40, 12);
    j.thrust = {0, 0, 1};
    expectRoundTrip({sw, fire(40, 11, 77), j, act(ActionKind::k_reload, 40, 13)}, 0);
}

TEST(ActionsBatchTest, RunsOverSeveralTicksWithGapsAndSeqGapsRoundTrip) {
    expectRoundTrip({act(ActionKind::k_jump, 3, 1), act(ActionKind::k_dash, 3, 2), fire(4, 5, 10),
                     act(ActionKind::k_jump, 90, 6), fire(90, 100, 11),
                     act(ActionKind::k_grapple_cut, 5000, 1000)},
                    9);
}

TEST(ActionsBatchTest, AFirstSeqNearTwoToTheSixtyThirdRoundTrips) {
    std::uint64_t const big = (std::uint64_t{1} << 63) - 3;
    expectRoundTrip({act(ActionKind::k_jump, 1, big), act(ActionKind::k_jump, 2, big + 1),
                     act(ActionKind::k_jump, 2, big + 9)},
                    0);
}

TEST(ActionsBatchTest, TheHighestSeqRoundTrips) {
    expectRoundTrip(
        {act(ActionKind::k_jump, 1, k_u64_max - 1), act(ActionKind::k_jump, 1, k_u64_max)}, 0);
}

TEST(ActionsBatchTest, PidsThatDecreaseBetweenEntriesRoundTrip) {
    expectRoundTrip({fire(1, 1, 1000), act(ActionKind::k_jump, 1, 2), fire(2, 3, 5),
                     fire(3, 4, k_u64_max), fire(4, 5, 1)},
                    0);
}

TEST(ActionsBatchTest, CoordinatesAndVelocitiesAtTheWireBoundsRoundTrip) {
    for (std::int64_t sign : {-1, 1}) {
        AgentAction a = fire(1, 1, 1);
        a.basis = basisOf(point(sign * k_wire, -sign * k_wire, sign * k_wire),
                          point(-sign * k_wire, sign * k_wire, -sign * k_wire),
                          {sign * k_speed, -sign * k_speed, sign * k_speed}, 1, 0);
        SCOPED_TRACE(sign);
        expectRoundTrip({a}, 0);
    }
}

TEST(ActionsBatchTest, AnAimAtTheLowerBoundWithTheOriginAtTheUpperBoundRoundTrips) {
    AgentAction a = fire(1, 1, 1);
    a.basis.origin = point(k_wire, k_wire, k_wire);
    a.basis.aim_target = point(-k_wire, -k_wire, -k_wire);
    expectRoundTrip({a}, 0);
}

TEST(ActionsBatchTest, YawAndPitchExtremesRoundTrip) {
    for (std::uint16_t yaw : {std::uint16_t{0}, std::uint16_t{65535}}) {
        for (std::int16_t pitch : {static_cast<std::int16_t>(-k_pitch), k_pitch}) {
            AgentAction a = fire(1, 1, 1);
            a.basis.yaw = yaw;
            a.basis.pitch = pitch;
            SCOPED_TRACE(::testing::Message() << yaw << " " << pitch);
            expectRoundTrip({a}, 0);
        }
    }
}

TEST(ActionsBatchTest, TickCountsZeroAndTheLargestRoundTrip) {
    expectRoundTrip({act(ActionKind::k_jump, 0, 1), act(ActionKind::k_jump, 0, 2),
                     act(ActionKind::k_jump, k_max_tick_count, 3)},
                    0);
    expectRoundTrip({act(ActionKind::k_jump, k_max_tick_count, 1)}, 0);
}

TEST(ActionsBatchTest, GenerationZeroAndTheLargestRoundTrip) {
    expectRoundTrip({fire(1, 1, 1)}, 0);
    expectRoundTrip({fire(1, 1, 1)}, std::numeric_limits<std::uint32_t>::max());
}

// --- Layout and size ---------------------------------------------------------------------------

TEST(ActionsBatchTest, APlainNextSeqInThePredecessorsTickAddsExactlyFiveBytes) {
    std::vector<AgentAction> in{fire(30, 4, 99)};
    for (int i = 0; i < 20; ++i) {
        std::size_t const before = encodeActionsBatch(in, 1).size();
        AgentAction next = act(ActionKind::k_reload, 30, in.back().seq + 1);
        next.slot = 1;
        in.push_back(next);
        ASSERT_EQ(encodeActionsBatch(in, 1).size(), before + 5) << "n = " << in.size();
    }
}

TEST(ActionsBatchTest, AHandBuiltEntryDecodesAsTheLayoutSays) {
    // generation 7; a dash at tick 5, seq 3, slot 2, thrust (+1, -1, 0); then a fire one tick
    // later, two seqs on, with pid 40 and a basis.
    Bytes b = header(7, 2);
    entry(b, static_cast<unsigned>(ActionKind::k_dash), 5, 3, 2, 0x04);
    push(b, 0x01 | (0x02 << 2));
    entry(b, static_cast<unsigned>(ActionKind::k_fire), 1, 2, 1, 0x03);
    appendZigzagVarint(b, 40);
    basisFields(b, {10, -20, 30}, {5, 5, -5}, {-7, 8, 9}, 600, -12);
    ActionsBatch const got = decodeActionsBatch(b);
    EXPECT_EQ(got.map_generation, 7U);
    ASSERT_EQ(got.actions.size(), 2U);
    AgentAction dash = act(ActionKind::k_dash, 5, 3);
    dash.slot = 2;
    dash.thrust = {1, -1, 0};
    expectActionEq(got.actions[0], dash);
    AgentAction shot = act(ActionKind::k_fire, 6, 5);
    shot.slot = 1;
    shot.first_projectile_id = 40;
    shot.basis = basisOf(point(10, -20, 30), point(15, -15, 25), {-7, 8, 9}, 600, -12);
    expectActionEq(got.actions[1], shot);
}

// --- Rejections, each next to its accepted twin ------------------------------------------------

TEST(ActionsBatchTest, EmptyBytesAreRejected) { expectRejected(Bytes{}); }

TEST(ActionsBatchTest, EveryCutInsideABatchIsRejected) {
    AgentAction dash = act(ActionKind::k_dash, 70000, 300);
    dash.thrust = {1, 0, -1};
    Bytes const good =
        encodeActionsBatch(std::vector<AgentAction>{fire(70000, 200, 0x123456789ULL), dash}, 70000);
    expectDecodes(good);
    for (std::size_t len = 0; len < good.size(); ++len) {
        expectRejected(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(len)));
    }
}

TEST(ActionsBatchTest, MoreThanTheActionCapIsRejected) {
    auto batch = [](std::size_t n) {
        Bytes b = header(0, n);
        for (std::size_t i = 0; i < n; ++i) {
            entry(b, static_cast<unsigned>(ActionKind::k_jump), 0, 1, 0, 0);
        }
        return b;
    };
    ActionsBatch const got = decodeActionsBatch(batch(k_max_actions_per_inputs));
    EXPECT_EQ(got.actions.size(), k_max_actions_per_inputs);
    expectRejected(batch(k_max_actions_per_inputs + 1));
}

TEST(ActionsBatchTest, ACountAboveTheBytesLeftOverFiveIsRejected) {
    Bytes good = header(0, 2);
    entry(good, static_cast<unsigned>(ActionKind::k_jump), 0, 1, 0, 0);
    entry(good, static_cast<unsigned>(ActionKind::k_jump), 0, 1, 0, 0);
    expectDecodes(good);
    Bytes bad = header(0, 3);
    bad.insert(bad.end(), good.begin() + 2, good.end());
    expectRejected(bad);
    expectRejected(header(0, k_u64_max));
}

TEST(ActionsBatchTest, AKindByteAtTheKindCountIsRejected) {
    expectDecodes(oneJump(0, k_action_kind_count - 1, 0, 1, 0));
    expectRejected(oneJump(0, k_action_kind_count, 0, 1, 0));
}

TEST(ActionsBatchTest, ASeqStepOfZeroIsRejected) {
    expectDecodes(oneJump(0, 0, 0, 1, 0));
    expectRejected(oneJump(0, 0, 0, 0, 0));
    Bytes second = header(0, 2);
    entry(second, 0, 0, 1, 0, 0);
    entry(second, 0, 0, 0, 0, 0);
    expectRejected(second);
}

TEST(ActionsBatchTest, ASeqPastTheU64RangeIsRejected) {
    Bytes good = header(0, 2);
    entry(good, 0, 0, k_u64_max - 1, 0, 0);
    entry(good, 0, 0, 1, 0, 0);
    ActionsBatch const got = decodeActionsBatch(good);
    ASSERT_EQ(got.actions.size(), 2U);
    EXPECT_EQ(got.actions[1].seq, k_u64_max);
    Bytes bad = header(0, 2);
    entry(bad, 0, 0, k_u64_max, 0, 0);
    entry(bad, 0, 0, 1, 0, 0);
    expectRejected(bad);
}

TEST(ActionsBatchTest, ASlotAtTheSlotCountIsRejected) {
    expectDecodes(oneJump(0, 0, 0, 1, k_inventory_slot_count - 1));
    expectRejected(oneJump(0, 0, 0, 1, k_inventory_slot_count));
}

TEST(ActionsBatchTest, EachReservedFieldsBitIsRejected) {
    for (unsigned bit = 3; bit < 8; ++bit) {
        Bytes bad = header(0, 1);
        entry(bad, 0, 0, 1, 0, 1U << bit);
        expectRejected(bad);
    }
}

TEST(ActionsBatchTest, APidThatDecodesToZeroIsRejected) {
    Bytes good = header(0, 1);
    entry(good, static_cast<unsigned>(ActionKind::k_fire), 0, 1, 0, 0x01);
    appendZigzagVarint(good, 1);
    expectDecodes(good);
    Bytes bad = header(0, 1);
    entry(bad, static_cast<unsigned>(ActionKind::k_fire), 0, 1, 0, 0x01);
    appendZigzagVarint(bad, 0);
    expectRejected(bad);
    // Against an earlier pid of 5, a delta of -5 also lands on 0.
    Bytes back = header(0, 2);
    entry(back, static_cast<unsigned>(ActionKind::k_fire), 0, 1, 0, 0x01);
    appendZigzagVarint(back, 5);
    entry(back, static_cast<unsigned>(ActionKind::k_fire), 0, 1, 0, 0x01);
    appendZigzagVarint(back, -5);
    expectRejected(back);
}

TEST(ActionsBatchTest, ThrustCodeThreeAndTheHighBitsAreRejected) {
    expectDecodes(oneWithThrust(0x01 | (0x02 << 2) | (0x01 << 4)));
    for (unsigned shift : {0U, 2U, 4U}) expectRejected(oneWithThrust(3U << shift));
    expectRejected(oneWithThrust(0x01 | 0x40));
    expectRejected(oneWithThrust(0x01 | 0x80));
}

TEST(ActionsBatchTest, APitchPastTheQuarterTurnIsRejected) {
    expectDecodes(oneWithBasis({0, 0, 0}, 0, k_pitch));
    expectDecodes(oneWithBasis({0, 0, 0}, 0, -k_pitch));
    expectRejected(oneWithBasis({0, 0, 0}, 0, k_pitch + 1));
    expectRejected(oneWithBasis({0, 0, 0}, 0, -k_pitch - 1));
}

TEST(ActionsBatchTest, AnOriginComponentPastTheWireBoundIsRejected) {
    for (int axis = 0; axis < 3; ++axis) {
        auto with = [&](std::int64_t v) {
            return oneWithBasis({axis == 0 ? v : 0, axis == 1 ? v : 0, axis == 2 ? v : 0}, 0, 0);
        };
        SCOPED_TRACE(axis);
        expectDecodes(with(k_wire));
        expectDecodes(with(-k_wire));
        expectRejected(with(k_wire + 1));
        expectRejected(with(-k_wire - 1));
    }
}

TEST(ActionsBatchTest, AYawAboveSixteenBitsIsRejected) {
    expectDecodes(oneWithBasis({0, 0, 0}, 65535, 0));
    expectRejected(oneWithBasis({0, 0, 0}, 65536, 0));
}

TEST(ActionsBatchTest, AGenerationAboveThirtyTwoBitsIsRejected) {
    ActionsBatch const got = decodeActionsBatch(oneJump(0xFFFF'FFFFULL, 0, 0, 1, 0));
    EXPECT_EQ(got.map_generation, std::numeric_limits<std::uint32_t>::max());
    expectRejected(oneJump(0x1'0000'0000ULL, 0, 0, 1, 0));
}

TEST(ActionsBatchTest, ATickCountAboveTheLargestIsRejected) {
    std::uint64_t const top = static_cast<std::uint64_t>(k_max_tick_count);
    expectDecodes(oneJump(0, 0, top, 1, 0));
    expectRejected(oneJump(0, 0, top + 1, 1, 0));
    Bytes later = header(0, 2);
    entry(later, 0, top, 1, 0, 0);
    entry(later, 0, 1, 1, 0, 0);
    expectRejected(later);
}

TEST(ActionsBatchTest, OneTrailingByteIsRejected) {
    Bytes b = encodeActionsBatch(std::vector<AgentAction>{fire(1, 1, 1)}, 0);
    expectDecodes(b);
    push(b, 0);
    expectRejected(b);
}

// --- tickRuns ----------------------------------------------------------------------------------

std::vector<std::vector<std::uint64_t>> runSeqs(std::vector<AgentAction> const& in) {
    std::vector<std::vector<std::uint64_t>> out;
    std::vector<AgentAction> joined;
    for (std::span<AgentAction const> run : tickRuns(in)) {
        std::vector<std::uint64_t>& seqs = out.emplace_back();
        for (AgentAction const& a : run) {
            seqs.push_back(a.seq);
            joined.push_back(a);
        }
    }
    EXPECT_EQ(joined.size(), in.size());
    for (std::size_t i = 0; i < std::min(joined.size(), in.size()); ++i) {
        EXPECT_EQ(joined[i].seq, in[i].seq) << "the concatenation is the input";
        EXPECT_EQ(toNanos(joined[i].tick), toNanos(in[i].tick));
    }
    return out;
}

using Runs = std::vector<std::vector<std::uint64_t>>;

TEST(TickRunsTest, AnEmptyListHasNoRuns) { EXPECT_TRUE(tickRuns({}).empty()); }

TEST(TickRunsTest, OneActionIsOneRun) {
    EXPECT_EQ(runSeqs({act(ActionKind::k_jump, 4, 1)}), (Runs{{1}}));
}

TEST(TickRunsTest, EqualTicksAreOneRun) {
    EXPECT_EQ(runSeqs({act(ActionKind::k_jump, 4, 1), act(ActionKind::k_dash, 4, 2),
                       act(ActionKind::k_reload, 4, 3)}),
              (Runs{{1, 2, 3}}));
}

TEST(TickRunsTest, ATickThatReturnsStartsANewRun) {
    EXPECT_EQ(runSeqs({act(ActionKind::k_jump, 4, 1), act(ActionKind::k_jump, 4, 2),
                       act(ActionKind::k_jump, 6, 3), act(ActionKind::k_jump, 4, 4)}),
              (Runs{{1, 2}, {3}, {4}}));
}

}  // namespace
}  // namespace unbound
