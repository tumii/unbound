/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Route JSON round trips and errors, the trace TSV layout and the CLI grammar.

#include "tools/route_search/route_io.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_file.hpp"
#include "tools/route_search/route_run.hpp"
#include "tools/route_search/route_search.hpp"
#include "unbound/common/suit/suit_type.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

RouteStands someStands() { return RouteStands{{-400000, 0, 0}, {400000, 1000, 2500}}; }

Route sampleRoute() {
    Route r;
    r.map_name = "katabatic_ta";
    r.team = 2;
    r.suit = suit::SuitType::k_medium;
    r.spawn_x_mm = -123456;
    r.spawn_y_mm = 7890;
    r.approach = {{1000, -2000}, {300000, 45000}};
    r.ret = {{-5, 6}};
    r.policies = {{90, 10, LegMode::k_high, LegJump::k_disc_45_behind},
                  {70, 0, LegMode::k_low, LegJump::k_none},
                  {100, 99, LegMode::k_default, LegJump::k_disc_45_behind},
                  {80, 30},
                  {55, 54, LegMode::k_high, LegJump::k_none}};
    r.enemy_arrive_dz_mm = -2500;
    r.home_arrive_dz_mm = 1500;
    r.limits = HumanLimits{400, 25};
    return r;
}

RouteScore sampleScore() {
    RouteScore s;
    s.tier = 4;
    s.grab_tick = 1200;
    s.capture_tick = 3400;
    s.min_gap_enemy_mm = 0;
    s.min_gap_home_mm = 17;
    s.start_armor = 75;
    s.end_armor = 20;
    s.max_hspeed_mm_s = 61234;
    s.end = RouteEnd::k_captured;
    s.ticks = 3401;
    return s;
}

std::string validJson() { return routeToJson(sampleRoute(), someStands(), sampleScore()); }

void expectError(std::string const& text) {
    RouteParse const p = parseRouteJson(text);
    EXPECT_FALSE(p.route.has_value()) << text;
    EXPECT_FALSE(p.score.has_value()) << text;
    EXPECT_FALSE(p.error.empty()) << text;
}

/// validJson() with the first occurrence of `from` replaced by `to`.
std::string patched(std::string_view from, std::string_view to) {
    std::string s = validJson();
    std::size_t const at = s.find(from);
    EXPECT_NE(at, std::string::npos) << from;
    if (at != std::string::npos) s.replace(at, from.size(), to);
    return s;
}

TEST(RouteJson, RoundTripsWithScore) {
    RouteParse const p = parseRouteJson(validJson());
    ASSERT_TRUE(p.route.has_value()) << p.error;
    EXPECT_EQ(*p.route, sampleRoute());
    ASSERT_TRUE(p.score.has_value());
    EXPECT_EQ(*p.score, sampleScore());
    EXPECT_TRUE(p.error.empty());
}

TEST(RouteJson, RoundTripsWithoutScore) {
    Route r = sampleRoute();
    r.ret.clear();
    r.policies.resize(r.approach.size() + 2);
    RouteParse const p = parseRouteJson(routeToJson(r, someStands(), std::nullopt));
    ASSERT_TRUE(p.route.has_value()) << p.error;
    EXPECT_EQ(*p.route, r);
    EXPECT_FALSE(p.score.has_value());
}

TEST(RouteJson, RoundTripsEveryEndKind) {
    for (RouteEnd e :
         {RouteEnd::k_captured, RouteEnd::k_timeout, RouteEnd::k_stalled, RouteEnd::k_lost_body}) {
        RouteScore s = sampleScore();
        s.end = e;
        RouteParse const p = parseRouteJson(routeToJson(sampleRoute(), someStands(), s));
        ASSERT_TRUE(p.score.has_value()) << p.error;
        EXPECT_EQ(*p.score, s);
    }
}

