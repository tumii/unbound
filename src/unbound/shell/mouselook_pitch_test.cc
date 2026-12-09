/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/mouselook_pitch.hpp"

#include "gtest/gtest.h"
#include "src/unbound/render/renderer_api.hpp"

namespace unbound::app {

using namespace unbound::render;
namespace {

TEST(PitchLimitForViewTest, FirstPersonIsNearVertical) {
    EXPECT_DOUBLE_EQ(pitchLimitForView(unbound::ViewMode::k_first), k_first_pitch_limit);
    EXPECT_GT(pitchLimitForView(unbound::ViewMode::k_first), k_third_pitch_limit);
}

TEST(PitchLimitForViewTest, ThirdPersonIsTighterCameraTiltClamp) {
    EXPECT_DOUBLE_EQ(pitchLimitForView(unbound::ViewMode::k_third), k_third_pitch_limit);
}

TEST(PitchLimitForViewTest, SideDefaultsToThirdPersonBound) {
    // k_side never drives a mouselook camera; the function stays total.
    EXPECT_DOUBLE_EQ(pitchLimitForView(unbound::ViewMode::k_side), k_third_pitch_limit);
}

TEST(ClampMouselookPitchTest, WithinBoundIsUnchanged) {
    EXPECT_DOUBLE_EQ(clampMouselookPitch(0.5, unbound::ViewMode::k_first), 0.5);
    EXPECT_DOUBLE_EQ(clampMouselookPitch(-0.5, unbound::ViewMode::k_third), -0.5);
}

TEST(ClampMouselookPitchTest, FirstPersonAllowsNearVerticalPitch) {
    // A steep look (85 deg) that would be clamped away in third-person must
    // survive untouched in first-person -- this is the bug under test.
    double const steep_pitch = 1.4835;  // ~85 deg
    EXPECT_DOUBLE_EQ(clampMouselookPitch(steep_pitch, unbound::ViewMode::k_first), steep_pitch);
}

TEST(ClampMouselookPitchTest, ThirdPersonClampsSteepFirstPersonPitchOnTransition) {
    // Simulates toggling third<->first while pitched steeply: the retained
    // pitch must be pulled back inside third-person's tighter bound.
    double const steep_pitch = 1.4835;  // ~85 deg, valid in first-person
    double const reclamped = clampMouselookPitch(steep_pitch, unbound::ViewMode::k_third);
    EXPECT_DOUBLE_EQ(reclamped, k_third_pitch_limit);
}

TEST(ClampMouselookPitchTest, NegativePitchClampsSymmetrically) {
    double const steep_pitch = -1.4835;
    EXPECT_DOUBLE_EQ(clampMouselookPitch(steep_pitch, unbound::ViewMode::k_third),
                     -k_third_pitch_limit);
}

}  // namespace
}  // namespace unbound::app
