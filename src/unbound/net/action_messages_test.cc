/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/controls.hpp"

// The k_actions, k_action_verdicts and k_agent_loadouts codecs, round
// trips and every rejection their Doxygen names, poking the documented byte layouts.
namespace unbound {
namespace {

using weapon::WeaponType;

// Offsets from messages.hpp's documented layouts: a type byte and a count byte, then rows.
constexpr std::size_t k_header = 2;
constexpr std::size_t k_action_bytes = 1 + 8 + 8 + 1 + 8 + 3 * 8 + 3 * 8 + 3 * 8 + 2 + 2 + 3;
constexpr std::size_t k_action_kind_at = 0;
constexpr std::size_t k_action_seq_at = 9;
constexpr std::size_t k_action_slot_at = 17;
constexpr std::size_t k_action_pitch_at = 100;
constexpr std::size_t k_action_thrust_at = 102;
constexpr std::size_t k_verdict_bytes = 8 + 1 + 8 + 1;
constexpr std::size_t k_verdict_kind_at = 8;
constexpr std::size_t k_verdict_reason_at = 17;
constexpr std::size_t k_loadout_bytes = 8 + k_inventory_slot_count;

Vec3Point<ExactLength> pointAt(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

AgentAction actionOf(ActionKind kind, std::uint64_t seq) {
    AgentAction a;
    a.kind = kind;
    a.tick = tickFromNanos(static_cast<std::int64_t>(seq) * 10'000'000 + 123);
    a.seq = seq;
    a.slot = static_cast<std::uint8_t>(seq % k_inventory_slot_count);
    a.first_projectile_id = (std::uint64_t{7} << 32) | seq;
    a.basis.origin = pointAt(-1234, 5678, -90);
    a.basis.aim_target = pointAt(1'000'000, -2'000'000, 3);
    a.basis.shooter_velocity =
        Vec3<ExactSpeed>{-12'345 * (mm / s), 0 * (mm / s), 67'890 * (mm / s)};
    a.basis.yaw = static_cast<std::uint16_t>(0xFFFF - seq);
    a.basis.pitch = static_cast<std::int16_t>(seq % 2 == 0 ? k_pitch_quarter_turn_units
                                                           : -k_pitch_quarter_turn_units);
    a.thrust = {static_cast<std::int8_t>(-1), 0, 1};
    return a;
}

void expectSameAction(AgentAction const& a, AgentAction const& b) {
    EXPECT_EQ(a.kind, b.kind);
    EXPECT_EQ(a.tick, b.tick);
    EXPECT_EQ(a.seq, b.seq);
    EXPECT_EQ(a.slot, b.slot);
    EXPECT_EQ(a.first_projectile_id, b.first_projectile_id);
    EXPECT_EQ(a.basis.origin.x, b.basis.origin.x);
    EXPECT_EQ(a.basis.origin.y, b.basis.origin.y);
    EXPECT_EQ(a.basis.origin.z, b.basis.origin.z);
    EXPECT_EQ(a.basis.aim_target.x, b.basis.aim_target.x);
    EXPECT_EQ(a.basis.aim_target.y, b.basis.aim_target.y);
    EXPECT_EQ(a.basis.aim_target.z, b.basis.aim_target.z);
    EXPECT_EQ(a.basis.shooter_velocity.x, b.basis.shooter_velocity.x);
    EXPECT_EQ(a.basis.shooter_velocity.y, b.basis.shooter_velocity.y);
    EXPECT_EQ(a.basis.shooter_velocity.z, b.basis.shooter_velocity.z);
    EXPECT_EQ(a.basis.yaw, b.basis.yaw);
    EXPECT_EQ(a.basis.pitch, b.basis.pitch);
    EXPECT_EQ(a.thrust, b.thrust);
}

// --- k_actions ---

TEST(ActionsCodecTest, OneActionOfEveryKindRoundTrips) {
    for (std::size_t k = 0; k < k_action_kind_count; ++k) {
        std::vector<AgentAction> const in{actionOf(static_cast<ActionKind>(k), k + 1)};
        std::vector<std::byte> const dg = encodeActions(in);
        EXPECT_EQ(messageType(dg), MessageType::k_actions);
        std::vector<AgentAction> const out = decodeActions(dg);
        ASSERT_EQ(out.size(), 1U);
        expectSameAction(out[0], in[0]);
    }
}

TEST(ActionsCodecTest, AFullMessageRoundTripsInOrder) {
    std::vector<AgentAction> in;
    for (std::size_t i = 0; i < k_max_actions_per_message; ++i) {
        in.push_back(actionOf(static_cast<ActionKind>(i % k_action_kind_count), i + 1));
    }
    std::vector<AgentAction> const out = decodeActions(encodeActions(in));
    ASSERT_EQ(out.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) expectSameAction(out[i], in[i]);
}

TEST(ActionsCodecTest, TrailingBytesAreIgnored) {
    std::vector<std::byte> dg = encodeActions({actionOf(ActionKind::k_fire, 3)});
    dg.push_back(std::byte{0xAB});
    EXPECT_EQ(decodeActions(dg).size(), 1U);
}

TEST(ActionsCodecTest, DecodeRejectsAWrongTag) {
    std::vector<std::byte> dg = encodeActions({actionOf(ActionKind::k_fire, 3)});
    dg[0] = static_cast<std::byte>(MessageType::k_action_verdicts);
    EXPECT_THROW((void)decodeActions(dg), std::runtime_error);
}

TEST(ActionsCodecTest, DecodeRejectsEveryTruncation) {
    std::vector<std::byte> const dg = encodeActions({actionOf(ActionKind::k_dash, 3)});
    ASSERT_EQ(dg.size(), k_header + k_action_bytes);
    for (std::size_t n = 0; n < dg.size(); ++n) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)decodeActions(cut), std::runtime_error) << n << " bytes";
    }
}

