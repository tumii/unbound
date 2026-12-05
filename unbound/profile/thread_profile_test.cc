/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/profile/thread_profile.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <thread>
#include <vector>

namespace unbound::profile {
namespace {

ThreadProfile makeProfile(std::optional<std::int64_t> retain_ns = std::nullopt,
                          std::int64_t warmup_ns = 0) {
    return ThreadProfile(ThreadProfileSettings{.thread_name = "t",
                                               .retain_ns = retain_ns,
                                               .capture_warmup_ns = warmup_ns,
                                               .budget_ns = {}});
}

void addFrame(ThreadProfile& p, std::int64_t start_ns, std::int64_t duration_ns) {
    p.beginFrame(start_ns);
    p.endFrame(start_ns + duration_ns);
}

TEST(ThreadProfileTest, BeginEndPairsRetainFrames) {
    ThreadProfile p = makeProfile();
    EXPECT_FALSE(p.frameOpen());
    p.beginFrame(100);
    EXPECT_TRUE(p.frameOpen());
    p.endFrame(150);
    EXPECT_FALSE(p.frameOpen());
    addFrame(p, 200, 60);
    EXPECT_EQ(p.retainedFrames(), 2u);
    ThreadCapture const c = p.capture();
    EXPECT_EQ(c.thread_name, "t");
    ASSERT_EQ(c.frames.size(), 2u);
    EXPECT_EQ(c.frames[0].start_ns, 100);
    EXPECT_EQ(c.frames[0].duration_ns, 50);
    EXPECT_EQ(c.frames[1].start_ns, 200);
    EXPECT_EQ(c.frames[1].duration_ns, 60);
}

TEST(ThreadProfileTest, NestedScopesRecordDepthOrderAndDuration) {
    ThreadProfile p = makeProfile();
    p.beginFrame(0);
    ScopeToken const a = p.open("a", 10);
    ScopeToken const b = p.open("b", 20);
    ScopeToken const c = p.open("c", 30);
    EXPECT_TRUE(a.recorded);
    p.close(c, 35);
    p.close(b, 40);
    p.close(a, 50);
    p.endFrame(60);
    std::vector<ScopeEvent> const s = p.capture().frames.at(0).scopes;
    ASSERT_EQ(s.size(), 3u);
    EXPECT_EQ(s[0].name, "a");
    EXPECT_EQ(s[0].depth, 0);
    EXPECT_EQ(s[0].start_ns, 10);
    EXPECT_EQ(s[0].duration_ns, 40);
    EXPECT_EQ(s[1].name, "b");
    EXPECT_EQ(s[1].depth, 1);
    EXPECT_EQ(s[1].duration_ns, 20);
    EXPECT_EQ(s[2].name, "c");
    EXPECT_EQ(s[2].depth, 2);
    EXPECT_EQ(s[2].duration_ns, 5);
}

TEST(ThreadProfileTest, OpenWithoutFrameIsUnrecorded) {
    ThreadProfile p = makeProfile();
    ScopeToken const t = p.open("a", 10);
    EXPECT_FALSE(t.recorded);
    p.close(t, 20);
    EXPECT_FALSE(p.frameOpen());
    EXPECT_EQ(p.retainedFrames(), 0u);
    addFrame(p, 30, 10);
    EXPECT_TRUE(p.capture().frames.at(0).scopes.empty());
}

TEST(ThreadProfileTest, TokenFromEndedFrameClosesNothing) {
    ThreadProfile p = makeProfile();
    p.beginFrame(0);
    ScopeToken const old = p.open("a", 1);
    p.endFrame(10);
    p.beginFrame(20);
    ScopeToken const fresh = p.open("b", 21);
    p.close(old, 25);
    p.endFrame(40);
    (void)fresh;
    std::vector<ScopeEvent> const s = p.capture().frames.at(1).scopes;
    ASSERT_EQ(s.size(), 1u);
    EXPECT_EQ(s[0].duration_ns, 19);
}

TEST(ThreadProfileTest, ClosingOuterClosesInner) {
    ThreadProfile p = makeProfile();
    p.beginFrame(0);
    ScopeToken const a = p.open("a", 1);
    ScopeToken const b = p.open("b", 2);
    p.close(a, 10);
    p.close(b, 20);  // already closed: no-op
    ScopeToken const c = p.open("c", 25);
    EXPECT_EQ(c.depth, 0);
    p.close(c, 26);
    p.endFrame(30);
    std::vector<ScopeEvent> const s = p.capture().frames.at(0).scopes;
    ASSERT_EQ(s.size(), 3u);
    EXPECT_EQ(s[0].duration_ns, 9);
    EXPECT_EQ(s[1].duration_ns, 8);
    EXPECT_EQ(s[2].depth, 0);
}

TEST(ThreadProfileTest, EndFrameClosesOpenScopesAtItsTime) {
    ThreadProfile p = makeProfile();
    p.beginFrame(0);
    (void)p.open("a", 5);
    p.endFrame(20);
    EXPECT_EQ(p.capture().frames.at(0).scopes.at(0).duration_ns, 15);
}

TEST(ThreadProfileTest, BeginFrameWhileOpenEndsTheOpenFrameFirst) {
    ThreadProfile p = makeProfile();
    p.beginFrame(0);
    (void)p.open("a", 5);
    p.beginFrame(30);
    EXPECT_TRUE(p.frameOpen());
    p.endFrame(40);
    ThreadCapture const c = p.capture();
    ASSERT_EQ(c.frames.size(), 2u);
    EXPECT_EQ(c.frames[0].duration_ns, 30);
    EXPECT_EQ(c.frames[0].scopes.at(0).duration_ns, 25);
    EXPECT_EQ(c.frames[1].start_ns, 30);
    EXPECT_EQ(c.frames[1].duration_ns, 10);
}

TEST(ThreadProfileTest, OpenBeyondMaxDepthIsNotRecordedAndClosesStillPair) {
    ThreadProfile p = makeProfile();
    p.beginFrame(0);
    std::vector<ScopeToken> tokens;
    for (int i = 0; i < k_max_depth; ++i) {
        tokens.push_back(p.open("s", 10 + i));
        EXPECT_TRUE(tokens.back().recorded);
    }
    ScopeToken const extra = p.open("extra", 100);
    EXPECT_FALSE(extra.recorded);
    p.close(extra, 101);
    for (int i = k_max_depth - 1; i >= 0; --i) {
        p.close(tokens[static_cast<std::size_t>(i)], 200 + (k_max_depth - 1 - i));
    }
    p.endFrame(300);
    std::vector<ScopeEvent> const s = p.capture().frames.at(0).scopes;
    ASSERT_EQ(s.size(), static_cast<std::size_t>(k_max_depth));
    for (int i = 0; i < k_max_depth; ++i) {
        auto const& e = s[static_cast<std::size_t>(i)];
        EXPECT_EQ(e.depth, i);
        EXPECT_EQ(e.start_ns, 10 + i);
        EXPECT_EQ(e.duration_ns, (200 + (k_max_depth - 1 - i)) - (10 + i));
    }
}

TEST(ThreadProfileTest, AddScopeDepthIsOpenCountAndAppends) {
    ThreadProfile p = makeProfile();
    p.addScope("none", 0, 5);  // no frame: no-op
    p.beginFrame(0);
    ScopeToken const a = p.open("a", 1);
    p.addScope("x", 2, 3);
    p.close(a, 10);
    p.addScope("y", 11, -4);
    p.endFrame(20);
    std::vector<ScopeEvent> const s = p.capture().frames.at(0).scopes;
    ASSERT_EQ(s.size(), 3u);
    EXPECT_EQ(s[0].name, "a");
    EXPECT_EQ(s[1].name, "x");
    EXPECT_EQ(s[1].depth, 1);
    EXPECT_EQ(s[1].start_ns, 2);
    EXPECT_EQ(s[1].duration_ns, 3);
    EXPECT_EQ(s[2].name, "y");
    EXPECT_EQ(s[2].depth, 0);
    EXPECT_EQ(s[2].duration_ns, 0);
}

TEST(ThreadProfileTest, EndsBeforeStartGiveZeroDuration) {
    ThreadProfile p = makeProfile();
    p.beginFrame(100);
    ScopeToken const a = p.open("a", 150);
    p.close(a, 120);
    p.endFrame(90);
    FrameRecord const f = p.capture().frames.at(0);
    EXPECT_EQ(f.duration_ns, 0);
    EXPECT_EQ(f.scopes.at(0).duration_ns, 0);
}

TEST(ThreadProfileTest, RetentionKeepsFrameEndingExactlyAtTheEdge) {
    ThreadProfile p = makeProfile(100);
    addFrame(p, 0, 10);
    addFrame(p, 50, 10);
    addFrame(p, 100, 10);  // latest end 110, edge 10
    EXPECT_EQ(p.retainedFrames(), 3u);
}

TEST(ThreadProfileTest, RetentionDropsFrameEndingOneNsBeforeTheEdge) {
    ThreadProfile p = makeProfile(100);
    addFrame(p, 0, 10);
    addFrame(p, 50, 10);
    addFrame(p, 101, 10);  // latest end 111, edge 11
    EXPECT_EQ(p.retainedFrames(), 2u);
    EXPECT_EQ(p.capture().frames.at(0).start_ns, 50);
}

TEST(ThreadProfileTest, NoRetainKeepsAll) {
    ThreadProfile p = makeProfile();
    for (int i = 0; i < 50; ++i) {
        addFrame(p, std::int64_t{i} * 1'000'000'000'000, 10);
    }
    EXPECT_EQ(p.retainedFrames(), 50u);
}

TEST(ThreadProfileTest, CaptureWarmupBoundaryIsInclusive) {
    ThreadProfile p = makeProfile(std::nullopt, 100);
    addFrame(p, 0, 1);
    addFrame(p, 99, 1);
    addFrame(p, 100, 1);
    ThreadCapture const c = p.capture();
    ASSERT_EQ(c.frames.size(), 1u);
    EXPECT_EQ(c.frames[0].start_ns, 100);
    EXPECT_EQ(p.retainedFrames(), 3u);
}

TEST(ThreadProfileTest, WarmupCountsFromFirstFrameEvenAfterItIsDropped) {
    ThreadProfile p = makeProfile(50, 100);
    addFrame(p, 0, 1);
    addFrame(p, 99, 1);
    addFrame(p, 100, 1);  // edge 51: the first frame is dropped
    EXPECT_EQ(p.retainedFrames(), 2u);
    ThreadCapture const c = p.capture();
    ASSERT_EQ(c.frames.size(), 1u);
    EXPECT_EQ(c.frames[0].start_ns, 100);
}

constexpr std::int64_t k_ms = 1'000'000;

// Frame i starts at 10 i ms and lasts i + 1 ms, for i = 0..9; the latest ends at 100 ms.
ThreadProfile tenFrames() {
    ThreadProfile p = makeProfile();
    for (std::int64_t i = 0; i < 10; ++i) {
        addFrame(p, i * 10 * k_ms, (i + 1) * k_ms);
    }
    return p;
}

TEST(ThreadProfileLiveTest, WindowBoundaryIsInclusive) {
    ThreadProfile const p = tenFrames();
    // Frame 6 ends at 67 ms.
    EXPECT_EQ(p.live(33 * k_ms, 0).summary.frames, 4);
    EXPECT_EQ(p.live(33 * k_ms - 1, 0).summary.frames, 3);
}

TEST(ThreadProfileLiveTest, HistoryShorterThanRetainedIsTheNewestOldestFirst) {
    ThreadProfile const p = tenFrames();
    LiveProfile const l = p.live(k_ms, 2);
    ASSERT_EQ(l.recent_frame_ms.size(), 2u);
    EXPECT_FLOAT_EQ(l.recent_frame_ms[0], 9.0f);
    EXPECT_FLOAT_EQ(l.recent_frame_ms[1], 10.0f);
}

TEST(ThreadProfileLiveTest, HistoryLongerThanRetainedHoldsAll) {
    ThreadProfile const p = tenFrames();
    LiveProfile const l = p.live(k_ms, 20);
    ASSERT_EQ(l.recent_frame_ms.size(), 10u);
    for (std::size_t i = 0; i < 10; ++i) {
        EXPECT_FLOAT_EQ(l.recent_frame_ms[i], static_cast<float>(i + 1));
    }
}

TEST(ThreadProfileLiveTest, NoFramesIsEmpty) {
    ThreadProfile const p = makeProfile();
    LiveProfile const l = p.live(k_ms, 10);
    EXPECT_EQ(l.summary.frames, 0);
    EXPECT_TRUE(l.recent_frame_ms.empty());
}

class InstalledProfileTest : public ::testing::Test {
   protected:
    void SetUp() override { m_previous = install(nullptr); }
    void TearDown() override { install(m_previous); }