TEST(RouteJson, IgnoresUnknownKeysAndSpawnYaw) {
    std::string const text = patched("\"map\"", "\"extra\": {\"x\": [1, 2]}, \"map\"");
    RouteParse const p = parseRouteJson(text);
    ASSERT_TRUE(p.route.has_value()) << p.error;
    EXPECT_EQ(*p.route, sampleRoute());

    std::string const no_yaw = patched("\"spawn_yaw_deg\"", "\"spawn_yaw_ignored\"");
    RouteParse const q = parseRouteJson(no_yaw);
    ASSERT_TRUE(q.route.has_value()) << q.error;
    EXPECT_EQ(*q.route, sampleRoute());
}

TEST(RouteJson, InvalidJsonOrNonObjectIsAnError) {
    expectError("{");
    expectError("not json");
    expectError("[1, 2]");
    expectError("42");
}

TEST(RouteJson, MissingRequiredKeyIsAnError) {
    for (std::string_view key : {"\"map\"", "\"team\"", "\"suit\"", "\"weapons\"", "\"spawn_mm\"",
                                 "\"approach_mm\"", "\"return_mm\"", "\"policies\"",
                                 "\"enemy_arrive_dz_mm\"", "\"home_arrive_dz_mm\"", "\"limits\""}) {
        std::string renamed(key);
        renamed.insert(1, "zz_");
        expectError(patched(key, renamed));
    }
}

TEST(RouteJson, WrongTypeIsAnError) {
    expectError(patched("\"team\": 2", "\"team\": \"2\""));
    expectError(patched("\"team\": 2", "\"team\": 99999"));
    expectError(patched("\"map\": \"katabatic_ta\"", "\"map\": 3"));
    expectError(patched("\"jump\": \"disc_45_behind\"", "\"jump\": 1"));
    expectError(patched("\"end\": \"captured\"", "\"end\": \"won\""));
    expectError(patched("\"tier\": 4", "\"tier\": 4.5"));
}

TEST(RouteJson, UnknownSuitOrWeaponNameIsAnError) {
    expectError(patched("\"suit\": \"medium\"", "\"suit\": \"titan\""));
    std::string const text = validJson();
    std::size_t const at = text.find("\"none\"");
    ASSERT_NE(at, std::string::npos);
    std::string bad = text;
    bad.replace(at, 6, "\"spoon\"");
    expectError(bad);
}

TEST(RouteJson, WeaponsArrayNotOfSixIsAnError) {
    std::string const text = validJson();
    std::size_t const at = text.find("\"none\"");
    ASSERT_NE(at, std::string::npos);
    std::string extra = text;
    extra.replace(at, 6, "\"none\", \"none\"");
    expectError(extra);
}

TEST(RouteJson, CoordinatePairNotOfTwoIsAnError) { expectError(patched("-123456", "-123456, 5")); }

TEST(RouteJson, ShapeInvalidResultIsAnError) {
    expectError(patched("\"team\": 2", "\"team\": 3"));
    expectError(patched("\"jet_on_pct\": 90", "\"jet_on_pct\": 5"));
}

TEST(RouteJson, RoundTripsEveryModeAndJump) {
    for (LegMode m : {LegMode::k_default, LegMode::k_low, LegMode::k_high}) {
        for (LegJump j : {LegJump::k_none, LegJump::k_disc_45_behind}) {
            Route r = sampleRoute();
            for (LegPolicy& p : r.policies) {
                p.mode = m;
                p.jump = j;
            }
            RouteParse const p = parseRouteJson(routeToJson(r, someStands(), std::nullopt));
            ASSERT_TRUE(p.route.has_value()) << p.error;
            EXPECT_EQ(*p.route, r);
        }
    }
}

TEST(RouteJson, MissingModeOrJumpIsAnError) {
    expectError(patched("\"mode\": \"high\"", "\"mode_x\": \"high\""));
    expectError(patched("\"jump\": \"none\"", "\"jump_x\": \"none\""));
}

