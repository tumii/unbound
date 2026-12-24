/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/highlights.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/launch_relative.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// highlights.hpp: capsuleGapMm, midairScore, formatHighlightLine and findHighlights over
// replays built record by record (world keys every 100 ms, match and game events as k_message).
namespace unbound::replay {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_s = 1'000 * k_ms;
constexpr std::int64_t k_step_ns = 100 * k_ms;

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

double radiusMm(suit::SuitType s) {
    return static_cast<double>(suit::describe(s).radius.numerical_value_in(mm));
}
double heightMm(suit::SuitType s) {
    return static_cast<double>(suit::describe(s).height.numerical_value_in(mm));
}

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

PlayerState agent(std::uint64_t id, std::uint8_t team, std::int64_t x, std::int64_t z) {
    PlayerState p = makeAgent(static_cast<double>(x), static_cast<double>(z), id);
    p.spawn.team_id = team;
    return p;
}

// A replay under construction: constant agents, a world key every 100 ms over [first, last]
// whose tick is the recording time plus `tick_offset_ns`, and k_message records.
struct Scene {
    std::vector<PlayerState> agents;
    std::int64_t first_ns = 0;
    std::int64_t last_ns = 10 * k_s;
    std::int64_t tick_offset_ns = 0;
    std::vector<std::pair<std::int64_t, std::vector<std::byte>>> messages;

    TickPoint tickAt(std::int64_t t) const { return tickFromNanos(t + tick_offset_ns); }

    void matchEvent(std::int64_t t, MatchEventData const& e) {
        messages.emplace_back(t, encodeMatchEvent(e));
    }
    void kill(std::int64_t t, std::uint64_t killer, std::uint64_t victim, bool midair = false,
              std::int32_t distance_mm = 0) {
        MatchEventData e;
        e.kind = MatchEventKind::k_kill;
        e.subject_agent = victim;
        e.other_agent = killer;
        e.value = midair ? k_kill_value_midair : 0;
        e.distance_mm = distance_mm;
        matchEvent(t, e);
    }
    void flagTaken(std::int64_t t, std::uint64_t catcher, std::uint8_t flag_team,
                   std::int32_t distance_mm) {
        MatchEventData e;
        e.kind = MatchEventKind::k_flag_taken;
        e.subject_agent = catcher;
        e.winner_team = flag_team;
        e.detail = 2;
        e.distance_mm = distance_mm;
        matchEvent(t, e);
    }
    void capture(std::int64_t t, std::uint64_t capper) {
        MatchEventData e;
        e.kind = MatchEventKind::k_flag_captured;
        e.subject_agent = capper;
        e.winner_team = 1;
        matchEvent(t, e);
    }
    void flagDenial(std::int64_t t, std::uint64_t actor, std::uint64_t denied, std::uint8_t detail,
                    std::int32_t margin_ms) {
        MatchEventData e;
        e.kind = MatchEventKind::k_flag_denial;
        e.subject_agent = actor;
        e.other_agent = denied;
        e.winner_team = 1;
        e.detail = detail;
        e.value = margin_ms;
        matchEvent(t, e);
    }
    void gameEvent(std::int64_t t, NetEventKind kind, std::uint64_t owner, std::uint64_t id,
                   weapon::WeaponType w, Vec3Point<ExactLength> const& position) {
        NetGameEvent e;
        e.kind = kind;
        e.tick = tickAt(t);
        e.owner = owner;
        e.projectile_id = id;
        e.weapon = w;
        e.position = position;
        messages.emplace_back(t, encodeGameEvents({e}));
    }

