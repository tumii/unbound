/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/ui_script.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// parseUiScript and UiScriptPlayer against a fake key table; no SDL.
namespace unbound::app {
namespace {

std::optional<int> fakeKey(std::string_view name) {
    if (name == "Y") return 28;
    if (name == "Return") return 40;
    if (name == "Left Shift") return 225;
    return std::nullopt;
}

UiScriptParse parse(std::string_view text) { return parseUiScript(text, fakeKey); }

UiScript parseOk(std::string_view text) {
    UiScriptParse result = parse(text);
    EXPECT_EQ(result.error, "") << text;
    EXPECT_TRUE(result.script.has_value()) << text;
    return result.script.value_or(UiScript{});
}

std::string errorOf(std::string_view text) {
    UiScriptParse const result = parse(text);
    EXPECT_FALSE(result.script.has_value()) << text;
    return result.error;
}

using Kind = UiScriptEdge::Kind;

// --- grammar -------------------------------------------------------------------------------

TEST(ParseUiScriptTest, AcceptsEveryCommandOnce) {
    UiScript const script = parseOk(
        "size 200 100\n"
        "wait 10\n"
        "move 50 20 100\n"
        "down\n"
        "up\n"
        "click right\n"
        "drag 10 10 40 middle\n"
        "key Y\n"
        "keydown Return\n"
        "keyup Return\n"
        "type ab\n"
        "look 5 -5 20\n"
        "mark hello\n"
        "quit\n");
    EXPECT_EQ(script.width, 200);
    EXPECT_EQ(script.height, 100);
    // 10 + 100 + 0 + 0 + tap + 40 + tap + 0 + 0 + 2 x type step + 20
    EXPECT_EQ(script.length_ms, 10 + 100 + k_ui_script_tap_ms + 40 + k_ui_script_tap_ms +
                                    2 * k_ui_script_type_step_ms + 20);
    EXPECT_EQ(script.glides.size(), 2U);
    ASSERT_EQ(script.looks.size(), 1U);
    EXPECT_EQ(script.looks[0].dx, 5.0F);
    EXPECT_EQ(script.looks[0].dy, -5.0F);
    ASSERT_FALSE(script.edges.empty());
    EXPECT_EQ(script.edges.back().kind, Kind::k_quit);
    EXPECT_EQ(script.edges.back().at_ms, script.length_ms);
    int marks = 0;
    for (UiScriptEdge const& edge : script.edges) {
        if (edge.kind == Kind::k_mark) {
            ++marks;
            EXPECT_EQ(edge.text, "hello");
        }
    }
    EXPECT_EQ(marks, 1);
}

TEST(ParseUiScriptTest, SkipsCommentsAndBlankLinesAndAcceptsCrlfAndExtraWhitespace) {
    UiScript const script =
        parseOk("  # a comment\r\n\r\n\t size   64 \t 64  \r\n\n  wait    5 \r\n");
    EXPECT_EQ(script.width, 64);
    EXPECT_EQ(script.height, 64);
    EXPECT_EQ(script.length_ms, 5);
    EXPECT_TRUE(script.edges.empty());
}

TEST(ParseUiScriptTest, AKeyNameMayHoldASpace) {
    UiScript const script = parseOk("size 64 64\nkeydown Left Shift\nkeyup Left Shift\n");
    ASSERT_EQ(script.edges.size(), 2U);
    EXPECT_EQ(script.edges[0].kind, Kind::k_key);
    EXPECT_EQ(script.edges[0].scancode, 225);
    EXPECT_TRUE(script.edges[0].down);
    EXPECT_EQ(script.edges[1].scancode, 225);
    EXPECT_FALSE(script.edges[1].down);
}

TEST(ParseUiScriptTest, TypeKeepsSpacesAndSplitsByCodePoint) {
    UiScript const script = parseOk("size 64 64\ntype a \xC3\xA4 b\n");
    ASSERT_EQ(script.edges.size(), 5U);
    std::vector<std::string> const expected{"a", " ", "\xC3\xA4", " ", "b"};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(script.edges[i].kind, Kind::k_text);
        EXPECT_EQ(script.edges[i].text, expected[i]);
    }
    EXPECT_EQ(script.length_ms, 5 * k_ui_script_type_step_ms);
}

// --- timeline ------------------------------------------------------------------------------

TEST(ParseUiScriptTest, ClickAfterAMovePressesAtTheMovesEndAndReleasesATapLater) {
    UiScript const script = parseOk("size 200 100\nmove 10 10 300\nclick\n");
    ASSERT_EQ(script.edges.size(), 2U);
    EXPECT_EQ(script.edges[0].kind, Kind::k_button);
    EXPECT_EQ(script.edges[0].button, UiScriptButton::k_left);
    EXPECT_TRUE(script.edges[0].down);
    EXPECT_EQ(script.edges[0].at_ms, 300);
    EXPECT_FALSE(script.edges[1].down);
    EXPECT_EQ(script.edges[1].at_ms, 300 + k_ui_script_tap_ms);
    EXPECT_EQ(script.length_ms, 300 + k_ui_script_tap_ms);
}

TEST(ParseUiScriptTest, TypeGivesOneTextEdgePerCodePointATypeStepApart) {
    UiScript const script = parseOk("size 64 64\nwait 7\ntype abc\n");
    ASSERT_EQ(script.edges.size(), 3U);
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(script.edges[i].kind, Kind::k_text);
        EXPECT_EQ(script.edges[i].at_ms,
                  7 + static_cast<std::int64_t>(i) * k_ui_script_type_step_ms);
    }
    EXPECT_EQ(script.length_ms, 7 + 3 * k_ui_script_type_step_ms);
}