TEST(ActionsCodecTest, DecodeRejectsACountOfZeroOrAboveTheCap) {
    std::vector<std::byte> zero = encodeActions({actionOf(ActionKind::k_fire, 3)});
    zero[1] = std::byte{0};
    EXPECT_THROW((void)decodeActions(zero), std::runtime_error);

    std::vector<AgentAction> full;
    for (std::size_t i = 0; i <= k_max_actions_per_message; ++i) {
        full.push_back(actionOf(ActionKind::k_jump, i + 1));
    }
    // Encode the cap, then append one more well-formed row and bump the count past the cap.
    std::vector<AgentAction> const at_cap(full.begin(), full.end() - 1);
    std::vector<std::byte> over = encodeActions(at_cap);
    std::vector<std::byte> const one = encodeActions({full.back()});
    over.insert(over.end(), one.begin() + k_header, one.end());
    over[1] = static_cast<std::byte>(k_max_actions_per_message + 1);
    EXPECT_THROW((void)decodeActions(over), std::runtime_error);
}

std::vector<std::byte> oneActionWith(std::size_t offset, std::byte value) {
    std::vector<std::byte> dg = encodeActions({actionOf(ActionKind::k_fire, 3)});
    dg[k_header + offset] = value;
    return dg;
}

TEST(ActionsCodecTest, DecodeRejectsAKindAtOrPastTheCount) {
    EXPECT_NO_THROW((void)decodeActions(
        oneActionWith(k_action_kind_at, static_cast<std::byte>(k_action_kind_count - 1))));
    EXPECT_THROW((void)decodeActions(
                     oneActionWith(k_action_kind_at, static_cast<std::byte>(k_action_kind_count))),
                 std::runtime_error);
}

TEST(ActionsCodecTest, DecodeRejectsASeqOfZero) {
    std::vector<std::byte> dg = encodeActions({actionOf(ActionKind::k_fire, 3)});
    for (std::size_t i = 0; i < 8; ++i) dg[k_header + k_action_seq_at + i] = std::byte{0};
    EXPECT_THROW((void)decodeActions(dg), std::runtime_error);
}

TEST(ActionsCodecTest, DecodeRejectsASlotAtOrPastTheSlotCount) {
    EXPECT_NO_THROW((void)decodeActions(
        oneActionWith(k_action_slot_at, static_cast<std::byte>(k_inventory_slot_count - 1))));
    EXPECT_THROW((void)decodeActions(oneActionWith(k_action_slot_at,
                                                   static_cast<std::byte>(k_inventory_slot_count))),
                 std::runtime_error);
}

TEST(ActionsCodecTest, DecodeRejectsAThrustComponentOutsideMinusOneToOne) {
    for (std::size_t c = 0; c < 3; ++c) {
        EXPECT_THROW((void)decodeActions(oneActionWith(k_action_thrust_at + c, std::byte{2})),
                     std::runtime_error)
            << "component " << c;
        EXPECT_THROW((void)decodeActions(oneActionWith(k_action_thrust_at + c, std::byte{0xFE})),
                     std::runtime_error)
            << "component " << c << " = -2";
    }
}