    std::vector<Highlight> highlights() const {
        std::vector<Record> records;
        for (std::int64_t t = first_ns; t <= last_ns; t += k_step_ns) {
            WorldState w;
            w.tick = tickAt(t);
            w.agents = agents;
            records.push_back(Record{
                RecordKind::k_world_key, at(t),
                serializeWorldState(w, SnapshotSections::k_full | SnapshotSections::k_loadouts)});
        }
        for (auto const& [t, bytes] : messages) {
            records.push_back(Record{RecordKind::k_message, at(t), bytes});
        }
        std::stable_sort(records.begin(), records.end(),
                         [](Record const& a, Record const& b) { return a.time < b.time; });
        std::vector<std::byte> file =
            encodeHeader(Header{Role::k_server, Fidelity::k_high, "flat", 0});
        for (Record const& r : records) {
            std::vector<std::byte> const one = encodeRecord(r);
            file.insert(file.end(), one.begin(), one.end());
        }
        ReplayReader reader(decodeReplay(file));
        return findHighlights(reader);
    }
};

std::vector<Highlight> ofKind(std::vector<Highlight> const& all, HighlightKind kind) {
    std::vector<Highlight> out;
    for (Highlight const& h : all) {
        if (h.kind == kind) out.push_back(h);
    }
    return out;
}

// ---------------------------------------------------------------- capsuleGapMm

TEST(CapsuleGapTest, APointOnTheAxisAboveTheHeadIsItsHeightAboveTheHeadTop) {
    for (suit::SuitType s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const a = makeAgent(1000.0, 5000.0, 1, s);
        double const head_top = 5000.0 + heightMm(s);
        EXPECT_NEAR(capsuleGapMm(a, Vec3d{1000.0, 0.0, head_top + 250.0}), 250.0, 1e-9);
    }
}

TEST(CapsuleGapTest, APointBesideTheMidSegmentIsItsHorizontalDistanceMinusTheRadius) {
    for (suit::SuitType s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const a = makeAgent(1000.0, 5000.0, 1, s);
        double const mid = 5000.0 + (heightMm(s) / 2.0);
        EXPECT_NEAR(capsuleGapMm(a, Vec3d{1000.0, 800.0, mid}), 800.0 - radiusMm(s), 1e-9);
        EXPECT_NEAR(capsuleGapMm(a, Vec3d{1000.0 - 600.0, 0.0, mid}), 600.0 - radiusMm(s), 1e-9);
    }
}

TEST(CapsuleGapTest, APointBelowTheFeetIsItsDepthBelowTheFeet) {
    for (suit::SuitType s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const a = makeAgent(1000.0, 5000.0, 1, s);
        EXPECT_NEAR(capsuleGapMm(a, Vec3d{1000.0, 0.0, 5000.0 - 120.0}), 120.0, 1e-9);
    }
}

TEST(CapsuleGapTest, APointInsideIsNegative) {
    for (suit::SuitType s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const a = makeAgent(1000.0, 5000.0, 1, s);
        double const mid = 5000.0 + (heightMm(s) / 2.0);
        EXPECT_NEAR(capsuleGapMm(a, Vec3d{1000.0, 0.0, mid}), -radiusMm(s), 1e-9);
    }
}

TEST(CapsuleGapTest, APointExactlyARadiusFromTheSegmentIsOnTheSurface) {
    for (suit::SuitType s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const a = makeAgent(1000.0, 5000.0, 1, s);
        double const r = radiusMm(s);
        double const mid = 5000.0 + (heightMm(s) / 2.0);
        EXPECT_NEAR(capsuleGapMm(a, Vec3d{1000.0 + r, 0.0, mid}), 0.0, 1e-9);
        EXPECT_NEAR(capsuleGapMm(a, Vec3d{1000.0, 0.0, 5000.0 + heightMm(s)}), 0.0, 1e-9);
        EXPECT_NEAR(capsuleGapMm(a, Vec3d{1000.0, 0.0, 5000.0}), 0.0, 1e-9);
    }
}

// ---------------------------------------------------------------- midairScore

TEST(MidairScoreTest, ZeroDistanceAndSpeedScoreZero) { EXPECT_DOUBLE_EQ(midairScore(0, 0.0), 0.0); }

TEST(MidairScoreTest, WithoutSpeedTheScoreIsTheDistanceInMetres) {
    EXPECT_DOUBLE_EQ(midairScore(25'000, 0.0), 25.0);
    EXPECT_DOUBLE_EQ(midairScore(1'500, 0.0), 1.5);
}

TEST(MidairScoreTest, IsMonotoneInDistanceAndInRelativeSpeed) {
    EXPECT_LT(midairScore(10'000, 20.0), midairScore(10'001, 20.0));
    EXPECT_LT(midairScore(10'000, 20.0), midairScore(30'000, 20.0));
    EXPECT_LT(midairScore(10'000, 20.0), midairScore(10'000, 20.5));
    EXPECT_LT(midairScore(10'000, 0.0), midairScore(10'000, 50.0));
}

// ---------------------------------------------------------------- formatHighlightLine

TEST(HighlightKindTokenTest, EachKindHasItsToken) {
    EXPECT_EQ(highlightKindToken(HighlightKind::k_midair_kill), "midair_kill");
    EXPECT_EQ(highlightKindToken(HighlightKind::k_midair_candidate), "midair_candidate");
    EXPECT_EQ(highlightKindToken(HighlightKind::k_capture), "capture");
    EXPECT_EQ(highlightKindToken(HighlightKind::k_multi_kill), "multi_kill");
    EXPECT_EQ(highlightKindToken(HighlightKind::k_long_pass), "long_pass");
    EXPECT_EQ(highlightKindToken(HighlightKind::k_flag_denial), "flag_denial");
    EXPECT_EQ(highlightKindToken(HighlightKind::k_clutch_return), "clutch_return");
}

bool endsWith(std::string const& s, std::string const& tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

TEST(FormatHighlightLineTest, AFlagDenialLineEndsWithExactAndItsMargin) {
    Highlight h;
    h.kind = HighlightKind::k_flag_denial;
    h.time = at(3 * k_s);
    h.start = at(1 * k_s);
    h.subject = 2;
    h.other = 5;
    h.margin_ms = 120;
    std::string const line = formatHighlightLine(h);
    EXPECT_EQ(line.rfind("highlight kind=flag_denial ", 0), 0u) << line;
    EXPECT_TRUE(endsWith(line, " exact=yes margin_ms=120")) << line;
}

TEST(FormatHighlightLineTest, AClutchReturnLineUsesItsTokenAndEndsWithItsMargin) {
    Highlight h;
    h.kind = HighlightKind::k_clutch_return;
    h.margin_ms = 7;
    std::string const line = formatHighlightLine(h);
    EXPECT_EQ(line.rfind("highlight kind=clutch_return ", 0), 0u) << line;
    EXPECT_TRUE(endsWith(line, " exact=yes margin_ms=7")) << line;
}

TEST(FormatHighlightLineTest, AMidairKillLineHasTheFieldsInOrderWithOneDecimalFloats) {
    Highlight h;
    h.kind = HighlightKind::k_midair_kill;
    h.time = at(12'345'678'901);
    h.start = at(10'999'999'999);
    h.subject = 3;
    h.other = 4;
    h.distance_mm = 25'000;
    h.relative_speed_mps = 12.34;
    h.score = 31.26;
    EXPECT_EQ(formatHighlightLine(h),
              "highlight kind=midair_kill time_ms=12345 start_ms=10999 subject=3 other=4 "
              "distance_mm=25000 count=1 rel_mps=12.3 score=31.3 exact=yes margin_ms=0");
}

TEST(FormatHighlightLineTest, AMidairCandidateIsNotExact) {
    Highlight h;
    h.kind = HighlightKind::k_midair_candidate;
    h.time = at(2'000'000'000);
    h.start = at(1'500'000'000);
    h.subject = 1;
    h.other = 2;
    h.distance_mm = 9'000;
    h.relative_speed_mps = 0.0;
    h.score = 9.0;
    h.exact = false;
    EXPECT_EQ(formatHighlightLine(h),
              "highlight kind=midair_candidate time_ms=2000 start_ms=1500 subject=1 other=2 "
              "distance_mm=9000 count=1 rel_mps=0.0 score=9.0 exact=no margin_ms=0");
}

TEST(FormatHighlightLineTest, CaptureMultiKillAndLongPassLines) {
    Highlight capture;
    capture.kind = HighlightKind::k_capture;
    capture.time = at(7'000'500'000);
    capture.start = capture.time;
    capture.subject = 5;
    EXPECT_EQ(formatHighlightLine(capture),
              "highlight kind=capture time_ms=7000 start_ms=7000 subject=5 other=0 "
              "distance_mm=0 count=1 rel_mps=0.0 score=0.0 exact=yes margin_ms=0");

    Highlight multi;
    multi.kind = HighlightKind::k_multi_kill;
    multi.time = at(9'000'000'000);
    multi.start = at(4'000'000'000);
    multi.subject = 6;
    multi.count = 3;
    EXPECT_EQ(formatHighlightLine(multi),
              "highlight kind=multi_kill time_ms=9000 start_ms=4000 subject=6 other=0 "
              "distance_mm=0 count=3 rel_mps=0.0 score=0.0 exact=yes margin_ms=0");

    Highlight pass;
    pass.kind = HighlightKind::k_long_pass;
    pass.time = at(1'000'000);
    pass.start = pass.time;
    pass.subject = 8;
    pass.distance_mm = 42'000;
    EXPECT_EQ(formatHighlightLine(pass),
              "highlight kind=long_pass time_ms=1 start_ms=1 subject=8 other=0 "
              "distance_mm=42000 count=1 rel_mps=0.0 score=0.0 exact=yes margin_ms=0");
}

TEST(FormatHighlightLineTest, MillisecondsTruncateTowardZero) {
    Highlight h;
    h.time = at(1'999'999);
    h.start = at(-1'500'000);
    std::string const line = formatHighlightLine(h);
    EXPECT_NE(line.find(" time_ms=1 "), std::string::npos) << line;
    EXPECT_NE(line.find(" start_ms=-1 "), std::string::npos) << line;
}

// ---------------------------------------------------------------- findHighlights: candidates

constexpr std::uint64_t k_shooter = 1;
constexpr std::uint64_t k_target = 2;
constexpr std::uint64_t k_round = (std::uint64_t{k_shooter} << 32) | 1;
constexpr std::int64_t k_fire_ns = 1'500 * k_ms;
constexpr std::int64_t k_hit_ns = 2'000 * k_ms;
constexpr std::int64_t k_target_x = 12'000;
constexpr std::int64_t k_target_z = 6'000;

weapon::WeaponType midairWeapon() { return weapon::WeaponType::k_disc_launcher_m; }
weapon::WeaponType nonMidairWeapon() { return weapon::WeaponType::k_chaingun_s; }

// Shooter at the origin (team 1), an airborne light target (team 2) high up.
Scene duel() {
    Scene s;
    s.agents = {agent(k_shooter, 1, 0, 0), agent(k_target, 2, k_target_x, k_target_z)};
    return s;
}

// The point `gap` mm outside the light target's capsule, beside its mid-segment.
Vec3Point<ExactLength> besideTarget(std::int64_t gap) {
    auto const r = static_cast<std::int64_t>(radiusMm(suit::SuitType::k_light));
    auto const mid = k_target_z + static_cast<std::int64_t>(heightMm(suit::SuitType::k_light) / 2);
    return pointMm(k_target_x - r - gap, 0, mid);
}

Vec3Point<ExactLength> muzzle() { return pointMm(0, 0, 1'000); }

std::int32_t muzzleTo(Vec3Point<ExactLength> const& end) {
    Vec3Point<ExactLength> const m = muzzle();
    auto const d = [](ExactLength a, ExactLength b) {
        return static_cast<double>((a - b).numerical_value_in(mm));
    };
    return static_cast<std::int32_t>(
        std::lround(std::hypot(d(end.x, m.x), d(end.y, m.y), d(end.z, m.z))));
}

void shoot(Scene& s, Vec3Point<ExactLength> const& end, weapon::WeaponType w = midairWeapon(),
           NetEventKind end_kind = NetEventKind::k_explosion) {
    s.gameEvent(k_fire_ns, NetEventKind::k_fire, k_shooter, k_round, w, muzzle());
    s.gameEvent(k_hit_ns, end_kind, k_shooter, k_round, w, end);
}

TEST(FindHighlightsTest, TheWeaponsUsedHereCountAsTheTestNeeds) {
    ASSERT_TRUE(weapon::countsMidair(midairWeapon()));
    ASSERT_FALSE(weapon::countsMidair(nonMidairWeapon()));
}

TEST(FindHighlightsTest, AnEndJustInsideTheRadiusOfAnAirborneTargetIsOneCandidate) {
    Scene s = duel();
    auto const gap = static_cast<std::int64_t>(k_midair_candidate_radius_mm) - 1;
    shoot(s, besideTarget(gap));
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    Highlight const& h = all[0];
    EXPECT_EQ(h.kind, HighlightKind::k_midair_candidate);
    EXPECT_QUANTITY_EQ(h.time, at(k_hit_ns));
    EXPECT_QUANTITY_EQ(h.start, at(k_fire_ns));
    EXPECT_EQ(h.subject, k_shooter);
    EXPECT_EQ(h.other, k_target);
    EXPECT_EQ(h.distance_mm, muzzleTo(besideTarget(gap)));
    EXPECT_EQ(h.count, 1);
    EXPECT_DOUBLE_EQ(h.score, midairScore(h.distance_mm, h.relative_speed_mps));
    EXPECT_FALSE(h.exact);
}

TEST(FindHighlightsTest, AnEndJustOutsideTheRadiusIsNoCandidate) {
    Scene s = duel();
    shoot(s, besideTarget(static_cast<std::int64_t>(k_midair_candidate_radius_mm) + 1));
    EXPECT_TRUE(s.highlights().empty());
}

TEST(FindHighlightsTest, ADespawnEndsARoundLikeAnExplosion) {
    Scene s = duel();
    shoot(s, besideTarget(100), midairWeapon(), NetEventKind::k_despawn);
    EXPECT_EQ(ofKind(s.highlights(), HighlightKind::k_midair_candidate).size(), 1u);
}

// The duel's round, fired at k_fire_ns, whose despawn at k_hit_ns `change` turns into what is sent.
template <typename Change>
std::vector<Highlight> highlightsWithDespawn(Change change) {
    Scene s = duel();
    NetGameEvent fired;
    fired.kind = NetEventKind::k_fire;
    fired.tick = s.tickAt(k_fire_ns);
    fired.owner = k_shooter;
    fired.projectile_id = k_round;
    fired.weapon = midairWeapon();
    fired.position = muzzle();
    NetGameEvent ended = fired;
    ended.kind = NetEventKind::k_despawn;
    ended.tick = s.tickAt(k_hit_ns);
    ended.position = besideTarget(100);
    s.messages.emplace_back(k_fire_ns, encodeGameEvents({fired}));
    s.messages.emplace_back(k_hit_ns, encodeGameEvents({change(ended, fired)}));
    return s.highlights();
}

TEST(FindHighlightsTest, ADespawnRelativeToItsLaunchGivesTheHighlightOfTheAbsoluteOne) {
    std::vector<Highlight> const absolute =
        highlightsWithDespawn([](NetGameEvent const& ended, NetGameEvent const&) { return ended; });
    std::vector<Highlight> const relative =
        highlightsWithDespawn([](NetGameEvent const& ended, NetGameEvent const& fired) {
            return unbound::testing::relativeToLaunch(ended, fired);
        });
    ASSERT_EQ(absolute.size(), 1u);
    EXPECT_EQ(absolute[0].kind, HighlightKind::k_midair_candidate);
    EXPECT_EQ(relative, absolute);
}

TEST(FindHighlightsTest, AnEndWithoutAPlaceGivesNoCandidate) {
    EXPECT_TRUE(highlightsWithDespawn([](NetGameEvent const& ended, NetGameEvent const&) {
                    return unbound::testing::withoutPlace(ended);
                }).empty());
}

TEST(FindHighlightsTest, AGroundedTargetIsNoCandidate) {
    Scene s = duel();
    s.agents[1].live.body.grounded = true;
    shoot(s, besideTarget(100));
    EXPECT_TRUE(s.highlights().empty());
}

TEST(FindHighlightsTest, ANearerTeammateIsSkippedForTheNextHostileAgent) {
    Scene s = duel();
    // A teammate of the shooter right where the round ends.
    PlayerState mate = agent(3, 1, 0, 0);
    Vec3Point<ExactLength> const end = besideTarget(200);
    mate.live.body.position = Vec3Point<ExactLength>{
        end.x, end.y,
        end.z -
            exactLengthFromMm(static_cast<std::int64_t>(heightMm(suit::SuitType::k_light) / 2))};
    mate.live.body.prev_position = mate.live.body.position;
    s.agents.push_back(mate);
    shoot(s, end);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].kind, HighlightKind::k_midair_candidate);
    EXPECT_EQ(all[0].other, k_target);
}

TEST(FindHighlightsTest, AWeaponThatDoesNotCountMidairGivesNoCandidate) {
    Scene s = duel();
    shoot(s, besideTarget(100), nonMidairWeapon());
    EXPECT_TRUE(s.highlights().empty());
}

TEST(FindHighlightsTest, AnEndWhoseFireIsNotInTheFileGivesNoCandidate) {
    Scene s = duel();
    s.gameEvent(k_hit_ns, NetEventKind::k_explosion, k_shooter, k_round, midairWeapon(),
                besideTarget(100));
    EXPECT_TRUE(s.highlights().empty());
}

TEST(FindHighlightsTest, EventTicksMapToRecordingTimeThroughTheLocalWorldTickOffset) {
    Scene s = duel();
    s.tick_offset_ns = 37 * k_s;
    shoot(s, besideTarget(100));
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].kind, HighlightKind::k_midair_candidate);
    EXPECT_QUANTITY_EQ(all[0].time, at(k_hit_ns));
    EXPECT_QUANTITY_EQ(all[0].start, at(k_fire_ns));
}

TEST(FindHighlightsTest, AFileWithoutEventsHasNoHighlights) {
    EXPECT_TRUE(duel().highlights().empty());
}

// ---------------------------------------------------------------- findHighlights: midair kills

TEST(FindHighlightsTest, AMidairKillAbsorbsItsMatchingCandidateAndTakesItsStart) {
    Scene s = duel();
    Vec3Point<ExactLength> const end = besideTarget(100);
    shoot(s, end);
    std::int64_t const kill_ns = k_hit_ns + (100 * k_ms);
    s.kill(kill_ns, k_shooter, k_target, true, muzzleTo(end) + 500);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    Highlight const& h = all[0];
    EXPECT_EQ(h.kind, HighlightKind::k_midair_kill);
    EXPECT_QUANTITY_EQ(h.time, at(kill_ns));
    EXPECT_QUANTITY_EQ(h.start, at(k_fire_ns));
    EXPECT_EQ(h.subject, k_shooter);
    EXPECT_EQ(h.other, k_target);
    EXPECT_EQ(h.distance_mm, muzzleTo(end) + 500);
    EXPECT_DOUBLE_EQ(h.score, midairScore(h.distance_mm, h.relative_speed_mps));
    EXPECT_TRUE(h.exact);
}

TEST(FindHighlightsTest, AMidairKillWithoutACandidateStartsTwoSecondsBefore) {
    Scene s = duel();
    std::int64_t const kill_ns = 5 * k_s;
    s.kill(kill_ns, k_shooter, k_target, true, 30'000);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].kind, HighlightKind::k_midair_kill);
    EXPECT_QUANTITY_EQ(all[0].time, at(kill_ns));
    EXPECT_QUANTITY_EQ(all[0].start, at(kill_ns - (2 * k_s)));
    EXPECT_EQ(all[0].distance_mm, 30'000);
}

TEST(FindHighlightsTest, AMidairKillsFallbackStartIsClampedToTheReplayStart) {
    Scene s = duel();
    s.first_ns = 400 * k_ms;
    std::int64_t const kill_ns = 1 * k_s;
    s.kill(kill_ns, k_shooter, k_target, true, 30'000);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_QUANTITY_EQ(all[0].start, at(s.first_ns));
}

TEST(FindHighlightsTest, ANonMidairKillIsNoMidairKill) {
    Scene s = duel();
    s.kill(3 * k_s, k_shooter, k_target, false);
    EXPECT_TRUE(s.highlights().empty());
}

// ---------------------------------------------------------------- findHighlights: multi-kills

TEST(FindHighlightsTest, TwoKillsExactlyTheWindowApartAreAMultiKillOfTwo) {
    Scene s = duel();
    std::int64_t const first = 1 * k_s;
    std::int64_t const second = first + k_multi_kill_window_ns;
    s.kill(first, k_shooter, k_target);
    s.kill(second, k_shooter, 3);
    std::vector<Highlight> const multi = ofKind(s.highlights(), HighlightKind::k_multi_kill);
    ASSERT_EQ(multi.size(), 1u);
    EXPECT_EQ(multi[0].count, 2);
    EXPECT_EQ(multi[0].subject, k_shooter);
    EXPECT_QUANTITY_EQ(multi[0].time, at(second));
    EXPECT_QUANTITY_EQ(multi[0].start, at(first));
}

TEST(FindHighlightsTest, TwoKillsOneMillisecondPastTheWindowAreNoMultiKill) {
    Scene s = duel();
    s.kill(1 * k_s, k_shooter, k_target);
    s.kill((1 * k_s) + k_multi_kill_window_ns + k_ms, k_shooter, 3);
    EXPECT_TRUE(ofKind(s.highlights(), HighlightKind::k_multi_kill).empty());
}

TEST(FindHighlightsTest, ThreeChainedKillsAreOneMultiKillOfThree) {
    Scene s = duel();
    s.kill(1 * k_s, k_shooter, k_target);
    s.kill(3 * k_s, k_shooter, 3);
    s.kill(6 * k_s, k_shooter, 4);
    std::vector<Highlight> const multi = ofKind(s.highlights(), HighlightKind::k_multi_kill);
    ASSERT_EQ(multi.size(), 1u);
    EXPECT_EQ(multi[0].count, 3);
    EXPECT_QUANTITY_EQ(multi[0].start, at(1 * k_s));
    EXPECT_QUANTITY_EQ(multi[0].time, at(6 * k_s));
}

TEST(FindHighlightsTest, KillsByDifferentKillersDoNotChain) {
    Scene s = duel();
    s.kill(1 * k_s, k_shooter, 3);
    s.kill(2 * k_s, k_target, 4);
    EXPECT_TRUE(ofKind(s.highlights(), HighlightKind::k_multi_kill).empty());
}

TEST(FindHighlightsTest, ASuicideIsNeitherAKillNorAChainLink) {
    Scene s = duel();
    // Without the suicide in the middle the two kills are too far apart to chain.
    s.kill(1 * k_s, k_shooter, k_target);
    s.kill(5 * k_s, k_shooter, k_shooter, true, 20'000);
    s.kill(9 * k_s, k_shooter, 3);
    std::vector<Highlight> const all = s.highlights();
    EXPECT_TRUE(ofKind(all, HighlightKind::k_multi_kill).empty());
    EXPECT_TRUE(ofKind(all, HighlightKind::k_midair_kill).empty());
}

// ---------------------------------------------------------------- findHighlights: flags

constexpr std::uint64_t k_catcher = 2;  // the duel's target, team 2

TEST(FindHighlightsTest, ACatchJustShortOfTheMinimumIsNoLongPass) {
    Scene s = duel();
    s.flagTaken(2 * k_s, k_catcher, 1, k_long_pass_min_mm - 1);
    EXPECT_TRUE(s.highlights().empty());
}

TEST(FindHighlightsTest, ACatchOfTheMinimumByAnEnemyOfTheFlagIsOneLongPass) {
    Scene s = duel();
    s.flagTaken(2 * k_s, k_catcher, 1, k_long_pass_min_mm);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].kind, HighlightKind::k_long_pass);
    EXPECT_QUANTITY_EQ(all[0].time, at(2 * k_s));
    EXPECT_QUANTITY_EQ(all[0].start, at(2 * k_s));
    EXPECT_EQ(all[0].subject, k_catcher);
    EXPECT_EQ(all[0].distance_mm, k_long_pass_min_mm);
    EXPECT_TRUE(all[0].exact);
}

TEST(FindHighlightsTest, ACatchByTheFlagsOwnTeamIsNoLongPass) {
    Scene s = duel();
    s.flagTaken(2 * k_s, k_catcher, 2, k_long_pass_min_mm + 5'000);
    EXPECT_TRUE(s.highlights().empty());
}

TEST(FindHighlightsTest, ACaptureIsOneHighlight) {
    Scene s = duel();
    s.capture(4 * k_s, k_shooter);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].kind, HighlightKind::k_capture);
    EXPECT_QUANTITY_EQ(all[0].time, at(4 * k_s));
    EXPECT_QUANTITY_EQ(all[0].start, at(4 * k_s));
    EXPECT_EQ(all[0].subject, k_shooter);
    EXPECT_TRUE(all[0].exact);
}

// ---------------------------------------------------------------- findHighlights: flag denials

TEST(FindHighlightsTest, AFlagDenialEventOfDetailZeroIsOneFlagDenial) {
    Scene s = duel();
    std::int64_t const t = 5 * k_s;
    s.flagDenial(t, k_shooter, k_target, 0, 120);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    Highlight const& h = all[0];
    EXPECT_EQ(h.kind, HighlightKind::k_flag_denial);
    EXPECT_QUANTITY_EQ(h.time, at(t));
    EXPECT_QUANTITY_EQ(h.start, at(t - k_flag_denial_lead_ns));
    EXPECT_EQ(h.subject, k_shooter);
    EXPECT_EQ(h.other, k_target);
    EXPECT_EQ(h.margin_ms, 120);
    EXPECT_EQ(h.distance_mm, 0);
    EXPECT_EQ(h.count, 1);
    EXPECT_TRUE(h.exact);
}

TEST(FindHighlightsTest, AFlagDenialEventOfDetailOneIsOneClutchReturn) {
    Scene s = duel();
    std::int64_t const t = 6 * k_s;
    s.flagDenial(t, k_target, k_shooter, 1, 45);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    Highlight const& h = all[0];
    EXPECT_EQ(h.kind, HighlightKind::k_clutch_return);
    EXPECT_QUANTITY_EQ(h.time, at(t));
    EXPECT_QUANTITY_EQ(h.start, at(t - k_flag_denial_lead_ns));
    EXPECT_EQ(h.subject, k_target);
    EXPECT_EQ(h.other, k_shooter);
    EXPECT_EQ(h.margin_ms, 45);
    EXPECT_EQ(h.distance_mm, 0);
    EXPECT_EQ(h.count, 1);
    EXPECT_TRUE(h.exact);
}

// decodeMatchEvent rejects a k_flag_denial detail above 1, and findHighlights skips a datagram
// that fails to decode, so a recorded detail 7 gives no highlight rather than a k_flag_denial.
TEST(FindHighlightsTest, AFlagDenialEventOfAnUndecodableDetailIsSkipped) {
    Scene s = duel();
    s.flagDenial(5 * k_s, k_shooter, k_target, 7, 300);
    s.flagDenial(6 * k_s, k_shooter, k_target, 0, 300);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].kind, HighlightKind::k_flag_denial);
    EXPECT_QUANTITY_EQ(all[0].time, at(6 * k_s));
}

TEST(FindHighlightsTest, AFlagDenialKeepsAnOtherOfZero) {
    Scene s = duel();
    s.flagDenial(5 * k_s, k_shooter, 0, 0, 10);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].subject, k_shooter);
    EXPECT_EQ(all[0].other, 0u);
}

TEST(FindHighlightsTest, AFlagDenialCloserThanTheLeadToTheStartIsClampedToTheReplayStart) {
    Scene s = duel();
    s.first_ns = 400 * k_ms;
    std::int64_t const t = s.first_ns + k_flag_denial_lead_ns - k_step_ns;
    s.flagDenial(t, k_shooter, k_target, 1, 50);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_QUANTITY_EQ(all[0].time, at(t));
    EXPECT_QUANTITY_EQ(all[0].start, at(s.first_ns));
}

TEST(FindHighlightsTest, EveryFlagDenialEventGivesOneHighlight) {
    Scene s = duel();
    s.flagDenial(3 * k_s, k_shooter, k_target, 0, 10);
    s.flagDenial(7 * k_s, k_target, k_shooter, 1, 20);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].kind, HighlightKind::k_flag_denial);
    EXPECT_EQ(all[1].kind, HighlightKind::k_clutch_return);
}

TEST(FindHighlightsTest, AFileWithoutFlagDenialEventsHasNoDenialKinds) {
    Scene s = duel();
    s.capture(4 * k_s, k_shooter);
    s.kill(6 * k_s, k_shooter, k_target, true, 25'000);
    std::vector<Highlight> const all = s.highlights();
    EXPECT_FALSE(all.empty());
    EXPECT_TRUE(ofKind(all, HighlightKind::k_flag_denial).empty());
    EXPECT_TRUE(ofKind(all, HighlightKind::k_clutch_return).empty());
}

// ---------------------------------------------------------------- findHighlights: order

TEST(FindHighlightsTest, ACaptureAndAFlagDenialAtOneTimeFollowEnumOrder) {
    Scene s = duel();
    s.flagDenial(4 * k_s, k_target, k_shooter, 0, 90);
    s.capture(4 * k_s, k_shooter);
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].kind, HighlightKind::k_capture);
    EXPECT_EQ(all[1].kind, HighlightKind::k_flag_denial);
}

TEST(FindHighlightsTest, HighlightsAreOrderedByTimeThenKind) {
    Scene s = duel();
    // In file order: a long pass and a capture at the same time, then an earlier-in-time candidate
    // whose end message comes later in the file.
    s.flagTaken(4 * k_s, k_catcher, 1, k_long_pass_min_mm);
    s.capture(4 * k_s, k_shooter);
    s.kill(6 * k_s, k_shooter, 3, true, 25'000);
    shoot(s, besideTarget(100));
    std::vector<Highlight> const all = s.highlights();
    ASSERT_EQ(all.size(), 4u);
    EXPECT_EQ(all[0].kind, HighlightKind::k_midair_candidate);
    EXPECT_EQ(all[1].kind, HighlightKind::k_capture);
    EXPECT_EQ(all[2].kind, HighlightKind::k_long_pass);
    EXPECT_EQ(all[3].kind, HighlightKind::k_midair_kill);
    for (std::size_t i = 1; i < all.size(); ++i) {
        EXPECT_LE(all[i - 1].time, all[i].time);
    }
}

}  // namespace
}  // namespace unbound::replay