   private:
    ThreadProfile* m_previous = nullptr;
};

TEST_F(InstalledProfileTest, InstallReturnsPreviousAndIsPerThread) {
    ThreadProfile p = makeProfile();
    ThreadProfile q = makeProfile();
    EXPECT_EQ(install(&p), nullptr);
    EXPECT_EQ(current(), &p);
    EXPECT_EQ(install(&q), &p);
    ThreadProfile* seen = &p;
    std::thread([&seen] { seen = current(); }).join();
    EXPECT_EQ(seen, nullptr);
    EXPECT_EQ(current(), &q);
}

TEST_F(InstalledProfileTest, RaiiRecordsOnInstalledProfile) {
    ThreadProfile p = makeProfile();
    install(&p);
    {
        FrameScope const f;
        Scope const a("a");
        {
            Scope const b("b");
        }
    }
    ThreadCapture const c = p.capture();
    ASSERT_EQ(c.frames.size(), 1u);
    ASSERT_EQ(c.frames[0].scopes.size(), 2u);
    EXPECT_EQ(c.frames[0].scopes[0].name, "a");
    EXPECT_EQ(c.frames[0].scopes[0].depth, 0);
    EXPECT_EQ(c.frames[0].scopes[1].name, "b");
    EXPECT_EQ(c.frames[0].scopes[1].depth, 1);
    EXPECT_FALSE(p.frameOpen());
}

TEST_F(InstalledProfileTest, RaiiWithoutProfileDoesNothing) {
    ThreadProfile p = makeProfile();
    {
        FrameScope const f;
        Scope const a("a");
    }
    EXPECT_EQ(current(), nullptr);
    EXPECT_EQ(p.retainedFrames(), 0u);
}

TEST_F(InstalledProfileTest, ScopeClosesOnProfileCurrentAtConstruction) {
    ThreadProfile p = makeProfile();
    ThreadProfile q = makeProfile();
    install(&p);
    p.beginFrame(nowNs());
    {
        Scope const a("a");
        install(&q);
        q.beginFrame(nowNs());
        (void)q.open("q", nowNs());
    }
    // `a` closed on p: a new scope on p opens at depth 0, and q's scope is still open.
    ScopeToken const b = p.open("b", nowNs());
    EXPECT_EQ(b.depth, 0);
    EXPECT_EQ(q.open("q2", nowNs()).depth, 1);
}

}  // namespace
}  // namespace unbound::profile
