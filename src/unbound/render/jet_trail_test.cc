/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/jet_trail.hpp"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/vec3.hpp"

namespace unbound::render {
namespace {

constexpr std::int64_t k_frame_ns = 16'666'667;  // 60 frames per second
constexpr std::int64_t k_t0 = 1'000'000'000;
SDL_FColor const k_red{1.0f, 0.0f, 0.0f, 1.0f};
SDL_FColor const k_blue{0.0f, 0.2f, 0.9f, 1.0f};

bool samePoint(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

Vec3<double> along(double x_mm) { return Vec3<double>{x_mm, 200.0, 3000.0}; }

void expectSameColor(SDL_FColor const& want, SDL_FColor const& got) {
    EXPECT_FLOAT_EQ(want.r, got.r);
    EXPECT_FLOAT_EQ(want.g, got.g);
    EXPECT_FLOAT_EQ(want.b, got.b);
}

// One frame with one agent: begin, observe the listed pods, finish.
void frame(JetTrailField& field, std::int64_t now_ns, std::uint64_t agent,
           std::vector<JetPodSample> const& firing, SDL_FColor effect = k_red) {
    beginJetTrailFrame(field, now_ns);
    observeJetPods(field, agent, effect, firing);
    finishJetTrailFrame(field);
}

std::vector<JetTrail const*> trailsOf(JetTrailField const& field, std::uint64_t agent,
                                      std::size_t pod) {
    std::vector<JetTrail const*> out;
    for (JetTrail const& t : field.trails) {
        if (t.agent_id == agent && t.pod == pod) out.push_back(&t);
    }
    return out;
}

// The stored-point invariants of JetTrail, and the drop rule after every finishJetTrailFrame.
void expectTrailInvariants(JetTrailField const& field) {
    for (JetTrail const& t : field.trails) {
        ASSERT_FALSE(t.points.empty());
        for (std::size_t i = 1; i < t.points.size(); ++i) {
            EXPECT_GT(t.points[i].stamp_ns, t.points[i - 1].stamp_ns);
            // A closed trail's last point (its head appended on closing) is exempt from spacing.
            if (!t.head && i + 1 == t.points.size()) continue;
            EXPECT_GE(t.points[i].stamp_ns - t.points[i - 1].stamp_ns,
                      k_jet_trail_sample_interval_ns);
        }
        if (t.head) EXPECT_GE(t.head->stamp_ns, t.points.back().stamp_ns);
        if (t.points.size() >= 2) {
            EXPECT_LT(field.frame_ns - t.points[1].stamp_ns, k_jet_trail_lifetime_ns);
        }
    }
}

// The segments jetTrailSegments documents for `field`.
std::vector<JetTrailSegment> documentedSegments(JetTrailField const& field) {
    std::vector<JetTrailSegment> out;
    auto add = [&](JetTrail const& t, JetTrailPoint const& a, JetTrailPoint const& b) {
        double const ra = jetTrailRadiusMm(field.frame_ns - a.stamp_ns);
        double const rb = jetTrailRadiusMm(field.frame_ns - b.stamp_ns);
        float const alpha = (jetTrailAlpha(field.frame_ns - a.stamp_ns) +
                             jetTrailAlpha(field.frame_ns - b.stamp_ns)) /
                            2.0f;
        if (samePoint(a.position_mm, b.position_mm) || (ra <= 0.0 && rb <= 0.0) || alpha <= 0.0f) {
            return;
        }
        out.push_back(JetTrailSegment{a.position_mm, b.position_mm, ra, rb,
                                      SDL_FColor{t.color.r, t.color.g, t.color.b, alpha}});
    };
    for (JetTrail const& t : field.trails) {
        for (std::size_t i = 1; i < t.points.size(); ++i) add(t, t.points[i - 1], t.points[i]);
        if (t.head && t.head->stamp_ns > t.points.back().stamp_ns) add(t, t.points.back(), *t.head);
    }
    return out;
}

// Every returned segment's invariants, and equality with the documented list.
void expectSegmentInvariants(JetTrailField const& field) {
    std::vector<JetTrailSegment> const got = jetTrailSegments(field);
    std::vector<JetTrailSegment> const want = documentedSegments(field);
    ASSERT_EQ(want.size(), got.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        JetTrailSegment const& s = got[i];
        EXPECT_FALSE(samePoint(s.start_mm, s.end_mm));
        EXPECT_GT(std::max(s.start_radius_mm, s.end_radius_mm), 0.0);
        EXPECT_GT(s.color.a, 0.0f);
        EXPECT_LE(s.color.a, k_jet_trail_start_alpha);
        // The start is the older end, and the radius does not shrink with age.
        EXPECT_GE(s.start_radius_mm, s.end_radius_mm);
        EXPECT_TRUE(samePoint(want[i].start_mm, s.start_mm));
        EXPECT_TRUE(samePoint(want[i].end_mm, s.end_mm));
        EXPECT_DOUBLE_EQ(want[i].start_radius_mm, s.start_radius_mm);
        EXPECT_DOUBLE_EQ(want[i].end_radius_mm, s.end_radius_mm);
        expectSameColor(want[i].color, s.color);
        EXPECT_NEAR(want[i].color.a, s.color.a, 1e-6f);
    }
}

// --- jetTrailRadiusMm ------------------------------------------------------

TEST(JetTrailRadiusTest, AgeAtOrBelowZeroGivesZero) {
    EXPECT_EQ(jetTrailRadiusMm(0), 0.0);
    EXPECT_EQ(jetTrailRadiusMm(-1), 0.0);
    EXPECT_EQ(jetTrailRadiusMm(-1'000'000'000'000), 0.0);
}

TEST(JetTrailRadiusTest, GrowingAgeLiesStrictlyBetweenZeroAndTheMaxAndIsLinear) {
    EXPECT_GT(jetTrailRadiusMm(1), 0.0);
    EXPECT_LT(jetTrailRadiusMm(k_jet_trail_growth_ns - 1), k_jet_trail_max_radius_mm);
    for (std::int64_t age = 1; age < k_jet_trail_growth_ns; age += k_jet_trail_growth_ns / 17) {
        EXPECT_GT(jetTrailRadiusMm(age), 0.0);
        EXPECT_LT(jetTrailRadiusMm(age), k_jet_trail_max_radius_mm);
    }
    EXPECT_NEAR(jetTrailRadiusMm(k_jet_trail_growth_ns / 2), k_jet_trail_max_radius_mm / 2.0,
                1e-9 * k_jet_trail_max_radius_mm);
}

TEST(JetTrailRadiusTest, FromTheGrowthTimeOnItIsTheMax) {
    EXPECT_EQ(jetTrailRadiusMm(k_jet_trail_growth_ns), k_jet_trail_max_radius_mm);
    EXPECT_EQ(jetTrailRadiusMm(k_jet_trail_growth_ns + 1), k_jet_trail_max_radius_mm);
    EXPECT_EQ(jetTrailRadiusMm(k_jet_trail_lifetime_ns), k_jet_trail_max_radius_mm);
    EXPECT_EQ(jetTrailRadiusMm(3 * k_jet_trail_lifetime_ns), k_jet_trail_max_radius_mm);
}

TEST(JetTrailRadiusTest, IsMonotoneNonDecreasing) {
    double prev = jetTrailRadiusMm(-k_jet_trail_growth_ns);
    for (std::int64_t age = -k_jet_trail_growth_ns; age <= 2 * k_jet_trail_lifetime_ns;
         age += 37'000'000) {
        double const r = jetTrailRadiusMm(age);
        EXPECT_GE(r, prev) << age;
        prev = r;
    }
}

// --- jetTrailAlpha ---------------------------------------------------------

TEST(JetTrailAlphaTest, AgeAtOrBelowZeroGivesTheStartAlpha) {
    EXPECT_EQ(jetTrailAlpha(0), k_jet_trail_start_alpha);
    EXPECT_EQ(jetTrailAlpha(-1), k_jet_trail_start_alpha);
    EXPECT_EQ(jetTrailAlpha(-1'000'000'000'000), k_jet_trail_start_alpha);
}

TEST(JetTrailAlphaTest, WithinTheLifetimeItFadesStrictly) {
    float prev = jetTrailAlpha(0);
    // From 100 ms: a float cannot tell the start alpha from its value a few ns later.
    for (std::int64_t age = 100'000'000; age < k_jet_trail_lifetime_ns; age += 100'000'000) {
        float const a = jetTrailAlpha(age);
        EXPECT_GT(a, 0.0f) << age;
        EXPECT_LT(a, k_jet_trail_start_alpha) << age;
        EXPECT_LT(a, prev) << age;
        prev = a;
    }
    EXPECT_GT(jetTrailAlpha(k_jet_trail_lifetime_ns - 1), 0.0f);
}

TEST(JetTrailAlphaTest, FromTheLifetimeOnItIsZero) {
    EXPECT_EQ(jetTrailAlpha(k_jet_trail_lifetime_ns), 0.0f);
    EXPECT_EQ(jetTrailAlpha(k_jet_trail_lifetime_ns + 1), 0.0f);
    EXPECT_EQ(jetTrailAlpha(4 * k_jet_trail_lifetime_ns), 0.0f);
}

TEST(JetTrailAlphaTest, VisibilityPeaksAtTheGrowthTime) {
    auto vis = [](std::int64_t t) {
        return jetTrailRadiusMm(t) * static_cast<double>(jetTrailAlpha(t));
    };
    constexpr std::int64_t k_step = 100'000'000;
    EXPECT_EQ(vis(0), 0.0);
    EXPECT_EQ(vis(k_jet_trail_lifetime_ns), 0.0);
    double const peak = vis(k_jet_trail_growth_ns);
    for (std::int64_t t = k_step; t <= k_jet_trail_lifetime_ns; t += k_step) {
        if (t < k_jet_trail_growth_ns) {
            EXPECT_GT(vis(t), vis(t - k_step)) << t;
        } else if (t > k_jet_trail_growth_ns) {
            EXPECT_LT(vis(t), vis(t - k_step)) << t;
        }
        EXPECT_LE(vis(t), peak) << t;
    }
}

// --- jetTrailColor ---------------------------------------------------------

TEST(JetTrailColorTest, BlackGivesTheWhitenInEveryChannel) {
    SDL_FColor const c = jetTrailColor(SDL_FColor{0.0f, 0.0f, 0.0f, 1.0f});
    EXPECT_FLOAT_EQ(c.r, k_jet_trail_whiten);
    EXPECT_FLOAT_EQ(c.g, k_jet_trail_whiten);
    EXPECT_FLOAT_EQ(c.b, k_jet_trail_whiten);
}

TEST(JetTrailColorTest, WhiteStaysWhite) {
    SDL_FColor const c = jetTrailColor(SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f});
    EXPECT_FLOAT_EQ(c.r, 1.0f);
    EXPECT_FLOAT_EQ(c.g, 1.0f);
    EXPECT_FLOAT_EQ(c.b, 1.0f);
}

TEST(JetTrailColorTest, EachChannelMovesTowardWhiteKeepingTheOrderAndAlphaIsOne) {
    for (SDL_FColor const in :
         {SDL_FColor{0.1f, 0.5f, 0.9f, 0.0f}, SDL_FColor{0.8f, 0.3f, 0.0f, 0.4f},
          SDL_FColor{0.25f, 0.25f, 0.7f, 1.0f}}) {
        SDL_FColor const c = jetTrailColor(in);
        EXPECT_GE(c.r, in.r);
        EXPECT_LE(c.r, 1.0f);
        EXPECT_GE(c.g, in.g);
        EXPECT_LE(c.g, 1.0f);
        EXPECT_GE(c.b, in.b);
        EXPECT_LE(c.b, 1.0f);
        EXPECT_EQ(in.r < in.g, c.r < c.g);
        EXPECT_EQ(in.g < in.b, c.g < c.b);
        EXPECT_EQ(in.r < in.b, c.r < c.b);
        EXPECT_EQ(c.a, 1.0f);
    }
}

// --- trail field -----------------------------------------------------------

TEST(JetTrailFieldTest, OnePodFiringForASecondLaysOneTrailEndingAtThePod) {
    JetTrailField field;
    Vec3<double> last;
    for (int f = 0; f <= 60; ++f) {
        last = along(50.0 * f);
        frame(field, k_t0 + f * k_frame_ns, 7, {JetPodSample{0, last}});
        expectTrailInvariants(field);
        expectSegmentInvariants(field);
    }
    ASSERT_EQ(field.trails.size(), 1u);
    JetTrail const& t = field.trails[0];
    ASSERT_TRUE(t.head.has_value());
    EXPECT_TRUE(samePoint(t.head->position_mm, last));
    std::vector<JetTrailSegment> const segs = jetTrailSegments(field);
    ASSERT_FALSE(segs.empty());
    EXPECT_TRUE(samePoint(segs.back().end_mm, last));
    EXPECT_EQ(segs.back().end_radius_mm, 0.0);
}

TEST(JetTrailFieldTest, APodThatStopsFiringClosesAndFiringAgainStartsASecondTrail) {
    JetTrailField field;
    Vec3<double> last;
    for (int f = 0; f <= 30; ++f) {
        last = along(50.0 * f);
        frame(field, k_t0 + f * k_frame_ns, 7, {JetPodSample{0, last}});
    }
    frame(field, k_t0 + 31 * k_frame_ns, 7, {});
    ASSERT_EQ(trailsOf(field, 7, 0).size(), 1u);
    JetTrail const& closed = *trailsOf(field, 7, 0)[0];
    EXPECT_FALSE(closed.head.has_value());
    EXPECT_TRUE(samePoint(closed.points.back().position_mm, last));
    expectTrailInvariants(field);
    expectSegmentInvariants(field);

    frame(field, k_t0 + 32 * k_frame_ns, 7, {JetPodSample{0, along(1600.0)}});
    std::vector<JetTrail const*> const both = trailsOf(field, 7, 0);
    ASSERT_EQ(both.size(), 2u);
    EXPECT_EQ(std::count_if(both.begin(), both.end(), [](JetTrail const* t) { return t->head; }),
              1);
    expectSegmentInvariants(field);
}

// Closing one frame after a stored sample: the head is appended as the last point though it is
// closer than a sample interval to the point before it.
TEST(JetTrailFieldTest, ClosingBetweenSamplesKeepsTheHeadAsTheLastPoint) {
    JetTrailField field;
    frame(field, k_t0, 7, {JetPodSample{0, along(0.0)}});
    frame(field, k_t0 + k_jet_trail_sample_interval_ns, 7, {JetPodSample{0, along(100.0)}});
    std::int64_t const head_ns = k_t0 + k_jet_trail_sample_interval_ns + k_frame_ns;
    frame(field, head_ns, 7, {JetPodSample{0, along(120.0)}});
    ASSERT_EQ(field.trails.size(), 1u);
    std::size_t const stored = field.trails[0].points.size();
    frame(field, head_ns + k_frame_ns, 7, {});
    ASSERT_EQ(field.trails.size(), 1u);
    JetTrail const& t = field.trails[0];
    EXPECT_FALSE(t.head.has_value());
    ASSERT_EQ(t.points.size(), stored + 1);
    EXPECT_EQ(t.points.back().stamp_ns, head_ns);
    EXPECT_TRUE(samePoint(t.points.back().position_mm, along(120.0)));
    EXPECT_LT(t.points.back().stamp_ns - t.points[t.points.size() - 2].stamp_ns,
              k_jet_trail_sample_interval_ns);
    expectTrailInvariants(field);
    expectSegmentInvariants(field);
}

TEST(JetTrailFieldTest, AnAgentNotObservedInAFrameHasItsTrailsClosed) {
    JetTrailField field;
    for (int f = 0; f <= 20; ++f) {
        beginJetTrailFrame(field, k_t0 + f * k_frame_ns);
        observeJetPods(field, 1, k_red, std::vector{JetPodSample{0, along(40.0 * f)}});
        observeJetPods(field, 2, k_red, std::vector{JetPodSample{0, along(-40.0 * f)}});
        finishJetTrailFrame(field);
    }
    beginJetTrailFrame(field, k_t0 + 21 * k_frame_ns);
    observeJetPods(field, 2, k_red, std::vector{JetPodSample{0, along(-40.0 * 21)}});
    finishJetTrailFrame(field);
    ASSERT_EQ(trailsOf(field, 1, 0).size(), 1u);
    ASSERT_EQ(trailsOf(field, 2, 0).size(), 1u);
    EXPECT_FALSE(trailsOf(field, 1, 0)[0]->head.has_value());
    EXPECT_TRUE(trailsOf(field, 2, 0)[0]->head.has_value());
}

// Two frames a sample interval apart, then a jump of `jump_mm`.
std::size_t trailsAfterJump(double jump_mm) {
    JetTrailField field;
    frame(field, k_t0, 3, {JetPodSample{1, along(0.0)}});
    frame(field, k_t0 + k_jet_trail_sample_interval_ns, 3, {JetPodSample{1, along(0.0)}});
    frame(field, k_t0 + 2 * k_jet_trail_sample_interval_ns, 3, {JetPodSample{1, along(jump_mm)}});
    expectTrailInvariants(field);
    expectSegmentInvariants(field);
    return trailsOf(field, 3, 1).size();
}

TEST(JetTrailFieldTest, AJumpPastTheBreakDistanceStartsANewTrail) {
    EXPECT_EQ(trailsAfterJump(k_jet_trail_break_mm + 1.0), 2u);
}

TEST(JetTrailFieldTest, AJumpUpToTheBreakDistanceKeepsOneTrail) {
    EXPECT_EQ(trailsAfterJump(k_jet_trail_break_mm), 1u);
    EXPECT_EQ(trailsAfterJump(k_jet_trail_break_mm - 1.0), 1u);
}

TEST(JetTrailFieldTest, TrailsAreSeparatePerAgentAndPod) {
    JetTrailField field;
    for (int f = 0; f <= 20; ++f) {
        beginJetTrailFrame(field, k_t0 + f * k_frame_ns);
        observeJetPods(field, 1, k_red,
                       std::vector{JetPodSample{0, along(40.0 * f)},
                                   JetPodSample{2, Vec3<double>{40.0 * f, 900.0, 3000.0}}});
        observeJetPods(field, 2, k_blue, std::vector{JetPodSample{0, along(-40.0 * f)}});
        finishJetTrailFrame(field);
    }
    EXPECT_EQ(field.trails.size(), 3u);
    EXPECT_EQ(trailsOf(field, 1, 0).size(), 1u);
    EXPECT_EQ(trailsOf(field, 1, 2).size(), 1u);
    EXPECT_EQ(trailsOf(field, 2, 0).size(), 1u);
    EXPECT_TRUE(trailsOf(field, 1, 1).empty());
    EXPECT_TRUE(
        samePoint(trailsOf(field, 1, 2)[0]->head->position_mm, Vec3<double>{800.0, 900.0, 3000.0}));
    expectSegmentInvariants(field);
}

TEST(JetTrailFieldTest, ATrailKeepsItsStartColourAndANewTrailTakesTheNewOne) {
    JetTrailField field;
    frame(field, k_t0, 1, {JetPodSample{0, along(0.0)}}, k_red);
    frame(field, k_t0 + k_jet_trail_sample_interval_ns, 1, {JetPodSample{0, along(100.0)}}, k_blue);
    ASSERT_EQ(field.trails.size(), 1u);
    expectSameColor(jetTrailColor(k_red), field.trails[0].color);
    frame(field, k_t0 + 2 * k_jet_trail_sample_interval_ns, 1, {}, k_blue);
    frame(field, k_t0 + 3 * k_jet_trail_sample_interval_ns, 1, {JetPodSample{0, along(300.0)}},
          k_blue);
    std::vector<JetTrail const*> const trails = trailsOf(field, 1, 0);
    ASSERT_EQ(trails.size(), 2u);
    for (JetTrail const* t : trails) {
        expectSameColor(t->head ? jetTrailColor(k_blue) : jetTrailColor(k_red), t->color);
    }
}

// Fires at three sample intervals, stops; the newest point is stamped `last`.
JetTrailField closedTrail(std::int64_t& last) {
    JetTrailField field;
    for (int i = 0; i < 3; ++i) {
        frame(field, k_t0 + i * k_jet_trail_sample_interval_ns, 1,
              {JetPodSample{0, along(500.0 * i)}});
    }
    last = k_t0 + 2 * k_jet_trail_sample_interval_ns;
    frame(field, last + k_jet_trail_sample_interval_ns, 1, {});
    return field;
}

TEST(JetTrailFieldTest, AClosedTrailIsVisibleUntilItsNewestPointIsALifetimeOld) {
    std::int64_t last = 0;
    JetTrailField field = closedTrail(last);
    frame(field, last + k_jet_trail_lifetime_ns - 1, 1, {});
    ASSERT_EQ(field.trails.size(), 1u);
    std::vector<JetTrailSegment> const segs = jetTrailSegments(field);
    ASSERT_FALSE(segs.empty());
    EXPECT_GT(segs.back().color.a, 0.0f);
    expectTrailInvariants(field);
    expectSegmentInvariants(field);
}

TEST(JetTrailFieldTest, AClosedTrailIsGoneOnceItsNewestPointIsALifetimeOld) {
    std::int64_t last = 0;
    JetTrailField field = closedTrail(last);
    frame(field, last + k_jet_trail_lifetime_ns, 1, {});
    EXPECT_TRUE(field.trails.empty());
    EXPECT_TRUE(jetTrailSegments(field).empty());
}

TEST(JetTrailFieldTest, FiringForTwoLifetimesKeepsTheSegmentCountBounded) {
    JetTrailField field;
    std::size_t const bound =
        static_cast<std::size_t>(k_jet_trail_lifetime_ns / k_jet_trail_sample_interval_ns + 2);
    std::int64_t const frames = 2 * k_jet_trail_lifetime_ns / k_frame_ns;
    for (std::int64_t f = 0; f <= frames; ++f) {
        frame(field, k_t0 + f * k_frame_ns, 1,
              {JetPodSample{0, along(30.0 * static_cast<double>(f))}});
        expectTrailInvariants(field);
        ASSERT_EQ(field.trails.size(), 1u);
        EXPECT_LE(jetTrailSegments(field).size(), bound) << f;
    }
    expectSegmentInvariants(field);
}

TEST(JetTrailFieldTest, TimeGoingBackwardsEmptiesTheField) {
    JetTrailField field;
    for (int f = 0; f <= 20; ++f)
        frame(field, k_t0 + f * k_frame_ns, 1, {JetPodSample{0, along(40.0 * f)}});
    ASSERT_FALSE(field.trails.empty());
    beginJetTrailFrame(field, k_t0 + 20 * k_frame_ns - 1);
    EXPECT_TRUE(field.trails.empty());
}

TEST(JetTrailFieldTest, AFrameAtTheSameTimeKeepsTheTrailsAndAddsNoPoint) {
    JetTrailField field;
    std::int64_t const t_last = k_t0 + 20 * k_frame_ns;
    for (int f = 0; f <= 20; ++f)
        frame(field, k_t0 + f * k_frame_ns, 1, {JetPodSample{0, along(40.0 * f)}});
    ASSERT_EQ(field.trails.size(), 1u);
    std::size_t const points = field.trails[0].points.size();
    frame(field, t_last, 1, {JetPodSample{0, along(40.0 * 20 + 5.0)}});
    ASSERT_EQ(field.trails.size(), 1u);
    EXPECT_EQ(field.trails[0].points.size(), points);
    EXPECT_EQ(field.frame_ns, t_last);
    expectSegmentInvariants(field);
}

TEST(JetTrailFieldTest, AHoveringPodYieldsNoZeroLengthSegment) {
    JetTrailField field;
    for (int f = 0; f <= 120; ++f) {
        frame(field, k_t0 + f * k_frame_ns, 1, {JetPodSample{0, along(0.0)}});
        for (JetTrailSegment const& s : jetTrailSegments(field)) {
            EXPECT_FALSE(samePoint(s.start_mm, s.end_mm));
        }
        expectSegmentInvariants(field);
    }
    frame(field, k_t0 + 121 * k_frame_ns, 1, {});
    for (JetTrailSegment const& s : jetTrailSegments(field)) {
        EXPECT_FALSE(samePoint(s.start_mm, s.end_mm));
    }
}

TEST(JetTrailFieldTest, ClearEmptiesTheField) {
    JetTrailField field;
    for (int f = 0; f <= 20; ++f)
        frame(field, k_t0 + f * k_frame_ns, 1, {JetPodSample{0, along(40.0 * f)}});
    clearJetTrails(field);
    EXPECT_TRUE(field.trails.empty());
    EXPECT_EQ(field.frame_ns, 0);
    EXPECT_EQ(field.frame, 0u);
    EXPECT_TRUE(jetTrailSegments(field).empty());
}

// --- dropAgentJetTrails ----------------------------------------------------

// Agents 1, 2 and 3, each with a closed trail of pod 0 and an open one, in interleaved order.
JetTrailField openAndClosedTrails() {
    JetTrailField field;
    for (int f = 0; f <= 40; ++f) {
        beginJetTrailFrame(field, k_t0 + f * k_frame_ns);
        for (std::uint64_t const agent : {1, 2, 3}) {
            if (f == 20) continue;  // nobody fires: every trail closes
            double const y = 1000.0 * static_cast<double>(agent);
            observeJetPods(field, agent, k_red,
                           std::vector{JetPodSample{0, Vec3<double>{40.0 * f, y, 3000.0}}});
        }
        finishJetTrailFrame(field);
    }
    return field;
}

void expectSameTrails(std::vector<JetTrail> const& want, std::vector<JetTrail> const& got) {
    ASSERT_EQ(want.size(), got.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(want[i].agent_id, got[i].agent_id);
        EXPECT_EQ(want[i].pod, got[i].pod);
        EXPECT_EQ(want[i].head.has_value(), got[i].head.has_value());
        ASSERT_EQ(want[i].points.size(), got[i].points.size());
        for (std::size_t p = 0; p < want[i].points.size(); ++p) {
            EXPECT_EQ(want[i].points[p].stamp_ns, got[i].points[p].stamp_ns);
            EXPECT_TRUE(samePoint(want[i].points[p].position_mm, got[i].points[p].position_mm));
        }
    }
}

TEST(DropAgentJetTrailsTest, OnlyTheNamedAgentsOpenAndClosedTrailsGo) {
    JetTrailField const before = openAndClosedTrails();
    for (std::uint64_t const agent : {1, 2, 3}) {
        std::vector<JetTrail const*> const trails = trailsOf(before, agent, 0);
        ASSERT_EQ(trails.size(), 2u) << "fixture: a closed and an open trail";
        ASSERT_NE(trails[0]->head.has_value(), trails[1]->head.has_value());
    }
    JetTrailField field = before;
    dropAgentJetTrails(field, std::vector<std::uint64_t>{2});

    std::vector<JetTrail> rest;
    for (JetTrail const& t : before.trails) {
        if (t.agent_id != 2) rest.push_back(t);
    }
    expectSameTrails(rest, field.trails);
    EXPECT_EQ(field.frame_ns, before.frame_ns);
    EXPECT_EQ(field.frame, before.frame);
    expectSegmentInvariants(field);
}

TEST(DropAgentJetTrailsTest, EveryNamedAgentGoesAndNoSegmentIsLeft) {
    JetTrailField field = openAndClosedTrails();
    ASSERT_FALSE(jetTrailSegments(field).empty());
    dropAgentJetTrails(field, std::vector<std::uint64_t>{3, 1, 2});
    EXPECT_TRUE(field.trails.empty());
    EXPECT_TRUE(jetTrailSegments(field).empty());
}

TEST(DropAgentJetTrailsTest, AnUnknownIdAndAnEmptyListChangeNothing) {
    JetTrailField const before = openAndClosedTrails();
    for (std::vector<std::uint64_t> const& ids :
         {std::vector<std::uint64_t>{}, std::vector<std::uint64_t>{99}}) {
        JetTrailField field = before;
        dropAgentJetTrails(field, ids);
        expectSameTrails(before.trails, field.trails);
        EXPECT_EQ(field.frame_ns, before.frame_ns);
        EXPECT_EQ(field.frame, before.frame);
    }
}

TEST(DropAgentJetTrailsTest, ADroppedAgentThatFiresAgainStartsANewTrail) {
    JetTrailField field = openAndClosedTrails();
    std::int64_t const now = field.frame_ns + k_frame_ns;
    beginJetTrailFrame(field, now);
    dropAgentJetTrails(field, std::vector<std::uint64_t>{2});
    observeJetPods(field, 2, k_red, std::vector{JetPodSample{0, along(1640.0)}});
    finishJetTrailFrame(field);
    std::vector<JetTrail const*> const trails = trailsOf(field, 2, 0);
    ASSERT_EQ(trails.size(), 1u);
    EXPECT_EQ(trails[0]->points.front().stamp_ns, now) << "nothing of the dropped trail returns";
}

}  // namespace
}  // namespace unbound::render