TEST(RouteJson, UnknownModeOrJumpNameIsAnError) {
    expectError(patched("\"mode\": \"high\"", "\"mode\": \"medium\""));
    expectError(patched("\"mode\": \"low\"", "\"mode\": \"Low\""));
    expectError(patched("\"jump\": \"disc_45_behind\"", "\"jump\": \"disc\""));
}

TEST(RouteJson, NonStringModeOrJumpIsAnError) {
    expectError(patched("\"mode\": \"high\"", "\"mode\": 2"));
    expectError(patched("\"jump\": \"none\"", "\"jump\": false"));
}

TEST(RouteJson, DiscKeyWithoutModeIsAnError) {
    expectError(patched("\"mode\": \"high\"", "\"disc\": true"));
}

TEST(RouteTraceTsv, HeaderAndOneLineOfTwentyFieldsPerRow) {
    std::vector<RouteTraceRow> rows(3);
    rows[1].tick = 1;
    rows[1].x_mm = -42;
    rows[1].grounded = true;
    rows[1].view_yaw = 65535;
    rows[2].tick = 2;
    rows[2].move_right = true;
    std::string const tsv = routeTraceTsv(rows);
    std::string const header =
        "tick\tx_mm\ty_mm\tz_mm\tvx_mm_s\tvy_mm_s\tvz_mm_s\tenergy\tshield\tarmor\tgrounded\tleg\t"
        "carrying\tview_yaw\tjet\tski\tfire\tjump\tleft\tright\n";
    ASSERT_EQ(tsv.substr(0, header.size()), header);
    ASSERT_FALSE(tsv.empty());
    EXPECT_EQ(tsv.back(), '\n');
    std::vector<std::string> lines;
    std::size_t start = 0;
    for (std::size_t i = 0; i < tsv.size(); ++i) {
        if (tsv[i] == '\n') {
            lines.push_back(tsv.substr(start, i - start));
            start = i + 1;
        }
    }
    ASSERT_EQ(lines.size(), rows.size() + 1);
    for (std::string const& line : lines) {
        EXPECT_EQ(std::count(line.begin(), line.end(), '\t'), 19) << line;
    }
    EXPECT_EQ(lines[2], "1\t-42\t0\t0\t0\t0\t0\t0\t0\t0\t1\t0\t0\t65535\t0\t0\t0\t0\t0\t0");
    EXPECT_EQ(lines[3], "2\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t1");
}

TEST(RouteTraceTsv, EmptyTraceIsTheHeaderOnly) {
    std::string const tsv = routeTraceTsv({});
    EXPECT_EQ(std::count(tsv.begin(), tsv.end(), '\n'), 1);
}

std::variant<RouteArgs, std::string> parse(std::vector<std::string_view> const& args) {
    return parseRouteArgs(args);
}

RouteArgs parseOk(std::vector<std::string_view> const& args) {
    auto const r = parse(args);
    EXPECT_TRUE(std::holds_alternative<RouteArgs>(r))
        << (std::holds_alternative<std::string>(r) ? std::get<std::string>(r) : "");
    return std::holds_alternative<RouteArgs>(r) ? std::get<RouteArgs>(r) : RouteArgs{};
}

std::string parseErr(std::vector<std::string_view> const& args) {
    auto const r = parse(args);
    EXPECT_TRUE(std::holds_alternative<std::string>(r));
    return std::holds_alternative<std::string>(r) ? std::get<std::string>(r) : "";
}

TEST(ParseRouteArgs, MapAloneGivesDefaults) {
    RouteArgs expected;
    expected.map = "katabatic_ta";
    EXPECT_EQ(parseOk({"--map", "katabatic_ta"}), expected);
    EXPECT_EQ(expected.jobs, 0);
}