TEST(ParseUiScriptTest, KeyPressesAtItsStartAndReleasesATapLater) {
    UiScript const script = parseOk("size 64 64\nwait 3\nkey Y\n");
    ASSERT_EQ(script.edges.size(), 2U);
    EXPECT_EQ(script.edges[0].kind, Kind::k_key);
    EXPECT_EQ(script.edges[0].scancode, 28);
    EXPECT_TRUE(script.edges[0].down);
    EXPECT_EQ(script.edges[0].at_ms, 3);
    EXPECT_FALSE(script.edges[1].down);
    EXPECT_EQ(script.edges[1].at_ms, 3 + k_ui_script_tap_ms);
}

TEST(ParseUiScriptTest, DragGivesADownAGlideAndAnUp) {
    UiScript const script = parseOk("size 200 100\nmove 20 30 0\ndrag 120 70 500 right\n");
    ASSERT_EQ(script.edges.size(), 2U);
    EXPECT_EQ(script.edges[0].kind, Kind::k_button);
    EXPECT_EQ(script.edges[0].button, UiScriptButton::k_right);
    EXPECT_TRUE(script.edges[0].down);
    EXPECT_EQ(script.edges[0].at_ms, 0);
    EXPECT_EQ(script.edges[1].button, UiScriptButton::k_right);
    EXPECT_FALSE(script.edges[1].down);
    EXPECT_EQ(script.edges[1].at_ms, 500);
    ASSERT_EQ(script.glides.size(), 2U);
    UiScriptGlide const& glide = script.glides[1];
    EXPECT_EQ(glide.start_ms, 0);
    EXPECT_EQ(glide.duration_ms, 500);
    EXPECT_EQ(glide.x0, 20.0F);
    EXPECT_EQ(glide.y0, 30.0F);
    EXPECT_EQ(glide.x1, 120.0F);
    EXPECT_EQ(glide.y1, 70.0F);
    EXPECT_TRUE(glide.eased);
}

TEST(ParseUiScriptTest, MoveGlidesFromTheCursorAndLinearClearsEasing) {
    UiScript const script = parseOk("size 200 100\nmove 10 20 100 linear\nmove 30 40 0\n");
    ASSERT_EQ(script.glides.size(), 2U);
    EXPECT_EQ(script.glides[0].x0, 100.0F);
    EXPECT_EQ(script.glides[0].y0, 50.0F);
    EXPECT_FALSE(script.glides[0].eased);
    EXPECT_EQ(script.glides[1].x0, 10.0F);
    EXPECT_EQ(script.glides[1].y0, 20.0F);
    EXPECT_EQ(script.glides[1].start_ms, 100);
    EXPECT_EQ(script.glides[1].duration_ms, 0);
}

