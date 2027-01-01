/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_expect.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"

namespace {

using unbound::tools::evaluateExpectations;
using unbound::tools::ExpectArgs;
using unbound::tools::ExpectationSet;
using unbound::tools::ExpectParseError;
using unbound::tools::ExpectResult;
using unbound::tools::ExpectVerdict;
using unbound::tools::formatExpectResult;
using unbound::tools::parseExpectations;
using unbound::tools::splitExpectArgs;

// ---- splitExpectArgs ----------------------------------------------------------------------------

ExpectArgs splitOk(std::vector<std::string_view> const& args) {
    auto const result = splitExpectArgs(args);
    if (auto const* error = std::get_if<std::string>(&result)) {
        ADD_FAILURE() << "unexpected error: " << *error;
        return {};
    }
    return std::get<ExpectArgs>(result);
}

std::string splitError(std::vector<std::string_view> const& args) {
    auto const result = splitExpectArgs(args);
    if (auto const* error = std::get_if<std::string>(&result)) return *error;
    ADD_FAILURE() << "split unexpectedly succeeded";
    return {};
}

using Args = std::vector<std::string_view>;

TEST(SplitExpectArgsTest, WithoutAFlagEverythingIsRest) {
    Args const args{"--map", "flat", "--until", "100"};
    ExpectArgs const split = splitOk(args);
    EXPECT_TRUE(split.path.empty());
    EXPECT_TRUE(split.tag.empty());
    EXPECT_EQ(split.rest, args);
}

TEST(SplitExpectArgsTest, ExpectIsRemovedFirstMiddleOrLast) {
    for (Args const& args : {Args{"--expect", "p.sh", "--map", "flat", "--until", "100"},
                             Args{"--map", "flat", "--expect", "p.sh", "--until", "100"},
                             Args{"--map", "flat", "--until", "100", "--expect", "p.sh"}}) {
        ExpectArgs const split = splitOk(args);
        EXPECT_EQ(split.path, "p.sh");
        EXPECT_TRUE(split.tag.empty());
        EXPECT_EQ(split.rest, (Args{"--map", "flat", "--until", "100"}));
    }
}

TEST(SplitExpectArgsTest, TagBeforeOrAfterExpectBothRemovedRestKeepsOrder) {
    for (Args const& args :
         {Args{"--map", "flat", "--expect-tag", "t_1", "--until", "100", "--expect", "p.sh"},
          Args{"--expect", "p.sh", "--map", "flat", "--until", "100", "--expect-tag", "t_1"}}) {
        ExpectArgs const split = splitOk(args);
        EXPECT_EQ(split.path, "p.sh");
        EXPECT_EQ(split.tag, "t_1");
        EXPECT_EQ(split.rest, (Args{"--map", "flat", "--until", "100"}));
    }
}

TEST(SplitExpectArgsTest, TheArgumentAfterAFlagIsItsValueWhateverItLooksLike) {
    ExpectArgs const split = splitOk({"--expect", "--map", "flat"});
    EXPECT_EQ(split.path, "--map");
    EXPECT_EQ(split.rest, (Args{"flat"}));
}

TEST(SplitExpectArgsTest, EachDocumentedErrorHasItsExactText) {
    EXPECT_EQ(splitError({"--map", "flat", "--expect"}), "'--expect' needs a value");
    EXPECT_EQ(splitError({"--expect", "p", "--expect-tag"}), "'--expect-tag' needs a value");
    EXPECT_EQ(splitError({"--expect", "p", "--expect", "q"}), "--expect given twice");
    EXPECT_EQ(splitError({"--expect", "p", "--expect-tag", "a", "--expect-tag", "b"}),
              "--expect-tag given twice");
    EXPECT_EQ(splitError({"--expect", "p", "--expect-tag", "Bad"}), "invalid --expect-tag 'Bad'");
    EXPECT_EQ(splitError({"--expect", "p", "--expect-tag", "a-b"}), "invalid --expect-tag 'a-b'");
    EXPECT_EQ(splitError({"--expect", "p", "--expect-tag", ""}), "invalid --expect-tag ''");
    EXPECT_EQ(splitError({"--map", "flat", "--expect-tag", "a"}), "--expect-tag needs --expect");
}

// ---- parseExpectations --------------------------------------------------------------------------

std::optional<ExpectationSet> parseOk(std::string_view text, std::string_view tag = "") {
    auto result = parseExpectations(text, tag);
    if (auto const* error = std::get_if<ExpectParseError>(&result)) {
        ADD_FAILURE() << "parse error at line " << error->line << ": " << error->message
                      << "\nin: " << text;
        return std::nullopt;
    }
    return std::get<ExpectationSet>(std::move(result));
}

std::optional<ExpectParseError> parseError(std::string_view text, std::string_view tag = "") {
    auto result = parseExpectations(text, tag);
    if (auto const* error = std::get_if<ExpectParseError>(&result)) return *error;
    return std::nullopt;
}

TEST(ParseExpectationsTest, OnlyExactlyPrefixedLinesCount) {
    std::string const text =
        "# Expect: 1 == 1\n#expect: 1 == 1\n # expect: 1 == 1\n# expected x\n# expect:1 == 1\n";
    auto const error = parseError(text);
    ASSERT_TRUE(error.has_value());
    EXPECT_EQ(error->line, 0);
    EXPECT_EQ(error->message, "no '# expect:' line");

    auto const set = parseOk(text + "# expect: 1 == 1\n");
    ASSERT_TRUE(set.has_value());
    EXPECT_EQ(set->size(), 1u);
}

TEST(ParseExpectationsTest, UntaggedLinesApplyWithAndWithoutATagTaggedOnlyWithTheirs) {
    std::string const text =
        "# expect: 1 == 1\n# expect[a]: 2 == 2\n# expect[a]: 3 == 3\n# expect[b]: 4 == 4\n";
    auto const untagged = parseOk(text);
    auto const tag_a = parseOk(text, "a");
    auto const tag_b = parseOk(text, "b");
    ASSERT_TRUE(untagged && tag_a && tag_b);
    EXPECT_EQ(untagged->size(), 1u);
    EXPECT_EQ(tag_a->size(), 3u);
    EXPECT_EQ(tag_b->size(), 2u);
}

TEST(ParseExpectationsTest, NoUntaggedLineWithoutATagIsAWholeFileError) {
    auto const error = parseError("# expect[a]: 1 == 1\n");
    ASSERT_TRUE(error.has_value());
    EXPECT_EQ(error->line, 0);
    EXPECT_EQ(error->message, "no '# expect:' line");
}

TEST(ParseExpectationsTest, ATagWithoutItsOwnLineIsAWholeFileError) {
    auto const error = parseError("# expect: 1 == 1\n# expect[a]: 1 == 1\n", "b");
    ASSERT_TRUE(error.has_value());
    EXPECT_EQ(error->line, 0);
    EXPECT_EQ(error->message, "no '# expect[b]:' line");
}

TEST(ParseExpectationsTest, ASyntaxErrorInAnotherTagsLineFailsWithItsLine) {
    auto const error = parseError("# expect: 1 == 1\n\n# expect[b]: 1 ==\n");
    ASSERT_TRUE(error.has_value());
    EXPECT_EQ(error->line, 3);
}

TEST(ParseExpectationsTest, EachStaticRuleIsAParseErrorAtItsLine) {
    for (std::string const bad : {
             "robot0.z@10 == 1",
             "agent0.height@10 == 1",
             "count(boom during start..end) == 0",
             "count(damage[colour=1] during start..end) == 0",
             "agent0.weapon@10 + 1 == 1",
             "agent0.weapon@10 < disc",
             "agent0.weapon@10 == 3",
             "disc == disc",
             "agent0.x@15 == 1",
             "agent0.x@1m == 1",
             "3q == 3",
             "agent0.z > 1",
             "ever agent0.x > 1 during 200..100",
             "agent0.x@10 == 1 1",
             "agent0.weapon@10 in [1, 2]",
             "min(agent0.weapon during start..end) == 1",
         }) {
        SCOPED_TRACE(bad);
        auto const error = parseError("# expect: 1 == 1\n# a comment\n# expect: " + bad + "\n");
        ASSERT_TRUE(error.has_value());
        EXPECT_EQ(error->line, 3);
    }
}

TEST(ParseExpectationsTest, AMalformedTagIsAParseErrorAtItsLine) {
    auto const error = parseError("# expect: 1 == 1\n# expect[A]: 1 == 1\n");
    ASSERT_TRUE(error.has_value());
    EXPECT_EQ(error->line, 2);
}

TEST(ParseExpectationsTest, EveryGrammarProductionParses) {
    for (std::string const good : {
             "1 < 2",
             "1 <= 2",
             "2 > 1",
             "2 >= 1",
             "1 == 1",
             "1 != 2",
             "agent0.x@10 in [1, 2]",
             "-(1 + 2) * 3 / 4 - 1 == 0",
             "agent0.x@start == agent0.x@end",
             "agent0.x@10ms == agent0.x@1s",
             "agent0.x@4.1s >= 0",
             "1.5m == 1500mm",
             "1m/s == 1000mm/s",
             "150km/h > 0",
             "20% == 0.2",
             "agent0.speed@10 >= agent0.hspeed@10",
             "always agent0.x > 0 during start..end",
             "never agent0.z < 0 during 4000..4100",
             "ever agent0.vx != 0 during 10..end",
             "min(agent0.z during start..end) >= 0",
             "max(agent0.z during start..end) >= 0",
             "count(damage during start..end) == 0",
             "count(damage[target_agent=1, source=projectile] during start..end) == 0",
             "count(damage[source_owner=-1] during start..end) == 0",
             "sum(damage.amount during start..end) >= 0",
             "min(damage.amount during start..end) >= 0",
             "max(damage.amount during start..end) >= 0",
             "first(death during start..end) > 0",
             "last(death[victim=1] during start..end) > 0",
             "first(agent0.x > 1000 during start..end) > 0",
             "last(agent0.x > 1000 during start..end) > 0",
             "agent0.weapon@end == disc",
             "agent0.weapon@end != disc",
             "agent0.weapon@end == agent1.weapon@end",
             "deployable3.kind@end == mine",
             "flag0.phase@end != home",
         }) {
        SCOPED_TRACE(good);
        auto const set = parseOk("# expect: " + good + "\n");
        ASSERT_TRUE(set.has_value());
        EXPECT_EQ(set->size(), 1u);
    }
}

// ---- trace building -----------------------------------------------------------------------------

struct AgentRow {
    int id = 0;
    std::string x = "0";
    long vx = 0;
    long vy = 0;
    long vz = 0;
    std::string weapon = "disc";
};

std::string agentLine(AgentRow const& a) {
    std::ostringstream out;
    // id team x y z vx vy vz armor shield energy slot weapon items_ready arm_item skiing ski_locked
    // ski_lock_assisting ski_preparing axis_x axis_y axis_z
    out << "agent " << a.id << " 1 " << a.x << " 0 0 " << a.vx << ' ' << a.vy << ' ' << a.vz
        << " 500 500 1000 2 " << a.weapon << " 2 grenade 0 0 0 0 0 0 0\n";
    return out.str();
}

std::string tickLine(std::int64_t ms) { return "tick " + std::to_string(ms * 1'000'000) + "\n"; }

// Records at 10, 20, 30 ms; agent0.x is 1000, 1500, 2000.
std::string threeRecordTrace(std::string const& extra_at_20 = "") {
    return tickLine(10) + agentLine({.x = "1000"}) + tickLine(20) + agentLine({.x = "1500"}) +
           extra_at_20 + tickLine(30) + agentLine({.x = "2000"});
}

std::vector<ExpectResult> evaluate(std::string const& file, std::string const& trace) {
    auto const set = parseOk(file);
    if (!set.has_value()) return {};
    return evaluateExpectations(*set, trace);
}

std::optional<ExpectVerdict> verdictOf(std::string const& expectation, std::string const& trace) {
    auto const results = evaluate("# expect: " + expectation + "\n", trace);
    if (results.size() != 1) {
        ADD_FAILURE() << "expected one result for " << expectation;
        return std::nullopt;
    }
    return results[0].verdict;
}

constexpr auto k_pass = ExpectVerdict::k_pass;
constexpr auto k_fail = ExpectVerdict::k_fail;
constexpr auto k_error = ExpectVerdict::k_error;

// ---- evaluateExpectations -----------------------------------------------------------------------

TEST(EvaluateExpectationsTest, EachComparatorIsTrueAndFalseOnAnIntegerField) {
    std::string const trace = threeRecordTrace();
    EXPECT_EQ(verdictOf("agent0.x@20 < 1501", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.x@20 < 1500", trace), k_fail);
    EXPECT_EQ(verdictOf("agent0.x@20 <= 1500", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.x@20 <= 1499", trace), k_fail);
    EXPECT_EQ(verdictOf("agent0.x@20 > 1499", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.x@20 > 1500", trace), k_fail);
    EXPECT_EQ(verdictOf("agent0.x@20 >= 1500", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.x@20 >= 1501", trace), k_fail);
    EXPECT_EQ(verdictOf("agent0.x@20 == 1500", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.x@20 == 1501", trace), k_fail);
    EXPECT_EQ(verdictOf("agent0.x@20 != 1501", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.x@20 != 1500", trace), k_fail);
}

TEST(EvaluateExpectationsTest, ABandHoldsAtBothEdgesAndFailsOneUnitOutside) {
    auto const at = [](std::string const& x) { return tickLine(10) + agentLine({.x = x}); };
    std::string const band = "agent0.x@10 in [1000, 2000]";
    EXPECT_EQ(verdictOf(band, at("999")), k_fail);
    EXPECT_EQ(verdictOf(band, at("1000")), k_pass);
    EXPECT_EQ(verdictOf(band, at("1001")), k_pass);
    EXPECT_EQ(verdictOf(band, at("1999")), k_pass);
    EXPECT_EQ(verdictOf(band, at("2000")), k_pass);
    EXPECT_EQ(verdictOf(band, at("2001")), k_fail);
}

TEST(EvaluateExpectationsTest, UnitsScaleToTheTracesUnits) {
    std::string const trace = tickLine(10) + agentLine({.x = "1000", .vx = 10000});
    EXPECT_EQ(verdictOf("agent0.x@10 == 1m", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.vx@10 == 36km/h", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.vx@10 == 10m/s", trace), k_pass);
    EXPECT_EQ(verdictOf("20% == 0.2", trace), k_pass);
}

TEST(EvaluateExpectationsTest, OneSecondAndThousandMillisecondsNameTheSameRecord) {
    std::string trace;
    for (std::int64_t ms = 10; ms <= 1100; ms += 10) {
        trace += tickLine(ms) + agentLine({.x = std::to_string(ms)});
    }
    EXPECT_EQ(verdictOf("agent0.x@1s == 1000", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.x@1000ms == 1000", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.x@1000 == 1000", trace), k_pass);
}

TEST(EvaluateExpectationsTest, SamplesReadStartEndAndAMiddleRecord) {
    std::string const trace = threeRecordTrace();
    EXPECT_EQ(verdictOf("agent0.x@start == 1000", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.x@20 == 1500", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.x@end == 2000", trace), k_pass);
}

TEST(EvaluateExpectationsTest, ASampleTimeWithoutARecordIsAnError) {
    std::string const gap =
        tickLine(10) + agentLine({.x = "1000"}) + tickLine(30) + agentLine({.x = "2000"});
    EXPECT_EQ(verdictOf("agent0.x@20 == 1500", gap), k_error);
    EXPECT_EQ(verdictOf("agent0.x@40 == 2000", gap), k_error);
}

TEST(EvaluateExpectationsTest, ASubjectMissingAtItsTimeFailsWithADetail) {
    auto const results = evaluate("# expect: agent1.x@20 == 0\n", threeRecordTrace());
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].verdict, k_fail);
    EXPECT_FALSE(results[0].detail.empty());
}

TEST(EvaluateExpectationsTest, SpeedAndHspeedAreDerivedFromTheVelocity) {
    std::string const trace = tickLine(10) + agentLine({.vx = 3, .vy = 4, .vz = 12});
    EXPECT_EQ(verdictOf("agent0.speed@10 == 13", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.hspeed@10 == 5", trace), k_pass);
}

TEST(EvaluateExpectationsTest, NonNumericTextInANumericFieldReadsAsAbsent) {
    std::string const trace = tickLine(10) + agentLine({.x = "abc"});
    EXPECT_EQ(verdictOf("agent0.x@10 == 0", trace), k_fail);
    EXPECT_EQ(verdictOf("agent0.x@10 != 0", trace), k_fail);
}

TEST(EvaluateExpectationsTest, CountAndSumOverNothingAreZero) {
    std::string const trace = threeRecordTrace();
    EXPECT_EQ(verdictOf("count(death during start..end) == 0", trace), k_pass);
    EXPECT_EQ(verdictOf("sum(damage.amount during start..end) == 0", trace), k_pass);
}

TEST(EvaluateExpectationsTest, MinAndMaxOverRecordsAndOverEventFields) {
    std::string const trace =
        threeRecordTrace("event damage 1 0 7 projectile\n") + "event damage 1 0 5 projectile\n";
    EXPECT_EQ(verdictOf("min(agent0.x during start..end) == 1000", trace), k_pass);
    EXPECT_EQ(verdictOf("max(agent0.x during start..end) == 2000", trace), k_pass);
    EXPECT_EQ(verdictOf("max(agent0.x during start..20) == 1500", trace), k_pass);
    EXPECT_EQ(verdictOf("min(damage.amount during start..end) == 5", trace), k_pass);
    EXPECT_EQ(verdictOf("max(damage.amount during start..end) == 7", trace), k_pass);
    EXPECT_EQ(verdictOf("sum(damage.amount during start..end) == 12", trace), k_pass);
    EXPECT_EQ(verdictOf("count(damage during start..end) == 2", trace), k_pass);
}

TEST(EvaluateExpectationsTest, MinOverNoEventIsAbsentSoTheRelationFails) {
    EXPECT_EQ(verdictOf("min(damage.amount during start..end) == 0", threeRecordTrace()), k_fail);
}

TEST(EvaluateExpectationsTest, FirstAndLastGiveTheRecordTimeOfAnEventAndOfARelation) {
    std::string const trace = threeRecordTrace("event death 1 0\n") + "event death 1 0\n";
    EXPECT_EQ(verdictOf("first(death during start..end) == 20", trace), k_pass);
    EXPECT_EQ(verdictOf("last(death during start..end) == 30", trace), k_pass);
    EXPECT_EQ(verdictOf("first(agent0.x > 1200 during start..end) == 20", trace), k_pass);
    EXPECT_EQ(verdictOf("last(agent0.x < 1600 during start..end) == 20", trace), k_pass);
}

TEST(EvaluateExpectationsTest, FirstOrLastWithNoMatchFails) {
    std::string const trace = threeRecordTrace();
    EXPECT_EQ(verdictOf("first(death during start..end) > 0", trace), k_fail);
    EXPECT_EQ(verdictOf("last(agent0.x > 5000 during start..end) > 0", trace), k_fail);
}

TEST(EvaluateExpectationsTest, FiltersMatchByExactText) {
    std::string const trace = threeRecordTrace("event damage 0 11 5 projectile\n");
    EXPECT_EQ(verdictOf("count(damage[target_agent=1] during start..end) == 0", trace), k_pass);
    EXPECT_EQ(verdictOf("count(damage[target_agent=11] during start..end) == 1", trace), k_pass);
    EXPECT_EQ(
        verdictOf("count(damage[target_agent=11, source=melee] during start..end) == 0", trace),
        k_pass);
    EXPECT_EQ(verdictOf("count(damage[target_agent=11, source=projectile] during start..end) == 1",
                        trace),
              k_pass);
}

TEST(EvaluateExpectationsTest, TwoEventsInOneRecordShareItsTime) {
    std::string const trace =
        threeRecordTrace("event damage 0 1 5 projectile\nevent damage 0 1 6 projectile\n");
    EXPECT_EQ(verdictOf("first(damage during start..end) == 20", trace), k_pass);
    EXPECT_EQ(verdictOf("last(damage during start..end) == 20", trace), k_pass);
}

TEST(EvaluateExpectationsTest, QuantifiersHoldAndFail) {
    std::string const trace = threeRecordTrace();
    EXPECT_EQ(verdictOf("always agent0.x >= 1000 during start..end", trace), k_pass);
    EXPECT_EQ(verdictOf("always agent0.x > 1000 during start..end", trace), k_fail);
    EXPECT_EQ(verdictOf("never agent0.x > 2000 during start..end", trace), k_pass);
    EXPECT_EQ(verdictOf("never agent0.x == 1500 during start..end", trace), k_fail);
    EXPECT_EQ(verdictOf("ever agent0.x == 1500 during start..end", trace), k_pass);
    EXPECT_EQ(verdictOf("ever agent0.x == 1500 during 30..end", trace), k_fail);
}

TEST(EvaluateExpectationsTest, ASubjectAbsentAtSomeRecordFailsAlwaysAndPassesNever) {
    // agent1 is present (x 5) at 10 and 20 only.
    std::string const trace = tickLine(10) + agentLine({}) + agentLine({.id = 1, .x = "5"}) +
                              tickLine(20) + agentLine({}) + agentLine({.id = 1, .x = "5"}) +
                              tickLine(30) + agentLine({});
    EXPECT_EQ(verdictOf("always agent1.x == 5 during start..20", trace), k_pass);
    EXPECT_EQ(verdictOf("always agent1.x == 5 during start..end", trace), k_fail);
    EXPECT_EQ(verdictOf("never agent1.x != 5 during start..end", trace), k_pass);
}

TEST(EvaluateExpectationsTest, ArithmeticPrecedenceUnaryMinusAndParentheses) {
    std::string const trace = threeRecordTrace();
    EXPECT_EQ(verdictOf("1 + 2 * 3 == 7", trace), k_pass);
    EXPECT_EQ(verdictOf("(1 + 2) * 3 == 9", trace), k_pass);
    EXPECT_EQ(verdictOf("-2 + 5 == 3", trace), k_pass);
    EXPECT_EQ(verdictOf("- -2 == 2", trace), k_pass);
    EXPECT_EQ(verdictOf("8 - 4 / 2 == 6", trace), k_pass);
}

TEST(EvaluateExpectationsTest, DivisionByZeroIsAbsentSoEveryRelationOnItFails) {
    std::string const trace = threeRecordTrace();
    EXPECT_EQ(verdictOf("1 / 0 == 1", trace), k_fail);
    EXPECT_EQ(verdictOf("1 / 0 != 1", trace), k_fail);
    EXPECT_EQ(verdictOf("1 / 0 + 1 > 0", trace), k_fail);
}

TEST(EvaluateExpectationsTest, TokenFieldsCompareAsText) {
    std::string const trace = tickLine(10) + agentLine({.weapon = "disc"}) +
                              agentLine({.id = 1, .weapon = "pistol"}) +
                              "flag 0 2 dropped 0 1 2 3\n"
                              "event explosion 0 7 mine 1 2 3\n"
                              "event explosion 0 8 disc 1 2 3\n";
    EXPECT_EQ(verdictOf("agent0.weapon@end == disc", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.weapon@end != disc", trace), k_fail);
    EXPECT_EQ(verdictOf("agent0.weapon@end != pistol", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.weapon@end == agent1.weapon@end", trace), k_fail);
    EXPECT_EQ(verdictOf("agent0.weapon@end != agent1.weapon@end", trace), k_pass);
    EXPECT_EQ(verdictOf("agent0.weapon@end == agent0.weapon@start", trace), k_pass);
    EXPECT_EQ(verdictOf("flag0.phase@end == dropped", trace), k_pass);
    EXPECT_EQ(verdictOf("flag0.z@end == 3", trace), k_pass);
    EXPECT_EQ(verdictOf("count(explosion[weapon=mine] during start..end) == 1", trace), k_pass);
}

TEST(EvaluateExpectationsTest, WindowsSelectTheirRecordsOrAreErrors) {
    std::string const trace = threeRecordTrace();
    EXPECT_EQ(verdictOf("always agent0.x > 0 during start..end", trace), k_pass);
    EXPECT_EQ(verdictOf("always agent0.x > 0 during 100..200", trace), k_error);
    EXPECT_EQ(verdictOf("count(death during 100..200) == 0", trace), k_error);
    EXPECT_EQ(verdictOf("ever agent0.x > 0 during end..20", trace), k_error);
}

TEST(EvaluateExpectationsTest, AnEmptyTraceErrsEveryExpectation) {
    auto const results = evaluate(
        "# expect: 1 == 1\n# expect: count(death during start..end) == 0\n"
        "# expect: agent0.x@10 == 0\n",
        "");
    ASSERT_EQ(results.size(), 3u);
    for (ExpectResult const& result : results) {
        EXPECT_EQ(result.verdict, k_error) << result.text;
    }
}

TEST(EvaluateExpectationsTest, OneResultPerExpectationInFileOrderWithLinesAndText) {
    std::string const file =
        "#!/usr/bin/env bash\n"
        "# expect: agent0.x@10 == 1000   \r\n"
        "echo hi\n"
        "# expect: agent0.x@10 == 7\n"
        "# expect[other]: 1 == 1\n"
        "# expect: agent0.x@990 == 7\n";
    auto const results = evaluate(file, threeRecordTrace());
    ASSERT_EQ(results.size(), 3u);
    EXPECT_EQ(results[0].line, 2);
    EXPECT_EQ(results[0].text, "agent0.x@10 == 1000");
    EXPECT_EQ(results[0].verdict, k_pass);
    EXPECT_TRUE(results[0].detail.empty());
    EXPECT_EQ(results[1].line, 4);
    EXPECT_EQ(results[1].text, "agent0.x@10 == 7");
    EXPECT_EQ(results[1].verdict, k_fail);
    EXPECT_FALSE(results[1].detail.empty());
    EXPECT_EQ(results[2].line, 6);
    EXPECT_EQ(results[2].verdict, k_error);
    EXPECT_FALSE(results[2].detail.empty());
}

// Drift guard: every numeric field of a real appendTrace trace reads back as the final WorldState
// holds it.
TEST(EvaluateExpectationsTest, ARealTraceReadsBackTheFinalWorldState) {
    auto const parsed = unbound::tools::parseSceneArgs(
        {"--out", "/dev/null", "--map", "flat", "--agent", "suit=light,team=2,x=8000", "--grenade",
         "ground_mine:explosive", "--do",
         "0:throw_hold:600@0,1:ski:1500@0,1:attach:1500@0,1:move:f:1500@0,1:jet:300@0",
         "--flag-ahead", "3000", "--until", "1500"});
    ASSERT_TRUE(std::holds_alternative<unbound::tools::SceneScript>(parsed))
        << std::get<std::string>(parsed);
    auto const& script = std::get<unbound::tools::SceneScript>(parsed);
    unbound::GameConfig const config;
    unbound::tools::SceneSetup const setup =
        unbound::tools::buildSceneSetup(script, unbound::flatFloor(), config);
    unbound::WorldState world = setup.world;
    std::string trace;
    unbound::WorldStepEvents last_events;
    std::int64_t const last = unbound::tools::lastSceneTick(script);
    for (std::int64_t tick = 0; tick <= last; ++tick) {
        unbound::tools::SceneTick const stepped =
            unbound::tools::stepScene(script, world, setup.map, tick);
        unbound::tools::appendTrace(&trace, stepped.world, stepped.events);
        world = stepped.world;
        last_events = stepped.events;
    }
    ASSERT_EQ(world.agents.size(), 2u);
    ASSERT_FALSE(world.deployables.empty());
    ASSERT_FALSE(world.flags.empty());

    std::string file;
    auto const expect = [&file](std::string const& subject, char const* field, auto value) {
        file += "# expect: " + subject + "." + field +
                "@end == " + std::to_string(static_cast<long long>(value)) + "\n";
    };
    using unbound::toMillimeters;
    for (auto const& agent : world.agents) {
        std::string const subject = "agent" + std::to_string(agent.spawn.agent_id);
        auto const& body = agent.live.body;
        expect(subject, "team", agent.spawn.team_id);
        expect(subject, "x", toMillimeters(body.position.x));
        expect(subject, "y", toMillimeters(body.position.y));
        expect(subject, "z", toMillimeters(body.position.z));
        expect(subject, "vx", body.velocity.x.numerical_value_in(unbound::ExactSpeed::unit));
        expect(subject, "vy", body.velocity.y.numerical_value_in(unbound::ExactSpeed::unit));
        expect(subject, "vz", body.velocity.z.numerical_value_in(unbound::ExactSpeed::unit));
        expect(subject, "armor", agent.live.vitals.armor);
        expect(subject, "shield", agent.live.vitals.shield);
        expect(subject, "energy", agent.live.vitals.energy);
        expect(subject, "slot", agent.live.slots.current);
        expect(subject, "items_ready", agent.live.arm.items_ready);
        expect(subject, "skiing", body.skiing ? 1 : 0);
        expect(subject, "ski_locked", body.ski_locked ? 1 : 0);
        unbound::PresentationSample sample;
        for (unbound::PresentationSample const& s : last_events.presentation) {
            if (s.agent_id == agent.spawn.agent_id) sample = s;
        }
        expect(subject, "ski_lock_assisting", sample.ski_lock_assisting ? 1 : 0);
        expect(subject, "ski_preparing", sample.ski_preparing ? 1 : 0);
        expect(subject, "axis_x", std::llround(sample.ski_axis.x * 1000.0));
        expect(subject, "axis_y", std::llround(sample.ski_axis.y * 1000.0));
        expect(subject, "axis_z", std::llround(sample.ski_axis.z * 1000.0));
    }
    for (auto const& deployable : world.deployables) {
        std::string const subject = "deployable" + std::to_string(deployable.spawn.id);
        expect(subject, "owner", deployable.spawn.owner);
        expect(subject, "x", toMillimeters(deployable.live.center.x));
        expect(subject, "y", toMillimeters(deployable.live.center.y));
        expect(subject, "z", toMillimeters(deployable.live.center.z));
        expect(subject, "hitpoints", deployable.live.hitpoints);
        expect(subject, "armed", deployable.live.mine_armed ? 1 : 0);
    }
    for (std::size_t i = 0; i < world.flags.size(); ++i) {
        std::string const subject = "flag" + std::to_string(i);
        auto const& flag = world.flags[i];
        expect(subject, "team", flag.spawn.team_id);
        expect(subject, "holder", flag.live.holder);
        expect(subject, "x", toMillimeters(flag.live.position.x));
        expect(subject, "y", toMillimeters(flag.live.position.y));
        expect(subject, "z", toMillimeters(flag.live.position.z));
    }
    for (ExpectResult const& result : evaluate(file, trace)) {
        EXPECT_EQ(result.verdict, k_pass) << result.text << " (" << result.detail << ")";
    }
}

TEST(EvaluateExpectationsTest, AFlagSubjectIsNamedByTheLinesFirstField) {
    std::string const trace = tickLine(10) + agentLine({}) + "flag 4 1 home 0 10 20 30\n" +
                              "flag 7 2 dropped 0 40 50 60\n";
    EXPECT_EQ(verdictOf("flag4.team@10 == 1", trace), k_pass);
    EXPECT_EQ(verdictOf("flag7.phase@10 == dropped", trace), k_pass);
    EXPECT_EQ(verdictOf("flag7.z@10 == 60", trace), k_pass);
    EXPECT_EQ(verdictOf("flag0.x@10 == 10", trace), k_fail);
}

// Two flag events through appendTrace: a zone flag's grab shows its zone, a team flag's reads -1.
TEST(EvaluateExpectationsTest, AFlagEventsZoneIsItsZoneOrMinusOneWithoutOne) {
    auto const trace_of = [](unbound::FlagEvent const& event) {
        unbound::WorldStepEvents events;
        events.flags.push_back(event);
        std::string trace;
        unbound::tools::appendTrace(&trace, unbound::WorldState{}, events);
        return trace;
    };
    std::string const zone_flag = trace_of({.agent = 1, .flag_team = 0, .zone_index = 4});
    EXPECT_EQ(verdictOf("count(flag[kind=grabbed, zone=4] during start..end) == 1", zone_flag),
              k_pass);
    EXPECT_EQ(verdictOf("min(flag.zone during start..end) == 4", zone_flag), k_pass);

    std::string const team_flag = trace_of({.agent = 1, .flag_team = 2, .agent_team = 1});
    EXPECT_EQ(verdictOf("count(flag[kind=grabbed, zone=-1] during start..end) == 1", team_flag),
              k_pass);
    EXPECT_EQ(verdictOf("max(flag.zone during start..end) == -1", team_flag), k_pass);
    EXPECT_EQ(verdictOf("count(flag[agent=1, flag_team=2, agent_team=1] during start..end) == 1",
                        team_flag),
              k_pass)
        << "the fields before it keep their places";
}

// ---- formatExpectResult -------------------------------------------------------------------------

TEST(FormatExpectResultTest, PassFailAndErrorHaveTheirExactShapes) {
    EXPECT_EQ(formatExpectResult("s.sh", ExpectResult{.line = 3, .text = "1 == 1"}),
              "scene_trace: s.sh:3: pass: 1 == 1");
    EXPECT_EQ(formatExpectResult("s.sh", ExpectResult{.line = 4,
                                                      .text = "1 == 2",
                                                      .verdict = ExpectVerdict::k_fail,
                                                      .detail = "1 vs 2"}),
              "scene_trace: s.sh:4: FAIL: 1 == 2 (1 vs 2)");
    EXPECT_EQ(formatExpectResult("s.sh", ExpectResult{.line = 5,
                                                      .text = "x",
                                                      .verdict = ExpectVerdict::k_error,
                                                      .detail = "no record"}),
              "scene_trace: s.sh:5: ERROR: x (no record)");
}

}  // namespace