TEST(ParseRouteArgs, EveryFlagIsRead) {
    RouteArgs const a =
        parseOk({"--map", "m", "--team", "2", "--suit", "heavy", "--jobs", "3", "--starts", "5",
                 "--max-rollouts-per-start", "0", "--armor-budget-pct", "100", "--route", "r.json",
                 "--trace", "t.tsv"});
    EXPECT_EQ(a.map, "m");
    EXPECT_EQ(a.team, 2);
    EXPECT_EQ(a.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(a.jobs, 3);
    EXPECT_EQ(a.starts, 5);
    EXPECT_EQ(a.max_rollouts_per_start, 0);
    EXPECT_EQ(a.armor_budget_pct, 100);
    EXPECT_EQ(a.route_file, "r.json");
    EXPECT_EQ(a.trace_file, "t.tsv");
    EXPECT_FALSE(a.out_file.has_value());
    EXPECT_EQ(parseOk({"--map", "m", "--out", "o.json"}).out_file, "o.json");
    EXPECT_EQ(parseOk({"--map", "m", "--suit", "light"}).suit, suit::SuitType::k_light);
    EXPECT_EQ(parseOk({"--map", "m", "--suit", "medium"}).suit, suit::SuitType::k_medium);
}

TEST(ParseRouteArgs, RangeBounds) {
    EXPECT_EQ(parseErr({"--map", "m", "--team", "0"}), "invalid value for --team: '0'");
    EXPECT_EQ(parseOk({"--map", "m", "--team", "1"}).team, 1);
    EXPECT_EQ(parseOk({"--map", "m", "--team", "2"}).team, 2);
    EXPECT_EQ(parseErr({"--map", "m", "--team", "3"}), "invalid value for --team: '3'");
    EXPECT_EQ(parseErr({"--map", "m", "--armor-budget-pct", "-1"}),
              "invalid value for --armor-budget-pct: '-1'");
    EXPECT_EQ(parseOk({"--map", "m", "--armor-budget-pct", "0"}).armor_budget_pct, 0);
    EXPECT_EQ(parseOk({"--map", "m", "--armor-budget-pct", "100"}).armor_budget_pct, 100);
    EXPECT_EQ(parseErr({"--map", "m", "--armor-budget-pct", "101"}),
              "invalid value for --armor-budget-pct: '101'");
    EXPECT_EQ(parseErr({"--map", "m", "--jobs", "0"}), "invalid value for --jobs: '0'");
    EXPECT_EQ(parseOk({"--map", "m", "--jobs", "1"}).jobs, 1);
    EXPECT_EQ(parseErr({"--map", "m", "--starts", "0"}), "invalid value for --starts: '0'");
    EXPECT_EQ(parseOk({"--map", "m", "--starts", "1"}).starts, 1);
    EXPECT_EQ(parseErr({"--map", "m", "--max-rollouts-per-start", "-1"}),
              "invalid value for --max-rollouts-per-start: '-1'");
    EXPECT_EQ(parseOk({"--map", "m", "--max-rollouts-per-start", "0"}).max_rollouts_per_start, 0);
}

TEST(ParseRouteArgs, NumbersMustBeWholeDecimalInt32) {
    EXPECT_EQ(parseErr({"--map", "m", "--jobs", "4x"}), "invalid value for --jobs: '4x'");
    EXPECT_EQ(parseErr({"--map", "m", "--jobs", ""}), "invalid value for --jobs: ''");
    EXPECT_EQ(parseErr({"--map", "m", "--starts", "99999999999"}),
              "invalid value for --starts: '99999999999'");
    EXPECT_EQ(parseErr({"--map", "m", "--suit", "titan"}), "invalid value for --suit: 'titan'");
}

TEST(ParseRouteArgs, DocumentedErrorStrings) {
    EXPECT_EQ(parseErr({"--map", "m", "--bogus"}), "unknown flag '--bogus'");
    EXPECT_EQ(parseErr({"--map"}), "missing value for --map");
    EXPECT_EQ(parseErr({"--map", "m", "--team"}), "missing value for --team");
    EXPECT_EQ(parseErr({}), "missing --map");
    EXPECT_EQ(parseErr({"--team", "2"}), "missing --map");
    EXPECT_EQ(parseErr({"--map", "m", "--route", "r", "--out", "o"}), "--route excludes --out");
}

TEST(ParseRouteArgs, ErrorsAreCheckedInTheDocumentedOrder) {
    // Per flag left to right, before the missing map and the route/out exclusion.
    EXPECT_EQ(parseErr({"--team", "9", "--bogus"}), "invalid value for --team: '9'");
    EXPECT_EQ(parseErr({"--bogus", "--team", "9"}), "unknown flag '--bogus'");
    EXPECT_EQ(parseErr({"--route", "r", "--out", "o", "--jobs"}), "missing value for --jobs");
    EXPECT_EQ(parseErr({"--route", "r", "--out", "o"}), "missing --map");
}

TEST(ParseRouteArgs, RepeatedFlagLastWins) {
    RouteArgs const a = parseOk({"--map", "a", "--team", "2", "--map", "b", "--team", "1", "--jobs",
                                 "2", "--jobs", "7", "--trace", "x", "--trace", "y"});
    EXPECT_EQ(a.map, "b");
    EXPECT_EQ(a.team, 1);
    EXPECT_EQ(a.jobs, 7);
    EXPECT_EQ(a.trace_file, "y");
}

TEST(ParseRouteArgs, SpawnGridValues) {
    using V = std::vector<SpawnGrid>;
    EXPECT_EQ(parseOk({"--map", "m", "--spawn-grid", "even"}).spawn_grids, V{SpawnGrid::k_even});
    EXPECT_EQ(parseOk({"--map", "m", "--spawn-grid", "high"}).spawn_grids, V{SpawnGrid::k_high});
    EXPECT_EQ(parseOk({"--map", "m", "--spawn-grid", "both"}).spawn_grids,
              (V{SpawnGrid::k_even, SpawnGrid::k_high}));
    EXPECT_EQ(parseOk({"--map", "m"}).spawn_grids, (V{SpawnGrid::k_even, SpawnGrid::k_high}));
    EXPECT_EQ(parseOk({"--map", "m", "--spawn-grid", "high", "--spawn-grid", "even"}).spawn_grids,
              V{SpawnGrid::k_even});
}

TEST(ParseRouteArgs, SpawnGridErrors) {
    EXPECT_EQ(parseErr({"--map", "m", "--spawn-grid", "x"}), "invalid value for --spawn-grid: 'x'");
    EXPECT_EQ(parseErr({"--map", "m", "--spawn-grid", "Both"}),
              "invalid value for --spawn-grid: 'Both'");
    EXPECT_EQ(parseErr({"--map", "m", "--spawn-grid"}), "missing value for --spawn-grid");
}

TEST(ParseRouteArgs, SeedsValues) {
    using V = std::vector<SeedFamily>;
    EXPECT_EQ(parseOk({"--map", "m", "--seeds", "plain"}).seed_families, V{SeedFamily::k_plain});
    EXPECT_EQ(parseOk({"--map", "m", "--seeds", "modes"}).seed_families, V{SeedFamily::k_modes});
    EXPECT_EQ(parseOk({"--map", "m", "--seeds", "both"}).seed_families,
              (V{SeedFamily::k_plain, SeedFamily::k_modes}));
    EXPECT_EQ(parseOk({"--map", "m"}).seed_families,
              (V{SeedFamily::k_plain, SeedFamily::k_modes, SeedFamily::k_site}));
    EXPECT_EQ(parseOk({"--map", "m", "--seeds", "modes", "--seeds", "plain"}).seed_families,
              V{SeedFamily::k_plain});
    // Parsed (and validated) alongside --route.
    EXPECT_EQ(parseOk({"--map", "m", "--route", "r", "--seeds", "modes"}).seed_families,
              V{SeedFamily::k_modes});
}

TEST(ParseRouteArgs, SeedsSiteAndAll) {
    using V = std::vector<SeedFamily>;
    EXPECT_EQ(parseOk({"--map", "m", "--seeds", "site"}).seed_families, V{SeedFamily::k_site});
    EXPECT_EQ(parseOk({"--map", "m", "--seeds", "all"}).seed_families,
              (V{SeedFamily::k_plain, SeedFamily::k_modes, SeedFamily::k_site}));
    EXPECT_EQ(parseOk({"--map", "m", "--seeds", "all"}).seed_families,
              parseOk({"--map", "m"}).seed_families);
    EXPECT_EQ(parseErr({"--map", "m", "--seeds", "Site"}), "invalid value for --seeds: 'Site'");
}

TEST(ParseRouteArgs, SeedsErrors) {
    EXPECT_EQ(parseErr({"--map", "m", "--seeds", "x"}), "invalid value for --seeds: 'x'");
    EXPECT_EQ(parseErr({"--map", "m", "--seeds", "Modes"}), "invalid value for --seeds: 'Modes'");
    EXPECT_EQ(parseErr({"--map", "m", "--seeds"}), "missing value for --seeds");
    EXPECT_EQ(parseErr({"--seeds", "x"}), "invalid value for --seeds: 'x'");
}

TEST(ParseRouteArgs, SurveyTakesNoValueAndDefaultsOff) {
    EXPECT_FALSE(parseOk({"--map", "m"}).survey);
    RouteArgs const a = parseOk({"--map", "m", "--survey", "--team", "2"});
    EXPECT_TRUE(a.survey);
    EXPECT_EQ(a.team, 2);
    EXPECT_TRUE(parseOk({"--survey", "--map", "m"}).survey);
}

TEST(ParseRouteArgs, SurveyMayRepeat) {
    EXPECT_TRUE(parseOk({"--map", "m", "--survey", "--survey"}).survey);
}

TEST(ParseRouteArgs, SurveyIgnoresOutAndTrace) {
    RouteArgs const a = parseOk({"--map", "m", "--survey", "--out", "o", "--trace", "t"});
    EXPECT_TRUE(a.survey);
}

TEST(ParseRouteArgs, DepthBasesFlagBoundDefaultAndLastWins) {
    EXPECT_EQ(parseOk({"--map", "m"}).depth_bases, 4);
    EXPECT_EQ(parseOk({"--map", "m", "--depth-bases", "0"}).depth_bases, 0);
    EXPECT_EQ(parseOk({"--map", "m", "--depth-bases", "7"}).depth_bases, 7);
    EXPECT_EQ(parseErr({"--map", "m", "--depth-bases", "-1"}),
              "invalid value for --depth-bases: '-1'");
    EXPECT_EQ(parseErr({"--map", "m", "--depth-bases", "2x"}),
              "invalid value for --depth-bases: '2x'");
    EXPECT_EQ(parseErr({"--map", "m", "--depth-bases"}), "missing value for --depth-bases");
    EXPECT_EQ(parseOk({"--map", "m", "--depth-bases", "1", "--depth-bases", "3"}).depth_bases, 3);
}

TEST(ParseRouteArgs, DepthBasesIsParsedAndIgnoredWithRouteAndSurvey) {
    EXPECT_EQ(parseOk({"--map", "m", "--route", "r", "--depth-bases", "2"}).depth_bases, 2);
    EXPECT_TRUE(parseOk({"--map", "m", "--survey", "--depth-bases", "2"}).survey);
    EXPECT_EQ(parseErr({"--map", "m", "--route", "r", "--depth-bases", "-1"}),
              "invalid value for --depth-bases: '-1'");
}

TEST(ParseRouteArgs, SurveyExcludesRoute) {
    EXPECT_EQ(parseErr({"--map", "m", "--survey", "--route", "r"}), "--survey excludes --route");
    // Checked after "missing --map" and before "--route excludes --out".
    EXPECT_EQ(parseErr({"--survey", "--route", "r"}), "missing --map");
    EXPECT_EQ(parseErr({"--map", "m", "--route", "r", "--out", "o", "--survey"}),
              "--survey excludes --route");
    EXPECT_EQ(parseErr({"--map", "m", "--survey=1"}), "unknown flag '--survey=1'");
}

}  // namespace
}  // namespace unbound::route_search