TEST(ParseUiScriptTest, LengthIsTheSumOfDurations) {
    UiScript const script =
        parseOk("size 64 64\nwait 11\nmove 1 1 13\nlook 1 1 17\nclick\ntype xy\nmark m\n");
    EXPECT_EQ(script.length_ms, 11 + 13 + 17 + k_ui_script_tap_ms + 2 * k_ui_script_type_step_ms);
}

TEST(ParseUiScriptTest, HeldAtTheEndIsReleasedAtTheEndInTheDocumentedOrder) {
    UiScript const script = parseOk(
        "size 64 64\nkeydown Return\nkeydown Y\ndown right\ndown middle\ndown left\nwait 30\n"
        "quit\n");
    EXPECT_EQ(script.length_ms, 30);
    std::vector<UiScriptEdge> ups;
    for (UiScriptEdge const& edge : script.edges) {
        if ((edge.kind == Kind::k_button || edge.kind == Kind::k_key) && !edge.down) {
            ups.push_back(edge);
        }
    }
    ASSERT_EQ(ups.size(), 5U);
    for (UiScriptEdge const& up : ups) EXPECT_EQ(up.at_ms, 30);
    EXPECT_EQ(ups[0].button, UiScriptButton::k_left);
    EXPECT_EQ(ups[1].button, UiScriptButton::k_middle);
    EXPECT_EQ(ups[2].button, UiScriptButton::k_right);
    EXPECT_EQ(ups[3].kind, Kind::k_key);
    EXPECT_EQ(ups[3].scancode, 28);
    EXPECT_EQ(ups[4].scancode, 40);
    EXPECT_EQ(script.edges.back().kind, Kind::k_quit);
    EXPECT_EQ(script.edges[script.edges.size() - 2].scancode, 40);
}

TEST(ParseUiScriptTest, EdgesAreInTimeOrder) {
    UiScript const script = parseOk("size 64 64\nclick\ntype abc\nkey Y\ndrag 1 1 50\nquit\n");
    for (std::size_t i = 1; i < script.edges.size(); ++i) {
        EXPECT_LE(script.edges[i - 1].at_ms, script.edges[i].at_ms);
    }
}

// --- boundaries ----------------------------------------------------------------------------

TEST(ParseUiScriptTest, SizeBoundaries) {
    EXPECT_TRUE(parse("size 64 64").script.has_value());
    EXPECT_TRUE(parse("size 7680 4320").script.has_value());
    EXPECT_EQ(errorOf("size 63 64"), "line 1: size: invalid width '63'");
    EXPECT_EQ(errorOf("size 7681 64"), "line 1: size: invalid width '7681'");
    EXPECT_EQ(errorOf("size 64 63"), "line 1: size: invalid height '63'");
    EXPECT_EQ(errorOf("size 64 4321"), "line 1: size: invalid height '4321'");
}

TEST(ParseUiScriptTest, MoveCoordinateBoundaries) {
    EXPECT_TRUE(parse("size 100 80\nmove 99 79 0").script.has_value());
    EXPECT_TRUE(parse("size 100 80\nmove 0 0 0").script.has_value());
    EXPECT_EQ(errorOf("size 100 80\nmove 100 0 0"), "line 2: move: invalid x '100'");
    EXPECT_EQ(errorOf("size 100 80\nmove 0 80 0"), "line 2: move: invalid y '80'");
    EXPECT_EQ(errorOf("size 100 80\nmove -1 0 0"), "line 2: move: invalid x '-1'");
}

TEST(ParseUiScriptTest, DurationBoundaries) {
    EXPECT_TRUE(parse("size 64 64\nwait 600000").script.has_value());
    EXPECT_TRUE(parse("size 64 64\nwait 0").script.has_value());
    EXPECT_EQ(errorOf("size 64 64\nwait 600001"), "line 2: wait: invalid ms '600001'");
    EXPECT_TRUE(parse("size 64 64\nmove 1 1 600000").script.has_value());
    EXPECT_EQ(errorOf("size 64 64\nmove 1 1 600001"), "line 2: move: invalid ms '600001'");
}

