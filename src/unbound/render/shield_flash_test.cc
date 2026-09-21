#include "src/unbound/render/shield_flash.hpp"

#include <gtest/gtest.h>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/state.hpp"

namespace unbound::render {
namespace {

// --- shieldFlashAlpha ---

TEST(ShieldFlashAlphaTest, UnsetLastShieldBlockIsZero) {
    PlayerState state;
    state.last_shield_block = std::nullopt;
    EXPECT_EQ(shieldFlashAlpha(state), 0.0f);
}

TEST(ShieldFlashAlphaTest, AgeZeroIsPeak) {
    PlayerState state;
    state.timestamp = tickFromNanos(1'000'000'000);
    state.last_shield_block = state.timestamp;
    EXPECT_FLOAT_EQ(shieldFlashAlpha(state), k_shield_flash_peak_alpha);
}

TEST(ShieldFlashAlphaTest, StrictlyDecreasesAcrossThreeAges) {
    PlayerState youngest;
    youngest.timestamp = tickFromNanos(1'000'000'000);
    youngest.last_shield_block =
        tickFromNanos(1'000'000'000 - toNanos(k_shield_flash_duration_ns) / 6);

    PlayerState middle = youngest;
    middle.last_shield_block =
        tickFromNanos(1'000'000'000 - toNanos(k_shield_flash_duration_ns) / 3);

    PlayerState oldest = youngest;
    oldest.last_shield_block =
        tickFromNanos(1'000'000'000 - toNanos(k_shield_flash_duration_ns) / 2);

    float const youngest_alpha = shieldFlashAlpha(youngest);
    float const middle_alpha = shieldFlashAlpha(middle);
    float const oldest_alpha = shieldFlashAlpha(oldest);

    EXPECT_GT(youngest_alpha, middle_alpha);
    EXPECT_GT(middle_alpha, oldest_alpha);
    EXPECT_GT(oldest_alpha, 0.0f);
    EXPECT_LT(youngest_alpha, k_shield_flash_peak_alpha);
}

TEST(ShieldFlashAlphaTest, ExactlyDurationIsZero) {
    PlayerState state;
    state.timestamp = tickFromNanos(1'000'000'000);
    state.last_shield_block = tickFromNanos(1'000'000'000 - toNanos(k_shield_flash_duration_ns));
    EXPECT_EQ(shieldFlashAlpha(state), 0.0f);
}

TEST(ShieldFlashAlphaTest, BeyondDurationIsZero) {
    PlayerState state;
    state.timestamp = tickFromNanos(1'000'000'000);
    state.last_shield_block =
        tickFromNanos(1'000'000'000 - toNanos(k_shield_flash_duration_ns) * 2);
    EXPECT_EQ(shieldFlashAlpha(state), 0.0f);
}

TEST(ShieldFlashAlphaTest, DeadAgentIsZeroEvenAtAgeZero) {
    PlayerState state;
    state.timestamp = tickFromNanos(1'000'000'000);
    state.last_shield_block = state.timestamp;
    state.armor = 0;
    EXPECT_EQ(shieldFlashAlpha(state), 0.0f);
}

TEST(ShieldFlashAlphaTest, LastShieldBlockLaterThanTimestampCountsAsAgeZero) {
    PlayerState state;
    state.timestamp = tickFromNanos(1'000'000'000);
    state.last_shield_block = tickFromNanos(1'000'000'000 + 50'000'000);
    EXPECT_FLOAT_EQ(shieldFlashAlpha(state), k_shield_flash_peak_alpha);
}

// Every sampled age within the flash's own window must stay within the documented bound
// [0, k_shield_flash_peak_alpha] -- not just the two named endpoints above.
TEST(ShieldFlashAlphaTest, BoundedByZeroAndPeakAcrossTheWholeWindow) {
    PlayerState state;
    state.timestamp = tickFromNanos(1'000'000'000);
    std::int64_t const duration_ns = toNanos(k_shield_flash_duration_ns);
    for (std::int64_t age_ns = 0; age_ns < duration_ns; age_ns += duration_ns / 20) {
        state.last_shield_block = tickFromNanos(1'000'000'000 - age_ns);
        float const alpha = shieldFlashAlpha(state);
        EXPECT_GE(alpha, 0.0f) << "age_ns=" << age_ns;
        EXPECT_LE(alpha, k_shield_flash_peak_alpha) << "age_ns=" << age_ns;
    }
}

}  // namespace
}  // namespace unbound::render
