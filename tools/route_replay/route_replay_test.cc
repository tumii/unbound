/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// route_replay.hpp: the CLI grammar, the recorded replay against a hand-stepped RouteRun and
// rollRoute on the flat course, the capture tail, determinism and the stdout line.

#include "tools/route_replay/route_replay.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_follow.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/route_search/route_run.hpp"
#include "tools/route_search/route_search.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::route_replay {
namespace {

namespace fs = std::filesystem;

// ---- parseRouteReplayArgs ----

std::variant<RouteReplayArgs, std::string> parse(std::vector<std::string_view> const& args) {
    return parseRouteReplayArgs(std::span<std::string_view const>(args));
}

std::string errorOf(std::vector<std::string_view> const& args) {
    auto const r = parse(args);
    if (!std::holds_alternative<std::string>(r)) return "<parsed>";
    return std::get<std::string>(r);
}

TEST(ParseRouteReplayArgs, AllThreeFlagsInAnyOrder) {
    RouteReplayArgs const want{"r.json", "o.replay.ubd", 500};
    for (auto const& args : std::vector<std::vector<std::string_view>>{
             {"--route", "r.json", "--out", "o.replay.ubd", "--tail-ms", "500"},
             {"--tail-ms", "500", "--out", "o.replay.ubd", "--route", "r.json"},
             {"--out", "o.replay.ubd", "--tail-ms", "500", "--route", "r.json"}}) {
        auto const r = parse(args);
        ASSERT_TRUE(std::holds_alternative<RouteReplayArgs>(r));
        EXPECT_EQ(want, std::get<RouteReplayArgs>(r));
    }
}

TEST(ParseRouteReplayArgs, TailDefaultsWhenAbsent) {
    auto const r = parse({"--route", "r.json", "--out", "o.replay.ubd"});
    ASSERT_TRUE(std::holds_alternative<RouteReplayArgs>(r));
    EXPECT_EQ(k_default_tail_ms, std::get<RouteReplayArgs>(r).tail_ms);
}

TEST(ParseRouteReplayArgs, RepeatedFlagLastWins) {
    auto const r = parse({"--route", "a.json", "--out", "a.replay.ubd", "--tail-ms", "100",
                          "--route", "b.json", "--out", "b.replay.ubd", "--tail-ms", "200"});
    ASSERT_TRUE(std::holds_alternative<RouteReplayArgs>(r));
    EXPECT_EQ((RouteReplayArgs{"b.json", "b.replay.ubd", 200}), std::get<RouteReplayArgs>(r));
}

TEST(ParseRouteReplayArgs, TailBoundsAccepted) {
    std::string const max = std::to_string(k_max_tail_ms);
    for (std::string const& v : {std::string("0"), max}) {
        auto const r = parse({"--route", "r.json", "--out", "o.replay.ubd", "--tail-ms", v});
        ASSERT_TRUE(std::holds_alternative<RouteReplayArgs>(r)) << v;
        EXPECT_EQ(std::stoi(v), std::get<RouteReplayArgs>(r).tail_ms);
    }
}

TEST(ParseRouteReplayArgs, TailOutOfRangeOrMalformedRejected) {
    std::string const over = std::to_string(k_max_tail_ms + 10);
    for (std::string const& v :
         {std::string("-10"), over, std::string("15"), std::string("abc"), std::string("20x")}) {
        EXPECT_EQ("invalid value for --tail-ms: '" + v + "'",
                  errorOf({"--route", "r.json", "--out", "o.replay.ubd", "--tail-ms", v}));
    }
}

TEST(ParseRouteReplayArgs, UnknownFlag) {
    EXPECT_EQ("unknown flag '--bogus'", errorOf({"--route", "r.json", "--bogus", "x"}));
}

TEST(ParseRouteReplayArgs, UnknownFlagBeforeMissingRoute) {
    EXPECT_EQ("unknown flag '--bogus'", errorOf({"--out", "o.replay.ubd", "--bogus"}));
}

TEST(ParseRouteReplayArgs, FlagErrorsLeftToRight) {
    EXPECT_EQ("invalid value for --tail-ms: 'x'",
              errorOf({"--tail-ms", "x", "--bogus", "--route", "r.json"}));
    EXPECT_EQ("unknown flag '--bogus'", errorOf({"--bogus", "--tail-ms", "x"}));
}

TEST(ParseRouteReplayArgs, MissingRouteBeforeMissingOut) {
    EXPECT_EQ("missing --route", errorOf({"--tail-ms", "100"}));
}

TEST(ParseRouteReplayArgs, MissingOutBeforeSuffix) {
    EXPECT_EQ("missing --out", errorOf({"--route", "r.json"}));
}

TEST(ParseRouteReplayArgs, OutSuffixChecked) {
    EXPECT_EQ("--out must end in .replay.ubd", errorOf({"--route", "r.json", "--out", "o.json"}));
}

TEST(ParseRouteReplayArgs, AnOutEndingInTheReplaySuffixParses) {
    std::string const out = "o" + std::string(k_replay_file_suffix);
    std::vector<std::string_view> const args{"--route", "r.json", "--out", out};
    EXPECT_TRUE(std::holds_alternative<RouteReplayArgs>(parseRouteReplayArgs(args)));
}

TEST(ParseRouteReplayArgs, AnOldUbreplayOutIsRefusedNamingTheReplaySuffix) {
    EXPECT_EQ("--out must end in " + std::string(k_replay_file_suffix),
              errorOf({"--route", "r.json", "--out", "o.ubreplay"}));
}

TEST(ParseRouteReplayArgs, TrailingFlagMissingValue) {
    EXPECT_EQ("missing value for --out", errorOf({"--route", "r.json", "--out"}));
    EXPECT_EQ("missing value for --route", errorOf({"--out", "o.replay.ubd", "--route"}));
    EXPECT_EQ("missing value for --tail-ms",
              errorOf({"--route", "r.json", "--out", "o.replay.ubd", "--tail-ms"}));
}

TEST(ParseRouteReplayArgs, EmptyArgvMissingRoute) { EXPECT_EQ("missing --route", errorOf({})); }

// ---- recordRouteReplay on the flat course ----

GameMap const& course() {
    static GameMap const* const k_map = new GameMap(route_search::flatFlagCourse());
    return *k_map;
}

// Route C: the best team-1 light seed on the flat course (it grabs and captures).
route::Route const& capturingRoute() {
    static route::Route const* const k_route = [] {
        route_search::SearchOptions opts;
        opts.team = 1;
        opts.suit = suit::SuitType::k_light;
        opts.jobs = 8;
        opts.max_rollouts_per_start = 0;
        return new route::Route(route_search::searchRoute(course(), "flat", opts).route);
    }();
    return *k_route;
}

fs::path scratch(std::string_view sub = "a") {
    ::testing::TestInfo const* info = ::testing::UnitTest::GetInstance()->current_test_info();
    fs::path const dir = fs::path(::testing::TempDir()) / "route_replay_test" / info->name() / sub;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

std::vector<std::byte> readBytes(fs::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

replay::ReplayReader readerFor(fs::path const& path) {
    return replay::ReplayReader(replay::decodeReplay(readBytes(path)));
}

PlayerState const* runnerIn(WorldState const& world) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_ego_agent_id) return &a;
    }
    return nullptr;
}