TEST(ParseUiScriptTest, LookBoundaries) {
    EXPECT_TRUE(parse("size 64 64\nlook -100000 100000 1").script.has_value());
    EXPECT_EQ(errorOf("size 64 64\nlook -100001 0 1"), "line 2: look: invalid dx '-100001'");
    EXPECT_EQ(errorOf("size 64 64\nlook 0 100001 1"), "line 2: look: invalid dy '100001'");
    EXPECT_EQ(errorOf("size 64 64\nlook 1 1 0"), "line 2: look: invalid ms '0'");
    EXPECT_TRUE(parse("size 64 64\nlook 1 1 600000").script.has_value());
}

TEST(ParseUiScriptTest, NumbersAreWholeDecimalTokens) {
    EXPECT_EQ(errorOf("size 64 64\nwait +5"), "line 2: wait: invalid ms '+5'");
    EXPECT_EQ(errorOf("size 64 64\nwait -5"), "line 2: wait: invalid ms '-5'");
    EXPECT_EQ(errorOf("size 64 64\nwait 1.5"), "line 2: wait: invalid ms '1.5'");
    EXPECT_EQ(errorOf("size 64 64\nwait abc"), "line 2: wait: invalid ms 'abc'");
    EXPECT_EQ(errorOf("size 64 64\nlook +1 0 1"), "line 2: look: invalid dx '+1'");
}

// --- errors --------------------------------------------------------------------------------

TEST(ParseUiScriptErrorTest, MustStartWithSize) {
    EXPECT_EQ(errorOf("wait 5"), "line 1: the script must start with size W H");
    EXPECT_EQ(errorOf("# c\n\nwait 5"), "line 3: the script must start with size W H");
    EXPECT_EQ(errorOf(""), "line 1: the script must start with size W H");
    EXPECT_EQ(errorOf("# only a comment\n"), "line 1: the script must start with size W H");
}

TEST(ParseUiScriptErrorTest, SizeOnlyOnce) {
    EXPECT_EQ(errorOf("size 64 64\nwait 1\nsize 64 64"),
              "line 3: size may appear only once, first");
}

TEST(ParseUiScriptErrorTest, UnknownCommand) {
    EXPECT_EQ(errorOf("size 64 64\njump 3"), "line 2: unknown command 'jump'");
}

TEST(ParseUiScriptErrorTest, WrongNumberOfArguments) {
    EXPECT_EQ(errorOf("size 64"), "line 1: size: wrong number of arguments");
    EXPECT_EQ(errorOf("size 64 64\nwait"), "line 2: wait: wrong number of arguments");
    EXPECT_EQ(errorOf("size 64 64\nwait 1 2"), "line 2: wait: wrong number of arguments");
    EXPECT_EQ(errorOf("size 64 64\nmove 1 1"), "line 2: move: wrong number of arguments");
    EXPECT_EQ(errorOf("size 64 64\nclick left right"), "line 2: click: wrong number of arguments");
    EXPECT_EQ(errorOf("size 64 64\nkey"), "line 2: key: wrong number of arguments");
    EXPECT_EQ(errorOf("size 64 64\ntype   "), "line 2: type: wrong number of arguments");
    EXPECT_EQ(errorOf("size 64 64\nmark"), "line 2: mark: wrong number of arguments");
    EXPECT_EQ(errorOf("size 64 64\nquit now"), "line 2: quit: wrong number of arguments");
}

TEST(ParseUiScriptErrorTest, InvalidButton) {
    EXPECT_EQ(errorOf("size 64 64\ndown thumb"), "line 2: down: invalid button 'thumb'");
    EXPECT_EQ(errorOf("size 64 64\nclick Left"), "line 2: click: invalid button 'Left'");
}

TEST(ParseUiScriptErrorTest, InvalidEase) {
    EXPECT_EQ(errorOf("size 64 64\nmove 1 1 10 eased"), "line 2: move: invalid ease 'eased'");
}

TEST(ParseUiScriptErrorTest, DragsFifthTokenMustBeAButton) {
    EXPECT_EQ(errorOf("size 64 64\ndrag 1 1 10 linear"), "line 2: drag: invalid button 'linear'");
}

