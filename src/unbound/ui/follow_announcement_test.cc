/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/follow_announcement.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

// follow_announcement.hpp: when a follow switch starts the name announcement,
// how long it lasts and how it fades. Times are relative to the header's hold and fade constants.
namespace unbound::ui {
namespace {

constexpr std::uint64_t k_a = 3;
constexpr std::uint64_t k_b = 9;
constexpr std::int64_t k_t0 = 10'000'000'000;
constexpr std::int64_t k_life = k_follow_announce_hold_ns + k_follow_announce_fade_ns;

// --- nextFollowAnnouncement -----------------------------------------------------------------

TEST(NextFollowAnnouncementTest, NoTargetEndsItWhateverCurrent) {
    EXPECT_FALSE(nextFollowAnnouncement(std::nullopt, k_a, std::nullopt, k_t0).has_value());
    EXPECT_FALSE(nextFollowAnnouncement(FollowAnnouncement{k_a, k_t0}, k_a, std::nullopt, k_t0 + 1)
                     .has_value());
    EXPECT_FALSE(
        nextFollowAnnouncement(FollowAnnouncement{k_a, k_t0}, std::nullopt, std::nullopt, k_t0)
            .has_value());
}

TEST(NextFollowAnnouncementTest, ANewTargetFromNoneStartsNow) {
    auto const next = nextFollowAnnouncement(std::nullopt, std::nullopt, k_a, k_t0);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->agent_id, k_a);
    EXPECT_EQ(next->started_ns, k_t0);
}

TEST(NextFollowAnnouncementTest, ASwitchRestartsForTheNewTarget) {
    auto const next = nextFollowAnnouncement(FollowAnnouncement{k_a, k_t0}, k_a, k_b, k_t0 + 100);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->agent_id, k_b);
    EXPECT_EQ(next->started_ns, k_t0 + 100);
}

TEST(NextFollowAnnouncementTest, ASwitchAfterExpiryStartsAgain) {
    auto const next = nextFollowAnnouncement(std::nullopt, k_a, k_b, k_t0 + (2 * k_life));
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->agent_id, k_b);
}

TEST(NextFollowAnnouncementTest, TheSameTargetWithinItsLifeKeepsCurrent) {
    FollowAnnouncement const current{k_a, k_t0};
    for (std::int64_t const age : {std::int64_t{0}, k_follow_announce_hold_ns, k_life - 1}) {
        auto const next = nextFollowAnnouncement(current, k_a, k_a, k_t0 + age);
        ASSERT_TRUE(next.has_value()) << age;
        EXPECT_EQ(next->agent_id, k_a);
        EXPECT_EQ(next->started_ns, k_t0) << "not restarted";
    }
}

TEST(NextFollowAnnouncementTest, TheSameTargetAtTheEndOfItsLifeExpires) {
    FollowAnnouncement const current{k_a, k_t0};
    EXPECT_FALSE(nextFollowAnnouncement(current, k_a, k_a, k_t0 + k_life).has_value());
    EXPECT_FALSE(nextFollowAnnouncement(current, k_a, k_a, k_t0 + (3 * k_life)).has_value());
}

TEST(NextFollowAnnouncementTest, AnExpiredOneIsNotAnnouncedAgainWithoutASwitch) {
    EXPECT_FALSE(nextFollowAnnouncement(std::nullopt, k_a, k_a, k_t0).has_value());
}

// --- followAnnouncementAlpha ----------------------------------------------------------------

TEST(FollowAnnouncementAlphaTest, ANegativeAgeIsInvisible) {
    EXPECT_FLOAT_EQ(followAnnouncementAlpha(-1), 0.0f);
}

TEST(FollowAnnouncementAlphaTest, FullyOpaqueThroughTheHold) {
    EXPECT_FLOAT_EQ(followAnnouncementAlpha(0), 1.0f);
    EXPECT_FLOAT_EQ(followAnnouncementAlpha(k_follow_announce_hold_ns - 1), 1.0f);
}

TEST(FollowAnnouncementAlphaTest, HalfwayThroughTheFadeIsHalf) {
    EXPECT_NEAR(
        followAnnouncementAlpha(k_follow_announce_hold_ns + (k_follow_announce_fade_ns / 2)), 0.5f,
        1e-4f);
}

TEST(FollowAnnouncementAlphaTest, TheFadeFallsMonotonically) {
    float last = followAnnouncementAlpha(k_follow_announce_hold_ns);
    for (int i = 1; i <= 10; ++i) {
        float const a = followAnnouncementAlpha(k_follow_announce_hold_ns +
                                                (k_follow_announce_fade_ns * i / 10));
        EXPECT_LE(a, last) << i;
        last = a;
    }
}

TEST(FollowAnnouncementAlphaTest, GoneAtTheEndOfTheFadeAndBeyond) {
    EXPECT_FLOAT_EQ(followAnnouncementAlpha(k_life), 0.0f);
    EXPECT_FLOAT_EQ(followAnnouncementAlpha(k_life * 4), 0.0f);
}

}  // namespace
}  // namespace unbound::ui
