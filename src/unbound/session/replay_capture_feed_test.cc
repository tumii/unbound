/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/replay_capture_feed.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/time_remap.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/playback_speed.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The capture feed over a replay built record by record: keys a second apart from k_t0, agent 1
// (the viewer) jetting along +x, and one chaingun shot off the tick grid.
namespace unbound {
namespace {

constexpr std::int64_t k_s = 1'000'000'000;
constexpr std::int64_t k_t0 = 1 * k_s;
constexpr std::int64_t k_tick = k_physics_tick_ns;
constexpr std::int64_t k_base = 7'000'000'000'000;
constexpr std::uint64_t k_viewer_id = 1;
constexpr std::int64_t k_shot_ns = k_t0 + (3 * k_s / 2) + 3'000'017;

replay::Record rec(replay::RecordKind kind, std::int64_t time_ns, std::vector<std::byte> payload) {
    return replay::Record{kind, NanosecondI64{time_ns * ns}, std::move(payload)};
}

WorldState world(std::int64_t second, bool round = false) {
    WorldState w;
    if (round) {
        ProjectileState r;
        r.spawn.id = 5;
        r.spawn.owner = k_viewer_id;
        r.live.position = Vec3Point<ExactLength>{exactLengthFromMm(500 * second), 0 * mm,
                                                 exactLengthFromMm(6000)};
        r.live.prev_position = r.live.position;
        w.projectiles = {r};
    }
    w.tick = tickFromNanos(second * k_s);
    PlayerState mover = makeAgent(static_cast<double>(second) * 1000.0, 5000.0, k_viewer_id);
    mover.live.body.jetting = true;
    w.agents = {mover, makeAgent(-3000.0, 5000.0, 2)};
    return w;
}

// Keys at k_t0 + n s for n in [0, seconds]; the shot when `shot`; a round in flight when `round`.
replay::DecodedReplay file(std::int64_t seconds, bool shot, bool round = false) {
    constexpr SnapshotSections k_sections = SnapshotSections::k_full | SnapshotSections::k_loadouts;
    std::vector<replay::Record> records;
    for (std::int64_t n = 0; n <= seconds; ++n) {
        std::int64_t const t = k_t0 + (n * k_s);
        records.push_back(rec(replay::RecordKind::k_world_key, t,
                              serializeWorldState(world(n, round), k_sections)));
        std::vector<std::byte> viewer(8);
        viewer[0] = static_cast<std::byte>(k_viewer_id);
        records.push_back(rec(replay::RecordKind::k_viewer, t, viewer));
        if (shot && n == 1) {
            NetGameEvent e;
            e.kind = NetEventKind::k_fire;
            e.tick = tickFromNanos(k_shot_ns - k_t0);
            e.owner = k_viewer_id;
            e.projectile_id = 99;
            e.weapon = weapon::WeaponType::k_chaingun_s;
            records.push_back(rec(replay::RecordKind::k_message, k_shot_ns, encodeGameEvents({e})));
        }
    }
    std::vector<std::byte> bytes = replay::encodeHeader(
        replay::Header{replay::Role::k_server, replay::Fidelity::k_low, "flat", 0});
    for (replay::Record const& r : records) {
        std::vector<std::byte> const one = replay::encodeRecord(r);
        bytes.insert(bytes.end(), one.begin(), one.end());
    }
    return replay::decodeReplay(bytes);
}

struct Outputs {
    SnapshotBuffer<SessionView> views;
    SoundQueue sounds;
    SoundSceneQueue scenes;