TEST(ParseUiScriptErrorTest, UnknownKey) {
    EXPECT_EQ(errorOf("size 64 64\nkey Space Bar"), "line 2: key: unknown key 'Space Bar'");
    EXPECT_EQ(errorOf("size 64 64\nkeydown Q"), "line 2: keydown: unknown key 'Q'");
}

TEST(ParseUiScriptErrorTest, AlreadyDown) {
    EXPECT_EQ(errorOf("size 64 64\ndown\ndown"), "line 3: down: left is already down");
    EXPECT_EQ(errorOf("size 64 64\ndown right\nclick right"),
              "line 3: click: right is already down");
    EXPECT_EQ(errorOf("size 64 64\ndown middle\ndrag 1 1 1 middle"),
              "line 3: drag: middle is already down");
    EXPECT_EQ(errorOf("size 64 64\nkeydown Left Shift\nkeydown Left Shift"),
              "line 3: keydown: Left Shift is already down");
    EXPECT_EQ(errorOf("size 64 64\nkeydown Y\nkey Y"), "line 3: key: Y is already down");
}

TEST(ParseUiScriptErrorTest, NotDown) {
    EXPECT_EQ(errorOf("size 64 64\nup middle"), "line 2: up: middle is not down");
    EXPECT_EQ(errorOf("size 64 64\nkeyup Return"), "line 2: keyup: Return is not down");
}

TEST(ParseUiScriptErrorTest, NothingMayFollowQuit) {
    EXPECT_EQ(errorOf("size 64 64\nquit\nwait 1"), "line 3: nothing may follow quit");
}

TEST(ParseUiScriptErrorTest, TheFirstErrorEndsTheParse) {
    EXPECT_EQ(errorOf("size 64 64\nwait x\njump"), "line 2: wait: invalid ms 'x'");
}

// --- player --------------------------------------------------------------------------------

TEST(UiScriptPlayerTest, EasedGlideHitsStartMidpointAndEndAndFallsShortOneMsBefore) {
    UiScriptPlayer player(parseOk("size 200 100\nmove 150 50 100\n"));
    EXPECT_FLOAT_EQ(player.advance(0).cursor_x, 100.0F);
    EXPECT_FLOAT_EQ(player.advance(50).cursor_x, 125.0F);
    UiScriptFrame const short_frame = player.advance(99);
    EXPECT_LT(short_frame.cursor_x, 150.0F);
    EXPECT_GT(short_frame.cursor_x, 125.0F);
    UiScriptFrame const end = player.advance(100);
    EXPECT_FLOAT_EQ(end.cursor_x, 150.0F);
    EXPECT_FLOAT_EQ(end.cursor_y, 50.0F);
}

TEST(UiScriptPlayerTest, EasedGlideIsSlowerThanLinearEarlyOn) {
    UiScriptPlayer eased(parseOk("size 200 100\nmove 199 50 100\n"));
    UiScriptPlayer linear(parseOk("size 200 100\nmove 199 50 100 linear\n"));
    EXPECT_LT(eased.advance(10).cursor_x, linear.advance(10).cursor_x);
}

TEST(UiScriptPlayerTest, LinearGlideAtAQuarterIsAQuarterOfTheWay) {
    UiScriptPlayer player(parseOk("size 200 100\nmove 140 10 100 linear\n"));
    UiScriptFrame const frame = player.advance(25);
    EXPECT_FLOAT_EQ(frame.cursor_x, 110.0F);
    EXPECT_FLOAT_EQ(frame.cursor_y, 40.0F);
}

TEST(UiScriptPlayerTest, CursorStartsAtTheCentreAndHoldsBetweenGlides) {
    UiScriptPlayer player(parseOk("size 201 101\nwait 50\nmove 10 20 10\nwait 50\nmove 0 0 0\n"));
    UiScriptFrame const before = player.advance(20);
    EXPECT_FLOAT_EQ(before.cursor_x, 100.0F);
    EXPECT_FLOAT_EQ(before.cursor_y, 50.0F);
    UiScriptFrame const between = player.advance(90);
    EXPECT_FLOAT_EQ(between.cursor_x, 10.0F);
    EXPECT_FLOAT_EQ(between.cursor_y, 20.0F);
    UiScriptFrame const jumped = player.advance(110);
    EXPECT_FLOAT_EQ(jumped.cursor_x, 0.0F);
    EXPECT_FLOAT_EQ(jumped.cursor_y, 0.0F);
}

