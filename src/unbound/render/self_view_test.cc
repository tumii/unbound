/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/self_view.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

#include "src/unbound/render/suit_model.hpp"

namespace unbound::render {
namespace {

constexpr std::array<SelfView, 4> k_levels = {SelfView::k_none, SelfView::k_low, SelfView::k_med,
                                              SelfView::k_high};
constexpr std::array<SuitModel, 3> k_models = {SuitModel::k_body, SuitModel::k_capsule,
                                               SuitModel::k_mesh};

TEST(SelfViewTokenTest, EachTokenMapsToItsLevelAndBack) {
    constexpr std::array<std::string_view, 4> k_tokens = {"none", "low", "med", "high"};
    for (std::size_t i = 0; i < k_levels.size(); ++i) {
        EXPECT_EQ(selfViewFromToken(k_tokens[i]), k_levels[i]) << k_tokens[i];
        EXPECT_EQ(selfViewToken(k_levels[i]), k_tokens[i]);
        EXPECT_EQ(selfViewFromToken(selfViewToken(k_levels[i])), k_levels[i]);
    }
}

TEST(SelfViewTokenTest, AnyOtherSpellingIsRejected) {
    for (std::string_view const token : {"", "Med", " med", "med ", "medium", "mid", "full"}) {
        EXPECT_EQ(selfViewFromToken(token), std::nullopt) << "'" << token << "'";
    }
}

TEST(SelfViewTokenTest, AnOutOfRangeLevelSpellsMed) {
    EXPECT_EQ(selfViewToken(static_cast<SelfView>(200)), "med");
}

TEST(SelfViewDrawsTest, NoneMakesNoDrawsForEveryModel) {
    for (SuitModel const model : k_models) {
        SelfViewDraws const d = selfViewDraws(SelfView::k_none, model);
        EXPECT_FALSE(d.held_items || d.arms || d.body || d.body_effects);
    }
}

TEST(SelfViewDrawsTest, HeldItemsAtEveryLevelButNone) {
    for (SuitModel const model : k_models) {
        for (SelfView const view : k_levels) {
            EXPECT_EQ(selfViewDraws(view, model).held_items, view != SelfView::k_none);
        }
    }
}

TEST(SelfViewDrawsTest, ArmsOnlyAtMedAndNeverForTheCapsule) {
    for (SuitModel const model : k_models) {
        for (SelfView const view : k_levels) {
            EXPECT_EQ(selfViewDraws(view, model).arms,
                      view == SelfView::k_med && model != SuitModel::k_capsule);
        }
    }
}

TEST(SelfViewDrawsTest, BodyOnlyAtHighAndNeverForTheCapsule) {
    for (SuitModel const model : k_models) {
        for (SelfView const view : k_levels) {
            EXPECT_EQ(selfViewDraws(view, model).body,
                      view == SelfView::k_high && model != SuitModel::k_capsule);
        }
    }
}

TEST(SelfViewDrawsTest, BodyEffectsOnlyAtHighForEveryModel) {
    for (SuitModel const model : k_models) {
        for (SelfView const view : k_levels) {
            EXPECT_EQ(selfViewDraws(view, model).body_effects, view == SelfView::k_high);
        }
    }
}

TEST(SelfViewDrawsTest, ArmsAndBodyAreNeverBothDrawn) {
    for (SuitModel const model : k_models) {
        for (SelfView const view : k_levels) {
            SelfViewDraws const d = selfViewDraws(view, model);
            EXPECT_FALSE(d.arms && d.body);
        }
    }
}

// Every group but `arms` stays on at every higher level; `arms` gives way to `body` at high.
TEST(SelfViewDrawsTest, AHigherLevelKeepsEveryGroupAndHighReplacesArmsByBody) {
    for (SuitModel const model : k_models) {
        for (std::size_t lo = 0; lo < k_levels.size(); ++lo) {
            SelfViewDraws const a = selfViewDraws(k_levels[lo], model);
            for (std::size_t hi = lo + 1; hi < k_levels.size(); ++hi) {
                SelfViewDraws const b = selfViewDraws(k_levels[hi], model);
                if (a.held_items) EXPECT_TRUE(b.held_items);
                if (a.body) EXPECT_TRUE(b.body);
                if (a.body_effects) EXPECT_TRUE(b.body_effects);
                if (a.arms) EXPECT_TRUE(b.arms || b.body);
            }
        }
    }
}

TEST(SelfViewDrawsTest, AnOutOfRangeLevelDrawsAsMed) {
    for (SuitModel const model : k_models) {
        SelfViewDraws const got = selfViewDraws(static_cast<SelfView>(200), model);
        SelfViewDraws const med = selfViewDraws(SelfView::k_med, model);
        EXPECT_EQ(got.held_items, med.held_items);
        EXPECT_EQ(got.arms, med.arms);
        EXPECT_EQ(got.body, med.body);
        EXPECT_EQ(got.body_effects, med.body_effects);
    }
}

}  // namespace
}  // namespace unbound::render
