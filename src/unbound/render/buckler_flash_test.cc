/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/buckler_flash.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound::render {
namespace {

// The tick every sample below is evaluated at.
constexpr std::int64_t k_now_ns = 2'000'000'000;
constexpr TickPoint k_now = tickFromNanos(k_now_ns);

std::int64_t blockNs() { return toNanos(k_buckler_flash_duration_ns); }
std::int64_t breakNs() { return toNanos(k_buckler_break_flash_duration_ns); }

AgentPresentation blockedAt(std::int64_t stamp_ns) {
    AgentPresentation presentation;
    presentation.last_buckler_block = tickFromNanos(stamp_ns);
    return presentation;
}

AgentPresentation brokeAt(std::int64_t stamp_ns) {
    AgentPresentation presentation;
    presentation.last_buckler_break = tickFromNanos(stamp_ns);
    return presentation;
}

// --- bucklerFlash ---

TEST(BucklerFlashTest, UnsetStampIsZero) {
    EXPECT_EQ(bucklerFlash(AgentPresentation{}, k_now), 0.0f);
}

TEST(BucklerFlashTest, AgeZeroIsOne) { EXPECT_EQ(bucklerFlash(blockedAt(k_now_ns), k_now), 1.0f); }

TEST(BucklerFlashTest, AStampAfterNowCountsAsAgeZero) {
    EXPECT_EQ(bucklerFlash(blockedAt(k_now_ns + 1), k_now), 1.0f);
    EXPECT_EQ(bucklerFlash(blockedAt(k_now_ns + 1'000'000'000), k_now), 1.0f);
}

TEST(BucklerFlashTest, FallsLinearlyAndStrictlyInsideTheWindow) {
    float previous = 1.0f;
    for (int quarter : {1, 2, 3}) {
        std::int64_t const age = blockNs() * quarter / 4;
        float const f = bucklerFlash(blockedAt(k_now_ns - age), k_now);
        EXPECT_NEAR(f, 1.0f - (static_cast<float>(quarter) / 4.0f), 1e-6) << quarter;
        EXPECT_LT(f, previous) << quarter;
        previous = f;
    }
}

TEST(BucklerFlashTest, BoundaryAtTheDuration) {
    EXPECT_GT(bucklerFlash(blockedAt(k_now_ns - (blockNs() - 1)), k_now), 0.0f);
    EXPECT_EQ(bucklerFlash(blockedAt(k_now_ns - blockNs()), k_now), 0.0f);
    EXPECT_EQ(bucklerFlash(blockedAt(k_now_ns - (blockNs() + 1)), k_now), 0.0f);
    EXPECT_EQ(bucklerFlash(blockedAt(k_now_ns - (2 * blockNs())), k_now), 0.0f);
}

TEST(BucklerFlashTest, ALaterStampRestartsAtOne) {
    AgentPresentation presentation = blockedAt(k_now_ns - (blockNs() / 2));
    ASSERT_LT(bucklerFlash(presentation, k_now), 1.0f);
    presentation.last_buckler_block = k_now;
    EXPECT_EQ(bucklerFlash(presentation, k_now), 1.0f);
}

TEST(BucklerFlashTest, ReadsOnlyTheBlockStamp) {
    EXPECT_EQ(bucklerFlash(brokeAt(k_now_ns), k_now), 0.0f);
}

// --- bucklerBreakFlash ---

TEST(BucklerBreakFlashTest, UnsetStampIsZero) {
    EXPECT_EQ(bucklerBreakFlash(AgentPresentation{}, k_now), 0.0f);
}

TEST(BucklerBreakFlashTest, AgeZeroIsOne) {
    EXPECT_EQ(bucklerBreakFlash(brokeAt(k_now_ns), k_now), 1.0f);
}

TEST(BucklerBreakFlashTest, AStampAfterNowCountsAsAgeZero) {
    EXPECT_EQ(bucklerBreakFlash(brokeAt(k_now_ns + 1), k_now), 1.0f);
    EXPECT_EQ(bucklerBreakFlash(brokeAt(k_now_ns + 1'000'000'000), k_now), 1.0f);
}

TEST(BucklerBreakFlashTest, FallsLinearlyAndStrictlyInsideTheWindow) {
    float previous = 1.0f;
    for (int quarter : {1, 2, 3}) {
        std::int64_t const age = breakNs() * quarter / 4;
        float const b = bucklerBreakFlash(brokeAt(k_now_ns - age), k_now);
        EXPECT_NEAR(b, 1.0f - (static_cast<float>(quarter) / 4.0f), 1e-6) << quarter;
        EXPECT_LT(b, previous) << quarter;
        previous = b;
    }
}

TEST(BucklerBreakFlashTest, BoundaryAtTheDuration) {
    EXPECT_GT(bucklerBreakFlash(brokeAt(k_now_ns - (breakNs() - 1)), k_now), 0.0f);
    EXPECT_EQ(bucklerBreakFlash(brokeAt(k_now_ns - breakNs()), k_now), 0.0f);
    EXPECT_EQ(bucklerBreakFlash(brokeAt(k_now_ns - (breakNs() + 1)), k_now), 0.0f);
}

TEST(BucklerBreakFlashTest, ALaterStampRestartsAtOne) {
    AgentPresentation presentation = brokeAt(k_now_ns - (breakNs() / 2));
    ASSERT_LT(bucklerBreakFlash(presentation, k_now), 1.0f);
    presentation.last_buckler_break = k_now;
    EXPECT_EQ(bucklerBreakFlash(presentation, k_now), 1.0f);
}

TEST(BucklerBreakFlashTest, ReadsOnlyTheBreakStamp) {
    EXPECT_EQ(bucklerBreakFlash(blockedAt(k_now_ns), k_now), 0.0f);
}

TEST(BucklerBreakFlashTest, BelowTheBlockFlashAtEveryAgeOfItsWindow) {
    for (std::int64_t age = breakNs() / 20; age < breakNs(); age += breakNs() / 20) {
        AgentPresentation presentation;
        presentation.last_buckler_block = tickFromNanos(k_now_ns - age);
        presentation.last_buckler_break = tickFromNanos(k_now_ns - age);
        EXPECT_LT(bucklerBreakFlash(presentation, k_now), bucklerFlash(presentation, k_now))
            << "age_ns=" << age;
    }
}

}  // namespace
}  // namespace unbound::render