TEST(UiScriptPlayerTest, AZeroDurationGlideIsAtItsEndFromItsStart) {
    UiScriptPlayer player(parseOk("size 200 100\nwait 10\nmove 7 9 0\nwait 10\n"));
    UiScriptFrame const frame = player.advance(10);
    EXPECT_FLOAT_EQ(frame.cursor_x, 7.0F);
    EXPECT_FLOAT_EQ(frame.cursor_y, 9.0F);
}

constexpr std::string_view k_busy_script =
    "size 200 100\nclick\nmove 150 50 100\nclick right\ntype h\xC3\xA9y\nkey Y\n"
    "drag 20 20 64 middle\nmark done\nwait 33\nquit\n";

std::vector<UiScriptEdge> playInSteps(std::string_view text, std::int64_t step) {
    UiScriptPlayer player(parseOk(text));
    std::vector<UiScriptEdge> edges;
    for (std::int64_t t = 0;; t += step) {
        UiScriptFrame const frame = player.advance(t);
        for (UiScriptFrame::Timed const& timed : frame.edges) edges.push_back(timed.edge);
        if (frame.finished) break;
    }
    return edges;
}

void expectSameEdges(std::vector<UiScriptEdge> const& got, std::vector<UiScriptEdge> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        EXPECT_EQ(got[i].kind, want[i].kind) << i;
        EXPECT_EQ(got[i].at_ms, want[i].at_ms) << i;
        EXPECT_EQ(got[i].down, want[i].down) << i;
        EXPECT_EQ(got[i].button, want[i].button) << i;
        EXPECT_EQ(got[i].scancode, want[i].scancode) << i;
        EXPECT_EQ(got[i].text, want[i].text) << i;
    }
}

TEST(UiScriptPlayerTest, EveryEdgeIsEmittedExactlyOnceWhateverTheFrameStep) {
    UiScript const script = parseOk(k_busy_script);
    expectSameEdges(playInSteps(k_busy_script, 1), script.edges);
    expectSameEdges(playInSteps(k_busy_script, 16), script.edges);
    expectSameEdges(playInSteps(k_busy_script, 7), script.edges);
    expectSameEdges(playInSteps(k_busy_script, 1'000'000), script.edges);
}

TEST(UiScriptPlayerTest, TheFirstFrameIncludesEdgesAtZero) {
    UiScriptPlayer player(parseOk("size 64 64\nclick\n"));
    UiScriptFrame const frame = player.advance(0);
    ASSERT_EQ(frame.edges.size(), 1U);
    EXPECT_TRUE(frame.edges[0].edge.down);
    EXPECT_EQ(frame.buttons, 1U);
}

TEST(UiScriptPlayerTest, AnEdgesPositionIsTheCursorAtItsOwnTime) {
    UiScriptPlayer player(parseOk("size 200 100\nmove 150 40 100\nclick\ndrag 50 60 100\n"));
    UiScriptFrame const frame = player.advance(10'000);
    ASSERT_EQ(frame.edges.size(), 4U);
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_FLOAT_EQ(frame.edges[i].x, 150.0F) << i;
        EXPECT_FLOAT_EQ(frame.edges[i].y, 40.0F) << i;
    }
    EXPECT_FLOAT_EQ(frame.edges[3].x, 50.0F);
    EXPECT_FLOAT_EQ(frame.edges[3].y, 60.0F);
    EXPECT_FLOAT_EQ(frame.cursor_x, 50.0F);
}

