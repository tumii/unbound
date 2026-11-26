// Test contract of the tube search: a slot score's terms and total, the row score as the sum of
// its slots, and the slot and row refinements (zero budget returns the seed, a full one improves
// on it without leaving the slot's swing anchor). Values of weights, steps and anchors are not
// checked.

#include "tools/arm_layout/tube_search.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/render/thruster_trunk.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::tools {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::array k_slots{StowSlot::k_small, StowSlot::k_medium};

TubeSuitRow const& shipped(suit::SuitType suit) {
    return k_tube_rows[static_cast<std::size_t>(suit)];
}

bool engaged(TubeSuitRow const& row, StowSlot slot) {
    return row.slots[static_cast<std::size_t>(slot)].has_value();
}

std::vector<TubeObstacleSphere> restTrunks(suit::SuitType suit) {
    return render::trunkObstacles(render::restThrusterTrunks(suit));
}

TubeSlotScore score(suit::SuitType suit, StowSlot slot, TubeSuitRow const& row,
                    std::span<TubeObstacleSphere const> trunks) {
    return tubeSlotScore(suit, slot, row, k_tube_search_sample_mm, trunks);
}

// Every row field but `slot`'s swing anchor equal.
void expectSameButSwingAnchor(TubeSuitRow const& a, TubeSuitRow const& b, StowSlot slot) {
    EXPECT_EQ(a.hand_over, b.hand_over);
    EXPECT_EQ(a.take_over, b.take_over);
    for (StowSlot const s : k_slots) {
        std::optional<TubeSlotRow> const& x = a.slots[static_cast<std::size_t>(s)];
        std::optional<TubeSlotRow> const& y = b.slots[static_cast<std::size_t>(s)];
        ASSERT_EQ(x.has_value(), y.has_value());
        if (!x.has_value()) continue;
        EXPECT_EQ(x->stow_right, y->stow_right);
        EXPECT_EQ(x->right_tube, y->right_tube);
        EXPECT_EQ(x->swing.forward, y->swing.forward);
        EXPECT_EQ(x->swing.up, y->swing.up);
        if (s != slot) EXPECT_EQ(x->swing.anchor, y->swing.anchor);
    }
}

// --- tubeSlotScore ---

TEST(TubeSlotScoreTest, EveryShippedSlotIsAdmissibleWithOrderedTermsAndTheWeightedTotal) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<TubeObstacleSphere> const trunks = restTrunks(suit);
        for (StowSlot const slot : k_slots) {
            if (!engaged(shipped(suit), slot)) continue;
            SCOPED_TRACE(testing::Message()
                         << static_cast<int>(suit) << " slot " << static_cast<int>(slot));
            TubeSlotScore const s = score(suit, slot, shipped(suit), trunks);
            EXPECT_EQ(s.hard, 0.0);
            EXPECT_GE(s.soft, 0.0);
            EXPECT_GE(s.comfort, s.soft);
            EXPECT_GT(s.length, 0.0);
            EXPECT_DOUBLE_EQ(s.total(), k_tube_hard_weight * s.hard + k_tube_soft_weight * s.soft +
                                            k_tube_comfort_weight * s.comfort + s.length);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(TubeSlotScoreTest, ASwingAnchorLeftOfTheStowsIsHardAndScoresWorse) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<TubeObstacleSphere> const trunks = restTrunks(suit);
        for (StowSlot const slot : k_slots) {
            if (!engaged(shipped(suit), slot)) continue;
            SCOPED_TRACE(testing::Message()
                         << static_cast<int>(suit) << " slot " << static_cast<int>(slot));
            TubeSuitRow row = shipped(suit);
            row.slots[static_cast<std::size_t>(slot)]->swing.anchor.right = 0 * mm;
            // The case's premise: every gun's stowed rear face lies at `right >= 0`, so the swing
            // at 0 is not right of it by 1 mm.
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                ASSERT_GE(tubeSwitchKeysOf(row, suit, slot, gun).stow.anchor.right, 0 * mm);
            }
            TubeSlotScore const bad = score(suit, slot, row, trunks);
            TubeSlotScore const good = score(suit, slot, shipped(suit), trunks);
            EXPECT_GT(bad.hard, 0.0);
            EXPECT_GT(bad.total(), good.total());
        }
    }
}