NanosecondI64 tickTime(std::int64_t k) { return NanosecondI64{k * k_physics_tick_ns * ns}; }

TEST(RecordRouteReplay, FileHeaderSpanAndViewer) {
    route::Route const& c = capturingRoute();
    RouteReplayResult const res = recordRouteReplay(course(), c, k_default_tail_ms, scratch());
    ASSERT_TRUE(fs::exists(res.file));
    replay::ReplayReader reader = readerFor(res.file);
    EXPECT_EQ(replay::Role::k_server, reader.header().role);
    EXPECT_EQ(replay::Fidelity::k_high, reader.header().fidelity);
    EXPECT_EQ(c.map_name, reader.header().map_stem);
    EXPECT_QUANTITY_EQ(tickTime(res.run_ticks - 1), NanosecondI64{reader.end() - reader.start()});
    std::int64_t const last = res.run_ticks - 1;
    for (std::int64_t k : {std::int64_t{0}, last / 2, last}) {
        auto const v = reader.viewerAt(tickTime(k));
        ASSERT_TRUE(v.has_value()) << k;
        EXPECT_EQ(k_ego_agent_id, *v) << k;
    }
}

TEST(RecordRouteReplay, WorldsMatchHandSteppedRun) {
    route::Route const& c = capturingRoute();
    RouteReplayResult const res = recordRouteReplay(course(), c, k_default_tail_ms, scratch());
    ASSERT_GE(res.grab_tick, 0);
    replay::ReplayReader reader = readerFor(res.file);

    std::int64_t const last = res.run_ticks - 1;
    std::vector<std::int64_t> const checks{0, res.grab_tick, last};
    route::RouteRun run = route::startRouteRun(course(), c);
    std::int64_t steps = 0;
    for (std::int64_t k : checks) {
        while (steps < k + 1) {
            ASSERT_NE(nullptr, route::routeRunner(run));
            (void)route::stepRouteRun(course(), c, &run);
            ++steps;
        }
        PlayerState const* want = route::routeRunner(run);
        WorldState const got_world = reader.worldAt(tickTime(k));
        PlayerState const* got = runnerIn(got_world);
        ASSERT_NE(nullptr, want) << k;
        ASSERT_NE(nullptr, got) << k;
        EXPECT_QUANTITY_EQ(want->live.body.position.x, got->live.body.position.x) << k;
        EXPECT_QUANTITY_EQ(want->live.body.position.y, got->live.body.position.y) << k;
        EXPECT_QUANTITY_EQ(want->live.body.position.z, got->live.body.position.z) << k;
    }
    EXPECT_EQ(res.run_ticks, run.run_ticks);
}