TEST(UiScriptPlayerTest, HeldButtonsAndKeysFollowTheEdges) {
    UiScriptPlayer player(parseOk(
        "size 64 64\ndown right\nkeydown Return\nkeydown Y\nwait 10\nup right\ndown middle\n"
        "wait 10\n"));
    UiScriptFrame const first = player.advance(5);
    EXPECT_EQ(first.buttons, 4U);
    EXPECT_EQ(first.held_keys, (std::vector<int>{28, 40}));
    UiScriptFrame const second = player.advance(15);
    EXPECT_EQ(second.buttons, 2U);
    EXPECT_EQ(second.held_keys, (std::vector<int>{28, 40}));
    UiScriptFrame const last = player.advance(20);
    EXPECT_TRUE(last.finished);
    EXPECT_EQ(last.buttons, 0U);
    EXPECT_TRUE(last.held_keys.empty());
}

float lookSum(std::string_view text, std::vector<std::int64_t> const& times, float* dy_sum) {
    UiScriptPlayer player(parseOk(text));
    float dx = 0.0F;
    *dy_sum = 0.0F;
    for (std::int64_t const t : times) {
        UiScriptFrame const frame = player.advance(t);
        dx += frame.look_dx;
        *dy_sum += frame.look_dy;
    }
    return dx;
}

TEST(UiScriptPlayerTest, LookCountsOverAnyPartitionSumToTheLook) {
    constexpr std::string_view k_text = "size 64 64\nwait 13\nlook 1000 -333 97\nwait 5\n";
    std::vector<std::vector<std::int64_t>> partitions;
    partitions.push_back({200});
    std::vector<std::int64_t> ones;
    for (std::int64_t t = 0; t <= 115; ++t) ones.push_back(t);
    partitions.push_back(ones);
    partitions.push_back({0, 13, 14, 50, 109, 110, 111, 115});
    partitions.push_back({3, 16, 32, 48, 64, 80, 96, 112, 128});
    for (std::vector<std::int64_t> const& times : partitions) {
        float dy = 0.0F;
        float const dx = lookSum(k_text, times, &dy);
        EXPECT_NEAR(dx, 1000.0F, 1e-3);
        EXPECT_NEAR(dy, -333.0F, 1e-3);
    }
}

TEST(UiScriptPlayerTest, LookIsSpreadAtAConstantRate) {
    UiScriptPlayer player(parseOk("size 64 64\nlook 100 0 100\n"));
    float const first = player.advance(25).look_dx;
    float const second = player.advance(50).look_dx;
    EXPECT_NEAR(first, 25.0F, 1e-3);
    EXPECT_NEAR(second, 25.0F, 1e-3);
}

TEST(UiScriptPlayerTest, TheQuitFrameHasQuitTrue) {
    UiScriptPlayer player(parseOk("size 64 64\nwait 50\nquit\n"));
    EXPECT_FALSE(player.advance(10).quit);
    UiScriptFrame const frame = player.advance(60);
    EXPECT_TRUE(frame.quit);
    EXPECT_TRUE(frame.finished);
}

TEST(UiScriptPlayerTest, AfterFinishingFramesAreEmptyAndFinished) {
    UiScriptPlayer player(parseOk("size 200 100\nmove 20 30 10\ndown\nkeydown Y\nlook 5 5 10\n"));
    EXPECT_FALSE(player.advance(5).finished);
    EXPECT_TRUE(player.advance(20).finished);
    for (std::int64_t const t : {20, 36, 5000}) {
        UiScriptFrame const frame = player.advance(t);
        EXPECT_TRUE(frame.finished);
        EXPECT_TRUE(frame.edges.empty());
        EXPECT_EQ(frame.look_dx, 0.0F);
        EXPECT_EQ(frame.look_dy, 0.0F);
        EXPECT_EQ(frame.buttons, 0U);
        EXPECT_TRUE(frame.held_keys.empty());
        EXPECT_FALSE(frame.quit);
        EXPECT_FLOAT_EQ(frame.cursor_x, 20.0F);
        EXPECT_FLOAT_EQ(frame.cursor_y, 30.0F);
    }
}

TEST(UiScriptPlayerTest, ScriptReturnsThePlayedScript) {
    UiScriptPlayer const player(parseOk("size 300 200\nwait 9\n"));
    EXPECT_EQ(player.script().width, 300);
    EXPECT_EQ(player.script().length_ms, 9);
}

}  // namespace
}  // namespace unbound::app