// origin and aim_target components: +-k_max_wire_coordinate_mm decodes, one beyond throws;
// shooter_velocity the same against k_max_wire_speed_mm_s. Forged by encoding the value.
TEST(ActionsCodecTest, DecodeBoundsEveryBasisPointAndVelocityComponent) {
    enum class Field { k_origin, k_aim_target, k_shooter_velocity };
    for (Field const field : {Field::k_origin, Field::k_aim_target, Field::k_shooter_velocity}) {
        std::int64_t const bound =
            field == Field::k_shooter_velocity ? k_max_wire_speed_mm_s : k_max_wire_coordinate_mm;
        for (int axis = 0; axis < 3; ++axis) {
            for (std::int64_t const sign : {std::int64_t{1}, std::int64_t{-1}}) {
                auto const encode_with = [&](std::int64_t v) {
                    AgentAction a = actionOf(ActionKind::k_fire, 4);
                    if (field == Field::k_shooter_velocity) {
                        auto& c = axis == 0   ? a.basis.shooter_velocity.x
                                  : axis == 1 ? a.basis.shooter_velocity.y
                                              : a.basis.shooter_velocity.z;
                        c = v * (mm / s);
                    } else {
                        Vec3Point<ExactLength>& p =
                            field == Field::k_origin ? a.basis.origin : a.basis.aim_target;
                        (axis == 0 ? p.x : axis == 1 ? p.y : p.z) = v * mm;
                    }
                    return encodeActions({a});
                };
                EXPECT_NO_THROW((void)decodeActions(encode_with(sign * bound)))
                    << static_cast<int>(field) << " axis " << axis << " sign " << sign;
                EXPECT_THROW((void)decodeActions(encode_with(sign * (bound + 1))),
                             std::runtime_error)
                    << static_cast<int>(field) << " axis " << axis << " sign " << sign;
            }
        }
    }
}

TEST(ActionsCodecTest, DecodeRejectsABasisPitchOutsideAQuarterTurn) {
    auto with_pitch = [](std::int16_t pitch) {
        std::vector<std::byte> dg = encodeActions({actionOf(ActionKind::k_fire, 3)});
        auto const bits = static_cast<std::uint16_t>(pitch);
        dg[k_header + k_action_pitch_at] = static_cast<std::byte>(bits & 0xFF);
        dg[k_header + k_action_pitch_at + 1] = static_cast<std::byte>(bits >> 8);
        return dg;
    };
    EXPECT_NO_THROW((void)decodeActions(with_pitch(k_pitch_quarter_turn_units)));
    EXPECT_NO_THROW((void)decodeActions(with_pitch(-k_pitch_quarter_turn_units)));
    EXPECT_THROW((void)decodeActions(with_pitch(k_pitch_quarter_turn_units + 1)),
                 std::runtime_error);
    EXPECT_THROW((void)decodeActions(with_pitch(-k_pitch_quarter_turn_units - 1)),
                 std::runtime_error);
}

// --- k_action_verdicts ---

std::vector<ActionVerdict> verdicts(std::size_t n) {
    std::vector<ActionVerdict> out;
    for (std::size_t i = 0; i < n; ++i) {
        ActionVerdict v;
        v.seq = 1000 + i;
        v.kind = static_cast<VerdictKind>(i % k_verdict_kind_count);
        v.applied_at = tickFromNanos(static_cast<std::int64_t>(i) * 10'000'000);
        v.reason = static_cast<ActionRejectReason>(i % k_action_reject_reason_count);
        out.push_back(v);
    }
    return out;
}

TEST(ActionVerdictsCodecTest, RoundTripsZeroOneAndTwoHundredFiftyFiveVerdicts) {
    for (std::size_t const n : {std::size_t{0}, std::size_t{1}, std::size_t{255}}) {
        std::vector<ActionVerdict> const in = verdicts(n);
        std::vector<std::byte> const dg = encodeActionVerdicts(in);
        EXPECT_EQ(messageType(dg), MessageType::k_action_verdicts);
        std::vector<ActionVerdict> const out = decodeActionVerdicts(dg);
        ASSERT_EQ(out.size(), n);
        for (std::size_t i = 0; i < n; ++i) {
            EXPECT_EQ(out[i].seq, in[i].seq);
            EXPECT_EQ(out[i].kind, in[i].kind);
            EXPECT_EQ(out[i].applied_at, in[i].applied_at);
            EXPECT_EQ(out[i].reason, in[i].reason);
        }
    }
}

