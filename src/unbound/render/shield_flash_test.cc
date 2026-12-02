/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/shield_flash.hpp"

#include <gtest/gtest.h>

#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound::render {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = suit::describe(state.spawn.suit_type).grenades;
    return state;
}

// The tick every sample below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

// --- shieldFlashAlpha ---

TEST(ShieldFlashAlphaTest, UnsetLastShieldBlockIsZero) {
    PlayerState state = freshAgent();
    AgentPresentation presentation;
    presentation.last_shield_block = std::nullopt;
    EXPECT_EQ(shieldFlashAlpha(state, presentation, k_now), 0.0f);
}

TEST(ShieldFlashAlphaTest, AgeZeroIsPeak) {
    PlayerState state = freshAgent();
    AgentPresentation presentation;
    presentation.last_shield_block = k_now;
    EXPECT_FLOAT_EQ(shieldFlashAlpha(state, presentation, k_now), k_shield_flash_peak_alpha);
}

TEST(ShieldFlashAlphaTest, StrictlyDecreasesAcrossThreeAges) {
    PlayerState youngest = freshAgent();
    AgentPresentation youngest_presentation;
    youngest_presentation.last_shield_block =
        tickFromNanos(1'000'000'000 - toNanos(k_shield_flash_duration_ns) / 6);

    PlayerState middle = youngest;
    AgentPresentation middle_presentation;
    middle_presentation.last_shield_block =
        tickFromNanos(1'000'000'000 - toNanos(k_shield_flash_duration_ns) / 3);

    PlayerState oldest = youngest;
    AgentPresentation oldest_presentation;
    oldest_presentation.last_shield_block =
        tickFromNanos(1'000'000'000 - toNanos(k_shield_flash_duration_ns) / 2);

    float const youngest_alpha = shieldFlashAlpha(youngest, youngest_presentation, k_now);
    float const middle_alpha = shieldFlashAlpha(middle, middle_presentation, k_now);
    float const oldest_alpha = shieldFlashAlpha(oldest, oldest_presentation, k_now);

    EXPECT_GT(youngest_alpha, middle_alpha);
    EXPECT_GT(middle_alpha, oldest_alpha);
    EXPECT_GT(oldest_alpha, 0.0f);
    EXPECT_LT(youngest_alpha, k_shield_flash_peak_alpha);
}

TEST(ShieldFlashAlphaTest, ExactlyDurationIsZero) {
    PlayerState state = freshAgent();
    AgentPresentation presentation;
    presentation.last_shield_block =
        tickFromNanos(1'000'000'000 - toNanos(k_shield_flash_duration_ns));
    EXPECT_EQ(shieldFlashAlpha(state, presentation, k_now), 0.0f);
}

TEST(ShieldFlashAlphaTest, BeyondDurationIsZero) {
    PlayerState state = freshAgent();
    AgentPresentation presentation;
    presentation.last_shield_block =
        tickFromNanos(1'000'000'000 - toNanos(k_shield_flash_duration_ns) * 2);
    EXPECT_EQ(shieldFlashAlpha(state, presentation, k_now), 0.0f);
}

TEST(ShieldFlashAlphaTest, DeadAgentIsZeroEvenAtAgeZero) {
    PlayerState state = freshAgent();
    AgentPresentation presentation;
    presentation.last_shield_block = k_now;
    state.live.vitals.armor = 0;
    EXPECT_EQ(shieldFlashAlpha(state, presentation, k_now), 0.0f);
}

TEST(ShieldFlashAlphaTest, LastShieldBlockLaterThanTimestampCountsAsAgeZero) {
    PlayerState state = freshAgent();
    AgentPresentation presentation;
    presentation.last_shield_block = tickFromNanos(1'000'000'000 + 50'000'000);
    EXPECT_FLOAT_EQ(shieldFlashAlpha(state, presentation, k_now), k_shield_flash_peak_alpha);
}

// Every sampled age within the flash's own window must stay within the documented bound
// [0, k_shield_flash_peak_alpha] -- not just the two named endpoints above.
TEST(ShieldFlashAlphaTest, BoundedByZeroAndPeakAcrossTheWholeWindow) {
    PlayerState state = freshAgent();
    std::int64_t const duration_ns = toNanos(k_shield_flash_duration_ns);
    for (std::int64_t age_ns = 0; age_ns < duration_ns; age_ns += duration_ns / 20) {
        AgentPresentation presentation;
        presentation.last_shield_block = tickFromNanos(1'000'000'000 - age_ns);
        float const alpha = shieldFlashAlpha(state, presentation, k_now);
        EXPECT_GE(alpha, 0.0f) << "age_ns=" << age_ns;
        EXPECT_LE(alpha, k_shield_flash_peak_alpha) << "age_ns=" << age_ns;
    }
}

}  // namespace
}  // namespace unbound::render