TEST(RecordRouteReplay, GrabAndCaptureMatchRollRoute) {
    route::Route const& c = capturingRoute();
    RouteReplayResult const res = recordRouteReplay(course(), c, k_default_tail_ms, scratch());
    route::RouteScore const score = route_search::rollRoute(course(), c, {}).score;
    ASSERT_NE(route::RouteEnd::k_stalled, score.end);
    EXPECT_GE(score.capture_tick, 0);
    EXPECT_EQ(score.grab_tick, res.grab_tick);
    EXPECT_EQ(score.capture_tick, res.capture_tick);
    EXPECT_EQ(RouteReplayEnd::k_captured, res.end);
}

TEST(RecordRouteReplay, TailAddsRunTicksAfterCapture) {
    route::Route const& c = capturingRoute();
    RouteReplayResult const none = recordRouteReplay(course(), c, 0, scratch("zero"));
    RouteReplayResult const dflt =
        recordRouteReplay(course(), c, k_default_tail_ms, scratch("default"));
    ASSERT_EQ(RouteReplayEnd::k_captured, none.end);
    ASSERT_EQ(RouteReplayEnd::k_captured, dflt.end);
    EXPECT_EQ(none.capture_tick + 1, none.run_ticks);
    EXPECT_EQ(k_default_tail_ms / 10, dflt.run_ticks - none.run_ticks);
    EXPECT_EQ(none.capture_tick, dflt.capture_tick);
    EXPECT_LT(dflt.run_ticks, route::k_max_rollout_ticks);
}

TEST(RecordRouteReplay, EqualArgumentsGiveIdenticalFiles) {
    route::Route const& c = capturingRoute();
    RouteReplayResult const a = recordRouteReplay(course(), c, k_default_tail_ms, scratch("a"));
    RouteReplayResult const b = recordRouteReplay(course(), c, k_default_tail_ms, scratch("b"));
    EXPECT_EQ(a.file.filename(), b.file.filename());
    std::vector<std::byte> const ba = readBytes(a.file);
    ASSERT_FALSE(ba.empty());
    EXPECT_TRUE(ba == readBytes(b.file));
}

// ---- routeReplayLine ----

route::Route lineRoute() {
    route::Route r;
    r.map_name = "flat";
    r.team = 2;
    r.suit = suit::SuitType::k_light;
    return r;
}

TEST(RouteReplayLine, GrabAndCapture) {
    RouteReplayResult res;
    res.run_ticks = 900;
    res.grab_tick = 300;
    res.capture_tick = 700;
    res.end = RouteReplayEnd::k_captured;
    EXPECT_EQ(
        "route_replay map=flat team=2 suit=light end=captured run_ticks=900 "
        "grab_ms=3000 capture_ms=7000 return_ms=4000 out=x.replay.ubd",
        routeReplayLine(lineRoute(), res, "x.replay.ubd"));
}

TEST(RouteReplayLine, GrabOnly) {
    RouteReplayResult res;
    res.run_ticks = 12000;
    res.grab_tick = 250;
    res.end = RouteReplayEnd::k_timeout;
    EXPECT_EQ(
        "route_replay map=flat team=2 suit=light end=timeout run_ticks=12000 "
        "grab_ms=2500 capture_ms=-1 return_ms=-1 out=o.replay.ubd",
        routeReplayLine(lineRoute(), res, "o.replay.ubd"));
}

TEST(RouteReplayLine, Neither) {
    RouteReplayResult res;
    res.run_ticks = 40;
    res.end = RouteReplayEnd::k_lost_body;
    EXPECT_EQ(
        "route_replay map=flat team=2 suit=light end=lost_body run_ticks=40 "
        "grab_ms=-1 capture_ms=-1 return_ms=-1 out=o.replay.ubd",
        routeReplayLine(lineRoute(), res, "o.replay.ubd"));
}

TEST(RouteReplayLine, SuitTokenFollowsRouteSuit) {
    RouteReplayResult res;
    res.run_ticks = 40;
    res.end = RouteReplayEnd::k_lost_body;
    route::Route r = lineRoute();
    r.suit = suit::SuitType::k_medium;
    EXPECT_NE(std::string::npos, routeReplayLine(r, res, "o.replay.ubd").find(" suit=medium "));
    r.suit = suit::SuitType::k_heavy;
    EXPECT_NE(std::string::npos, routeReplayLine(r, res, "o.replay.ubd").find(" suit=heavy "));
}

}  // namespace
}  // namespace unbound::route_replay