TEST(ActionVerdictsCodecTest, DecodeRejectsAWrongTagAndEveryTruncation) {
    std::vector<std::byte> const dg = encodeActionVerdicts(verdicts(1));
    ASSERT_EQ(dg.size(), k_header + k_verdict_bytes);
    std::vector<std::byte> wrong = dg;
    wrong[0] = static_cast<std::byte>(MessageType::k_actions);
    EXPECT_THROW((void)decodeActionVerdicts(wrong), std::runtime_error);
    for (std::size_t n = 0; n < dg.size(); ++n) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)decodeActionVerdicts(cut), std::runtime_error) << n << " bytes";
    }
}

TEST(ActionVerdictsCodecTest, DecodeRejectsAnOutOfRangeKindOrReasonByte) {
    std::vector<std::byte> bad_kind = encodeActionVerdicts(verdicts(1));
    bad_kind[k_header + k_verdict_kind_at] = static_cast<std::byte>(k_verdict_kind_count);
    EXPECT_THROW((void)decodeActionVerdicts(bad_kind), std::runtime_error);
    std::vector<std::byte> bad_reason = encodeActionVerdicts(verdicts(1));
    bad_reason[k_header + k_verdict_reason_at] =
        static_cast<std::byte>(k_action_reject_reason_count);
    EXPECT_THROW((void)decodeActionVerdicts(bad_reason), std::runtime_error);
}

// --- k_welcome's map generation ---

TEST(WelcomeCodecTest, TheMapGenerationAndAgentIdRoundTrip) {
    WorldState world;
    world.tick = tickFromNanos(30'000'000);
    for (std::uint32_t const generation : {0U, 3U, 0xFFFF'FFFFU}) {
        std::vector<std::byte> const dg = encodeWelcome(42, world, generation);
        EXPECT_EQ(decodeWelcomeMapGeneration(dg), generation);
        EXPECT_EQ(decodeWelcomeAgentId(dg), 42U);
        EXPECT_EQ(decodeWelcomeWorld(dg).tick, world.tick);
    }
    std::vector<std::byte> cut = encodeWelcome(42, world, 3);
    cut.resize(1 + 8 + 2);
    EXPECT_THROW((void)decodeWelcomeMapGeneration(cut), std::runtime_error);
}

// --- k_agent_loadouts ---

std::vector<AgentLoadoutEntryData> loadoutRows(std::size_t n) {
    std::vector<AgentLoadoutEntryData> out;
    auto const count = static_cast<std::size_t>(toUnderlying(WeaponType::k_count));
    for (std::size_t i = 0; i < n; ++i) {
        AgentLoadoutEntryData row;
        row.agent_id = (std::uint64_t{1} << 40) + i;
        for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
            row.loadout.weapons[s] = static_cast<WeaponType>((i * 7 + s * 3) % count);
        }
        out.push_back(row);
    }
    return out;
}

TEST(AgentLoadoutsCodecTest, RoundTripsZeroOneAndTwoHundredFiftyFiveRows) {
    for (std::size_t const n : {std::size_t{0}, std::size_t{1}, std::size_t{255}}) {
        std::vector<AgentLoadoutEntryData> const in = loadoutRows(n);
        std::vector<std::byte> const dg = encodeAgentLoadouts(in);
        EXPECT_EQ(messageType(dg), MessageType::k_agent_loadouts);
        std::vector<AgentLoadoutEntryData> const out = decodeAgentLoadouts(dg);
        ASSERT_EQ(out.size(), n);
        for (std::size_t i = 0; i < n; ++i) {
            EXPECT_EQ(out[i].agent_id, in[i].agent_id);
            EXPECT_EQ(out[i].loadout.weapons, in[i].loadout.weapons);
        }
    }
}

TEST(AgentLoadoutsCodecTest, DecodeRejectsAWrongTagAndEveryTruncation) {
    std::vector<std::byte> const dg = encodeAgentLoadouts(loadoutRows(1));
    ASSERT_EQ(dg.size(), k_header + k_loadout_bytes);
    std::vector<std::byte> wrong = dg;
    wrong[0] = static_cast<std::byte>(MessageType::k_actions);
    EXPECT_THROW((void)decodeAgentLoadouts(wrong), std::runtime_error);
    for (std::size_t n = 0; n < dg.size(); ++n) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)decodeAgentLoadouts(cut), std::runtime_error) << n << " bytes";
    }
}

TEST(AgentLoadoutsCodecTest, DecodeRejectsAWeaponByteAtOrPastTheWeaponCount) {
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        std::vector<std::byte> dg = encodeAgentLoadouts(loadoutRows(1));
        dg[k_header + 8 + s] = static_cast<std::byte>(toUnderlying(WeaponType::k_count));
        EXPECT_THROW((void)decodeAgentLoadouts(dg), std::runtime_error) << "slot " << s;
    }
}

}  // namespace
}  // namespace unbound