TEST(TubeSlotScoreTest, RemovingTheTrunksNeverAddsSoft) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<TubeObstacleSphere> const trunks = restTrunks(suit);
        for (StowSlot const slot : k_slots) {
            if (!engaged(shipped(suit), slot)) continue;
            SCOPED_TRACE(testing::Message()
                         << static_cast<int>(suit) << " slot " << static_cast<int>(slot));
            EXPECT_LE(score(suit, slot, shipped(suit), {}).soft,
                      score(suit, slot, shipped(suit), trunks).soft);
        }
    }
}

TEST(TubeSlotScoreTest, IsDeterministic) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::vector<TubeObstacleSphere> const trunks = restTrunks(suit);
    for (StowSlot const slot : k_slots) {
        TubeSlotScore const a = score(suit, slot, shipped(suit), trunks);
        TubeSlotScore const b = score(suit, slot, shipped(suit), trunks);
        EXPECT_EQ(a.hard, b.hard);
        EXPECT_EQ(a.soft, b.soft);
        EXPECT_EQ(a.comfort, b.comfort);
        EXPECT_EQ(a.length, b.length);
    }
}

// --- tubeRowScore ---

TEST(TubeRowScoreTest, IsTheSumOfTheEngagedSlotTotalsWithTheRestTrunks) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(static_cast<int>(suit));
        std::vector<TubeObstacleSphere> const trunks = restTrunks(suit);
        double sum = 0.0;
        for (StowSlot const slot : k_slots) {
            if (engaged(shipped(suit), slot))
                sum += score(suit, slot, shipped(suit), trunks).total();
        }
        EXPECT_DOUBLE_EQ(tubeRowScore(suit, shipped(suit), k_tube_search_sample_mm), sum);
    }
}

// --- refineTubeSlot ---

TEST(RefineTubeSlotTest, ZeroBudgetReturnsTheSeedWithItsScoreAndOneEvaluation) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    StowSlot const slot = StowSlot::k_medium;
    TubeSearchResult const r = refineTubeSlot(suit, slot, shipped(suit), 0.0);
    expectSameButSwingAnchor(r.row, shipped(suit), slot);
    EXPECT_EQ(r.row.slots[1]->swing.anchor, shipped(suit).slots[1]->swing.anchor);
    EXPECT_EQ(r.score, score(suit, slot, shipped(suit), restTrunks(suit)).total());
    EXPECT_EQ(r.evaluations, 1U);
    EXPECT_TRUE(r.budget_hit);
}

// A full refinement of the light small slot (about two minutes).
TEST(RefineTubeSlotTest, AFullBudgetImprovesOnTheSeedAndChangesOnlyTheSwingAnchor) {
    suit::SuitType const suit = suit::SuitType::k_light;
    StowSlot const slot = StowSlot::k_small;
    std::vector<TubeObstacleSphere> const trunks = restTrunks(suit);
    TubeSearchResult const r = refineTubeSlot(suit, slot, shipped(suit), k_tube_budget_s);
    EXPECT_FALSE(r.budget_hit);
    EXPECT_LE(r.score, score(suit, slot, shipped(suit), trunks).total());
    EXPECT_EQ(r.score, score(suit, slot, r.row, trunks).total());
    expectSameButSwingAnchor(r.row, shipped(suit), slot);
}

// --- refineTubeRow ---

TEST(RefineTubeRowTest, ZeroBudgetReturnsEverySeedWithOneEvaluationPerEngagedSlot) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        TubeSearchResult const r = refineTubeRow(suit, shipped(suit), 0.0);
        std::size_t slots = 0;
        for (StowSlot const slot : k_slots) {
            if (!engaged(shipped(suit), slot)) continue;
            ++slots;
            EXPECT_EQ(r.row.slots[static_cast<std::size_t>(slot)]->swing.anchor,
                      shipped(suit).slots[static_cast<std::size_t>(slot)]->swing.anchor);
        }
        expectSameButSwingAnchor(r.row, shipped(suit), StowSlot::k_small);
        EXPECT_TRUE(r.budget_hit);
        EXPECT_EQ(r.evaluations, slots);
    }
}

}  // namespace
}  // namespace unbound::tools
