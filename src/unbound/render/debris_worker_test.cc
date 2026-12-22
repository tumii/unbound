/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// render/debris_worker.hpp against its Doxygen. The worker thread is synchronised through
// waitIdle() only; no wall-clock time, no sleeps. Expected pieces are rebuilt from spawnDebris,
// stepDebris and debrisAt as the class detail says the worker uses them.
#include "src/unbound/render/debris_worker.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/render/debris.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::int64_t k_frame_ns = 16'000'000;
constexpr std::int64_t k_start_ns = 7'000'000'000;
constexpr std::uint64_t k_epoch = 3;

DebrisSuit suitAt(std::uint64_t agent_id, std::int64_t x_mm, std::int64_t y_mm) {
    PlayerState state;
    state.spawn.agent_id = agent_id;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.live.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, 0 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    WeaponAim const aim{
        .frame = Vec3<double>{1.0, 0.0, 0.0},
        .target = Vec3<Length>{(x_mm + 10'000.0) * mm, y_mm * 1.0 * mm, 1500.0 * mm}};
    return DebrisSuit{.state = state,
                      .aim = aim,
                      .motion = BodyMotion{},
                      .body_color = RenderColor{0.2f, 0.4f, 0.6f, 1.0f},
                      .armor_color = RenderColor{0.3f, 0.3f, 0.35f, 1.0f},
                      .effect_color = RenderColor{0.9f, 0.1f, 0.1f, 1.0f}};
}

void expectLengthVecNear(Vec3<Length> const& e, Vec3<Length> const& a) {
    EXPECT_QUANTITY_NEAR(e.x, a.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(e.y, a.y, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(e.z, a.z, 1e-6 * mm);
}

void expectSamePieces(std::vector<DebrisPiece> const& e, std::vector<DebrisPiece> const& a) {
    ASSERT_EQ(e.size(), a.size());
    for (std::size_t i = 0; i < e.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(e[i].part.kind, a[i].part.kind);
        EXPECT_EQ(e[i].part_index, a[i].part_index);
        expectLengthVecNear(e[i].part.a, a[i].part.a);
        expectLengthVecNear(e[i].part.b, a[i].part.b);
        expectLengthVecNear(e[i].part.box.center, a[i].part.box.center);
        EXPECT_NEAR(e[i].velocity.x, a[i].velocity.x, 1e-6);
        EXPECT_NEAR(e[i].velocity.y, a[i].velocity.y, 1e-6);
        EXPECT_NEAR(e[i].velocity.z, a[i].velocity.z, 1e-6);
        EXPECT_EQ(e[i].born_ns, a[i].born_ns);
        EXPECT_EQ(e[i].resting, a[i].resting);
    }
}

std::vector<DebrisPiece> carried(std::vector<DebrisPiece> const& pieces, std::int64_t elapsed_ns) {
    std::vector<DebrisPiece> out;
    for (DebrisPiece const& p : pieces) out.push_back(debrisAt(p, elapsed_ns));
    return out;
}

class DebrisWorkerTest : public ::testing::Test {
   protected:
    GameMap m_map = flatFloor();
    DebrisWorker m_worker{m_map, profile::ThreadProfileSettings{"debris", {}, 0, {}}};
    DebrisSuit m_a = suitAt(1, -2000, 0);
    DebrisSuit m_b = suitAt(2, 2000, 0);
    std::int64_t m_now = k_start_ns;

    std::vector<DebrisPiece> update(std::vector<DebrisSuit> const& suits,
                                    std::uint64_t epoch = k_epoch) {
        return m_worker.update(suits, {}, m_now, epoch);
    }
    // One frame later, waits idle after the call.
    std::vector<DebrisPiece> frame(std::vector<DebrisSuit> const& suits) {
        m_now += k_frame_ns;
        std::vector<DebrisPiece> out = update(suits);
        m_worker.waitIdle();
        return out;
    }
};

TEST_F(DebrisWorkerTest, TheFirstCallOnlyRemembers) {
    EXPECT_TRUE(update({m_a, m_b}).empty());
    m_worker.waitIdle();
    EXPECT_EQ(m_worker.collected(), 0u);
}

TEST_F(DebrisWorkerTest, AMissingSuitFallsApartOnThatSameFrame) {
    update({m_a, m_b});
    m_worker.waitIdle();
    m_now += k_frame_ns;
    std::vector<DebrisPiece> const drawn = update({m_a});
    expectSamePieces(spawnDebris(m_b, {}, m_now), drawn);
}

// Frame 1 spawns b (job 1), frame 2 collects it and spawns a (job 2), frame 3 collects job 2.
TEST_F(DebrisWorkerTest, EachFrameDrawsTheCollectedStepCarriedForward) {
    update({m_a, m_b});
    m_worker.waitIdle();
    std::int64_t const t0 = m_now;
    std::vector<DebrisPiece> const b = frame({m_a});
    std::int64_t const t1 = m_now;
    ASSERT_FALSE(b.empty());

    // Job 1: empty stepped set at t0, b born t1 stepped by 0, target t1.
    std::vector<DebrisPiece> stepped1;
    stepDebris(stepped1, m_map, t1 - t0);
    std::vector<DebrisPiece> fresh_b = spawnDebris(m_b, {}, t1);
    stepDebris(fresh_b, m_map, 0);
    stepped1.insert(stepped1.end(), fresh_b.begin(), fresh_b.end());

    std::vector<DebrisPiece> const drawn2 = frame({});
    std::int64_t const t2 = m_now;
    std::vector<DebrisPiece> expected2 = carried(stepped1, t2 - t1);
    std::vector<DebrisPiece> const a_fresh = carried(spawnDebris(m_a, {}, t2), 0);
    expected2.insert(expected2.end(), a_fresh.begin(), a_fresh.end());
    expectSamePieces(expected2, drawn2);

    // Job 2: stepped set (job 1) by t2 - t1, then a born t2 by 0, target t2.
    std::vector<DebrisPiece> stepped2 = stepped1;
    stepDebris(stepped2, m_map, t2 - t1);
    std::vector<DebrisPiece> fresh_a = spawnDebris(m_a, {}, t2);
    stepDebris(fresh_a, m_map, 0);
    stepped2.insert(stepped2.end(), fresh_a.begin(), fresh_a.end());

    std::vector<DebrisPiece> const drawn3 = frame({});
    expectSamePieces(carried(stepped2, m_now - t2), drawn3);
}

// Three suits vanish on three frames; each job steps the collected set and appends the new run.
TEST_F(DebrisWorkerTest, SteppingAccumulatesAcrossJobsInOrder) {
    DebrisSuit const c = suitAt(3, 0, 4000);
    update({m_a, m_b, c});
    m_worker.waitIdle();
    (void)frame({m_a, c});
    std::int64_t const t1 = m_now;
    (void)frame({c});
    std::int64_t const t2 = m_now;
    (void)frame({});
    std::int64_t const t3 = m_now;

    std::vector<DebrisPiece> s = spawnDebris(m_b, {}, t1);  // job 1 result at t1
    stepDebris(s, m_map, t2 - t1);                          // job 2: stepped set by t2 - t1
    std::vector<DebrisPiece> a = spawnDebris(m_a, {}, t2);
    s.insert(s.end(), a.begin(), a.end());
    stepDebris(s, m_map, t3 - t2);  // job 3: whole stepped set
    std::vector<DebrisPiece> cp = spawnDebris(c, {}, t3);
    s.insert(s.end(), cp.begin(), cp.end());
    std::vector<DebrisPiece> const drawn = frame({});
    expectSamePieces(carried(s, m_now - t3), drawn);
}

class DebrisWorkerResetTest : public DebrisWorkerTest, public ::testing::WithParamInterface<int> {};

INSTANTIATE_TEST_SUITE_P(EveryResetCase, DebrisWorkerResetTest, ::testing::Values(0, 1, 2));

// 0: a new round epoch, 1: pose time going back, 2: a gap beyond the snap time. The job submitted
// just before the reset is still in flight when it comes (no waitIdle in between).
TEST_P(DebrisWorkerResetTest, AResetDropsEverythingIncludingAJobInFlight) {
    update({m_a, m_b});
    m_worker.waitIdle();
    m_now += k_frame_ns;
    ASSERT_FALSE(update({m_a}).empty());  // b's pieces go to the worker
    std::uint64_t epoch = k_epoch;
    switch (GetParam()) {
        case 0:
            epoch = k_epoch + 1;
            break;
        case 1:
            m_now -= 2 * k_frame_ns;
            break;
        default:
            m_now += k_debris_snap_ns + 1;
            break;
    }
    EXPECT_TRUE(m_worker.update(std::vector<DebrisSuit>{m_a}, {}, m_now, epoch).empty());
    m_worker.waitIdle();
    for (int i = 0; i < 5; ++i) {
        m_now += k_frame_ns;
        EXPECT_TRUE(m_worker.update(std::vector<DebrisSuit>{m_a}, {}, m_now, epoch).empty());
        m_worker.waitIdle();
    }
    // A later vanish still works, and only its pieces are drawn.
    m_now += k_frame_ns;
    std::vector<DebrisPiece> const drawn = m_worker.update({}, {}, m_now, epoch);
    expectSamePieces(spawnDebris(m_a, {}, m_now), drawn);
}

// The worker resets on debrisFieldResets: replay jitter keeps the drawn pieces, a real rewind or
// a jump past the snap time clears them.
TEST_F(DebrisWorkerTest, AJitterStepBackKeepsTheDrawnPieces) {
    update({m_a, m_b});
    m_worker.waitIdle();
    std::vector<DebrisPiece> const drawn = frame({m_a});
    ASSERT_FALSE(drawn.empty());
    std::int64_t const last = m_now;
    m_now = last - 1'830'000;
    std::vector<DebrisPiece> const jitter = update({m_a});
    m_worker.waitIdle();
    expectSamePieces(drawn, jitter);
}

TEST_F(DebrisWorkerTest, AStepBackBeyondTheToleranceClearsThePieces) {
    update({m_a, m_b});
    m_worker.waitIdle();
    ASSERT_FALSE(frame({m_a}).empty());
    m_now -= k_debris_rewind_tolerance_ns + 1'000'000;
    EXPECT_TRUE(update({m_a}).empty());
    m_worker.waitIdle();
    EXPECT_TRUE(frame({m_a}).empty());
}

TEST_F(DebrisWorkerTest, AJumpPastTheSnapTimeClearsThePieces) {
    update({m_a, m_b});
    m_worker.waitIdle();
    ASSERT_FALSE(frame({m_a}).empty());
    m_now += k_debris_snap_ns + 1;
    EXPECT_TRUE(update({m_a}).empty());
    m_worker.waitIdle();
    EXPECT_TRUE(frame({m_a}).empty());
}

TEST_F(DebrisWorkerTest, AGapOfExactlyTheSnapTimeDoesNotReset) {
    update({m_a, m_b});
    m_worker.waitIdle();
    m_now += k_debris_snap_ns;
    EXPECT_EQ(update({m_a}).size(), spawnDebris(m_b, {}, m_now).size());
}

TEST_F(DebrisWorkerTest, PiecesExpireAtTheLifeTime) {
    update({m_a, m_b});
    m_worker.waitIdle();
    std::size_t const per_suit = frame({m_a}).size();
    ASSERT_GT(per_suit, 0u);
    std::int64_t const born = m_now;
    std::int64_t const step = k_debris_snap_ns / 2;
    while (m_now + step < born + k_debris_life_ns) {
        m_now += step;
        EXPECT_EQ(update({m_a}).size(), per_suit);
        m_worker.waitIdle();
    }
    m_now = born + k_debris_life_ns - 1;
    EXPECT_EQ(update({m_a}).size(), per_suit);
    m_worker.waitIdle();
    m_now = born + k_debris_life_ns;
    EXPECT_TRUE(update({m_a}).empty());
    m_worker.waitIdle();
    m_now += k_frame_ns;
    EXPECT_TRUE(update({m_a}).empty());
}

// The early suits fall apart one frame before the late ones; the cap drops early pieces only.
TEST_F(DebrisWorkerTest, ThePieceCapDropsTheOldest) {
    std::size_t const per_suit = spawnDebris(m_a, {}, m_now).size();
    std::size_t const late_suits = k_debris_max_pieces / per_suit;
    ASSERT_GE(late_suits, 1u);
    std::vector<DebrisSuit> early;
    std::vector<DebrisSuit> late;
    for (std::size_t i = 0; i < 2; ++i) early.push_back(suitAt(100 + i, -6000, -6000 + 800 * i));
    for (std::size_t i = 0; i < late_suits; ++i) {
        late.push_back(suitAt(200 + i, 3000 + 300 * static_cast<std::int64_t>(i % 10),
                              -6000 + 1200 * static_cast<std::int64_t>(i / 10)));
    }
    ASSERT_GT((early.size() + late_suits) * per_suit, k_debris_max_pieces);
    std::vector<DebrisSuit> all = early;
    all.insert(all.end(), late.begin(), late.end());
    update(all);
    m_worker.waitIdle();
    EXPECT_EQ(frame(late).size(), early.size() * per_suit);
    std::int64_t const early_born = m_now;
    std::int64_t late_born = 0;
    for (int f = 0; f < 3; ++f) {
        SCOPED_TRACE(f);
        std::vector<DebrisPiece> const drawn = frame({});
        if (f == 0) late_born = m_now;
        EXPECT_EQ(drawn.size(), k_debris_max_pieces);
        std::size_t late_count = 0;
        for (DebrisPiece const& p : drawn) {
            EXPECT_TRUE(p.born_ns == early_born || p.born_ns == late_born);
            late_count += p.born_ns == late_born ? 1 : 0;
        }
        EXPECT_EQ(late_count, late_suits * per_suit);
    }
}

// No waitIdle: the worker's timing is uncontrolled, so only the documented bounds are checked.
TEST_F(DebrisWorkerTest, WithoutWaitingEveryFrameStaysWithinTheCapAndTheLife) {
    std::size_t const per_suit = spawnDebris(m_a, {}, m_now).size();
    std::size_t const suits_per_frame = k_debris_max_pieces / per_suit + 2;
    std::uint64_t next_id = 1;
    auto batch = [&] {
        std::vector<DebrisSuit> out;
        for (std::size_t i = 0; i < suits_per_frame; ++i) {
            out.push_back(suitAt(next_id++, 400 * static_cast<std::int64_t>(i), 0));
        }
        return out;
    };
    std::int64_t const step = 100'000'000;
    std::int64_t const end = m_now + k_debris_life_ns + 2 * k_debris_snap_ns;
    bool reached_cap = false;
    while (m_now < end) {
        std::vector<DebrisPiece> const& drawn = m_worker.update(batch(), {}, m_now, k_epoch);
        EXPECT_LE(drawn.size(), k_debris_max_pieces);
        reached_cap = reached_cap || drawn.size() == k_debris_max_pieces;
        for (DebrisPiece const& p : drawn) EXPECT_LT(m_now - p.born_ns, k_debris_life_ns);
        m_now += step;
    }
    EXPECT_TRUE(reached_cap);
}

using Ids = std::vector<std::uint64_t>;

TEST_F(DebrisWorkerTest, AForgottenSuitSpawnsNothingAndTheOtherFallsApart) {
    update({m_a, m_b});
    m_worker.waitIdle();
    m_worker.forget(Ids{1});
    std::vector<DebrisPiece> const drawn = frame({});
    expectSamePieces(spawnDebris(m_b, {}, m_now), drawn);
    EXPECT_EQ(frame({}).size(), drawn.size()) << "the forgotten suit spawns nothing later either";
}

TEST_F(DebrisWorkerTest, ForgettingAnUnknownIdOrNobodyChangesNothing) {
    update({m_a, m_b});
    m_worker.waitIdle();
    m_worker.forget(Ids{});
    m_worker.forget(Ids{99});
    EXPECT_EQ(frame({}).size(),
              spawnDebris(m_a, {}, m_now).size() + spawnDebris(m_b, {}, m_now).size());
}

// Without a wait between the frames b's pieces may be in flight and c's pending when all three ids
// are forgotten; whichever stage each piece is in, none is lost.
TEST_F(DebrisWorkerTest, ForgettingKeepsTheSteppedInFlightAndPendingPieces) {
    DebrisSuit const c = suitAt(3, 0, 4000);
    update({m_a, m_b, c});
    m_worker.waitIdle();
    std::size_t const per_suit = frame({m_b, c}).size();  // the next call has a's stepped
    ASSERT_GT(per_suit, 0u);
    m_now += k_frame_ns;
    EXPECT_EQ(update({c}).size(), 2 * per_suit);
    m_now += k_frame_ns;
    EXPECT_EQ(update({}).size(), 3 * per_suit);
    m_worker.forget(Ids{1, 2, 3});
    EXPECT_EQ(frame({}).size(), 3 * per_suit);
    EXPECT_EQ(frame({}).size(), 3 * per_suit);
}

TEST_F(DebrisWorkerTest, AForgottenSuitDrawnAgainShattersWhenItVanishes) {
    update({m_a, m_b});
    m_worker.waitIdle();
    m_worker.forget(Ids{1});
    EXPECT_TRUE(frame({m_b}).empty());
    EXPECT_TRUE(frame({m_a, m_b}).empty());
    std::vector<DebrisPiece> const drawn = frame({m_b});
    expectSamePieces(spawnDebris(m_a, {}, m_now), drawn);
}

TEST_F(DebrisWorkerTest, CollectedCountsCollectedJobs) {
    EXPECT_EQ(m_worker.collected(), 0u);
    update({m_a, m_b});
    m_worker.waitIdle();
    (void)frame({m_a});  // submits a job
    EXPECT_EQ(m_worker.collected(), 0u);
    (void)frame({m_a});  // collects it, submits the next (pieces still in flight)
    EXPECT_EQ(m_worker.collected(), 1u);
    (void)frame({m_a});
    EXPECT_EQ(m_worker.collected(), 2u);
}

TEST_F(DebrisWorkerTest, EveryCapturedFrameHoldsOneDebrisStep) {
    update({m_a, m_b});
    m_worker.waitIdle();
    for (int i = 0; i < 4; ++i) (void)frame({m_a});
    profile::ThreadCapture const c = m_worker.capture();
    EXPECT_EQ(c.thread_name, "debris");
    EXPECT_GE(c.frames.size(), m_worker.collected());
    ASSERT_FALSE(c.frames.empty());
    for (profile::FrameRecord const& f : c.frames) {
        int steps = 0;
        for (profile::ScopeEvent const& e : f.scopes) {
            if (e.depth == 0) {
                EXPECT_EQ(e.name, "debris.step");
                ++steps;
            }
        }
        EXPECT_EQ(steps, 1);
    }
}

}  // namespace
}  // namespace unbound::render