    [[nodiscard]] PlaybackView playback() const { return views.readShared()->replay_playback; }
};

// G(t): the largest grid point start + k * tick (k >= 0) at or before min(t, end).
std::int64_t grid(std::int64_t start, std::int64_t end, std::int64_t t) {
    std::int64_t const c = std::min(t, end);
    return start + ((c - start) / k_tick) * k_tick;
}

// Recording time of 60 fps frame f at `speed` from `from` (the capture's frame mapping).
std::int64_t frameNs(std::int64_t from, int speed, std::int64_t f) {
    std::int64_t const video = f * k_s / 60;
    return from + (video * speed / 100);
}

TEST(ReplayCaptureFeedTest, FirstCallPublishesTwoThenNothingUntilTheGridMoves) {
    replay::DecodedReplay const f = file(2, false);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", start, 100, k_base);
    EXPECT_EQ(feed.publishes(), 0);
    Outputs out;
    (void)feed.showAt(start, &out.views, &out.sounds, &out.scenes);
    EXPECT_EQ(feed.publishes(), 2);
    EXPECT_EQ(out.playback().position_ns, grid(start, toNanos(reader.end()), start + k_tick));
    // Within the same grid cell nothing more is published.
    (void)feed.showAt(start, &out.views, &out.sounds, &out.scenes);
    (void)feed.showAt(start + k_tick / 2, &out.views, &out.sounds, &out.scenes);
    EXPECT_EQ(feed.publishes(), 2);
    // One grid step further publishes exactly one.
    (void)feed.showAt(start + k_tick, &out.views, &out.sounds, &out.scenes);
    EXPECT_EQ(feed.publishes(), 3);
}

TEST(ReplayCaptureFeedTest, AReplayShorterThanATickPublishesOnce) {
    replay::DecodedReplay const f = file(0, false);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    ASSERT_LT(toNanos(reader.end()) - start, k_tick);
    ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", start, 100, k_base);
    Outputs out;
    (void)feed.showAt(start, &out.views, &out.sounds, &out.scenes);
    EXPECT_EQ(feed.publishes(), 1);
    EXPECT_EQ(out.playback().position_ns, start);
}

TEST(ReplayCaptureFeedTest, PublishedPlaybackCarriesTheGridPositionAndTheSpeed) {
    replay::DecodedReplay const f = file(2, false);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    std::int64_t const end = toNanos(reader.end());
    for (int const speed : {5, 25, 100, 400}) {
        ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", start, speed, k_base);
        Outputs out;
        for (std::int64_t frame = 0;; ++frame) {
            std::int64_t const r = frameNs(start, speed, frame);
            if (r > end) break;
            double const fraction = feed.showAt(r, &out.views, &out.sounds, &out.scenes);
            PlaybackView const p = out.playback();
            std::int64_t const g = grid(start, end, r + k_tick);
            ASSERT_EQ(p.position_ns, g) << speed << " % frame " << frame;
            EXPECT_EQ(p.percent, speed);
            EXPECT_FALSE(p.paused);
            EXPECT_TRUE(p.active);
            EXPECT_EQ(p.file_name, "cap.replay.ubd");
            if (r + k_tick <= grid(start, end, end)) {
                double const drawn =
                    static_cast<double>(g - k_tick) + (fraction * static_cast<double>(k_tick));
                EXPECT_NEAR(drawn, static_cast<double>(r), 1.0) << speed << " % frame " << frame;
            }
        }
    }
}

TEST(ReplayCaptureFeedTest, PositionIsTheGridPointAfterOneTickAtEverySpeed) {
    replay::DecodedReplay const f = file(1, false);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    std::int64_t const end = toNanos(reader.end());
    for (int speed = 5; speed <= 400; speed += 5) {
        ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", start, speed, k_base);
        Outputs out;
        for (std::int64_t k = 0; k < 6; ++k) {
            for (std::int64_t const offset :
                 {std::int64_t{0}, std::int64_t{1}, k_tick / 3, k_tick - 1}) {
                std::int64_t const r = start + (k * k_tick) + offset;
                (void)feed.showAt(r, &out.views, &out.sounds, &out.scenes);
                ASSERT_EQ(out.playback().position_ns, grid(start, end, r + k_tick))
                    << speed << " % at " << r - start;
            }
        }
    }
}

TEST(ReplayCaptureFeedTest, PastTheEndPositionHoldsAtTheLastGridPointAndFractionIsOne) {
    replay::DecodedReplay const f = file(1, false);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    std::int64_t const end = toNanos(reader.end());
    std::int64_t const last = grid(start, end, end);
    ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", end - k_tick, 100, k_base);
    Outputs out;
    (void)feed.showAt(end - k_tick, &out.views, &out.sounds, &out.scenes);
    for (std::int64_t const r : {last, end, end + k_tick, end + (10 * k_tick)}) {
        double const fraction = feed.showAt(r, &out.views, &out.sounds, &out.scenes);
        EXPECT_EQ(out.playback().position_ns, last);
        EXPECT_DOUBLE_EQ(fraction, 1.0);
    }
    std::int64_t const held = feed.publishes();
    (void)feed.showAt(end + (20 * k_tick), &out.views, &out.sounds, &out.scenes);
    EXPECT_EQ(feed.publishes(), held);
}

TEST(ReplayCaptureFeedTest, ARecordedShotIsHeardAtItsStampedRecordingTime) {
    replay::DecodedReplay const f = file(2, true);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    std::int64_t const end = toNanos(reader.end());
    std::vector<replay::TimedMessage> const shots =
        reader.oneShotsBetween(NanosecondI64{(start - 1) * ns}, reader.end());
    ASSERT_EQ(shots.size(), 1u);
    std::int64_t const shot_ns = toNanos(shots[0].time);

    for (int const speed : {25, 100}) {
        ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", start, speed, k_base);
        Outputs out;
        (void)feed.showAt(start, &out.views, &out.sounds, &out.scenes);
        EXPECT_TRUE(out.sounds.drain().empty()) << "the first call crosses no recorded sound";
        std::vector<SoundEvent> heard;
        for (std::int64_t frame = 1;; ++frame) {
            std::int64_t const r = frameNs(start, speed, frame);
            if (r > end) break;
            (void)feed.showAt(r, &out.views, &out.sounds, &out.scenes);
            for (SoundEvent const& e : out.sounds.drain()) heard.push_back(e);
        }
        std::vector<SoundEvent> fires;
        for (SoundEvent const& e : heard) {
            if (e.kind == SoundKind::k_fire) fires.push_back(e);
        }
        ASSERT_EQ(fires.size(), 1u) << speed << " %";
        EXPECT_LE(std::llabs(fires[0].play_at_ns - feed.stampNs(shot_ns)), 1000) << speed << " %";
    }
}

TEST(ReplayCaptureFeedTest, StampMapsRecordingTimeOntoTheVirtualClock) {
    replay::DecodedReplay const f = file(2, false);
    replay::ReplayReader reader(f);
    std::int64_t const from = toNanos(reader.start()) + k_s;
    ReplayCaptureFeed half(replay::ReplayReader(f), "cap.replay.ubd", from, 50, k_base);
    EXPECT_EQ(half.stampNs(from), k_base);
    EXPECT_LT(half.stampNs(from - 1), k_base);
    EXPECT_LT(half.stampNs(from - k_tick), half.stampNs(from - 1));
    EXPECT_EQ(half.stampNs(from + k_tick) - half.stampNs(from), 2 * k_tick);
    ReplayCaptureFeed quad(replay::ReplayReader(f), "cap.replay.ubd", from, 400, k_base);
    EXPECT_EQ(quad.stampNs(from + (4 * k_tick)) - quad.stampNs(from), k_tick);
}

// Every agent (the replay view spectates: all of them are `others`) and round of `view`, keyed by
// id, with its position.
std::vector<std::pair<std::uint64_t, Vec3Point<ExactLength>>> positions(SessionView const& view) {
    std::vector<std::pair<std::uint64_t, Vec3Point<ExactLength>>> out;
    for (PlayerState const& a : *view.others)
        out.emplace_back(a.spawn.agent_id, a.live.body.position);
    for (ProjectileState const& r : *view.projectiles)
        out.emplace_back(r.spawn.id, r.live.position);
    return out;
}

// `actual` is the point `expected`, component by component.
void expectSamePoint(Vec3Point<ExactLength> const& expected, Vec3Point<ExactLength> const& actual,
                     std::string const& what) {
    SCOPED_TRACE(what);
    EXPECT_QUANTITY_EQ(expected.x, actual.x);
    EXPECT_QUANTITY_EQ(expected.y, actual.y);
    EXPECT_QUANTITY_EQ(expected.z, actual.z);
}

TEST(ReplayCaptureFeedTest, EachPublishCarriesThePreviousPublishsPositionsAsPrevPosition) {
    replay::DecodedReplay const f = file(2, false, true);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", start, 100, k_base);
    Outputs out;
    (void)feed.showAt(start, &out.views, &out.sounds, &out.scenes);
    for (std::int64_t k = 1; k <= 30; ++k) {
        std::int64_t const before = feed.publishes();
        auto const first = positions(*out.views.readShared());
        (void)feed.showAt(start + (k * k_tick), &out.views, &out.sounds, &out.scenes);
        ASSERT_EQ(feed.publishes(), before + 1) << "one publish per tick step";
        auto const view = out.views.readShared();
        SessionView const& second = *view;
        ASSERT_EQ(second.projectiles->size(), 1u) << "the round is in the published view";
        ASSERT_EQ(second.others->size(), 2u) << "both recorded agents are in the published view";
        EXPECT_FALSE(second.local.has_body) << "the replay view spectates: no agent is local";
        EXPECT_FALSE(second.local.agent_id.has_value()) << "the replay view has no own agent";
        auto const previous = [&](std::uint64_t id) {
            for (auto const& [pid, pos] : first) {
                if (pid == id) return pos;
            }
            ADD_FAILURE() << "id " << id << " missing from the earlier publish";
            return Vec3Point<ExactLength>{};
        };
        std::string const tick = "tick " + std::to_string(k);
        for (PlayerState const& a : *second.others) {
            expectSamePoint(previous(a.spawn.agent_id), a.live.body.prev_position,
                            tick + " agent " + std::to_string(a.spawn.agent_id));
        }
        for (ProjectileState const& r : *second.projectiles) {
            expectSamePoint(previous(r.spawn.id), r.live.prev_position, tick + " round");
        }
    }
}

// A 100 -> 25 ramp over [start + 200 ms, start + 700 ms]: dozens of grid points inside it.
replay::TimeRemap slowDown(std::int64_t start) {
    return replay::TimeRemap({replay::SpeedKey{start + (k_s / 5), 25, k_s / 2}}, start, 100);
}

// The recording time a 60 fps capture shows at frame f under `remap`.
std::int64_t remapFrameNs(replay::TimeRemap const& remap, std::int64_t f) {
    return remap.recordingNsAt(f * k_s / 60);
}

TEST(ReplayCaptureFeedRemapTest, StampIsTheBasePlusTheRemapsVideoTime) {
    replay::DecodedReplay const f = file(2, false);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    replay::TimeRemap const remap = slowDown(start);
    ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", remap, k_base);
    for (std::int64_t const t : {start, start + k_tick, start + (k_s / 5), start + (k_s * 3 / 10),
                                 start + (k_s / 2) + 17, start + k_s, start + (2 * k_s)}) {
        EXPECT_EQ(feed.stampNs(t), k_base + remap.videoNsAt(t)) << t - start;
    }
}

TEST(ReplayCaptureFeedRemapTest, ConstantSpeedConstructorEqualsTheRemapWithoutKeys) {
    replay::DecodedReplay const f = file(2, false);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    std::int64_t const from = start + (k_s / 2);
    for (int const speed : {25, 100, 400}) {
        ReplayCaptureFeed constant(replay::ReplayReader(f), "cap.replay.ubd", from, speed, k_base);
        ReplayCaptureFeed remapped(replay::ReplayReader(f), "cap.replay.ubd",
                                   replay::TimeRemap({}, from, speed), k_base);
        for (std::int64_t const t : {start, from - 1, from, from + k_tick + 3, start + (2 * k_s)}) {
            EXPECT_EQ(constant.stampNs(t), remapped.stampNs(t)) << speed << " % at " << t;
        }
        Outputs a;
        Outputs b;
        for (std::int64_t frame = 0; frame < 40; ++frame) {
            std::int64_t const r = frameNs(from, speed, frame);
            EXPECT_DOUBLE_EQ(constant.showAt(r, &a.views, &a.sounds, &a.scenes),
                             remapped.showAt(r, &b.views, &b.sounds, &b.scenes));
            EXPECT_EQ(a.playback().position_ns, b.playback().position_ns);
            EXPECT_EQ(a.playback().percent, b.playback().percent);
        }
    }
}

TEST(ReplayCaptureFeedRemapTest, PublishedPercentFollowsTheRemapAtTheGridPoint) {
    replay::DecodedReplay const f = file(2, false);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    std::int64_t const end = toNanos(reader.end());
    replay::TimeRemap const remap = slowDown(start);
    ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", remap, k_base);
    Outputs out;
    for (std::int64_t frame = 0;; ++frame) {
        std::int64_t const r = remapFrameNs(remap, frame);
        if (r > start + k_s) break;
        (void)feed.showAt(r, &out.views, &out.sounds, &out.scenes);
        PlaybackView const p = out.playback();
        std::int64_t const g = grid(start, end, r + k_tick);
        ASSERT_EQ(p.position_ns, g) << "frame " << frame;
        EXPECT_EQ(p.percent,
                  snappedPlaybackPercent(static_cast<int>(std::lround(remap.percentAt(g)))))
            << "frame " << frame;
        EXPECT_FALSE(p.paused);
        EXPECT_TRUE(p.active);
    }
}

TEST(ReplayCaptureFeedRemapTest, ASlowDownRampPublishesNonIncreasingPercentEndingAtTheTarget) {
    replay::DecodedReplay const f = file(2, false);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    replay::TimeRemap const remap = slowDown(start);
    ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", remap, k_base);
    Outputs out;
    std::vector<int> seen;
    for (std::int64_t frame = 0;; ++frame) {
        std::int64_t const r = remapFrameNs(remap, frame);
        if (r > start + k_s) break;
        (void)feed.showAt(r, &out.views, &out.sounds, &out.scenes);
        seen.push_back(out.playback().percent);
    }
    ASSERT_GT(seen.size(), 2u);
    EXPECT_EQ(seen.front(), 100);
    for (std::size_t i = 1; i < seen.size(); ++i) EXPECT_LE(seen[i], seen[i - 1]) << i;
    EXPECT_EQ(seen.back(), 25);
    // The ramp passes through intermediate speeds, not a single jump.
    EXPECT_TRUE(std::any_of(seen.begin(), seen.end(), [](int p) { return p > 25 && p < 100; }));
}

TEST(ReplayCaptureFeedRemapTest, AShotInsideARampIsHeardAtTheRemappedVideoTime) {
    replay::DecodedReplay const f = file(2, true);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    std::int64_t const end = toNanos(reader.end());
    std::vector<replay::TimedMessage> const shots =
        reader.oneShotsBetween(NanosecondI64{(start - 1) * ns}, reader.end());
    ASSERT_EQ(shots.size(), 1u);
    std::int64_t const shot_ns = toNanos(shots[0].time);
    // A 100 -> 25 ramp over [start + 1 s, start + 2 s] holds the shot.
    replay::SpeedKey const key{start + k_s, 25, k_s};
    ASSERT_GT(shot_ns, key.at_ns);
    ASSERT_LT(shot_ns, key.at_ns + key.ramp_ns);
    replay::TimeRemap const remap({key}, start, 100);
    ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", remap, k_base);
    Outputs out;
    (void)feed.showAt(start, &out.views, &out.sounds, &out.scenes);
    std::vector<SoundEvent> fires;
    for (std::int64_t frame = 1;; ++frame) {
        std::int64_t const r = remapFrameNs(remap, frame);
        if (r > end) break;
        (void)feed.showAt(r, &out.views, &out.sounds, &out.scenes);
        for (SoundEvent const& e : out.sounds.drain()) {
            if (e.kind == SoundKind::k_fire) fires.push_back(e);
        }
    }
    ASSERT_EQ(fires.size(), 1u);
    EXPECT_LE(std::llabs(fires[0].play_at_ns - (k_base + remap.videoNsAt(shot_ns))), 1000);
}

TEST(ReplayCaptureFeedRemapTest, TheTapeEpochHoldsAcrossARampAndItsRateFollowsThePercent) {
    replay::DecodedReplay const f = file(2, false);
    replay::ReplayReader reader(f);
    std::int64_t const start = toNanos(reader.start());
    replay::TimeRemap const remap = slowDown(start);
    ReplayCaptureFeed feed(replay::ReplayReader(f), "cap.replay.ubd", remap, k_base);
    Outputs out;
    (void)feed.showAt(start, &out.views, &out.sounds, &out.scenes);
    std::int64_t const epoch = out.scenes.read().tape.epoch_ns;
    bool saw_ramp = false;
    for (std::int64_t frame = 1;; ++frame) {
        std::int64_t const r = remapFrameNs(remap, frame);
        if (r > start + k_s) break;
        (void)feed.showAt(r, &out.views, &out.sounds, &out.scenes);
        SoundScene const scene = out.scenes.read();
        int const percent = out.playback().percent;
        saw_ramp = saw_ramp || (percent > 25 && percent < 100);
        EXPECT_EQ(scene.tape.epoch_ns, epoch) << "frame " << frame;
        EXPECT_DOUBLE_EQ(scene.tape.rate, percent / 100.0) << "frame " << frame;
    }
    EXPECT_TRUE(saw_ramp);
}

}  // namespace
}  // namespace unbound
