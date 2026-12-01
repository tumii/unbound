/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/live_profile.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>

#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"

namespace unbound::app {
namespace {

using profile::k_live_publish_period_ns;

profile::ThreadProfile profileWithFrames(int frames) {
    profile::ThreadProfile p(profile::ThreadProfileSettings{"t", {}, 0, {}});
    for (int i = 0; i < frames; ++i) {
        p.beginFrame(std::int64_t{i} * 1000);
        p.endFrame(std::int64_t{i} * 1000 + 500);
    }
    return p;
}

TEST(ProfileInstallTest, InstallsForItsLifetimeAndRestoresThePrevious) {
    profile::ThreadProfile outer = profileWithFrames(0);
    profile::ThreadProfile inner = profileWithFrames(0);
    profile::ThreadProfile* const before = profile::install(&outer);
    {
        ProfileInstall const install(&inner);
        EXPECT_EQ(profile::current(), &inner);
        {
            ProfileInstall const none(nullptr);
            EXPECT_EQ(profile::current(), nullptr);
        }
        EXPECT_EQ(profile::current(), &inner);
    }
    EXPECT_EQ(profile::current(), &outer);
    profile::install(before);
}

TEST(LiveProfilePublisherTest, NullProfileGivesNull) {
    LiveProfilePublisher publisher;
    EXPECT_EQ(publisher.refresh(nullptr, 0), nullptr);
}

TEST(LiveProfilePublisherTest, FirstRefreshWithFramesTakesTheLiveSummary) {
    profile::ThreadProfile const p = profileWithFrames(3);
    LiveProfilePublisher publisher;
    std::shared_ptr<profile::LiveProfile const> const taken = publisher.refresh(&p, 10'000);
    ASSERT_NE(taken, nullptr);
    profile::LiveProfile const expected =
        p.live(profile::k_live_window_ns, profile::k_live_history_frames);
    EXPECT_EQ(taken->summary.frames, expected.summary.frames);
    EXPECT_EQ(taken->summary.thread_name, "t");
    EXPECT_EQ(taken->recent_frame_ms, expected.recent_frame_ms);
}

TEST(LiveProfilePublisherTest, SamePointerUntilThePeriodHasPassed) {
    profile::ThreadProfile const p = profileWithFrames(3);
    LiveProfilePublisher publisher;
    auto const first = publisher.refresh(&p, 1000);
    EXPECT_EQ(publisher.refresh(&p, 1000), first);
    EXPECT_EQ(publisher.refresh(&p, 1000 + k_live_publish_period_ns - 1), first);
    auto const second = publisher.refresh(&p, 1000 + k_live_publish_period_ns);
    ASSERT_NE(second, nullptr);
    EXPECT_NE(second, first);
}

TEST(LiveProfilePublisherTest, EveryTakeIsANewObjectEvenWhenEqual) {
    profile::ThreadProfile const p = profileWithFrames(2);
    LiveProfilePublisher publisher;
    auto const a = publisher.refresh(&p, 0);
    auto const b = publisher.refresh(&p, k_live_publish_period_ns);
    auto const c = publisher.refresh(&p, 2 * k_live_publish_period_ns);
    EXPECT_NE(a, b);
    EXPECT_NE(b, c);
}

TEST(LiveProfilePublisherTest, NullProfileChangesNothing) {
    profile::ThreadProfile const p = profileWithFrames(2);
    LiveProfilePublisher publisher;
    auto const first = publisher.refresh(&p, 0);
    EXPECT_EQ(publisher.refresh(nullptr, k_live_publish_period_ns), nullptr);
    // Neither the latest snapshot nor the time of the last take moved.
    EXPECT_EQ(publisher.refresh(&p, k_live_publish_period_ns - 1), first);
    EXPECT_NE(publisher.refresh(&p, k_live_publish_period_ns), first);
}

TEST(LiveProfilePublisherTest, NoRetainedFramesTakesNothingAndStartsNoPeriod) {
    profile::ThreadProfile const empty = profileWithFrames(0);
    profile::ThreadProfile const full = profileWithFrames(2);
    LiveProfilePublisher publisher;
    EXPECT_EQ(publisher.refresh(&empty, 0), nullptr);
    // No period started at 0, so a profile with frames is taken right away.
    EXPECT_NE(publisher.refresh(&full, 1), nullptr);
}

TEST(LiveProfilePublisherTest, EachPublisherKeepsItsOwnState) {
    profile::ThreadProfile const p = profileWithFrames(2);
    LiveProfilePublisher a;
    LiveProfilePublisher b;
    auto const from_a = a.refresh(&p, 0);
    auto const from_b = b.refresh(&p, 1);
    ASSERT_NE(from_a, nullptr);
    ASSERT_NE(from_b, nullptr);
    EXPECT_NE(from_a, from_b);
    EXPECT_EQ(a.refresh(&p, 2), from_a);
}

}  // namespace
}  // namespace unbound::app
