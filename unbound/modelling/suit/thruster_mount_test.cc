#include "unbound/modelling/suit/thruster_mount.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <span>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// PLAN-compact-pods: the mount kind per role and the rule the pasted pan and strut rows keep.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

ThrusterMountRow const& rowOf(suit::SuitType suit) {
    return k_thruster_mount_rows[static_cast<std::size_t>(suit)];
}

std::size_t pairCount(suit::SuitType suit) { return suitThrusters(suit).size() / 2; }

ThrusterRole pairRole(suit::SuitType suit, std::size_t q) {
    return suitThrusters(suit)[(2 * q) + 1].role;
}

/// \brief The first pair of `suit` whose kind is `kind` (and, when given, whose role is `role`).
std::optional<std::size_t> findPair(suit::SuitType suit, ThrusterMountKind kind,
                                    std::optional<ThrusterRole> role = std::nullopt) {
    for (std::size_t q = 0; q < pairCount(suit); ++q) {
        if (thrusterMountKind(pairRole(suit, q)) != kind) continue;
        if (role && pairRole(suit, q) != *role) continue;
        return q;
    }
    return std::nullopt;
}

TEST(ThrusterMountKindTest, ShoulderAndHipAreYokedEveryOtherRoleIsPanOnly) {
    EXPECT_EQ(thrusterMountKind(ThrusterRole::k_shoulder), ThrusterMountKind::k_yoked);
    EXPECT_EQ(thrusterMountKind(ThrusterRole::k_hip), ThrusterMountKind::k_yoked);
    for (ThrusterRole const role :
         {ThrusterRole::k_main_lower, ThrusterRole::k_main_upper, ThrusterRole::k_main_lower_outer,
          ThrusterRole::k_main_upper_outer, ThrusterRole::k_ankle_outer,
          ThrusterRole::k_ankle_inner}) {
        EXPECT_EQ(thrusterMountKind(role), ThrusterMountKind::k_pan_only) << static_cast<int>(role);
    }
}

TEST(ThrusterMountRowHoldsTest, ThePastedRowsHold) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_TRUE(thrusterMountRowHolds(rowOf(suit), suit)) << suit::name(suit);
    }
}

TEST(ThrusterMountRowHoldsTest, AllZeroRowHoldsOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_TRUE(thrusterMountRowHolds(ThrusterMountRow{}, suit)) << suit::name(suit);
    }
}

TEST(ThrusterMountRowHoldsTest, AYokedPairWithAPanFails) {
    for (suit::SuitType const suit : k_suits) {
        std::optional<std::size_t> const q = findPair(suit, ThrusterMountKind::k_yoked);
        ASSERT_TRUE(q.has_value()) << suit::name(suit);
        ThrusterMountRow row = rowOf(suit);
        row.pan_deg[*q] = k_pan_min_deg;
        EXPECT_FALSE(thrusterMountRowHolds(row, suit)) << suit::name(suit);
    }
}

TEST(ThrusterMountRowHoldsTest, PanOnlyEntriesHoldAtZeroAndInsideTheRangeOnly) {
    for (suit::SuitType const suit : k_suits) {
        std::optional<std::size_t> const q = findPair(suit, ThrusterMountKind::k_pan_only);
        ASSERT_TRUE(q.has_value()) << suit::name(suit);
        ThrusterMountRow row = rowOf(suit);
        for (U8 const deg : {U8{0}, k_pan_min_deg, k_pan_max_deg}) {
            row.pan_deg[*q] = deg;
            EXPECT_TRUE(thrusterMountRowHolds(row, suit)) << suit::name(suit) << " " << int{deg};
        }
        for (U8 const deg : {U8{1}, static_cast<U8>(k_pan_min_deg - 1),
                             static_cast<U8>(k_pan_max_deg + 1), U8{255}}) {
            row.pan_deg[*q] = deg;
            EXPECT_FALSE(thrusterMountRowHolds(row, suit)) << suit::name(suit) << " " << int{deg};
        }
    }
}

TEST(ThrusterMountRowHoldsTest, ANonZeroEntryPastThePairCountFails) {
    for (suit::SuitType const suit : k_suits) {
        std::size_t const pairs = pairCount(suit);
        if (pairs >= k_max_thruster_pairs) continue;
        ThrusterMountRow pan = rowOf(suit);
        pan.pan_deg[pairs] = k_pan_min_deg;
        EXPECT_FALSE(thrusterMountRowHolds(pan, suit)) << suit::name(suit);
        ThrusterMountRow strut = rowOf(suit);
        strut.strut_deg[k_max_thruster_pairs - 1] = 1;
        EXPECT_FALSE(thrusterMountRowHolds(strut, suit)) << suit::name(suit);
    }
}

TEST(ThrusterMountRowHoldsTest, AShoulderStrutHoldsUpToItsMaximumOnly) {
    for (suit::SuitType const suit : k_suits) {
        std::optional<std::size_t> const q =
            findPair(suit, ThrusterMountKind::k_yoked, ThrusterRole::k_shoulder);
        if (!q) continue;
        ThrusterMountRow row = rowOf(suit);
        row.strut_deg[*q] = k_shoulder_strut_max_deg;
        EXPECT_TRUE(thrusterMountRowHolds(row, suit)) << suit::name(suit);
        row.strut_deg[*q] = 0;
        EXPECT_TRUE(thrusterMountRowHolds(row, suit)) << suit::name(suit);
        row.strut_deg[*q] = static_cast<U8>(k_shoulder_strut_max_deg + 1);
        EXPECT_FALSE(thrusterMountRowHolds(row, suit)) << suit::name(suit);
    }
}

TEST(ThrusterMountRowHoldsTest, AStrutAngleOnANonShoulderPairFails) {
    for (suit::SuitType const suit : k_suits) {
        for (std::size_t q = 0; q < pairCount(suit); ++q) {
            if (pairRole(suit, q) == ThrusterRole::k_shoulder) continue;
            ThrusterMountRow row = rowOf(suit);
            row.strut_deg[q] = 1;
            EXPECT_FALSE(thrusterMountRowHolds(row, suit)) << suit::name(suit) << " pair " << q;
        }
    }
}

}  // namespace
}  // namespace unbound
