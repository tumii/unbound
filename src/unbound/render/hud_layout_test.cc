/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_layout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/render/hud_row_geometry.hpp"
#include "src/unbound/render/hud_row_scale.hpp"
#include "src/unbound/render/keycaps.hpp"
#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "src/unbound/render/ui_scale.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"

// The HUD-as-data grammar: parseHudElement/serializeHudElement round-trip identity, the whole-
// layout parse's error collection, resolveHudRect's anchor+pivot+offset -> screen-rect algebra,
// and defaultHudLines' own contract (parses clean, reproduces today's fixed HUD elements).
namespace unbound::render {
namespace {

// Asserts a real parse and returns the element; a failed expectation on a malformed test input is
// a test bug, not a HUD parse error, so this fails loudly rather than silently returning garbage.
HudElement parseOk(std::string_view line) {
    std::variant<HudElement, HudParseError> result = parseHudElement(line, 0);
    if (!std::holds_alternative<HudElement>(result)) {
        ADD_FAILURE() << "expected a clean parse for: " << line;
        return HudElement{};
    }
    return std::get<HudElement>(result);
}

HudParseError parseErr(std::string_view line, std::size_t line_index = 0) {
    std::variant<HudElement, HudParseError> result = parseHudElement(line, line_index);
    if (!std::holds_alternative<HudParseError>(result)) {
        ADD_FAILURE() << "expected a parse error for: " << line;
        return HudParseError{};
    }
    return std::get<HudParseError>(result);
}

// Field-by-field comparison backing the round-trip identity contract (serializeHudElement's
// \detail: parseHudElement(serializeHudElement(e)) == e) -- HudElement itself declares no
// operator==, so the test pins the same equality the doc promises.
bool sameElement(HudElement const& a, HudElement const& b) {
    return a.type == b.type && a.enabled == b.enabled && a.anchor == b.anchor &&
           a.pivot == b.pivot && a.offset_x == b.offset_x && a.offset_y == b.offset_y &&
           a.width == b.width && a.height == b.height && a.color == b.color && a.bg == b.bg &&
           a.fill == b.fill && a.border_px == b.border_px && a.font_px == b.font_px &&
           a.thickness_px == b.thickness_px && a.radius_px == b.radius_px && a.from_x == b.from_x &&
           a.from_y == b.from_y && a.to_x == b.to_x && a.to_y == b.to_y &&
           a.horizontal == b.horizontal && a.label == b.label && a.box == b.box &&
           a.keys == b.keys && a.keyset == b.keyset && a.range_m == b.range_m &&
           a.heading_up == b.heading_up && a.terrain == b.terrain && a.shots == b.shots &&
           a.text == b.text && a.stat == b.stat && a.name == b.name && a.group == b.group &&
           a.file == b.file && a.team_border == b.team_border && a.team_bg == b.team_bg &&
           a.team == b.team && a.timers == b.timers && a.when == b.when &&
           a.mirror_follow == b.mirror_follow && a.team_follow == b.team_follow &&
           a.extend_max_range == b.extend_max_range;
}

// One minimal-but-valid line per type, exercised by both the "every type parses" test and the
// round-trip test below.
struct TypeLine {
    HudElementType type;
    char const* line;
};

std::vector<TypeLine> const& typeLines() {
    static std::vector<TypeLine> const k_lines = {
        {HudElementType::k_panel, "type=panel anchor=top-left offset=0,0 size=100,50"},
        {HudElementType::k_bar, "type=bar anchor=top-left offset=0,0 size=20,100 stat=health"},
        {HudElementType::k_weapons, "type=weapons anchor=top-left offset=0,0 size=100,50"},
        {HudElementType::k_chat, "type=chat anchor=top-left offset=0,0 size=100,50"},
        {HudElementType::k_fps, "type=fps anchor=top-left offset=0,0"},
        {HudElementType::k_ping, "type=ping anchor=top-left offset=0,0"},
        {HudElementType::k_debug_vectors,
         "type=debug_vectors anchor=top-left offset=0,0 size=50,50"},
        {HudElementType::k_text, R"(type=text anchor=top-left offset=0,0 text="hi there")"},
        {HudElementType::k_line,
         "type=line anchor=center offset=0,0 from=-11,0 to=-3,0 thickness=1.5"},
        {HudElementType::k_circle, "type=circle anchor=center offset=0,0 radius=10 border=2"},
        {HudElementType::k_keymap, "type=keymap anchor=top-left offset=0,0 size=100,100"},
        {HudElementType::k_minimap, "type=minimap anchor=top-right offset=-16,16 size=180,180"},
        {HudElementType::k_crosshair, "type=crosshair anchor=center offset=0,0 file=default"},
        {HudElementType::k_score, "type=score anchor=top offset=0,8 size=440,56"},
        {HudElementType::k_compass, "type=compass anchor=bottom offset=0,-16 size=320,36"},
        {HudElementType::k_announce, "type=announce anchor=top offset=0,270"},
        {HudElementType::k_eventlog, "type=eventlog anchor=top-right offset=16,212 size=520,240"},
        {HudElementType::k_player_list,
         "type=player_list anchor=left offset=0,0 size=300,200 team=0"},
        {HudElementType::k_timeline, "type=timeline anchor=bottom offset=0,0 size=600,24"},
        {HudElementType::k_transport, "type=transport anchor=bottom offset=0,0 size=200,32"},
        {HudElementType::k_speed_dial, "type=speed_dial anchor=bottom offset=0,0 size=120,32"},
        {HudElementType::k_voice_timers,
         "type=voice_timers anchor=top offset=0,0 size=200,60 timers=offense"},
        {HudElementType::k_queue, "type=queue anchor=top offset=0,0 size=300,28"},
        {HudElementType::k_voice_menu,
         "type=voice_menu anchor=bottom-left offset=0,0 size=400,120"},
        {HudElementType::k_banner, "type=banner anchor=top offset=0,260"},
        {HudElementType::k_match_strip, "type=match_strip anchor=top offset=0,72"},
    };
    return k_lines;
}

// -- parseHudElement ---------------------------------------------------------

TEST(ParseHudElementTest, EveryTypeWithItsRequiredTokensParses) {
    for (TypeLine const& tl : typeLines()) {
        HudElement const e = parseOk(tl.line);
        EXPECT_EQ(e.type, tl.type) << tl.line;
    }
}

TEST(ParseHudElementTest, BarWithoutSizeErrorsNamingSize) {
    HudParseError const err = parseErr("type=bar anchor=top-left offset=0,0 stat=health");
    EXPECT_NE(err.message.find("size"), std::string::npos) << err.message;
}

TEST(ParseHudElementTest, PanelWithoutSizeErrorsNamingSize) {
    HudParseError const err = parseErr("type=panel anchor=top-left offset=0,0");
    EXPECT_EQ(err.message, "missing required key: size");
}

TEST(ParseHudElementTest, PanelWithSizeParses) {
    HudElement const e = parseOk("type=panel anchor=top-left offset=0,0 size=100,50");
    EXPECT_EQ(e.type, HudElementType::k_panel);
}

TEST(ParseHudElementTest, StatusBarsTypeErrorsAsUnknownType) {
    HudParseError const err = parseErr("type=status_bars anchor=top-left offset=0,0 size=1,1");
    EXPECT_NE(err.message.find("unknown type"), std::string::npos) << err.message;
}

TEST(ParseHudElementTest, StatWordsMapOntoHudBarStatInDocumentedOrder) {
    struct StatWord {
        char const* word;
        HudBarStat expected;
    };
    std::vector<StatWord> const words = {
        {"health", HudBarStat::k_health}, {"shield", HudBarStat::k_shield},
        {"energy", HudBarStat::k_energy}, {"speed", HudBarStat::k_speed},
        {"arm", HudBarStat::k_arm},
    };
    for (StatWord const& sw : words) {
        HudElement const e = parseOk(std::string("type=bar anchor=top-left offset=0,0 "
                                                 "size=20,100 stat=") +
                                     sw.word);
        EXPECT_EQ(e.stat, sw.expected) << sw.word;
    }
}

TEST(ParseHudElementTest, UnknownStatWordErrorsNamingTheAllowedWords) {
    HudParseError const err =
        parseErr("type=bar anchor=top-left offset=0,0 size=20,100 stat=armor");
    EXPECT_EQ(err.message, "stat must be health, shield, energy, speed or arm");
}

TEST(ParseHudElementTest, BarWithoutStatErrorsNamingStat) {
    HudParseError const err = parseErr("type=bar anchor=top-left offset=0,0 size=20,100");
    EXPECT_EQ(err.message, "missing required key: stat");
}

// -- minimap's own tokens (range=/terrain=/shots=/heading_up=) ------------------------

TEST(ParseHudElementTest, MinimapDefaultsToDefaultRangeNorthUpAndTerrainAndShotsOn) {
    HudElement const e = parseOk("type=minimap anchor=top-right offset=-16,16 size=180,180");
    EXPECT_EQ(e.type, HudElementType::k_minimap);
    EXPECT_FLOAT_EQ(e.range_m, k_minimap_default_range_m);
    EXPECT_FALSE(e.heading_up);
    EXPECT_TRUE(e.terrain);
    EXPECT_TRUE(e.shots);
}

TEST(ParseHudElementTest, MinimapWithoutSizeErrorsNamingSize) {
    HudParseError const err = parseErr("type=minimap anchor=top-right offset=-16,16");
    EXPECT_EQ(err.message, "missing required key: size");
}

TEST(ParseHudElementTest, MinimapRangeTerrainAndShotsTokensParse) {
    HudElement const e = parseOk(
        "type=minimap anchor=top-right offset=-16,16 size=180,180 range=250 terrain=0 shots=0");
    EXPECT_FLOAT_EQ(e.range_m, 250.0f);
    EXPECT_FALSE(e.terrain);
    EXPECT_FALSE(e.shots);
}

TEST(ParseHudElementTest, MinimapNegativeRangeErrors) {
    HudParseError const err =
        parseErr("type=minimap anchor=top-right offset=-16,16 size=180,180 range=-1");
    EXPECT_EQ(err.message, "range must be a number > 0");
}

TEST(ParseHudElementTest, MinimapNonNumericRangeErrors) {
    HudParseError const err =
        parseErr("type=minimap anchor=top-right offset=-16,16 size=180,180 range=abc");
    EXPECT_EQ(err.message, "range must be a number > 0");
}

TEST(ParseHudElementTest, MinimapRangeJustAboveZeroIsAccepted) {
    HudElement const e =
        parseOk("type=minimap anchor=top-right offset=-16,16 size=180,180 range=0.001");
    EXPECT_FLOAT_EQ(e.range_m, 0.001f);
}

TEST(ParseHudElementTest, MinimapZeroRangeErrors) {
    HudParseError const err =
        parseErr("type=minimap anchor=top-right offset=-16,16 size=180,180 range=0");
    EXPECT_EQ(err.message, "range must be a number > 0");
}

TEST(ParseHudElementTest, MinimapHeadingUpZeroAndOneParse) {
    EXPECT_FALSE(parseOk("type=minimap anchor=top-right offset=-16,16 size=180,180 heading_up=0")
                     .heading_up);
    EXPECT_TRUE(parseOk("type=minimap anchor=top-right offset=-16,16 size=180,180 heading_up=1")
                    .heading_up);
}

TEST(ParseHudElementTest, MinimapHeadingUpNotZeroOrOneErrors) {
    for (char const* v : {"2", "yes"}) {
        HudParseError const err = parseErr(
            std::string("type=minimap anchor=top-right offset=-16,16 size=180,180 heading_up=") +
            v);
        EXPECT_EQ(err.message, "heading_up must be 0 or 1") << v;
    }
}

TEST(ParseHudElementTest, HeadingUpOnAPanelIsAnUnknownKey) {
    HudParseError const err =
        parseErr("type=panel anchor=top-left offset=0,0 size=100,50 heading_up=1");
    EXPECT_EQ(err.message, "unknown key: heading_up");
}

// The exact wording of the terrain=/shots= boolean-parse error isn't spelled out in
// hud_layout.hpp's Doxygen (only that it follows "the same 0/1 rule as enabled") -- this only
// pins that an out-of-range value is rejected, not a specific message.
TEST(ParseHudElementTest, MinimapTerrainNotZeroOrOneErrors) {
    parseErr("type=minimap anchor=top-right offset=-16,16 size=180,180 terrain=2");
}

TEST(ParseHudElementTest, MinimapShotsNotZeroOrOneErrors) {
    parseErr("type=minimap anchor=top-right offset=-16,16 size=180,180 shots=2");
}

// range=/terrain=/shots= are minimap-only: given to any other type they are the same "unknown
// key" error as any other unrecognised key.
TEST(ParseHudElementTest, RangeOnAnotherTypeErrorsAsUnknownKeyNamingIt) {
    HudParseError const err = parseErr(R"(type=text anchor=top-left offset=0,0 text=hi range=10)");
    EXPECT_NE(err.message.find("range"), std::string::npos) << err.message;
}

// name=/group= are optional on every type, including the three that carry no size= token --
// exercised here on a line, a text and a fps.
TEST(ParseHudElementTest, NameAndGroupParseOnTypesWithNoSizeToken) {
    HudElement const line_elem = parseOk(
        "type=line name=cross group=hud anchor=center offset=0,0 from=-1,0 to=1,0 thickness=1");
    EXPECT_EQ(line_elem.name, "cross");
    EXPECT_EQ(line_elem.group, "hud");

    HudElement const text_elem =
        parseOk(R"(type=text name=hi group=hud anchor=top-left offset=0,0 text="hi")");
    EXPECT_EQ(text_elem.name, "hi");
    EXPECT_EQ(text_elem.group, "hud");

    HudElement const fps_elem =
        parseOk("type=fps name=fpscounter group=hud anchor=top-left offset=0,0");
    EXPECT_EQ(fps_elem.name, "fpscounter");
    EXPECT_EQ(fps_elem.group, "hud");
}

TEST(ParseHudElementTest, ValidNameIdentifiersParse) {
    for (char const* ident : {"a", "status_box", "x-1", "ABC123"}) {
        HudElement const e =
            parseOk(std::string("type=fps anchor=top-left offset=0,0 name=") + ident);
        EXPECT_EQ(e.name, ident) << ident;
    }
}

TEST(ParseHudElementTest, ValidGroupIdentifiersParse) {
    for (char const* ident : {"a", "status_box", "x-1", "ABC123"}) {
        HudElement const e =
            parseOk(std::string("type=fps anchor=top-left offset=0,0 group=") + ident);
        EXPECT_EQ(e.group, ident) << ident;
    }
}

TEST(ParseHudElementTest, EmptyNameErrorsNamingTheRule) {
    HudParseError const err = parseErr("type=fps anchor=top-left offset=0,0 name=");
    EXPECT_EQ(err.message, "name must be letters, digits, _ or -");
}

TEST(ParseHudElementTest, QuotedNameWithASpaceErrors) {
    HudParseError const err = parseErr(R"(type=fps anchor=top-left offset=0,0 name="two words")");
    EXPECT_EQ(err.message, "name must be letters, digits, _ or -");
}

TEST(ParseHudElementTest, NameWithADotErrors) {
    HudParseError const err = parseErr("type=fps anchor=top-left offset=0,0 name=a.b");
    EXPECT_EQ(err.message, "name must be letters, digits, _ or -");
}

TEST(ParseHudElementTest, UnquotedGroupWithASpaceFailsToTokenizeAndErrors) {
    parseErr("type=fps anchor=top-left offset=0,0 group=a b");
}

TEST(ParseHudElementTest, EmptyQuotedGroupErrorsNamingTheRule) {
    HudParseError const err = parseErr(R"(type=fps anchor=top-left offset=0,0 group="")");
    EXPECT_EQ(err.message, "group must be letters, digits, _, - or :");
}

TEST(ParseHudElementTest, UnknownAnchorErrors) { parseErr("type=fps anchor=middle offset=0,0"); }

TEST(ParseHudElementTest, MalformedColourErrors) {
    parseErr(R"(type=text anchor=top-left offset=0,0 text=hi color=#12345)");
}

TEST(ParseHudElementTest, QuotedTextKeepsTheSpace) {
    HudElement const e = parseOk(R"(type=text anchor=top-left offset=0,0 text="two words")");
    EXPECT_EQ(e.text, "two words");
}

TEST(ParseHudElementTest, UnquotedTextWithASpaceFailsToTokenizeAndErrors) {
    parseErr("type=text anchor=top-left offset=0,0 text=two words");
}

TEST(ParseHudElementTest, EnabledAbsentDefaultsToTrue) {
    HudElement const e = parseOk("type=fps anchor=top-left offset=0,0");
    EXPECT_TRUE(e.enabled);
}

TEST(ParseHudElementTest, PivotAbsentEqualsAnchor) {
    HudElement const e = parseOk("type=fps anchor=bottom-right offset=0,0");
    EXPECT_EQ(e.pivot, HudAnchor::k_bottom_right);
}

TEST(ParseHudElementTest, UnknownKeyErrorsNamingTheKey) {
    HudParseError const err = parseErr("type=fps anchor=top-left offset=0,0 foo=1");
    EXPECT_NE(err.message.find("foo"), std::string::npos) << err.message;
}

TEST(ParseHudElementTest, ColourAlphaAbsentDefaultsTo255) {
    HudElement const e = parseOk(R"(type=text anchor=top-left offset=0,0 text=hi color=#112233)");
    EXPECT_EQ(e.color, (HudColor{0x11, 0x22, 0x33, 255}));
}

TEST(ParseHudElementTest, ErrorCarriesTheGivenLineIndex) {
    HudParseError const err = parseErr("type=fps anchor=nowhere offset=0,0", /*line_index=*/7);
    EXPECT_EQ(err.line_index, 7u);
}

// -- crosshair-specific parseHudElement rules -----------

TEST(ParseHudElementTest, CrosshairElementWithEveryGenericTokenParses) {
    HudElement const e = parseOk(
        "type=crosshair name=xh group=default enabled=0 anchor=center pivot=center offset=3,-5 "
        "file=mine");
    EXPECT_EQ(e.type, HudElementType::k_crosshair);
    EXPECT_EQ(e.file, "mine");
    EXPECT_EQ(e.name, "xh");
    EXPECT_EQ(e.group, "default");
    EXPECT_FALSE(e.enabled);
    EXPECT_EQ(e.anchor, HudAnchor::k_center);
    EXPECT_FLOAT_EQ(e.width, 0.0f);
    EXPECT_FLOAT_EQ(e.height, 0.0f);
}

TEST(ParseHudElementTest, CrosshairWithoutFileErrorsNamingIt) {
    HudParseError const err = parseErr("type=crosshair anchor=center offset=0,0");
    EXPECT_EQ(err.message, "missing required key: file");
}

TEST(ParseHudElementTest, CrosshairFileWithInvalidCharactersErrorsNamingTheRule) {
    HudParseError const quoted_with_space =
        parseErr(R"(type=crosshair anchor=center offset=0,0 file="my crosshair")");
    EXPECT_EQ(quoted_with_space.message, "file must be letters, digits, _ or -");

    HudParseError const with_dot = parseErr("type=crosshair anchor=center offset=0,0 file=a.b");
    EXPECT_EQ(with_dot.message, "file must be letters, digits, _ or -");
}

TEST(ParseHudElementTest, FileOnANonCrosshairTypeErrorsAsUnknownKeyNamingIt) {
    HudParseError const err =
        parseErr("type=line anchor=center offset=0,0 from=-1,0 to=1,0 thickness=1 file=x");
    EXPECT_NE(err.message.find("file"), std::string::npos) << err.message;
}

TEST(ParseHudElementTest, SizeOnCrosshairErrorsAsUnknownKey) {
    HudParseError const err =
        parseErr("type=crosshair anchor=center offset=0,0 file=default size=10,10");
    EXPECT_NE(err.message.find("size"), std::string::npos) << err.message;
}

// -- score/compass/announce -----------------------------------

TEST(ParseHudElementTest, ScoreWithoutSizeErrorsNamingSize) {
    HudParseError const err = parseErr("type=score anchor=top offset=0,8");
    EXPECT_EQ(err.message, "missing required key: size");
}

TEST(ParseHudElementTest, CompassWithoutSizeErrorsNamingSize) {
    HudParseError const err = parseErr("type=compass anchor=bottom offset=0,-16");
    EXPECT_EQ(err.message, "missing required key: size");
}

TEST(ParseHudElementTest, AnnounceWithSizeErrorsAsUnknownKey) {
    HudParseError const err = parseErr("type=announce anchor=top offset=0,270 size=1,1");
    EXPECT_EQ(err.message, "unknown key: size");
}

// -- banner/match_strip ----------------------------------------

TEST(ParseHudElementTest, BannerAndMatchStripAreContentSizedAndRoundTrip) {
    for (std::string const line :
         {std::string("type=banner name=banner anchor=top offset=0,260 font=26"),
          std::string("type=match_strip name=match_strip anchor=top offset=0,72")}) {
        auto const parsed = parseHudElement(line, 0);
        ASSERT_TRUE(std::holds_alternative<HudElement>(parsed)) << line;
        EXPECT_EQ(serializeHudElement(std::get<HudElement>(parsed)), line);
        HudParseError const err = parseErr(line + " size=10,10");
        EXPECT_EQ(err.message, "unknown key: size") << line;
    }
}

TEST(DefaultHudLinesTest, TheDefaultLayoutShowsTheBannerAndTheMatchStrip) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    for (HudElementType const type : {HudElementType::k_banner, HudElementType::k_match_strip}) {
        EXPECT_TRUE(std::ranges::any_of(layout.elements, [type](HudElement const& e) {
            return e.type == type && e.enabled;
        })) << static_cast<int>(type);
    }
}

// -- team_border -----------------------------------------------

TEST(ParseHudElementTest, TeamBorderParsesOnPanelMinimapScoreAndCompass) {
    for (char const* line : {
             "type=panel anchor=top-left offset=0,0 size=100,50 border=1 team_border=1",
             "type=minimap anchor=top-right offset=-16,16 size=180,180 border=1 team_border=1",
             "type=score anchor=top offset=0,8 size=440,56 border=1 team_border=1",
             "type=compass anchor=bottom offset=0,-16 size=320,36 border=1 team_border=1",
         }) {
        HudElement const e = parseOk(line);
        EXPECT_TRUE(e.team_border) << line;
    }
}

TEST(ParseHudElementTest, TeamBorderOnAnotherTypeErrorsAsUnknownKeyNamingIt) {
    HudParseError const err =
        parseErr("type=bar anchor=top-left offset=0,0 size=20,100 stat=health team_border=1");
    EXPECT_EQ(err.message, "unknown key: team_border");
}

TEST(ParseHudElementTest, VoiceMenuTeamKeysRoundTripThroughSerialize) {
    HudElement const e = parseOk(
        "type=voice_menu anchor=bottom-left offset=8,-136 size=408,124 bg=#00000070 border=1 "
        "team_border=1 team_bg=1");
    EXPECT_TRUE(e.team_border);
    EXPECT_TRUE(e.team_bg);
    HudElement const round = parseOk(serializeHudElement(e));
    EXPECT_TRUE(sameElement(e, round));
    EXPECT_TRUE(round.team_border);
    EXPECT_TRUE(round.team_bg);
}

TEST(ParseHudElementTest, TeamKeysStayUnknownOnChat) {
    EXPECT_EQ(parseErr("type=chat anchor=top-left offset=0,0 size=300,200 team_border=1").message,
              "unknown key: team_border");
    EXPECT_EQ(parseErr("type=chat anchor=top-left offset=0,0 size=300,200 team_bg=1").message,
              "unknown key: team_bg");
}

// The exact wording of the team_border= boolean-parse error isn't spelled out in
// hud_layout.hpp's Doxygen (only that it follows "the enabled 0/1 rule") -- this only pins that
// an out-of-range value is rejected, not a specific message (same convention as
// MinimapTerrainNotZeroOrOneErrors above).
TEST(ParseHudElementTest, TeamBorderNotZeroOrOneErrors) {
    parseErr("type=panel anchor=top-left offset=0,0 size=100,50 team_border=2");
}

// -- team_bg ---------------------------------------------------

TEST(ParseHudElementTest, TeamBgParsesOnTheFiveTeamTypesAndRoundTrips) {
    for (char const* line : {
             "type=panel anchor=top-left offset=0,0 size=100,50 team_bg=1",
             "type=minimap anchor=top-right offset=-16,16 size=180,180 team_bg=1",
             "type=score anchor=top offset=0,8 size=440,56 team_bg=1",
             "type=compass anchor=bottom offset=0,-16 size=320,36 team_bg=1",
             "type=player_list anchor=left offset=0,0 size=300,200 team=0 team_bg=1",
         }) {
        HudElement const e = parseOk(line);
        EXPECT_TRUE(e.team_bg) << line;
        HudElement const round = parseOk(serializeHudElement(e));
        EXPECT_TRUE(round.team_bg) << line;
        EXPECT_TRUE(sameElement(e, round)) << line;
    }
}

TEST(ParseHudElementTest, TeamBgDefaultsOffAndIsOmittedWhenOff) {
    HudElement const e = parseOk("type=panel anchor=top-left offset=0,0 size=100,50");
    EXPECT_FALSE(e.team_bg);
    EXPECT_EQ(serializeHudElement(e).find("team_bg"), std::string::npos);
}

TEST(ParseHudElementTest, TeamBgOnTextBarOrLineErrorsAsUnknownKey) {
    for (char const* line : {
             "type=text anchor=top-left offset=0,0 text=hi team_bg=1",
             "type=bar anchor=top-left offset=0,0 size=20,100 stat=health team_bg=1",
             "type=line anchor=center offset=0,0 from=-1,0 to=1,0 thickness=1 team_bg=1",
         }) {
        EXPECT_EQ(parseErr(line).message, "unknown key: team_bg") << line;
    }
}

TEST(ParseHudElementTest, TeamBgNotZeroOrOneErrors) {
    EXPECT_EQ(parseErr("type=panel anchor=top-left offset=0,0 size=100,50 team_bg=2").message,
              "team_bg must be 0 or 1");
}

TEST(ParseHudElementTest, GroupWithColonSelectorSyntaxParsesOnAnyType) {
    HudElement const kind_group =
        parseOk("type=line anchor=center offset=0,0 from=-1,0 to=1,0 thickness=1 group=kind:disc");
    EXPECT_EQ(kind_group.group, "kind:disc");

    HudElement const weapon_group = parseOk(
        "type=line anchor=center offset=0,0 from=-1,0 to=1,0 thickness=1 "
        "group=weapon:disc_launcher_s");
    EXPECT_EQ(weapon_group.group, "weapon:disc_launcher_s");
}

// -- serializeHudElement ------------------------------------------------------

TEST(ParseHudElementTest, QueueMinimalLineParses) {
    HudElement const e = parseOk("type=queue anchor=top offset=0,0 size=300,28");
    EXPECT_EQ(e.type, HudElementType::k_queue);
    EXPECT_TRUE(e.enabled);
}

TEST(ParseHudElementTest, QueueWithoutSizeErrorsNamingSize) {
    EXPECT_NE(
        parseErr("type=queue anchor=top offset=0,0").message.find("missing required key: size"),
        std::string::npos);
}

TEST(ParseHudElementTest, QueueAcceptsBgBorderColorAndFont) {
    for (char const* extra : {"bg=#00000070", "border=2", "color=#ffffff", "font=18"}) {
        HudElement const e =
            parseOk(std::string("type=queue anchor=top offset=0,0 size=300,28 ") + extra);
        EXPECT_EQ(e.type, HudElementType::k_queue) << extra;
    }
}

TEST(ParseHudElementTest, QueueRefusesAnUnknownKey) {
    EXPECT_NE(
        parseErr("type=queue anchor=top offset=0,0 size=300,28 team=1").message.find("unknown key"),
        std::string::npos);
}

TEST(SerializeHudElementTest, QueueWithEveryAcceptedKeyRoundTrips) {
    HudElement const e = parseOk(
        "type=queue name=queue group=spec anchor=top pivot=top offset=0,92 size=320,28 "
        "bg=#00000070 border=2 color=#ffcc00 font=18 enabled=0");
    std::variant<HudElement, HudParseError> const again =
        parseHudElement(serializeHudElement(e), 0);
    ASSERT_TRUE(std::holds_alternative<HudElement>(again)) << serializeHudElement(e);
    EXPECT_TRUE(sameElement(std::get<HudElement>(again), e)) << serializeHudElement(e);
}

TEST(SerializeHudElementTest, RoundTripIdentityForEveryType) {
    for (TypeLine const& tl : typeLines()) {
        HudElement const original = parseOk(tl.line);
        HudElement const round = parseOk(serializeHudElement(original));
        EXPECT_TRUE(sameElement(original, round)) << "round-trip mismatch for: " << tl.line;
    }
}

TEST(SerializeHudElementTest, OmitsEnabledWhenTrueIncludesWhenFalse) {
    HudElement const enabled_elem = parseOk("type=fps anchor=top-left offset=0,0");
    EXPECT_EQ(serializeHudElement(enabled_elem).find("enabled="), std::string::npos);

    HudElement const disabled_elem = parseOk("type=fps anchor=top-left offset=0,0 enabled=0");
    ASSERT_FALSE(disabled_elem.enabled);
    EXPECT_NE(serializeHudElement(disabled_elem).find("enabled=0"), std::string::npos);
}

TEST(SerializeHudElementTest, OmitsPivotWhenEqualToAnchorIncludesWhenDifferent) {
    HudElement const same_pivot = parseOk("type=fps anchor=bottom-right offset=0,0");
    EXPECT_EQ(serializeHudElement(same_pivot).find("pivot="), std::string::npos);

    HudElement const diff_pivot = parseOk("type=fps anchor=bottom-right pivot=top-left offset=0,0");
    EXPECT_NE(serializeHudElement(diff_pivot).find("pivot="), std::string::npos);
}

// A minimap line carries range=/terrain=/shots=/heading_up= even at their defaults (the header
// spells the default form out), and a non-default line keeps its values; both round-trip.
TEST(SerializeHudElementTest, MinimapAlwaysCarriesRangeTerrainShotsHeadingUp) {
    HudElement const defaults = parseOk("type=minimap anchor=top-right offset=-16,16 size=180,180");
    std::string const default_serialized = serializeHudElement(defaults);
    EXPECT_NE(default_serialized.find(" range=2000 terrain=1 shots=1 heading_up=0"),
              std::string::npos)
        << default_serialized;
    EXPECT_TRUE(sameElement(defaults, parseOk(default_serialized)));

    HudElement const custom = parseOk(
        "type=minimap anchor=top-right offset=-16,16 size=180,180 range=250 terrain=0 shots=0");
    std::string const custom_serialized = serializeHudElement(custom);
    EXPECT_NE(custom_serialized.find(" range=250 terrain=0 shots=0 heading_up=0"),
              std::string::npos)
        << custom_serialized;
    HudElement const round = parseOk(custom_serialized);
    EXPECT_TRUE(sameElement(custom, round));
}

TEST(SerializeHudElementTest, MinimapRangeAndHeadingUpRoundTrip) {
    HudElement const e =
        parseOk("type=minimap anchor=top-right offset=-16,16 size=180,180 range=150 heading_up=1");
    std::string const s = serializeHudElement(e);
    EXPECT_NE(s.find("range=150"), std::string::npos) << s;
    EXPECT_NE(s.find("heading_up=1"), std::string::npos) << s;
    HudElement const back = parseOk(s);
    EXPECT_TRUE(sameElement(e, back));
    EXPECT_FLOAT_EQ(back.range_m, 150.0f);
    EXPECT_TRUE(back.heading_up);
}

// The four minimap tokens of `s`, each exactly once, in the documented order, as
// "range=.. terrain=.. shots=.. heading_up=..".
void expectMinimapTokensOnceInOrder(std::string const& s, HudElement const& e) {
    for (char const* key : {" range=", " terrain=", " shots=", " heading_up="}) {
        std::size_t const first = s.find(key);
        ASSERT_NE(first, std::string::npos) << key << " missing in " << s;
        EXPECT_EQ(s.find(key, first + 1), std::string::npos) << key << " twice in " << s;
    }
    std::size_t const r = s.find(" range=");
    std::size_t const t = s.find(" terrain=");
    std::size_t const sh = s.find(" shots=");
    std::size_t const h = s.find(" heading_up=");
    EXPECT_LT(r, t) << s;
    EXPECT_LT(t, sh) << s;
    EXPECT_LT(sh, h) << s;
    EXPECT_NE(s.find(std::string(" terrain=") + (e.terrain ? "1" : "0")), std::string::npos) << s;
    EXPECT_NE(s.find(std::string(" shots=") + (e.shots ? "1" : "0")), std::string::npos) << s;
    EXPECT_NE(s.find(std::string(" heading_up=") + (e.heading_up ? "1" : "0")), std::string::npos)
        << s;
}

TEST(SerializeHudElementTest, MinimapEveryOffDefaultClassCarriesAllFourTokensAndRoundTrips) {
    std::string const base = "type=minimap anchor=top-left offset=8,8 size=180,180";
    for (char const* extra : {"", " range=250", " range=0.5", " terrain=0", " shots=0",
                              " heading_up=1", " range=0.5 terrain=0 shots=0 heading_up=1"}) {
        HudElement const e = parseOk(base + extra);
        std::string const s = serializeHudElement(e);
        expectMinimapTokensOnceInOrder(s, e);
        HudElement const back = parseOk(s);
        EXPECT_TRUE(sameElement(e, back)) << extra << " -> " << s;
        EXPECT_EQ(serializeHudElement(back), s) << extra;
    }
}

TEST(SerializeHudElementTest, MinimapRangeValueRoundTripsIntegralAndFractional) {
    for (char const* range : {"250", "0.5"}) {
        HudElement const e = parseOk(
            std::string("type=minimap anchor=top-left offset=8,8 size=180,180 range=") + range);
        HudElement const back = parseOk(serializeHudElement(e));
        EXPECT_EQ(back.range_m, e.range_m) << range;
    }
    HudElement const defaults = parseOk("type=minimap anchor=top-left offset=8,8 size=180,180");
    EXPECT_EQ(parseOk(serializeHudElement(defaults)).range_m, k_minimap_default_range_m);
}

TEST(SerializeHudElementTest, MinimapTokensFollowSizeAndTeamBg) {
    HudElement const e = parseOk(
        "type=minimap name=mm anchor=top-left offset=8,8 size=180,180 bg=#00000080 border=1 "
        "team_border=1 team_bg=1 heading_up=1");
    std::string const s = serializeHudElement(e);
    expectMinimapTokensOnceInOrder(s, e);
    std::size_t const team_bg = s.find("team_bg=1");
    ASSERT_NE(team_bg, std::string::npos) << s;
    EXPECT_LT(team_bg, s.find(" range=")) << s;
    EXPECT_LT(s.find("size="), s.find(" range=")) << s;
    EXPECT_TRUE(sameElement(e, parseOk(s)));
}

TEST(SerializeHudElementTest, NoNonMinimapTypeEverCarriesTheMinimapTokens) {
    std::vector<TypeLine> lines = typeLines();
    lines.push_back({HudElementType::k_voice_menu, k_default_voice_menu_line.data()});
    for (TypeLine const& tl : lines) {
        if (tl.type == HudElementType::k_minimap) continue;
        std::string const s = serializeHudElement(parseOk(tl.line));
        for (char const* key : {"range=", "terrain=", "shots=", "heading_up="}) {
            EXPECT_EQ(s.find(key), std::string::npos) << key << " in " << s;
        }
    }
}

TEST(SerializeHudElementTest, OldShortMinimapLineParsesEqualToItsSerializedForm) {
    std::string const old_line =
        "type=minimap name=minimap anchor=top-left offset=12,12 size=180,180";
    HudElement const old_parse = parseOk(old_line);
    std::string const canonical = serializeHudElement(old_parse);
    EXPECT_NE(canonical, old_line);
    EXPECT_TRUE(sameElement(old_parse, parseOk(canonical)));
}

TEST(SerializeHudElementTest, OmitsTeamBorderWhenFalseIncludesWhenTrue) {
    HudElement const off = parseOk("type=panel anchor=top-left offset=0,0 size=100,50 border=1");
    EXPECT_EQ(serializeHudElement(off).find("team_border="), std::string::npos);

    HudElement const on =
        parseOk("type=panel anchor=top-left offset=0,0 size=100,50 border=1 team_border=1");
    ASSERT_TRUE(on.team_border);
    std::string const serialized = serializeHudElement(on);
    EXPECT_NE(serialized.find("team_border=1"), std::string::npos) << serialized;
    HudElement const round = parseOk(serialized);
    EXPECT_TRUE(sameElement(on, round));
}

TEST(SerializeHudElementTest, OmitsColourTokensAtDefaultIncludesWhenSet) {
    HudElement const default_colour = parseOk("type=text anchor=top-left offset=0,0 text=hi");
    EXPECT_EQ(serializeHudElement(default_colour).find("color="), std::string::npos);

    HudElement const custom_colour =
        parseOk(R"(type=text anchor=top-left offset=0,0 text=hi color=#112233)");
    EXPECT_NE(serializeHudElement(custom_colour).find("color="), std::string::npos);
}

// Round-trip identity (parseHudElement(serializeHudElement(e)) == e) with name= and group= set on
// every type -- the same identity as RoundTripIdentityForEveryType above, extended with the two
// optional tokens.
TEST(SerializeHudElementTest, RoundTripIdentityForEveryTypeWithNameAndGroupSet) {
    for (TypeLine const& tl : typeLines()) {
        std::string const line_with_name_group = std::string(tl.line) + " name=elname group=elgrp";
        HudElement const original = parseOk(line_with_name_group);
        ASSERT_EQ(original.name, "elname") << tl.line;
        ASSERT_EQ(original.group, "elgrp") << tl.line;
        HudElement const round = parseOk(serializeHudElement(original));
        EXPECT_TRUE(sameElement(original, round)) << "round-trip mismatch for: " << tl.line;
        EXPECT_EQ(round.name, "elname") << tl.line;
        EXPECT_EQ(round.group, "elgrp") << tl.line;
    }
}

// A crosshair element with every generic token set (enabled=0, a pivot equal to its anchor, a
// name, a group and its own file=) round-trips identically -- asserted specifically for
// `crosshair`, beyond the generic loop above.
TEST(SerializeHudElementTest, CrosshairRoundTripsWithEveryGenericTokenSet) {
    HudElement const original = parseOk(
        "type=crosshair name=xh group=default enabled=0 anchor=center pivot=center offset=3,-5 "
        "file=mine");
    HudElement const round = parseOk(serializeHudElement(original));
    EXPECT_TRUE(sameElement(original, round));
}

// A panel with bg/border/color explicitly set to non-default values must round-trip to the same
// text -- the actual invariant serializeHudElement's own
// \detail promises is round-trip IDENTITY (parseHudElement(serializeHudElement(e)) == e), and
// separately that a non-default colour/bg token is never omitted
// (OmitsColourTokensAtDefaultIncludes WhenSet above already pins the omission side for a plain
// default-white colour, which is why this uses a non-white colour rather than the literal `#FFFFFF`
// -- that value equals HudColor's own default and so is the one case serializeHudElement's
// documented omission rule would drop).
TEST(SerializeHudElementTest, PanelWithBgBorderColourRoundTripsIdenticallyAndKeepsTheTokens) {
    HudElement const original = parseOk(
        "type=panel anchor=top-left offset=0,0 size=100,50 bg=#00000070 border=2 color=#3399FF");
    std::string const serialized = serializeHudElement(original);
    EXPECT_NE(serialized.find("bg=#00000070"), std::string::npos) << serialized;
    EXPECT_NE(serialized.find("border=2"), std::string::npos) << serialized;
    EXPECT_NE(serialized.find("color=#3399FF"), std::string::npos) << serialized;

    HudElement const round = parseOk(serialized);
    EXPECT_TRUE(sameElement(original, round));
}

// Serialization order: type, name, group, enabled=0 (only when false), anchor, pivot (only when
// different from anchor), offset -- exactly as serializeHudElement's \detail documents, for an
// element that sets every one of those optional tokens and nothing else (fps needs no size=, and
// every other field stays at its default so nothing else follows).
TEST(SerializeHudElementTest, NameGroupEnabledPivotSerializeInDocumentedOrder) {
    HudElement const e = parseOk(
        "type=fps name=hud1 group=g1 enabled=0 anchor=bottom-right pivot=top-left offset=0,0");
    EXPECT_EQ(
        serializeHudElement(e),
        "type=fps name=hud1 group=g1 enabled=0 anchor=bottom-right pivot=top-left offset=0,0");
}

// -- keymap's set= token ---------------------------------

TEST(ParseHudElementTest, KeymapDefaultsToFreeSet) {
    HudElement const e = parseOk("type=keymap anchor=top-left offset=0,0 size=160,80");
    EXPECT_EQ(e.keyset, HudKeySet::k_free);
}

TEST(ParseHudElementTest, KeymapSetSliceParses) {
    HudElement const e = parseOk("type=keymap anchor=top-left offset=0,0 size=160,80 set=slice");
    EXPECT_EQ(e.keyset, HudKeySet::k_slice);
}

TEST(ParseHudElementTest, KeymapSetFreeParsesExplicitly) {
    HudElement const e = parseOk("type=keymap anchor=top-left offset=0,0 size=160,80 set=free");
    EXPECT_EQ(e.keyset, HudKeySet::k_free);
}

TEST(ParseHudElementTest, SetOnANonKeymapTypeErrorsAsUnknownKeyNamingIt) {
    HudParseError const err = parseErr(R"(type=text anchor=top-left offset=0,0 text=hi set=slice)");
    EXPECT_NE(err.message.find("set"), std::string::npos) << err.message;
}

TEST(ParseHudElementTest, KeymapSetBadValueErrorsWithTheDocumentedMessage) {
    HudParseError const err =
        parseErr("type=keymap anchor=top-left offset=0,0 size=160,80 set=diag");
    EXPECT_EQ(err.message, "set must be free, slice or auto");
}

TEST(SerializeHudElementTest, KeymapSerializesSetOnlyWhenNotFree) {
    // " set=" (leading space) to avoid matching the "set=" substring inside "offset=".
    HudElement const free_set = parseOk("type=keymap anchor=top-left offset=0,0 size=160,80");
    EXPECT_EQ(serializeHudElement(free_set).find(" set="), std::string::npos);

    HudElement const slice_set =
        parseOk("type=keymap anchor=top-left offset=0,0 size=160,80 set=slice");
    EXPECT_NE(serializeHudElement(slice_set).find(" set=slice"), std::string::npos);
}

TEST(SerializeHudElementTest, KeymapSetSliceRoundTripsWithKeysZero) {
    HudElement const original =
        parseOk("type=keymap anchor=top-left offset=0,0 size=160,80 set=slice keys=0");
    EXPECT_EQ(original.keyset, HudKeySet::k_slice);
    EXPECT_FALSE(original.keys);
    HudElement const round = parseOk(serializeHudElement(original));
    EXPECT_TRUE(sameElement(original, round));
    EXPECT_EQ(round.keyset, HudKeySet::k_slice);
    EXPECT_FALSE(round.keys);
}

// -- parseHudLayout ------------------------------------------------------------

TEST(ParseHudLayoutTest, SixtyFourEmptyLinesYieldNoElementsAndNoErrors) {
    std::array<std::string, 64> lines{};
    HudLayout const layout = parseHudLayout(lines);
    EXPECT_TRUE(layout.elements.empty());
    EXPECT_TRUE(layout.errors.empty());
}

TEST(ParseHudLayoutTest, TwoGoodLinesAroundABadOneReportOneErrorAtItsIndexAndPreserveOrder) {
    std::array<std::string, 64> lines{};
    lines[2] = "type=fps anchor=top-left offset=0,0";
    lines[5] = "type=nonsense-garbage";
    lines[9] = "type=ping anchor=top-left offset=0,0";

    HudLayout const layout = parseHudLayout(lines);
    ASSERT_EQ(layout.elements.size(), 2u);
    EXPECT_EQ(layout.elements[0].type, HudElementType::k_fps);
    EXPECT_EQ(layout.elements[1].type, HudElementType::k_ping);
    ASSERT_EQ(layout.errors.size(), 1u);
    EXPECT_EQ(layout.errors[0].line_index, 5u);
}

// -- resolveHudRect --------------------------------------------------------------

TEST(ResolveHudRectTest, BottomRightPivotBottomRightWithNegativeOffset) {
    HudElement e;
    e.anchor = HudAnchor::k_bottom_right;
    e.pivot = HudAnchor::k_bottom_right;
    e.offset_x = -16.0f;
    e.offset_y = -16.0f;
    e.width = 200.0f;
    e.height = 60.0f;

    HudRect const rect = resolveHudRect(e, 1920.0f, 1080.0f, 0.0f, 0.0f);
    EXPECT_FLOAT_EQ(rect.x, 1704.0f);
    EXPECT_FLOAT_EQ(rect.y, 1004.0f);
    EXPECT_FLOAT_EQ(rect.w, 200.0f);
    EXPECT_FLOAT_EQ(rect.h, 60.0f);
}

TEST(ResolveHudRectTest, CenterPivotCenterAtOrigin) {
    HudElement e;
    e.anchor = HudAnchor::k_center;
    e.pivot = HudAnchor::k_center;
    e.width = 100.0f;
    e.height = 100.0f;

    HudRect const rect = resolveHudRect(e, 1920.0f, 1080.0f, 0.0f, 0.0f);
    EXPECT_FLOAT_EQ(rect.x, 910.0f);
    EXPECT_FLOAT_EQ(rect.y, 490.0f);
    EXPECT_FLOAT_EQ(rect.w, 100.0f);
    EXPECT_FLOAT_EQ(rect.h, 100.0f);
}

// No clamping to the viewport: an element positioned off-screen is the author's choice, not an
// error -- a top-right pivot placed near the left edge pushes the rect's x negative.
TEST(ResolveHudRectTest, TopLeftAnchorTopRightPivotGoesOffscreenWithNoClamping) {
    HudElement e;
    e.anchor = HudAnchor::k_top_left;
    e.pivot = HudAnchor::k_top_right;
    e.offset_x = 50.0f;
    e.offset_y = 0.0f;
    e.width = 100.0f;
    e.height = 20.0f;

    HudRect const rect = resolveHudRect(e, 1920.0f, 1080.0f, 0.0f, 0.0f);
    EXPECT_FLOAT_EQ(rect.x, -50.0f);
    EXPECT_FLOAT_EQ(rect.y, 0.0f);
}

TEST(ResolveHudRectTest, ContentSizeUsedWhenNoSizeTokenWasGiven) {
    HudElement e;  // width/height left at 0 -- "no size= token"
    e.type = HudElementType::k_fps;
    e.anchor = HudAnchor::k_top_left;
    e.pivot = HudAnchor::k_top_left;
    e.offset_x = 8.0f;
    e.offset_y = 8.0f;

    HudRect const rect = resolveHudRect(e, 1920.0f, 1080.0f, /*content_w=*/80.0f,
                                        /*content_h=*/20.0f);
    EXPECT_FLOAT_EQ(rect.x, 8.0f);
    EXPECT_FLOAT_EQ(rect.y, 8.0f);
    EXPECT_FLOAT_EQ(rect.w, 80.0f);
    EXPECT_FLOAT_EQ(rect.h, 20.0f);
}

// A `crosshair` element's content is always 0x0 (hud_layout.hpp's resolveHudRect \detail): its
// resolved rect's x,y IS its anchor point, regardless of what content_w/content_h the caller
// passes.
TEST(ResolveHudRectTest, CrosshairAtCenterOffsetResolvesToTheAnchorPointWithZeroSize) {
    HudElement e;
    e.type = HudElementType::k_crosshair;
    e.anchor = HudAnchor::k_center;
    e.pivot = HudAnchor::k_center;
    e.offset_x = 5.0f;
    e.offset_y = -7.0f;

    HudRect const rect = resolveHudRect(e, 1920.0f, 1080.0f, /*content_w=*/0.0f,
                                        /*content_h=*/0.0f);
    EXPECT_FLOAT_EQ(rect.x, 960.0f + 5.0f);
    EXPECT_FLOAT_EQ(rect.y, 540.0f - 7.0f);
    EXPECT_FLOAT_EQ(rect.w, 0.0f);
    EXPECT_FLOAT_EQ(rect.h, 0.0f);
}

// Every one of the eight edge/corner/center references, hugging its own screen point (pivot ==
// anchor, offset zero), at two different viewport resolutions -- the anchor table itself, not just
// one spot-checked corner.
TEST(ResolveHudRectTest, EveryAnchorHugsItsScreenPointAtTwoResolutions) {
    struct AnchorFraction {
        HudAnchor anchor;
        float fx;
        float fy;
    };
    std::vector<AnchorFraction> const anchors = {
        {HudAnchor::k_top_left, 0.0f, 0.0f},     {HudAnchor::k_top, 0.5f, 0.0f},
        {HudAnchor::k_top_right, 1.0f, 0.0f},    {HudAnchor::k_left, 0.0f, 0.5f},
        {HudAnchor::k_center, 0.5f, 0.5f},       {HudAnchor::k_right, 1.0f, 0.5f},
        {HudAnchor::k_bottom_left, 0.0f, 1.0f},  {HudAnchor::k_bottom, 0.5f, 1.0f},
        {HudAnchor::k_bottom_right, 1.0f, 1.0f},
    };
    struct Viewport {
        float w, h;
    };
    std::vector<Viewport> const viewports = {{1920.0f, 1080.0f}, {1280.0f, 720.0f}};

    for (Viewport const& vp : viewports) {
        for (AnchorFraction const& af : anchors) {
            HudElement e;
            e.anchor = af.anchor;
            e.pivot = af.anchor;
            e.width = 40.0f;
            e.height = 20.0f;

            HudRect const rect = resolveHudRect(e, vp.w, vp.h, 0.0f, 0.0f);
            float const expected_x = af.fx * vp.w - af.fx * e.width;
            float const expected_y = af.fy * vp.h - af.fy * e.height;
            EXPECT_FLOAT_EQ(rect.x, expected_x) << "anchor fx=" << af.fx << " viewport=" << vp.w;
            EXPECT_FLOAT_EQ(rect.y, expected_y) << "anchor fy=" << af.fy << " viewport=" << vp.h;
            EXPECT_FLOAT_EQ(rect.w, 40.0f);
            EXPECT_FLOAT_EQ(rect.h, 20.0f);
        }
    }
}

// -- defaultHudLines --------------------------------------------------------------

TEST(DefaultHudLinesTest, ParsesWithZeroErrors) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    EXPECT_TRUE(layout.errors.empty());
}

TEST(DefaultHudLinesTest, EveryElementCarriesANonEmptyName) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    ASSERT_FALSE(layout.elements.empty());
    for (HudElement const& e : layout.elements) {
        EXPECT_FALSE(e.name.empty()) << "element type " << static_cast<int>(e.type);
    }
}

// The status group is exactly the panel plus the three health/shield/energy bars; the speed bar
// (also type=bar) carries no group at all.
TEST(DefaultHudLinesTest, PanelAndTheThreeStatusBarsShareTheStatusGroupSpeedBarDoesNot) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    int status_group_members = 0;
    int status_stat_bars = 0;
    for (HudElement const& e : layout.elements) {
        if (e.group == "status") ++status_group_members;
        if (e.type == HudElementType::k_bar &&
            (e.stat == HudBarStat::k_health || e.stat == HudBarStat::k_shield ||
             e.stat == HudBarStat::k_energy)) {
            ++status_stat_bars;
            EXPECT_EQ(e.group, "status") << "stat=" << static_cast<int>(e.stat);
        }
        if (e.type == HudElementType::k_bar && e.stat == HudBarStat::k_speed) {
            EXPECT_TRUE(e.group.empty());
        }
    }
    EXPECT_EQ(status_stat_bars, 3);
    EXPECT_EQ(status_group_members, 4);  // panel + shield + health + energy
}

// The center crosshair lines live in configs/default.crosshair.cfg (defaultCrosshairLines()), not
// in the HUD layout itself; defaultHudLines() carries exactly one `crosshair` element pointing at
// that file.
TEST(DefaultHudLinesTest, ExactlyOneCrosshairElementReferencingTheDefaultFile) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    int crosshair_elements = 0;
    for (HudElement const& e : layout.elements) {
        if (e.type == HudElementType::k_crosshair) {
            ++crosshair_elements;
            EXPECT_EQ(e.file, "default");
        }
    }
    EXPECT_EQ(crosshair_elements, 1);
}

// The status bars share one left edge and match a weapons row's own bar size
// (render/hud_row_geometry.hpp's k_hud_row_bar_w_px/k_hud_row_bar_h_px), spaced by
// k_hud_row_pitch_px: shield sits above health sits above energy, each consecutive pair's
// bottom edge exactly k_hud_row_pitch_px apart, with energy (the bottom row) sitting
// k_hud_row_backdrop_margin_px above the status panel's own bottom edge.
TEST(DefaultHudLinesTest, ThreeStatusBarsResolveToWeaponBarSizedRowsAt1920x1080) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    HudElement const* panel = nullptr;
    HudElement const* shield = nullptr;
    HudElement const* health = nullptr;
    HudElement const* energy = nullptr;
    for (HudElement const& e : layout.elements) {
        if (e.type == HudElementType::k_panel && e.group == "status") panel = &e;
        if (e.type != HudElementType::k_bar) continue;
        switch (e.stat) {
            case HudBarStat::k_shield:
                shield = &e;
                break;
            case HudBarStat::k_health:
                health = &e;
                break;
            case HudBarStat::k_energy:
                energy = &e;
                break;
            default:
                break;
        }
    }
    ASSERT_NE(panel, nullptr);
    ASSERT_NE(shield, nullptr);
    ASSERT_NE(health, nullptr);
    ASSERT_NE(energy, nullptr);

    HudRect const panel_rect = resolveHudRect(*panel, 1920.0f, 1080.0f, 0.0f, 0.0f);
    HudRect const shield_rect = resolveHudRect(*shield, 1920.0f, 1080.0f, 0.0f, 0.0f);
    HudRect const health_rect = resolveHudRect(*health, 1920.0f, 1080.0f, 0.0f, 0.0f);
    HudRect const energy_rect = resolveHudRect(*energy, 1920.0f, 1080.0f, 0.0f, 0.0f);

    for (HudRect const& rect : {shield_rect, health_rect, energy_rect}) {
        EXPECT_FLOAT_EQ(rect.x, shield_rect.x);
        EXPECT_FLOAT_EQ(rect.w, k_hud_row_bar_w_px);
        EXPECT_FLOAT_EQ(rect.h, k_hud_row_bar_h_px);
    }

    EXPECT_FLOAT_EQ((health_rect.y + health_rect.h) - (shield_rect.y + shield_rect.h),
                    k_hud_row_pitch_px);
    EXPECT_FLOAT_EQ((energy_rect.y + energy_rect.h) - (health_rect.y + health_rect.h),
                    k_hud_row_pitch_px);
    EXPECT_FLOAT_EQ((panel_rect.y + panel_rect.h) - (energy_rect.y + energy_rect.h),
                    k_hud_row_backdrop_margin_px);
}

// The status panel is a backdrop for the three status bars (the `weapons` group's own backdrop
// panel is unrelated) -- the test contract asks only that its rect contains all three, not any
// exact padding/colour.
TEST(DefaultHudLinesTest, PanelRectContainsAllThreeStatusBarRects) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    HudElement const* panel = nullptr;
    std::vector<HudElement const*> bars;
    for (HudElement const& e : layout.elements) {
        if (e.type == HudElementType::k_panel && e.group == "status") panel = &e;
        if (e.type == HudElementType::k_bar &&
            (e.stat == HudBarStat::k_health || e.stat == HudBarStat::k_shield ||
             e.stat == HudBarStat::k_energy)) {
            bars.push_back(&e);
        }
    }
    ASSERT_NE(panel, nullptr);
    ASSERT_EQ(bars.size(), 3u);

    HudRect const panel_rect = resolveHudRect(*panel, 1920.0f, 1080.0f, 0.0f, 0.0f);
    for (HudElement const* bar : bars) {
        HudRect const bar_rect = resolveHudRect(*bar, 1920.0f, 1080.0f, 0.0f, 0.0f);
        EXPECT_LE(panel_rect.x, bar_rect.x);
        EXPECT_LE(panel_rect.y, bar_rect.y);
        EXPECT_GE(panel_rect.x + panel_rect.w, bar_rect.x + bar_rect.w);
        EXPECT_GE(panel_rect.y + panel_rect.h, bar_rect.y + bar_rect.h);
    }
}

// Smoke: every default element resolves to a finite rect at two different viewports -- the
// fallback shape when there is no headless-ImGui harness to drive drawHudLayout end to end.
TEST(DefaultHudLinesTest, EveryElementResolvesToAFiniteRectAtTwoViewports) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    ASSERT_FALSE(layout.elements.empty());
    for (float const vw : {1920.0f, 1280.0f}) {
        for (float const vh : {1080.0f, 720.0f}) {
            for (HudElement const& e : layout.elements) {
                HudRect const rect = resolveHudRect(e, vw, vh, /*content_w=*/80.0f,
                                                    /*content_h=*/20.0f);
                EXPECT_TRUE(std::isfinite(rect.x));
                EXPECT_TRUE(std::isfinite(rect.y));
                EXPECT_TRUE(std::isfinite(rect.w));
                EXPECT_TRUE(std::isfinite(rect.h));
            }
        }
    }
}

// -- isCrosshairSelector ---------------------------------

TEST(IsCrosshairSelectorTest, TrueForDefaultAndValidKindFamilyWeaponSelectors) {
    for (char const* s : {"default", "kind:bullet_light", "kind:rail_slug", "family:disc_launcher",
                          "family:arm", "weapon:pistol", "weapon:railgun"}) {
        EXPECT_TRUE(isCrosshairSelector(s)) << s;
    }
}

TEST(IsCrosshairSelectorTest, FalseForEmptyMalformedOrExcludedTokens) {
    for (char const* s :
         {"", "Default", "crosshair", "kind:", "kind:disc_launcher", "family:disc_launcher_s",
          "weapon:disc_launcher", "weapon:none", "family:none", "default:x", " default"}) {
        EXPECT_FALSE(isCrosshairSelector(s)) << s;
    }
}

// -- crosshairCandidates -----------------------------------------------------------

TEST(CrosshairCandidatesTest, MostSpecificFirstIncludingKindOnlyWhenTheWeaponFiresAProjectile) {
    EXPECT_EQ(crosshairCandidates(weapon::WeaponType::k_disc_launcher_m),
              (std::vector<std::string>{"weapon:disc_launcher_m", "family:disc_launcher",
                                        "kind:disc", "default"}));
    EXPECT_EQ(crosshairCandidates(weapon::WeaponType::k_pistol),
              (std::vector<std::string>{"weapon:pistol", "family:pistol", "kind:bullet_light",
                                        "default"}));
    // Melee fires no projectile and draws no default: only its own two groups.
    EXPECT_EQ(crosshairCandidates(weapon::WeaponType::k_sword),
              (std::vector<std::string>{"weapon:sword", "family:sword"}));
    EXPECT_EQ(crosshairCandidates(weapon::WeaponType::k_none),
              (std::vector<std::string>{"default"}));
    EXPECT_EQ(crosshairCandidates(std::nullopt), (std::vector<std::string>{"default"}));
}

TEST(CrosshairCandidatesTest, EachMeleeWeaponGivesExactlyItsWeaponAndFamilyGroupsNoDefault) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton,
          weapon::WeaponType::k_speed_lance, weapon::WeaponType::k_buckler}) {
        ASSERT_TRUE(weapon::isMeleeWeapon(w)) << weapon::name(w);
        EXPECT_EQ(crosshairCandidates(w),
                  (std::vector<std::string>{"weapon:" + std::string(weapon::name(w)),
                                            "family:" + std::string(weapon::describe(w).family)}));
    }
}

TEST(CrosshairCandidatesTest, EveryNonMeleeWeaponStillEndsInDefault) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::isMeleeWeapon(w)) continue;
        std::vector<std::string> const list = crosshairCandidates(w);
        ASSERT_FALSE(list.empty()) << weapon::name(w);
        EXPECT_EQ(list.back(), "default") << weapon::name(w);
    }
}

// -- parseCrosshairFile -------------------------------------------------------------

TEST(ParseCrosshairFileTest, EmptyTextYieldsAnEmptySetWithNoErrors) {
    CrosshairSet const set = parseCrosshairFile("");
    EXPECT_TRUE(set.elements.empty());
    EXPECT_TRUE(set.errors.empty());
}

TEST(ParseCrosshairFileTest, OnlyCommentsBlankLinesAndCrlfEndingsYieldAnEmptySet) {
    CrosshairSet const set = parseCrosshairFile("# comment\r\n\r\n   \r\n# another\r\n");
    EXPECT_TRUE(set.elements.empty());
    EXPECT_TRUE(set.errors.empty());
}

TEST(ParseCrosshairFileTest, TheShippedLinesParseAsTheirDocumentedGroupsInOrderNoErrors) {
    std::vector<std::string> const lines = defaultCrosshairLines();
    std::string text;
    for (std::string const& line : lines) text += line + "\n";

    CrosshairSet const set = parseCrosshairFile(text);
    EXPECT_TRUE(set.errors.empty());
    ASSERT_EQ(set.elements.size(), lines.size());
    std::vector<std::string> group_runs;
    for (HudElement const& e : set.elements) {
        if (group_runs.empty() || group_runs.back() != e.group) group_runs.push_back(e.group);
    }
    EXPECT_EQ(group_runs, (std::vector<std::string>{
                              "default", "kind:disc", "family:shuriken_launcher", "kind:bolt",
                              "family:impaler", "kind:grenade", "kind:mortar", "weapon:railgun"}));
}

TEST(ParseCrosshairFileTest, LineIndexCountsSkippedLinesAndTheGoodElementSurvives) {
    CrosshairSet const set = parseCrosshairFile(
        "# c\n\ntype=panel anchor=center offset=0,0 group=default size=1,1\n"
        "type=line anchor=center offset=0,0 group=default from=-1,0 to=1,0 thickness=1\n");
    ASSERT_EQ(set.errors.size(), 1u);
    EXPECT_EQ(set.errors[0].line_index, 2u);
    ASSERT_EQ(set.elements.size(), 1u);
    EXPECT_EQ(set.elements[0].type, HudElementType::k_line);
}

TEST(ParseCrosshairFileTest, RejectsATypeOtherThanLineCircleOrText) {
    CrosshairSet const set =
        parseCrosshairFile("type=panel anchor=center offset=0,0 group=default size=1,1\n");
    ASSERT_EQ(set.errors.size(), 1u);
    EXPECT_EQ(set.errors[0].message, "crosshair lines must be type line, circle or text");
    EXPECT_TRUE(set.elements.empty());
}

TEST(ParseCrosshairFileTest, RejectsANonCenterAnchor) {
    CrosshairSet const set = parseCrosshairFile(
        "type=line anchor=top-left offset=0,0 group=default from=-1,0 to=1,0 thickness=1\n");
    ASSERT_EQ(set.errors.size(), 1u);
    EXPECT_EQ(set.errors[0].message, "crosshair lines must use anchor=center");
}

TEST(ParseCrosshairFileTest, RejectsANonCenterPivotEvenWithACenterAnchor) {
    CrosshairSet const set = parseCrosshairFile(
        "type=line anchor=center pivot=left offset=0,0 group=default from=-1,0 to=1,0 "
        "thickness=1\n");
    ASSERT_EQ(set.errors.size(), 1u);
    EXPECT_EQ(set.errors[0].message, "crosshair lines must use anchor=center");
}

TEST(ParseCrosshairFileTest, RejectsAMissingGroup) {
    CrosshairSet const set =
        parseCrosshairFile("type=line anchor=center offset=0,0 from=-1,0 to=1,0 thickness=1\n");
    ASSERT_EQ(set.errors.size(), 1u);
    EXPECT_EQ(set.errors[0].message, "missing required key: group");
}

TEST(ParseCrosshairFileTest, RejectsAGroupThatIsNotACrosshairSelector) {
    CrosshairSet const set = parseCrosshairFile(
        "type=line anchor=center offset=0,0 group=chain from=-1,0 to=1,0 thickness=1\n");
    ASSERT_EQ(set.errors.size(), 1u);
    EXPECT_EQ(
        set.errors[0].message,
        "group must be default, kind:<projectile>, family:<weapon family> or weapon:<weapon>");
}

TEST(ParseCrosshairFileTest, PropagatesAnOrdinaryParseHudElementErrorAndDropsTheElement) {
    CrosshairSet const set =
        parseCrosshairFile("type=line anchor=center offset=0,0 group=default from=1\n");
    ASSERT_EQ(set.errors.size(), 1u);
    EXPECT_NE(set.errors[0].message.find("from"), std::string::npos) << set.errors[0].message;
    EXPECT_TRUE(set.elements.empty());
}

TEST(ParseCrosshairFileTest, ARejectedLineDoesNotDropItsNeighbours) {
    CrosshairSet const set = parseCrosshairFile(
        "type=line anchor=center offset=0,0 group=default from=-1,0 to=1,0 thickness=1\n"
        "type=panel anchor=center offset=0,0 group=default size=1,1\n"
        "type=circle anchor=center offset=0,0 group=default radius=4 border=1\n");
    ASSERT_EQ(set.errors.size(), 1u);
    EXPECT_EQ(set.errors[0].line_index, 1u);
    ASSERT_EQ(set.elements.size(), 2u);
    EXPECT_EQ(set.elements[0].type, HudElementType::k_line);
    EXPECT_EQ(set.elements[1].type, HudElementType::k_circle);
}

// -- resolveCrosshairGroup ----------------------------------------------------------

HudElement crosshairSetElement(std::string const& group, bool enabled = true) {
    HudElement e;
    e.type = HudElementType::k_line;
    e.anchor = HudAnchor::k_center;
    e.pivot = HudAnchor::k_center;
    e.group = group;
    e.enabled = enabled;
    return e;
}

TEST(ResolveCrosshairGroupTest, MostSpecificEnabledGroupWinsOverLessSpecificOnes) {
    CrosshairSet set;
    set.elements = {crosshairSetElement("default"), crosshairSetElement("family:disc_launcher"),
                    crosshairSetElement("weapon:disc_launcher_l")};
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_disc_launcher_l),
              "weapon:disc_launcher_l");
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_disc_launcher_s),
              "family:disc_launcher");
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_mortar), "default");
    EXPECT_EQ(resolveCrosshairGroup(set, std::nullopt), "default");
}

TEST(ResolveCrosshairGroupTest, KindOnlySetMatchesEveryWeaponOfThatKindAndNothingElse) {
    CrosshairSet set;
    set.elements = {crosshairSetElement("kind:bullet_light")};
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_pistol), "kind:bullet_light");
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_shotgun), "kind:bullet_light");
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_mortar), "");
    EXPECT_EQ(resolveCrosshairGroup(set, std::nullopt), "");
}

TEST(ResolveCrosshairGroupTest, TheShippedSetDrawsNothingForAMeleeWeapon) {
    std::string text;
    for (std::string const& line : defaultCrosshairLines()) text += line + "\n";
    CrosshairSet const set = parseCrosshairFile(text);
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton,
          weapon::WeaponType::k_speed_lance, weapon::WeaponType::k_buckler}) {
        EXPECT_EQ(resolveCrosshairGroup(set, w), "") << weapon::name(w);
    }
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_none), "default");
}

TEST(ResolveCrosshairGroupTest, AnEnabledMeleeWeaponGroupDrawsForThatWeapon) {
    CrosshairSet set;
    set.elements = {crosshairSetElement("default"), crosshairSetElement("weapon:sword")};
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_sword), "weapon:sword");
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_shock_baton), "");
}

TEST(ResolveCrosshairGroupTest, OnlyADisabledMeleeFamilyGroupDrawsNothing) {
    CrosshairSet set;
    set.elements = {crosshairSetElement("family:sword", /*enabled=*/false)};
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_sword), "");
}

TEST(ResolveCrosshairGroupTest, ADisabledElementNeverSatisfiesACandidate) {
    CrosshairSet set;
    set.elements = {crosshairSetElement("weapon:pistol", /*enabled=*/false),
                    crosshairSetElement("default")};
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_pistol), "default");
}

TEST(ResolveCrosshairGroupTest, EmptySetResolvesToEmptyForEveryInput) {
    CrosshairSet const set;
    EXPECT_EQ(resolveCrosshairGroup(set, weapon::WeaponType::k_pistol), "");
    EXPECT_EQ(resolveCrosshairGroup(set, std::nullopt), "");
}

// -- defaultCrosshairLines ----------------------------------------------------------

TEST(DefaultCrosshairLinesTest, HasAtLeastOneLineForEachDocumentedGroupAndParsesWithZeroErrors) {
    std::vector<std::string> const lines = defaultCrosshairLines();
    std::string text;
    for (std::string const& line : lines) text += line + "\n";
    CrosshairSet const set = parseCrosshairFile(text);
    EXPECT_TRUE(set.errors.empty());
    ASSERT_EQ(set.elements.size(), lines.size());
    for (std::string const& group :
         {"default", "kind:disc", "family:shuriken_launcher", "kind:bolt", "family:impaler",
          "kind:grenade", "kind:mortar", "weapon:railgun"}) {
        EXPECT_TRUE(std::any_of(set.elements.begin(), set.elements.end(), [&](HudElement const& e) {
            return e.group == group;
        })) << group;
    }
}

// -- default crosshair groups -----------------------------

CrosshairSet defaultCrosshairSet() {
    std::string text;
    for (std::string const& line : defaultCrosshairLines()) text += line + "\n";
    return parseCrosshairFile(text);
}

std::vector<HudElement> groupElements(CrosshairSet const& set, std::string const& group) {
    std::vector<HudElement> out;
    for (HudElement const& e : set.elements) {
        if (e.group == group) out.push_back(e);
    }
    return out;
}

struct Segment {
    float x0, y0, x1, y1, thickness;
    bool operator<(Segment const& o) const {
        return std::tie(x0, y0, x1, y1, thickness) < std::tie(o.x0, o.y0, o.x1, o.y1, o.thickness);
    }
    bool operator==(Segment const& o) const = default;
};

std::vector<Segment> geometry(std::vector<HudElement> const& elements, bool swap_xy = false) {
    std::vector<Segment> out;
    for (HudElement const& e : elements) {
        if (swap_xy) {
            out.push_back({e.from_y, e.from_x, e.to_y, e.to_x, e.thickness_px});
        } else {
            out.push_back({e.from_x, e.from_y, e.to_x, e.to_y, e.thickness_px});
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<HudElement> withoutNamed(std::vector<HudElement> elements, std::string const& name) {
    std::erase_if(elements, [&](HudElement const& e) { return e.name == name; });
    return elements;
}

// Acceptance criterion 12: each listed weapon resolves to its documented group in the shipped set.
TEST(DefaultCrosshairLinesTest, EveryListedWeaponResolvesToItsDocumentedGroup) {
    CrosshairSet const set = defaultCrosshairSet();
    ASSERT_TRUE(set.errors.empty());
    using W = weapon::WeaponType;
    struct Case {
        W weapon;
        char const* group;
    };
    for (Case const& c : std::initializer_list<Case>{
             {W::k_disc_launcher_s, "kind:disc"},
             {W::k_disc_launcher_m, "kind:disc"},
             {W::k_disc_launcher_l, "kind:disc"},
             {W::k_shuriken_launcher_s, "family:shuriken_launcher"},
             {W::k_shuriken_launcher_m, "family:shuriken_launcher"},
             {W::k_shuriken_launcher_l, "family:shuriken_launcher"},
             {W::k_impaler_s, "family:impaler"},
             {W::k_impaler_m, "family:impaler"},
             {W::k_impaler_l, "family:impaler"},
             {W::k_impaler_xs, "family:impaler"},
             {W::k_imploder_xs, "kind:bolt"},
             {W::k_imploder_s, "kind:bolt"},
             {W::k_imploder_m, "kind:bolt"},
             {W::k_imploder_l, "kind:bolt"},
             {W::k_grenade_launcher_s, "kind:grenade"},
             {W::k_grenade_launcher_m, "kind:grenade"},
             {W::k_grenade_launcher_l, "kind:grenade"},
             {W::k_thumper, "kind:grenade"},
             {W::k_mortar, "kind:mortar"},
             {W::k_railgun, "weapon:railgun"},
             {W::k_pistol, "default"},
             {W::k_shotgun, "default"},
             {W::k_chaingun_s, "default"},
             {W::k_chaingun_m, "default"},
             {W::k_chaingun_l, "default"},
             {W::k_ball_launcher, "default"},
         }) {
        EXPECT_EQ(resolveCrosshairGroup(set, c.weapon), c.group) << static_cast<int>(c.weapon);
    }
}

TEST(DefaultCrosshairLinesTest, TheRailgunGroupIsTwoCircles) {
    std::vector<HudElement> const railgun = groupElements(defaultCrosshairSet(), "weapon:railgun");
    ASSERT_EQ(railgun.size(), 2u);
    for (HudElement const& e : railgun) {
        EXPECT_EQ(e.type, HudElementType::k_circle);
    }
}

TEST(DefaultCrosshairLinesTest, TheShurikenGroupIsTheDiscBoxPlusTheDot) {
    CrosshairSet const set = defaultCrosshairSet();
    std::vector<HudElement> const shuriken = groupElements(set, "family:shuriken_launcher");
    std::vector<HudElement> const rest = withoutNamed(shuriken, "shuriken_dot");
    EXPECT_EQ(rest.size() + 1, shuriken.size());
    EXPECT_EQ(geometry(rest), geometry(groupElements(set, "kind:disc")));
}

TEST(DefaultCrosshairLinesTest, TheImpalerGroupIsTheBoltBoxPlusTheCentreLine) {
    CrosshairSet const set = defaultCrosshairSet();
    std::vector<HudElement> const impaler = groupElements(set, "family:impaler");
    std::vector<HudElement> const rest = withoutNamed(impaler, "impaler_center");
    EXPECT_EQ(rest.size() + 1, impaler.size());
    EXPECT_EQ(geometry(rest), geometry(groupElements(set, "kind:bolt")));
}

TEST(DefaultCrosshairLinesTest, TheBoltGroupIsTheDiscGroupWithXAndYSwapped) {
    CrosshairSet const set = defaultCrosshairSet();
    std::vector<Segment> const disc = geometry(groupElements(set, "kind:disc"));
    ASSERT_FALSE(disc.empty());
    EXPECT_EQ(geometry(groupElements(set, "kind:bolt"), /*swap_xy=*/true), disc);
}

// The one vertical line of a ladder group is its shaft; every other line is a horizontal tick.
struct Ladder {
    HudElement shaft;
    std::vector<HudElement> ticks;
};

Ladder ladderOf(CrosshairSet const& set, std::string const& group) {
    Ladder ladder;
    int shafts = 0;
    for (HudElement const& e : groupElements(set, group)) {
        if (e.from_x == e.to_x) {
            ladder.shaft = e;
            ++shafts;
        } else {
            ladder.ticks.push_back(e);
        }
    }
    EXPECT_EQ(shafts, 1) << group;
    return ladder;
}

float shaftLength(HudElement const& e) { return std::abs(e.to_y - e.from_y); }

TEST(DefaultCrosshairLinesTest, TheMortarShaftIsLongerThanTheGrenadeShaftAndBothRunDownward) {
    CrosshairSet const set = defaultCrosshairSet();
    Ladder const grenade = ladderOf(set, "kind:grenade");
    Ladder const mortar = ladderOf(set, "kind:mortar");
    EXPECT_GT(shaftLength(mortar.shaft), shaftLength(grenade.shaft));
    EXPECT_GE(mortar.shaft.thickness_px, grenade.shaft.thickness_px);
    for (Ladder const* l : {&grenade, &mortar}) {
        // +y is down: the shaft starts above the aim point and runs down past it.
        EXPECT_LT(std::min(l->shaft.from_y, l->shaft.to_y), 0.0f);
        EXPECT_GT(std::max(l->shaft.from_y, l->shaft.to_y), 0.0f);
        EXPECT_FLOAT_EQ(l->shaft.from_x, 0.0f);
    }
}

TEST(DefaultCrosshairLinesTest, EveryLadderTickIsHorizontalAndLiesOnItsShaft) {
    CrosshairSet const set = defaultCrosshairSet();
    for (std::string const group : {"kind:grenade", "kind:mortar"}) {
        Ladder const l = ladderOf(set, group);
        ASSERT_FALSE(l.ticks.empty()) << group;
        float const top = std::min(l.shaft.from_y, l.shaft.to_y);
        float const bottom = std::max(l.shaft.from_y, l.shaft.to_y);
        for (HudElement const& t : l.ticks) {
            EXPECT_FLOAT_EQ(t.from_y, t.to_y) << group << " " << t.name;
            EXPECT_GE(t.from_y, top) << group << " " << t.name;
            EXPECT_LE(t.from_y, bottom) << group << " " << t.name;
            // Centred on the shaft: it spans the shaft's x symmetrically.
            EXPECT_FLOAT_EQ(t.from_x + t.to_x, 2.0f * l.shaft.from_x) << group << " " << t.name;
            EXPECT_LT(std::min(t.from_x, t.to_x), l.shaft.from_x) << group << " " << t.name;
        }
    }
}

// -- Spectator HUD: player_list / timeline / transport / speed_dial ---------------

TEST(SpectatorHudGrammarTest, EachNewTypeWithoutSizeIsMissingSize) {
    for (char const* line :
         {"type=player_list anchor=left offset=0,0 team=1",
          "type=timeline anchor=bottom offset=0,0", "type=transport anchor=bottom offset=0,0",
          "type=speed_dial anchor=bottom offset=0,0"}) {
        EXPECT_EQ(parseErr(line).message, "missing required key: size") << line;
    }
}

TEST(SpectatorHudGrammarTest, PlayerListWithoutTeamIsMissingTeam) {
    EXPECT_EQ(parseErr("type=player_list anchor=left offset=0,0 size=300,200").message,
              "missing required key: team");
}

TEST(SpectatorHudGrammarTest, PlayerListTeamAcceptsZeroThroughMaxTeam) {
    for (int team = 0; team <= k_hud_max_team; ++team) {
        std::string const line =
            "type=player_list anchor=left offset=0,0 size=300,200 team=" + std::to_string(team);
        EXPECT_EQ(parseOk(line).team, team) << line;
    }
}

TEST(SpectatorHudGrammarTest, PlayerListTeamOutOfRangeOrNotAnIntegerIsRejected) {
    std::string const above = std::to_string(k_hud_max_team + 1);
    for (std::string const& value : {above, std::string("x"), std::string("1.5"), std::string("-1"),
                                     std::string("+1"), std::string("")}) {
        std::string const line =
            "type=player_list anchor=left offset=0,0 size=300,200 team=" + value;
        EXPECT_EQ(parseErr(line).message, "team must be 0..4") << line;
    }
}

TEST(SpectatorHudGrammarTest, PlayerListTeamLongOrWrappingValuesAreOutOfRange) {
    // Values that would wrap to a valid team in a narrow integer are still out of range.
    for (std::string const value :
         {"257", "1000", "4294967297", "18446744073709551617", "99999999999999999999999"}) {
        std::string const line =
            "type=player_list anchor=left offset=0,0 size=300,200 team=" + value;
        EXPECT_EQ(parseErr(line).message, "team must be 0..4") << line;
    }
}

TEST(SpectatorHudGrammarTest, TeamOnAnyOtherTypeIsAnUnknownKey) {
    for (char const* line : {"type=panel anchor=top-left offset=0,0 size=100,50 team=1",
                             "type=timeline anchor=bottom offset=0,0 size=600,24 team=1",
                             "type=transport anchor=bottom offset=0,0 size=200,32 team=1",
                             "type=speed_dial anchor=bottom offset=0,0 size=120,32 team=1"}) {
        EXPECT_EQ(parseErr(line).message, "unknown key: team") << line;
    }
}

TEST(SpectatorHudGrammarTest, PlayerListAcceptsTeamBorder) {
    HudElement const e = parseOk(
        "type=player_list anchor=left offset=0,0 size=300,200 team=2 border=2 team_border=1");
    EXPECT_TRUE(e.team_border);
    EXPECT_EQ(e.team, 2);
}

TEST(SpectatorHudGrammarTest, TeamBorderOnTimelineTransportSpeedDialIsAnUnknownKey) {
    for (char const* line :
         {"type=timeline anchor=bottom offset=0,0 size=600,24 border=1 team_border=1",
          "type=transport anchor=bottom offset=0,0 size=200,32 border=1 team_border=1",
          "type=speed_dial anchor=bottom offset=0,0 size=120,32 border=1 team_border=1"}) {
        EXPECT_EQ(parseErr(line).message, "unknown key: team_border") << line;
    }
}

TEST(SpectatorHudGrammarTest, SerializeEmitsTeamForPlayerListIncludingZero) {
    for (int team = 0; team <= k_hud_max_team; ++team) {
        HudElement const e = parseOk("type=player_list anchor=left offset=0,0 size=300,200 team=" +
                                     std::to_string(team));
        std::string const out = serializeHudElement(e);
        EXPECT_NE(out.find(" team=" + std::to_string(team)), std::string::npos) << out;
    }
}

TEST(SpectatorHudGrammarTest, SerializeNeverEmitsTeamForTheOtherNewTypes) {
    for (char const* line : {"type=timeline anchor=bottom offset=0,0 size=600,24",
                             "type=transport anchor=bottom offset=0,0 size=200,32",
                             "type=speed_dial anchor=bottom offset=0,0 size=120,32"}) {
        EXPECT_EQ(serializeHudElement(parseOk(line)).find("team="), std::string::npos) << line;
    }
}

TEST(SpectatorHudGrammarTest, NewTypesRoundTripWithAndWithoutNameBgBorderTeamBorder) {
    std::vector<std::string> const lines = {
        "type=player_list anchor=left offset=0,0 size=300,200 team=0",
        "type=player_list name=t1 anchor=left pivot=left offset=12,20 size=380,240 team=1 "
        "bg=#00000080 border=2 team_border=1",
        "type=player_list anchor=right offset=-4,0 size=300,200 team=4 border=1",
        "type=timeline anchor=bottom offset=0,0 size=600,24",
        "type=timeline name=tl anchor=bottom offset=0,-12 size=900,28 bg=#10203040 border=2",
        "type=transport anchor=bottom offset=0,0 size=200,32",
        "type=transport name=tr anchor=bottom offset=0,-58 size=240,36 bg=#00000080 border=1",
        "type=speed_dial anchor=bottom offset=0,0 size=120,32",
        "type=speed_dial name=sd anchor=bottom offset=260,-58 size=150,32 bg=#00000080 border=3",
    };
    for (std::string const& line : lines) {
        HudElement const e = parseOk(line);
        std::string const text = serializeHudElement(e);
        HudElement const again = parseOk(text);
        EXPECT_TRUE(sameElement(e, again)) << line << " -> " << text;
        EXPECT_EQ(serializeHudElement(again), text) << line;
    }
}

// -- The followed player's keys: when= / mirror= / team=follow -----------------------------------

TEST(FollowGrammarTest, WhenAndMirrorParseOnEveryType) {
    for (TypeLine const& tl : typeLines()) {
        std::string const line = tl.line;
        HudElement const absent = parseOk(line);
        EXPECT_EQ(absent.when, HudShowWhen::k_always) << line;
        EXPECT_FALSE(absent.mirror_follow) << line;

        EXPECT_EQ(parseOk(line + " when=follow").when, HudShowWhen::k_follow) << line;
        EXPECT_TRUE(parseOk(line + " mirror=follow").mirror_follow) << line;
        EXPECT_TRUE(sameElement(parseOk(line + " when=always mirror=none"), absent)) << line;
    }
}

TEST(FollowGrammarTest, AnyOtherWhenOrMirrorValueIsRejectedOnEveryType) {
    for (TypeLine const& tl : typeLines()) {
        std::string const line = tl.line;
        for (char const* value : {"yes", "none", "1", ""}) {
            EXPECT_EQ(parseErr(line + " when=" + value).message, "when must be always or follow")
                << line << " when=" << value;
        }
        for (char const* value : {"team2", "always", "1", ""}) {
            EXPECT_EQ(parseErr(line + " mirror=" + value).message, "mirror must be none or follow")
                << line << " mirror=" << value;
        }
    }
}

TEST(FollowGrammarTest, TeamFollowOnPlayerListAndVoiceTimersLeavesTeamZero) {
    for (std::string const line :
         {"type=player_list anchor=left offset=0,0 size=300,200 team=follow",
          "type=voice_timers anchor=top offset=0,0 size=200,60 timers=defense team=follow"}) {
        HudElement const e = parseOk(line);
        EXPECT_TRUE(e.team_follow) << line;
        EXPECT_EQ(e.team, 0) << line;
    }
}

TEST(FollowGrammarTest, VoiceTimersTeamIsOptionalAndTakesThePlayerListValues) {
    std::string const line = "type=voice_timers anchor=top offset=0,0 size=200,60 timers=offense";
    EXPECT_EQ(parseOk(line).team, 0);
    EXPECT_FALSE(parseOk(line).team_follow);
    for (int team = 0; team <= k_hud_max_team; ++team) {
        for (std::string const& digits : {std::to_string(team), "0" + std::to_string(team)}) {
            HudElement const e = parseOk(line + " team=" + digits);
            EXPECT_EQ(e.team, team) << digits;
            EXPECT_FALSE(e.team_follow) << digits;
        }
    }
}

TEST(FollowGrammarTest, VoiceTimersTeamRejectsWhatPlayerListRejects) {
    std::string const above = std::to_string(k_hud_max_team + 1);
    for (std::string const& value : {above, std::string("x"), std::string("0004"),
                                     std::string("-1"), std::string("257"), std::string("")}) {
        std::string const line =
            "type=voice_timers anchor=top offset=0,0 size=200,60 timers=offense team=" + value;
        EXPECT_EQ(parseErr(line).message, "team must be 0..4") << line;
    }
}

TEST(FollowGrammarTest, TeamFollowOnEveryOtherTypeIsAnUnknownKey) {
    for (TypeLine const& tl : typeLines()) {
        if (tl.type == HudElementType::k_player_list || tl.type == HudElementType::k_voice_timers) {
            continue;
        }
        std::string const line = std::string(tl.line) + " team=follow";
        EXPECT_EQ(parseErr(line).message, "unknown key: team") << line;
    }
}

TEST(FollowGrammarTest, TheLastOfARepeatedKeyWins) {
    std::string const line = "type=player_list anchor=left offset=0,0 size=300,200";
    HudElement const number_last = parseOk(line + " team=follow team=2");
    EXPECT_EQ(number_last.team, 2);
    EXPECT_FALSE(number_last.team_follow);
    HudElement const follow_last = parseOk(line + " team=2 team=follow");
    EXPECT_EQ(follow_last.team, 0);
    EXPECT_TRUE(follow_last.team_follow);

    HudElement const reset =
        parseOk(line + " team=0 when=follow mirror=follow when=always mirror=none");
    EXPECT_EQ(reset.when, HudShowWhen::k_always);
    EXPECT_FALSE(reset.mirror_follow);
}

TEST(FollowGrammarTest, EveryTypeRoundTripsWithTheFollowKeys) {
    for (TypeLine const& tl : typeLines()) {
        std::vector<std::string> extras = {" when=follow", " mirror=follow",
                                           " when=follow mirror=follow"};
        if (tl.type == HudElementType::k_player_list || tl.type == HudElementType::k_voice_timers) {
            for (char const* team : {" team=follow", " team=0", " team=2"}) {
                extras.emplace_back(team);
                extras.push_back(std::string(" when=follow mirror=follow") + team);
            }
        }
        for (std::string const& extra : extras) {
            HudElement const e = parseOk(tl.line + extra);
            std::string const text = serializeHudElement(e);
            EXPECT_TRUE(sameElement(e, parseOk(text))) << tl.line << extra << " -> " << text;
        }
    }
}

TEST(FollowGrammarTest, DefaultsAreNeverSerialized) {
    for (TypeLine const& tl : typeLines()) {
        std::string const text =
            serializeHudElement(parseOk(std::string(tl.line) + " when=always mirror=none"));
        EXPECT_EQ(text.find(" when="), std::string::npos) << text;
        EXPECT_EQ(text.find(" mirror="), std::string::npos) << text;
    }
    std::string const timers = serializeHudElement(
        parseOk("type=voice_timers anchor=top offset=0,0 size=200,60 timers=offense team=0"));
    EXPECT_EQ(timers.find(" team="), std::string::npos) << timers;
}

// Each line is already in the documented token order, so it serializes to itself.
TEST(FollowGrammarTest, TheFollowKeysSerializeInTheirDocumentedSlots) {
    for (std::string const line :
         {"type=panel name=p group=g enabled=0 when=follow mirror=follow anchor=left pivot=right "
          "offset=1,2 size=100,50",
          "type=chat when=follow anchor=left offset=1,2 size=100,50",
          "type=chat mirror=follow anchor=left offset=1,2 size=100,50",
          "type=player_list anchor=left offset=1,2 size=300,200 team=follow bg=#00000080",
          "type=voice_timers anchor=top offset=1,2 size=200,60 timers=defense team=2 bg=#00000080",
          "type=voice_timers when=follow mirror=follow anchor=top offset=1,2 size=200,60 "
          "timers=offense team=follow bg=#00000080"}) {
        EXPECT_EQ(serializeHudElement(parseOk(line)), line);
    }
}

// -- resolveFollowElement ------------------------------------------------------------------------

using FollowedTeam = std::optional<std::uint8_t>;

constexpr std::array<HudAnchor, 9> k_all_anchors{
    HudAnchor::k_top_left,    HudAnchor::k_top,    HudAnchor::k_top_right,
    HudAnchor::k_left,        HudAnchor::k_center, HudAnchor::k_right,
    HudAnchor::k_bottom_left, HudAnchor::k_bottom, HudAnchor::k_bottom_right};

// The documented left-right partner of each entry of k_all_anchors.
constexpr std::array<HudAnchor, 9> k_mirrored_anchors{
    HudAnchor::k_top_right,    HudAnchor::k_top,    HudAnchor::k_top_left,
    HudAnchor::k_right,        HudAnchor::k_center, HudAnchor::k_left,
    HudAnchor::k_bottom_right, HudAnchor::k_bottom, HudAnchor::k_bottom_left};

// A line element with every horizontal and vertical coordinate set.
HudElement mirrorLine() {
    return parseOk(
        "type=line name=l group=g mirror=follow anchor=left pivot=bottom-right offset=37,21 "
        "from=-11,3 to=5,-7 thickness=1.5 color=#112233");
}

TEST(ResolveFollowElementTest, AnElementWithoutFollowKeysIsReturnedUnchanged) {
    for (TypeLine const& tl : typeLines()) {
        HudElement const e = parseOk(tl.line);
        for (FollowedTeam const team : {FollowedTeam{}, FollowedTeam{1}, FollowedTeam{2}}) {
            std::optional<HudElement> const r = resolveFollowElement(e, team);
            ASSERT_TRUE(r.has_value()) << tl.line;
            EXPECT_TRUE(sameElement(*r, e)) << tl.line;
        }
    }
}

TEST(ResolveFollowElementTest, WhenFollowDrawsOnlyWithAFollowedTeam) {
    HudElement const e =
        parseOk("type=chat anchor=left offset=12,20 size=300,200 when=follow bg=#10203040");
    EXPECT_FALSE(resolveFollowElement(e, std::nullopt).has_value());
    for (int team = 0; team <= k_hud_max_team; ++team) {
        std::optional<HudElement> const r =
            resolveFollowElement(e, static_cast<std::uint8_t>(team));
        ASSERT_TRUE(r.has_value()) << team;
        EXPECT_TRUE(sameElement(*r, e)) << team;
    }
}

TEST(ResolveFollowElementTest, TeamFollowTakesTheFollowedTeam) {
    for (char const* line :
         {"type=player_list anchor=left offset=12,20 size=300,200 team=follow",
          "type=voice_timers anchor=top offset=0,0 size=200,60 timers=defense team=follow"}) {
        HudElement const e = parseOk(line);
        EXPECT_FALSE(resolveFollowElement(e, std::nullopt).has_value()) << line;
        for (std::uint8_t team = 0; team <= k_hud_max_team; ++team) {
            std::optional<HudElement> const r = resolveFollowElement(e, team);
            ASSERT_TRUE(r.has_value()) << line;
            HudElement expected = e;
            expected.team = team;
            expected.team_follow = false;
            EXPECT_TRUE(sameElement(*r, expected)) << line << " team " << int{team};
        }
    }
}

TEST(ResolveFollowElementTest, ATeamAboveTheMaximumIsNoFollowedTeam) {
    std::string const line = "type=player_list anchor=left offset=12,20 size=300,200";
    for (int const team : {k_hud_max_team + 1, 255}) {
        FollowedTeam const followed = static_cast<std::uint8_t>(team);
        EXPECT_FALSE(resolveFollowElement(parseOk(line + " team=follow"), followed)) << team;
        EXPECT_FALSE(resolveFollowElement(parseOk(line + " team=1 when=follow"), followed)) << team;
        HudElement const always = parseOk(line + " team=1 mirror=follow");
        std::optional<HudElement> const r = resolveFollowElement(always, followed);
        ASSERT_TRUE(r.has_value()) << team;
        EXPECT_TRUE(sameElement(*r, always)) << team;
    }
}

TEST(ResolveFollowElementTest, MirrorMapsAnchorAndPivotIndependently) {
    for (std::size_t a = 0; a < k_all_anchors.size(); ++a) {
        for (std::size_t p = 0; p < k_all_anchors.size(); ++p) {
            HudElement e = mirrorLine();
            e.anchor = k_all_anchors[a];
            e.pivot = k_all_anchors[p];
            std::optional<HudElement> const r = resolveFollowElement(e, 2);
            ASSERT_TRUE(r.has_value());
            EXPECT_EQ(r->anchor, k_mirrored_anchors[a]) << "anchor " << a << " pivot " << p;
            EXPECT_EQ(r->pivot, k_mirrored_anchors[p]) << "anchor " << a << " pivot " << p;
        }
    }
}

TEST(ResolveFollowElementTest, MirrorNegatesOnlyTheHorizontalCoordinates) {
    HudElement const e = mirrorLine();
    std::optional<HudElement> const r = resolveFollowElement(e, 2);
    ASSERT_TRUE(r.has_value());
    HudElement expected = e;
    expected.anchor = HudAnchor::k_right;
    expected.pivot = HudAnchor::k_bottom_left;
    expected.offset_x = -e.offset_x;
    expected.from_x = -e.from_x;
    expected.to_x = -e.to_x;
    EXPECT_TRUE(sameElement(*r, expected)) << serializeHudElement(*r);
}

TEST(ResolveFollowElementTest, MirrorAppliesToTeamTwoOnly) {
    HudElement const e = mirrorLine();
    for (FollowedTeam const team :
         {FollowedTeam{}, FollowedTeam{0}, FollowedTeam{1}, FollowedTeam{3}, FollowedTeam{4}}) {
        std::optional<HudElement> const r = resolveFollowElement(e, team);
        ASSERT_TRUE(r.has_value());
        EXPECT_TRUE(sameElement(*r, e)) << (team ? int{*team} : -1);
    }
}

TEST(ResolveFollowElementTest, MirroringTwiceRestoresTheElement) {
    HudElement const e = mirrorLine();
    std::optional<HudElement> const once = resolveFollowElement(e, 2);
    ASSERT_TRUE(once.has_value());
    std::optional<HudElement> const twice = resolveFollowElement(*once, 2);
    ASSERT_TRUE(twice.has_value());
    EXPECT_TRUE(sameElement(*twice, e));
}

TEST(ResolveFollowElementTest, AllThreeKeysApplyTogetherAndEnabledIsNotConsulted) {
    HudElement const e = parseOk(
        "type=player_list enabled=0 when=follow mirror=follow anchor=left offset=12,20 "
        "size=300,200 team=follow");
    std::optional<HudElement> const r = resolveFollowElement(e, 2);
    ASSERT_TRUE(r.has_value());
    HudElement expected = e;
    expected.anchor = HudAnchor::k_right;
    expected.pivot = HudAnchor::k_right;
    expected.offset_x = -e.offset_x;
    expected.team = 2;
    expected.team_follow = false;
    EXPECT_TRUE(sameElement(*r, expected)) << serializeHudElement(*r);
}

// The mirrored element's rect is the authored rect reflected about the viewport's vertical centre
// line, for an authored size and for a content-derived one.
TEST(ResolveFollowElementTest, TheMirroredRectIsTheAuthoredRectReflectedAboutTheCentreLine) {
    float const content_w = 90.0f;
    float const content_h = 18.0f;
    for (char const* line : {"type=panel mirror=follow anchor=left offset=37,21 size=200,60",
                             "type=text mirror=follow anchor=left offset=37,21 text=hi"}) {
        for (auto const [w, h] : {std::pair{1280.0f, 720.0f}, std::pair{1920.0f, 1080.0f}}) {
            for (HudAnchor const anchor : k_all_anchors) {
                for (HudAnchor const pivot : k_all_anchors) {
                    HudElement e = parseOk(line);
                    e.anchor = anchor;
                    e.pivot = pivot;
                    std::optional<HudElement> const m = resolveFollowElement(e, 2);
                    ASSERT_TRUE(m.has_value());
                    HudRect const authored = resolveHudRect(e, w, h, content_w, content_h);
                    HudRect const mirrored = resolveHudRect(*m, w, h, content_w, content_h);
                    SCOPED_TRACE(std::string(line) + " anchor " +
                                 std::to_string(static_cast<int>(anchor)) + " pivot " +
                                 std::to_string(static_cast<int>(pivot)));
                    EXPECT_NEAR(mirrored.x, w - authored.x - authored.w, 1e-3f);
                    EXPECT_FLOAT_EQ(mirrored.y, authored.y);
                    EXPECT_FLOAT_EQ(mirrored.w, authored.w);
                    EXPECT_FLOAT_EQ(mirrored.h, authored.h);
                }
            }
        }
    }
}

// -- followAnnouncementCentreY -------------------------------------------

HudElement scoreElement(bool enabled, float offset_y, float height) {
    HudElement e;
    e.type = HudElementType::k_score;
    e.enabled = enabled;
    e.anchor = HudAnchor::k_top;
    e.pivot = HudAnchor::k_top;
    e.offset_y = offset_y;
    e.width = 400.0f;
    e.height = height;
    return e;
}

float bottomOf(HudElement const& e, float w, float h) {
    HudRect const r = resolveHudRect(e, w, h, 0.0f, 0.0f);
    return r.y + r.h;
}

TEST(FollowAnnouncementCentreYTest, MidwayBetweenTheCentreAndTheScoreBottom) {
    HudLayout layout;
    layout.elements.push_back(scoreElement(true, 8.0f, 56.0f));
    float const b = bottomOf(layout.elements[0], 1280.0f, 720.0f);
    EXPECT_FLOAT_EQ(followAnnouncementCentreY(layout, 1280.0f, 720.0f),
                    ((720.0f / 2.0f) + b) / 2.0f);
}

TEST(FollowAnnouncementCentreYTest, ADisabledScoreElementCountsAsNone) {
    HudLayout layout;
    layout.elements.push_back(scoreElement(false, 8.0f, 56.0f));
    EXPECT_FLOAT_EQ(followAnnouncementCentreY(layout, 1280.0f, 720.0f), 720.0f / 4.0f);
    EXPECT_FLOAT_EQ(followAnnouncementCentreY(HudLayout{}, 1280.0f, 720.0f), 720.0f / 4.0f);
}

TEST(FollowAnnouncementCentreYTest, TheFirstEnabledScoreElementDecides) {
    HudLayout layout;
    layout.elements.push_back(scoreElement(false, 200.0f, 56.0f));
    layout.elements.push_back(scoreElement(true, 8.0f, 56.0f));
    layout.elements.push_back(scoreElement(true, 100.0f, 80.0f));
    float const b = bottomOf(layout.elements[1], 1920.0f, 1080.0f);
    EXPECT_FLOAT_EQ(followAnnouncementCentreY(layout, 1920.0f, 1080.0f),
                    ((1080.0f / 2.0f) + b) / 2.0f);
}

TEST(FollowAnnouncementCentreYTest, TheDefaultLayoutPutsItBetweenTheScoreAndTheCrosshair) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    auto const score = std::find_if(
        layout.elements.begin(), layout.elements.end(),
        [](HudElement const& e) { return e.enabled && e.type == HudElementType::k_score; });
    ASSERT_NE(score, layout.elements.end());
    for (auto const [w, h] : {std::pair{1280.0f, 720.0f}, std::pair{1920.0f, 1080.0f}}) {
        float const y = followAnnouncementCentreY(layout, w, h);
        EXPECT_GT(y, bottomOf(*score, w, h)) << w << "x" << h;
        EXPECT_LT(y, h / 2.0f) << w << "x" << h;
    }
}

// -- fitHudLines -------------------------------------------------------------------------------

// The 64 hud_element_* values of `config`, in field order (hud_element_1 at index 0).
std::array<std::string, 64> hudLinesOf(GameConfig const& config) {
    std::array<std::string, 64> lines{};
    for (FieldDescriptor const& field : fieldDescriptors()) {
        std::string_view const prefix = "hud_element_";
        if (!field.key.starts_with(prefix)) continue;
        int const n = std::stoi(std::string(field.key.substr(prefix.size())));
        auto const* spec = std::get_if<StringField>(&field.spec);
        if (spec == nullptr || n < 1 || n > 64) {
            ADD_FAILURE() << "unexpected hud field " << field.key;
            continue;
        }
        lines[static_cast<std::size_t>(n - 1)] = config.*(spec->member);
    }
    return lines;
}

std::optional<std::size_t> indexOfName(std::array<std::string, 64> const& lines,
                                       std::string_view name) {
    for (std::size_t i = 0; i < lines.size(); ++i) {
        auto const parsed = parseHudElement(lines[i], i);
        if (auto const* e = std::get_if<HudElement>(&parsed); e && e->enabled && e->name == name) {
            return i;
        }
    }
    return std::nullopt;
}

HudRect rectOfName(std::array<std::string, 64> const& lines, std::string_view name, float w,
                   float h) {
    std::optional<std::size_t> const i = indexOfName(lines, name);
    if (!i) {
        ADD_FAILURE() << "no enabled element named " << name;
        return HudRect{};
    }
    return resolveHudRect(parseOk(lines[*i]), w, h, 0, 0);
}

bool intersects(HudRect const& a, HudRect const& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

bool isSized(HudElementType t) {
    switch (t) {
        case HudElementType::k_fps:
        case HudElementType::k_ping:
        case HudElementType::k_text:
        case HudElementType::k_line:
        case HudElementType::k_circle:
        case HudElementType::k_crosshair:
        case HudElementType::k_announce:
            return false;
        default:
            return true;
    }
}

std::array<std::string, 64> withoutName(std::array<std::string, 64> lines, std::string_view name) {
    while (std::optional<std::size_t> const i = indexOfName(lines, name)) lines[*i].clear();
    return lines;
}

std::array<std::string, 64> withoutGroup(std::array<std::string, 64> lines,
                                         std::string_view group) {
    for (std::string& line : lines) {
        auto const parsed = parseHudElement(line, 0);
        if (auto const* e = std::get_if<HudElement>(&parsed); e && e->group == group) line.clear();
    }
    return lines;
}

std::array<std::string, 64> withDisabled(std::array<std::string, 64> lines, std::string_view name) {
    std::optional<std::size_t> const i = indexOfName(lines, name);
    if (!i) {
        ADD_FAILURE() << "no enabled element named " << name;
        return lines;
    }
    HudElement e = parseOk(lines[*i]);
    e.enabled = false;
    lines[*i] = serializeHudElement(e);
    return lines;
}

// A labelled bar's caption band (name caption above, unit caption below), counted by the fit.
constexpr float k_caption_band_px = k_hud_row_caption_font_px + k_hud_row_caption_gap_px;

constexpr std::array<std::pair<float, float>, 4> k_fit_sizes{
    {{1280.0f, 720.0f}, {1600.0f, 900.0f}, {1920.0f, 1080.0f}, {2560.0f, 1440.0f}}};

constexpr std::array<std::string_view, 5> k_fitted_names{"compass", "speed_l", "speed_r", "chat",
                                                         "eventlog"};

TEST(FitHudLinesTest, ShippedFileLayoutFitsWithoutWarningsAt16x9Sizes) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        EXPECT_TRUE(fitHudLines(input, w, h).warnings.empty()) << w << "x" << h;
    }
}

TEST(FitHudLinesTest, BothSpeedBarsGetEqualHeight) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        EXPECT_FLOAT_EQ(rectOfName(fit.lines, "speed_l", w, h).h,
                        rectOfName(fit.lines, "speed_r", w, h).h)
            << w << "x" << h;
    }
}

TEST(FitHudLinesTest, BarsKeepTheirWidthAndCompassKeepsItsHeight) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        for (std::string_view const name : {"speed_l", "speed_r"}) {
            EXPECT_FLOAT_EQ(rectOfName(fit.lines, name, w, h).w, rectOfName(input, name, w, h).w);
        }
        EXPECT_FLOAT_EQ(rectOfName(fit.lines, "compass", w, h).h,
                        rectOfName(input, "compass", w, h).h);
        EXPECT_FLOAT_EQ(rectOfName(fit.lines, "chat", w, h).w, rectOfName(input, "chat", w, h).w);
        EXPECT_FLOAT_EQ(rectOfName(fit.lines, "eventlog", w, h).h,
                        rectOfName(input, "eventlog", w, h).h);
    }
}

float groupMaxRight(std::array<std::string, 64> const& lines, std::string_view group, float w,
                    float h) {
    float r = 0.0f;
    for (HudElement const& e : parseHudLayout(lines).elements) {
        if (!e.enabled || e.group != group) continue;
        HudRect const rect = resolveHudRect(e, w, h, 0, 0);
        r = std::max(r, rect.x + rect.w);
    }
    return r;
}

float groupMinLeft(std::array<std::string, 64> const& lines, std::string_view group, float w,
                   float h) {
    float l = w;
    for (HudElement const& e : parseHudLayout(lines).elements) {
        if (!e.enabled || e.group != group) continue;
        l = std::min(l, resolveHudRect(e, w, h, 0, 0).x);
    }
    return l;
}

// The compass keeps its anchor point as its centre and clears both groups.
TEST(FitHudLinesTest, CompassStaysCentredOnItsAnchorAndClearsBothGroups) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        HudRect const before = rectOfName(input, "compass", w, h);
        HudRect const after = rectOfName(fit.lines, "compass", w, h);
        EXPECT_NEAR(after.x + after.w / 2, before.x + before.w / 2, 0.5f) << w << "x" << h;
        EXPECT_GT(after.x, groupMaxRight(fit.lines, "status", w, h)) << w << "x" << h;
        EXPECT_LT(after.x + after.w, groupMinLeft(fit.lines, "weapons", w, h)) << w << "x" << h;
    }
}

// With the groups mirrored about a centred compass, its two gaps are equal.
TEST(FitHudLinesTest, CompassGapsAreEqualWhenTheGroupsAreSymmetricAboutIt) {
    std::array<std::string, 64> lines{};
    lines[0] =
        "type=panel name=status_box group=status anchor=bottom-left offset=16,-16 size=200,100";
    lines[1] =
        "type=panel name=weapons_box group=weapons anchor=bottom-right offset=-16,-16 "
        "size=200,100";
    lines[2] = "type=compass name=compass anchor=bottom offset=0,-16 size=300,36";
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(lines, w, h);
        HudRect const c = rectOfName(fit.lines, "compass", w, h);
        float const left_gap = c.x - groupMaxRight(fit.lines, "status", w, h);
        float const right_gap = groupMinLeft(fit.lines, "weapons", w, h) - (c.x + c.w);
        EXPECT_NEAR(left_gap, right_gap, 0.5f) << w << "x" << h;
        EXPECT_GT(left_gap, 0.0f);
    }
}

TEST(FitHudLinesTest, CompassWidthGrowsWithTheViewport) {
    std::array<std::string, 64> const input = defaultHudLines();
    float previous = 0.0f;
    for (auto const& [w, h] : k_fit_sizes) {
        float const width = rectOfName(fitHudLines(input, w, h).lines, "compass", w, h).w;
        EXPECT_GE(width, previous) << w << "x" << h;
        previous = width;
    }
}

// Chat stands right of the left bar; the event log stands above the right bar's column and ends
// a gap above it.
TEST(FitHudLinesTest, ChatSitsRightOfSpeedLAndEventLogEndsAboveSpeedR) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        HudRect const speed_l = rectOfName(fit.lines, "speed_l", w, h);
        HudRect const speed_r = rectOfName(fit.lines, "speed_r", w, h);
        EXPECT_GT(rectOfName(fit.lines, "chat", w, h).x, speed_l.x + speed_l.w);
        HudRect const log = rectOfName(fit.lines, "eventlog", w, h);
        EXPECT_FLOAT_EQ(log.y + log.h, speed_r.y - k_caption_band_px - 16.0f) << w << "x" << h;
        EXPECT_GT(log.x + log.w, speed_r.x) << w << "x" << h;
    }
}

TEST(FitHudLinesTest, BarsClearTheMinimapAndBothGroups) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        HudRect const minimap = rectOfName(fit.lines, "minimap", w, h);
        float const groups_top = std::min(rectOfName(fit.lines, "status_box", w, h).y,
                                          rectOfName(fit.lines, "weapons_box", w, h).y);
        for (std::string_view const name : {"speed_l", "speed_r"}) {
            HudRect const bar = rectOfName(fit.lines, name, w, h);
            EXPECT_GT(bar.y, minimap.y + minimap.h) << name << " at " << w << "x" << h;
            EXPECT_LT(bar.y + bar.h, groups_top) << name << " at " << w << "x" << h;
        }
    }
}

TEST(FitHudLinesTest, IsIdempotentForTheFileAndSchemaLayouts) {
    for (std::array<std::string, 64> const& input : {defaultHudLines(), hudLinesOf(GameConfig{})}) {
        for (auto const& [w, h] : k_fit_sizes) {
            HudFit const once = fitHudLines(input, w, h);
            EXPECT_EQ(fitHudLines(once.lines, w, h).lines, once.lines) << w << "x" << h;
        }
    }
}

TEST(FitHudLinesTest, LinesOfElementsNoRuleNamesAreUnchanged) {
    for (std::array<std::string, 64> const& input : {defaultHudLines(), hudLinesOf(GameConfig{})}) {
        for (auto const& [w, h] : k_fit_sizes) {
            HudFit const fit = fitHudLines(input, w, h);
            std::vector<std::size_t> fitted;
            for (std::string_view const name : k_fitted_names) {
                if (std::optional<std::size_t> const i = indexOfName(input, name)) {
                    fitted.push_back(*i);
                }
            }
            for (std::size_t i = 0; i < input.size(); ++i) {
                if (std::find(fitted.begin(), fitted.end(), i) != fitted.end()) continue;
                EXPECT_EQ(fit.lines[i], input[i]) << "line " << i << " at " << w << "x" << h;
            }
        }
    }
}

// The schema defaults carry a bar named `speed` and `keys`, neither of which a rule names.
TEST(FitHudLinesTest, SchemaDefaultSpeedBarAndKeysAreNotFitted) {
    std::array<std::string, 64> const input = hudLinesOf(GameConfig{});
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        for (std::string_view const name : {"speed", "keys"}) {
            if (std::optional<std::size_t> const i = indexOfName(input, name)) {
                EXPECT_EQ(fit.lines[*i], input[*i]) << name;
            }
        }
    }
}

TEST(FitHudLinesTest, WithoutCompassTheOtherRulesStillApply) {
    std::array<std::string, 64> const input = withoutName(defaultHudLines(), "compass");
    HudFit const fit = fitHudLines(input, 1920, 1080);
    EXPECT_TRUE(fit.warnings.empty());
    EXPECT_FLOAT_EQ(rectOfName(fit.lines, "speed_l", 1920, 1080).h,
                    rectOfName(fit.lines, "speed_r", 1920, 1080).h);
    EXPECT_EQ(fitHudLines(fit.lines, 1920, 1080).lines, fit.lines);
}

TEST(FitHudLinesTest, WithoutMinimapTheBarsAreNoShorter) {
    std::array<std::string, 64> const full = defaultHudLines();
    std::array<std::string, 64> const no_minimap = withoutName(full, "minimap");
    for (auto const& [w, h] : k_fit_sizes) {
        float const with = rectOfName(fitHudLines(full, w, h).lines, "speed_l", w, h).h;
        HudFit const fit = fitHudLines(no_minimap, w, h);
        EXPECT_GE(rectOfName(fit.lines, "speed_l", w, h).h, with) << w << "x" << h;
        EXPECT_FLOAT_EQ(rectOfName(fit.lines, "speed_l", w, h).h,
                        rectOfName(fit.lines, "speed_r", w, h).h);
    }
}

TEST(FitHudLinesTest, WithoutGroupsTheCompassIsWiderAndBarsNoShorterButOnScreen) {
    std::array<std::string, 64> const full = defaultHudLines();
    std::array<std::string, 64> const bare = withoutGroup(withoutGroup(full, "status"), "weapons");
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const with = fitHudLines(full, w, h);
        HudFit const without = fitHudLines(bare, w, h);
        HudRect const compass = rectOfName(without.lines, "compass", w, h);
        EXPECT_GT(compass.w, rectOfName(with.lines, "compass", w, h).w);
        EXPECT_GE(compass.x, 0.0f);
        EXPECT_LE(compass.x + compass.w, w);
        HudRect const bar = rectOfName(without.lines, "speed_l", w, h);
        EXPECT_GE(bar.h, rectOfName(with.lines, "speed_l", w, h).h);
        EXPECT_LE(bar.y + bar.h, h);
    }
}

TEST(FitHudLinesTest, DisabledSpeedLLeavesChatUntouchedAndStillFitsSpeedR) {
    std::array<std::string, 64> const input = withDisabled(defaultHudLines(), "speed_l");
    std::size_t const chat = *indexOfName(input, "chat");
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        EXPECT_EQ(fit.lines[chat], input[chat]) << w << "x" << h;
        HudRect const speed_r = rectOfName(fit.lines, "speed_r", w, h);
        HudRect const log = rectOfName(fit.lines, "eventlog", w, h);
        EXPECT_FLOAT_EQ(log.y + log.h, speed_r.y - k_caption_band_px - 16.0f) << w << "x" << h;
    }
}

TEST(FitHudLinesTest, UnparsableAndEmptyLinesPassThroughByteForByte) {
    std::array<std::string, 64> input = defaultHudLines();
    input[40] = "type=bogus anchor=nowhere !!";
    input[41] = "   \t";
    input[42] = "";
    std::string const bar_missing_required_keys = "type=bar name=compass";
    input[43] = bar_missing_required_keys;
    HudFit const fit = fitHudLines(input, 1920, 1080);
    for (std::size_t i = 40; i <= 43; ++i) EXPECT_EQ(fit.lines[i], input[i]) << i;
}

// At most one warning per element, except the event log (height rule and centre-column rule).
TEST(FitHudLinesTest, TooSmallViewportLeavesTheCompassAndWarnsOnceByName) {
    std::array<std::string, 64> const input = defaultHudLines();
    std::size_t const compass = *indexOfName(input, "compass");
    HudFit const fit = fitHudLines(input, 400, 300);
    EXPECT_EQ(fit.lines[compass], input[compass]);
    EXPECT_EQ(std::count(fit.warnings.begin(), fit.warnings.end(),
                         std::string("compass: no room at 400x300")),
              1);
    std::string const eventlog = "eventlog: no room at 400x300";
    for (std::string const& warning : fit.warnings) {
        long const n = std::count(fit.warnings.begin(), fit.warnings.end(), warning);
        if (warning == eventlog) {
            EXPECT_LE(n, 2);
        } else {
            EXPECT_EQ(n, 1) << warning;
        }
    }
}

TEST(FitHudLinesTest, TooShortBarsAreBothLeftAndEachWarnedOnce) {
    std::array<std::string, 64> const input = defaultHudLines();
    std::size_t const l = *indexOfName(input, "speed_l");
    std::size_t const r = *indexOfName(input, "speed_r");
    HudFit const fit = fitHudLines(input, 400, 300);
    EXPECT_EQ(fit.lines[l], input[l]);
    EXPECT_EQ(fit.lines[r], input[r]);
    for (std::string const name : {"speed_l", "speed_r"}) {
        EXPECT_EQ(
            std::count(fit.warnings.begin(), fit.warnings.end(), name + ": no room at 400x300"), 1)
            << name;
    }
}

// -- fitHudLines: weapons backdrop, centre column, logical viewports ----------------------------

// The height fitHudLines and the drawer grow a weapons backdrop panel to: six rows plus margins.
constexpr float k_six_row_backdrop_h =
    static_cast<float>(k_hud_weapons_max_rows) * k_hud_row_pitch_px +
    2.0f * k_hud_row_backdrop_margin_px;

// `e` re-authored at `height`, its resolved rect's bottom edge, left edge and width kept.
HudElement withBottomFixedHeight(HudElement e, float height, float w, float h) {
    HudRect const r = resolveHudRect(e, w, h, 0, 0);
    e.anchor = HudAnchor::k_top_left;
    e.pivot = HudAnchor::k_bottom_left;
    e.offset_x = r.x;
    e.offset_y = r.y + r.h;
    e.height = height;
    return e;
}

// Groups that hold an enabled `weapons` element.
std::vector<std::string> weaponsGroups(std::vector<HudElement> const& elements) {
    std::vector<std::string> groups;
    for (HudElement const& e : elements) {
        if (e.enabled && e.type == HudElementType::k_weapons && !e.group.empty()) {
            groups.push_back(e.group);
        }
    }
    return groups;
}

bool isWeaponsBackdrop(HudElement const& e, std::vector<std::string> const& groups) {
    return e.enabled && e.type == HudElementType::k_panel && !e.group.empty() &&
           std::find(groups.begin(), groups.end(), e.group) != groups.end();
}

// `lines` with every weapons backdrop panel re-authored at `height` (bottom edge kept).
std::array<std::string, 64> withWeaponsBackdropHeight(std::array<std::string, 64> lines,
                                                      float height, float w, float h) {
    std::vector<std::string> const groups = weaponsGroups(parseHudLayout(lines).elements);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        auto const parsed = parseHudElement(lines[i], i);
        auto const* e = std::get_if<HudElement>(&parsed);
        if (e != nullptr && isWeaponsBackdrop(*e, groups)) {
            lines[i] = serializeHudElement(withBottomFixedHeight(*e, height, w, h));
        }
    }
    return lines;
}

// Every pair of enabled sized elements sharing no group, with weapons backdrops grown to six
// rows (when shorter), must not intersect at w x h.
void expectNoOverlapWithSixRowBackdrop(std::array<std::string, 64> const& lines, float w, float h,
                                       std::string_view what) {
    std::vector<HudElement> const all = parseHudLayout(lines).elements;
    std::vector<std::string> const groups = weaponsGroups(all);
    std::vector<std::pair<HudElement, HudRect>> placed;
    for (HudElement const& e : all) {
        if (!e.enabled || !isSized(e.type)) continue;
        HudElement shown = e;
        if (isWeaponsBackdrop(e, groups) && e.height < k_six_row_backdrop_h) {
            shown = withBottomFixedHeight(e, k_six_row_backdrop_h, w, h);
        }
        placed.emplace_back(e, resolveHudRect(shown, w, h, 0, 0));
    }
    for (std::size_t i = 0; i < placed.size(); ++i) {
        for (std::size_t j = i + 1; j < placed.size(); ++j) {
            HudElement const& a = placed[i].first;
            HudElement const& b = placed[j].first;
            if (!a.group.empty() && a.group == b.group) continue;
            EXPECT_FALSE(intersects(placed[i].second, placed[j].second))
                << what << ": " << a.name << " overlaps " << b.name << " at " << w << "x" << h;
        }
    }
}

std::vector<std::pair<float, float>> oddLogicalViewports() {
    std::vector<std::pair<float, float>> out{
        {1280.0f, 720.0f}, {1366.0f, 768.0f}, {1280.0f, 1024.0f}};
    for (auto const& [pw, ph] : {std::pair{2560, 1080}, std::pair{1152, 864}}) {
        UiViewport const ui = uiViewport(pw, ph, k_ui_scale_percent_neutral);
        out.emplace_back(ui.width, ui.height);
    }
    return out;
}

TEST(FitHudLinesTest, ShippedFileLayoutFittedOrNotHasNoOverlapAtOddLogicalViewports) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : oddLogicalViewports()) {
        expectNoOverlapWithSixRowBackdrop(input, w, h, "unfitted");
        expectNoOverlapWithSixRowBackdrop(fitHudLines(input, w, h).lines, w, h, "fitted");
    }
}

TEST(FitHudLinesTest, ShortWeaponsBackdropFitsTheBarsAsIfAuthoredAtSixRows) {
    std::array<std::string, 64> const input = defaultHudLines();
    float const short_h = k_six_row_backdrop_h / 2.0f;
    for (auto const& [w, h] : oddLogicalViewports()) {
        HudFit const short_fit = fitHudLines(withWeaponsBackdropHeight(input, short_h, w, h), w, h);
        HudFit const tall_fit =
            fitHudLines(withWeaponsBackdropHeight(input, k_six_row_backdrop_h, w, h), w, h);
        for (std::string_view const name : {"speed_l", "speed_r"}) {
            HudRect const a = rectOfName(short_fit.lines, name, w, h);
            HudRect const b = rectOfName(tall_fit.lines, name, w, h);
            EXPECT_FLOAT_EQ(a.y, b.y) << name << " at " << w << "x" << h;
            EXPECT_FLOAT_EQ(a.h, b.h) << name << " at " << w << "x" << h;
        }
    }
}

constexpr float k_fit_gap_px = 16.0f;  // fitHudLines' documented g

TEST(FitHudLinesTest, CentreColumnChatAndEventLogEndAtLeastAGapOutsideTheScore) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : oddLogicalViewports()) {
        HudFit const fit = fitHudLines(input, w, h);
        HudRect const score = rectOfName(fit.lines, "score", w, h);
        HudRect const chat = rectOfName(fit.lines, "chat", w, h);
        HudRect const log = rectOfName(fit.lines, "eventlog", w, h);
        EXPECT_LE(chat.x + chat.w, score.x - k_fit_gap_px + 0.01f) << w << "x" << h;
        EXPECT_GE(log.x, score.x + score.w + k_fit_gap_px - 0.01f) << w << "x" << h;
    }
}

TEST(FitHudLinesTest, CentreColumnNeverWidensChatOrEventLog) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : oddLogicalViewports()) {
        HudFit const fit = fitHudLines(input, w, h);
        for (std::string_view const name : {"chat", "eventlog"}) {
            EXPECT_LE(rectOfName(fit.lines, name, w, h).w, rectOfName(input, name, w, h).w)
                << name << " at " << w << "x" << h;
        }
    }
}

TEST(FitHudLinesTest, WithoutScoreChatAndEventLogKeepTheirWidths) {
    std::array<std::string, 64> const input = withoutName(defaultHudLines(), "score");
    for (auto const& [w, h] : oddLogicalViewports()) {
        HudFit const fit = fitHudLines(input, w, h);
        for (std::string_view const name : {"chat", "eventlog"}) {
            EXPECT_FLOAT_EQ(rectOfName(fit.lines, name, w, h).w, rectOfName(input, name, w, h).w)
                << name << " at " << w << "x" << h;
        }
    }
}

TEST(FitHudLinesTest, ANarrowCentreColumnKeepsTheWidthAndWarnsOncePerElement) {
    std::array<std::string, 64> input = defaultHudLines();
    std::size_t const score = *indexOfName(input, "score");
    HudElement wide = parseOk(input[score]);
    wide.width = 1280.0f;  // the score fills the screen: no column is left beside it
    input[score] = serializeHudElement(wide);
    HudFit const fit = fitHudLines(input, 1280.0f, 720.0f);
    for (std::string const name : {"chat", "eventlog"}) {
        EXPECT_FLOAT_EQ(rectOfName(fit.lines, name, 1280.0f, 720.0f).w,
                        rectOfName(input, name, 1280.0f, 720.0f).w)
            << name;
        EXPECT_EQ(
            std::count(fit.warnings.begin(), fit.warnings.end(), name + ": no room at 1280x720"), 1)
            << name;
    }
}

TEST(FitHudLinesTest, IsIdempotentAtOddLogicalViewports) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : oddLogicalViewports()) {
        HudFit const once = fitHudLines(input, w, h);
        EXPECT_EQ(fitHudLines(once.lines, w, h).lines, once.lines) << w << "x" << h;
    }
}

// -- fitHudLines: the voice menu in the bars' B edge ---------------------------------------------

// `lines` with the voice_menu element moved horizontally so its left edge lies `dx` px right of
// the unfitted speed_l rect's right edge (negative: overlapping the bar column).
std::array<std::string, 64> withVoiceMenuRightOfSpeedL(std::array<std::string, 64> lines, float dx,
                                                       float w, float h) {
    std::optional<std::size_t> const i = indexOfName(lines, "voice_menu");
    if (!i) {
        ADD_FAILURE() << "no enabled voice_menu";
        return lines;
    }
    HudRect const bar = rectOfName(lines, "speed_l", w, h);
    HudElement e = parseOk(lines[*i]);
    e.offset_x += bar.x + bar.w + dx - resolveHudRect(e, w, h, 0, 0).x;
    lines[*i] = serializeHudElement(e);
    return lines;
}

void expectSameBars(std::array<std::string, 64> const& a, std::array<std::string, 64> const& b,
                    float w, float h) {
    for (std::string_view const name : {"speed_l", "speed_r"}) {
        HudRect const ra = rectOfName(fitHudLines(a, w, h).lines, name, w, h);
        HudRect const rb = rectOfName(fitHudLines(b, w, h).lines, name, w, h);
        EXPECT_FLOAT_EQ(ra.y, rb.y) << name << " at " << w << "x" << h;
        EXPECT_FLOAT_EQ(ra.h, rb.h) << name << " at " << w << "x" << h;
    }
}

TEST(FitHudLinesVoiceMenuTest, ShippedBarsEndOneFitGapAboveTheVoiceMenu) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        HudRect const menu = rectOfName(fit.lines, "voice_menu", w, h);
        for (std::string_view const name : {"speed_l", "speed_r"}) {
            HudRect const bar = rectOfName(fit.lines, name, w, h);
            EXPECT_FLOAT_EQ(bar.y + bar.h + k_caption_band_px, menu.y - k_fit_gap_px)
                << name << " at " << w << "x" << h;
        }
    }
}

TEST(FitHudLinesVoiceMenuTest, TheVoiceMenuItselfIsNeverChanged) {
    std::array<std::string, 64> const input = defaultHudLines();
    std::optional<std::size_t> const i = indexOfName(input, "voice_menu");
    ASSERT_TRUE(i.has_value());
    for (auto const& [w, h] : k_fit_sizes) {
        EXPECT_EQ(fitHudLines(input, w, h).lines[*i], input[*i]) << w << "x" << h;
    }
}

TEST(FitHudLinesVoiceMenuTest, ADisabledVoiceMenuLeavesTheBarsToTheGroupsAlone) {
    std::array<std::string, 64> const input = defaultHudLines();
    std::array<std::string, 64> const disabled = withDisabled(input, "voice_menu");
    std::array<std::string, 64> const absent = withoutName(input, "voice_menu");
    for (auto const& [w, h] : k_fit_sizes) {
        expectSameBars(disabled, absent, w, h);
        float const groups_top = std::min(rectOfName(input, "status_box", w, h).y,
                                          rectOfName(input, "weapons_box", w, h).y);
        HudRect const bar = rectOfName(fitHudLines(disabled, w, h).lines, "speed_l", w, h);
        EXPECT_LT(bar.y + bar.h, groups_top) << w << "x" << h;
    }
}

TEST(FitHudLinesVoiceMenuTest, AVoiceMenuRightOfTheBarColumnIsIgnored) {
    std::array<std::string, 64> const input = defaultHudLines();
    std::array<std::string, 64> const absent = withoutName(input, "voice_menu");
    for (auto const& [w, h] : k_fit_sizes) {
        // Touching edges do not overlap; clearly clear of the column neither.
        for (float const dx : {0.0f, 16.0f}) {
            expectSameBars(withVoiceMenuRightOfSpeedL(input, dx, w, h), absent, w, h);
        }
    }
}

TEST(FitHudLinesVoiceMenuTest, AVoiceMenuOnePixelIntoTheBarColumnBoundsTheBars) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        std::array<std::string, 64> const lines = withVoiceMenuRightOfSpeedL(input, -1.0f, w, h);
        HudFit const fit = fitHudLines(lines, w, h);
        HudRect const menu = rectOfName(fit.lines, "voice_menu", w, h);
        HudRect const bar = rectOfName(fit.lines, "speed_l", w, h);
        EXPECT_FLOAT_EQ(bar.y + bar.h + k_caption_band_px, menu.y - k_fit_gap_px) << w << "x" << h;
    }
}

TEST(FitHudLinesVoiceMenuTest, IsIdempotentWithTheVoiceMenuShippedDisabledOrMoved) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        for (std::array<std::string, 64> const& lines :
             {input, withDisabled(input, "voice_menu"),
              withVoiceMenuRightOfSpeedL(input, 16.0f, w, h)}) {
            HudFit const once = fitHudLines(lines, w, h);
            EXPECT_EQ(fitHudLines(once.lines, w, h).lines, once.lines) << w << "x" << h;
        }
    }
}

// -- fitHudLines: the speed bars' caption bands ------------------------------------------------

// The min top edge of the enabled sized elements of `group` in `lines`.
float groupTop(std::array<std::string, 64> const& lines, std::string_view group, float w, float h) {
    float top = h;
    for (HudElement const& e : parseHudLayout(lines).elements) {
        if (e.enabled && e.group == group) top = std::min(top, resolveHudRect(e, w, h, 0, 0).y);
    }
    return top;
}

TEST(FitHudLinesCaptionBandTest, ShippedBarsKeepTheirCaptionsAFitGapFromEveryNeighbour) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        HudRect const minimap = rectOfName(fit.lines, "minimap", w, h);
        HudRect const menu = rectOfName(fit.lines, "voice_menu", w, h);
        float const groups =
            std::min(groupTop(fit.lines, "status", w, h), groupTop(fit.lines, "weapons", w, h));
        for (std::string_view const name : {"speed_l", "speed_r"}) {
            HudRect const bar = rectOfName(fit.lines, name, w, h);
            float const caption_top = bar.y - k_caption_band_px;
            float const caption_bottom = bar.y + bar.h + k_caption_band_px;
            EXPECT_GE(caption_top - (minimap.y + minimap.h), k_fit_gap_px - 0.01f)
                << name << " at " << w << "x" << h;
            EXPECT_GE(groups - caption_bottom, k_fit_gap_px - 0.01f)
                << name << " at " << w << "x" << h;
            EXPECT_GE(menu.y - caption_bottom, k_fit_gap_px - 0.01f)
                << name << " at " << w << "x" << h;
        }
    }
}

// `lines` with the named bar's `label` set to `label`.
std::array<std::string, 64> withLabel(std::array<std::string, 64> lines, std::string_view name,
                                      bool label) {
    std::optional<std::size_t> const i = indexOfName(lines, name);
    if (!i) {
        ADD_FAILURE() << "no enabled element named " << name;
        return lines;
    }
    HudElement e = parseOk(lines[*i]);
    e.label = label;
    lines[*i] = serializeHudElement(e);
    return lines;
}

TEST(FitHudLinesCaptionBandTest, UnlabelledBarsAreTwoBandsTallerThanLabelledOnes) {
    std::array<std::string, 64> const input = defaultHudLines();
    std::array<std::string, 64> const bare =
        withLabel(withLabel(input, "speed_l", false), "speed_r", false);
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const labelled = fitHudLines(input, w, h);
        HudFit const unlabelled = fitHudLines(bare, w, h);
        EXPECT_TRUE(unlabelled.warnings.empty()) << w << "x" << h;
        for (std::string_view const name : {"speed_l", "speed_r"}) {
            EXPECT_FLOAT_EQ(rectOfName(unlabelled.lines, name, w, h).h,
                            rectOfName(labelled.lines, name, w, h).h + 2.0f * k_caption_band_px)
                << name << " at " << w << "x" << h;
        }
        // Without captions the bars end one plain fit gap above the voice box.
        HudRect const menu = rectOfName(unlabelled.lines, "voice_menu", w, h);
        HudRect const bar = rectOfName(unlabelled.lines, "speed_l", w, h);
        EXPECT_FLOAT_EQ(bar.y + bar.h, menu.y - k_fit_gap_px) << w << "x" << h;
    }
}

TEST(FitHudLinesCaptionBandTest, TheLeadBarsLabelDecidesTheBandForBothBars) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        // speed_l leads: its label alone decides.
        HudFit const lead_off = fitHudLines(withLabel(input, "speed_l", false), w, h);
        HudFit const follower_off = fitHudLines(withLabel(input, "speed_r", false), w, h);
        HudFit const both_on = fitHudLines(input, w, h);
        HudFit const both_off =
            fitHudLines(withLabel(withLabel(input, "speed_l", false), "speed_r", false), w, h);
        for (std::string_view const name : {"speed_l", "speed_r"}) {
            EXPECT_FLOAT_EQ(rectOfName(lead_off.lines, name, w, h).h,
                            rectOfName(both_off.lines, name, w, h).h)
                << name << " at " << w << "x" << h;
            EXPECT_FLOAT_EQ(rectOfName(follower_off.lines, name, w, h).h,
                            rectOfName(both_on.lines, name, w, h).h)
                << name << " at " << w << "x" << h;
        }
    }
}

// -- fitHudLines: event log height rule --------------------------------------------------------

// A minimap at the top-left (so the bars have a top limit) and a right speed bar whose authored
// height the fit changes.
std::array<std::string, 64> barLayout() {
    std::array<std::string, 64> lines{};
    lines[0] = "type=minimap name=minimap anchor=top-left offset=8,8 size=180,180";
    lines[1] =
        "type=bar name=speed_r anchor=right offset=-8,0 size=28,100 orientation=v stat=speed";
    return lines;
}

// barLayout plus `log` at line 2.
std::array<std::string, 64> withLog(std::string const& log) {
    std::array<std::string, 64> lines = barLayout();
    lines[2] = log;
    return lines;
}

std::string logLine(std::string_view pivot, float offset_x, float offset_y, float width,
                    float height) {
    HudElement e = parseOk("type=eventlog name=eventlog anchor=top-right offset=0,0 size=10,10");
    e.pivot = pivot == "top-right"  ? HudAnchor::k_top_right
              : pivot == "top"      ? HudAnchor::k_top
              : pivot == "top-left" ? HudAnchor::k_top_left
              : pivot == "right"    ? HudAnchor::k_right
                                    : HudAnchor::k_bottom_right;
    e.offset_x = offset_x;
    e.offset_y = offset_y;
    e.width = width;
    e.height = height;
    return serializeHudElement(e);
}

constexpr float k_vw = 1280.0f;
constexpr float k_vh = 720.0f;

HudRect fittedSpeedR() {
    return rectOfName(fitHudLines(barLayout(), k_vw, k_vh).lines, "speed_r", k_vw, k_vh);
}

TEST(FitHudLinesEventLogTest, TheBarsFitChangesItsHeightInThisFixture) {
    EXPECT_NE(fittedSpeedR().h, rectOfName(barLayout(), "speed_r", k_vw, k_vh).h);
}

TEST(FitHudLinesEventLogTest, AboveTheColumnWithATopPivotTheHeightEndsAGapAboveTheFittedBar) {
    for (std::string_view const pivot : {"top-left", "top", "top-right"}) {
        std::array<std::string, 64> const input = withLog(logLine(pivot, -8, 8, 300, 100));
        HudFit const fit = fitHudLines(input, k_vw, k_vh);
        EXPECT_TRUE(fit.warnings.empty()) << pivot;
        HudRect const bar = rectOfName(fit.lines, "speed_r", k_vw, k_vh);
        HudRect const before = rectOfName(input, "eventlog", k_vw, k_vh);
        HudRect const log = rectOfName(fit.lines, "eventlog", k_vw, k_vh);
        EXPECT_FLOAT_EQ(log.y + log.h, bar.y - k_caption_band_px - k_fit_gap_px) << pivot;
        EXPECT_FLOAT_EQ(log.y, before.y) << pivot;
        EXPECT_FLOAT_EQ(log.w, before.w) << pivot;
        HudElement const in = parseOk(input[2]);
        HudElement const out = parseOk(fit.lines[2]);
        EXPECT_FLOAT_EQ(out.offset_x, in.offset_x) << pivot;
        EXPECT_FLOAT_EQ(out.offset_y, in.offset_y) << pivot;
    }
}

// Right edge exactly at the bar's left edge - g and one px left of it: unchanged; one px right:
// set.
TEST(FitHudLinesEventLogTest, AnUnlabelledSpeedRLeavesOnlyTheFitGapAboveItsTop) {
    std::array<std::string, 64> const input =
        withLabel(withLog(logLine("top-right", -8, 8, 300, 100)), "speed_r", false);
    HudFit const fit = fitHudLines(input, k_vw, k_vh);
    EXPECT_TRUE(fit.warnings.empty());
    HudRect const bar = rectOfName(fit.lines, "speed_r", k_vw, k_vh);
    HudRect const log = rectOfName(fit.lines, "eventlog", k_vw, k_vh);
    EXPECT_FLOAT_EQ(log.y + log.h, bar.y - k_fit_gap_px);
}

TEST(FitHudLinesEventLogTest, ALogLeftOfTheColumnIsUnchangedUpToTheBoundary) {
    HudRect const bar = fittedSpeedR();
    float const boundary = bar.x - k_fit_gap_px;
    for (float const dx : {-1.0f, 0.0f, 1.0f}) {
        float const right = boundary + dx;
        std::array<std::string, 64> const input =
            withLog(logLine("top-right", right - k_vw, 8, 200, 100));
        HudFit const fit = fitHudLines(input, k_vw, k_vh);
        if (dx <= 0.0f) {
            EXPECT_EQ(fit.lines[2], input[2]) << dx;
        } else {
            HudRect const log = rectOfName(fit.lines, "eventlog", k_vw, k_vh);
            EXPECT_FLOAT_EQ(log.y + log.h, bar.y - k_caption_band_px - k_fit_gap_px) << dx;
        }
        EXPECT_TRUE(fit.warnings.empty()) << dx;
    }
}

TEST(FitHudLinesEventLogTest, WithoutSpeedRTheLogIsUnchanged) {
    std::array<std::string, 64> input = withLog(logLine("top-right", -8, 8, 300, 600));
    input[1].clear();
    HudFit const fit = fitHudLines(input, k_vw, k_vh);
    EXPECT_EQ(fit.lines[2], input[2]);
    EXPECT_TRUE(fit.warnings.empty());
}

TEST(FitHudLinesEventLogTest, WithADisabledSpeedRTheLogIsUnchanged) {
    std::array<std::string, 64> input = withLog(logLine("top-right", -8, 8, 300, 600));
    HudElement bar = parseOk(input[1]);
    bar.enabled = false;
    input[1] = serializeHudElement(bar);
    EXPECT_EQ(fitHudLines(input, k_vw, k_vh).lines[2], input[2]);
}

TEST(FitHudLinesEventLogTest, APivotOffTheTopEdgeLeavesTheLogUnchangedWithoutWarning) {
    for (std::string_view const pivot : {"right", "bottom-right"}) {
        std::array<std::string, 64> const input = withLog(logLine(pivot, -8, 120, 300, 100));
        HudFit const fit = fitHudLines(input, k_vw, k_vh);
        EXPECT_EQ(fit.lines[2], input[2]) << pivot;
        EXPECT_TRUE(fit.warnings.empty()) << pivot;
    }
}

// The computed height is bar.y - band - g - log.y; place the log's top so it comes out at 31,
// 32, 33.
TEST(FitHudLinesEventLogTest, AComputedHeightBelow32WarnsAndKeepsTheHeightAt32AndAboveSetsIt) {
    HudRect const bar = fittedSpeedR();
    for (float const computed : {31.0f, 32.0f, 33.0f}) {
        float const top = bar.y - k_caption_band_px - k_fit_gap_px - computed;
        std::array<std::string, 64> const input = withLog(logLine("top-right", -8, top, 300, 100));
        HudFit const fit = fitHudLines(input, k_vw, k_vh);
        long const warned = std::count(fit.warnings.begin(), fit.warnings.end(),
                                       std::string("eventlog: no room at 1280x720"));
        if (computed < 32.0f) {
            EXPECT_EQ(fit.lines[2], input[2]);
            EXPECT_EQ(warned, 1);
        } else {
            EXPECT_FLOAT_EQ(rectOfName(fit.lines, "eventlog", k_vw, k_vh).h, computed);
            EXPECT_EQ(warned, 0) << computed;
        }
    }
}

TEST(FitHudLinesEventLogTest, TheScoreWidthRuleStillAppliesAfterTheHeightStep) {
    std::array<std::string, 64> input = withLog(logLine("top-right", -8, 8, 600, 100));
    input[3] = "type=score name=score anchor=top offset=0,8 size=440,56";
    HudFit const fit = fitHudLines(input, k_vw, k_vh);
    EXPECT_TRUE(fit.warnings.empty());
    HudRect const before = rectOfName(input, "eventlog", k_vw, k_vh);
    HudRect const score = rectOfName(fit.lines, "score", k_vw, k_vh);
    HudRect const bar = rectOfName(fit.lines, "speed_r", k_vw, k_vh);
    HudRect const log = rectOfName(fit.lines, "eventlog", k_vw, k_vh);
    EXPECT_FLOAT_EQ(log.x + log.w, before.x + before.w);
    EXPECT_FLOAT_EQ(log.w,
                    std::min(before.w, before.x + before.w - (score.x + score.w + k_fit_gap_px)));
    EXPECT_LT(log.w, before.w);
    EXPECT_FLOAT_EQ(log.y + log.h, bar.y - k_caption_band_px - k_fit_gap_px);
}

// A top-left pivot keeps the log's offset and left edge when the score narrows it.
TEST(FitHudLinesEventLogTest, ATopLeftPivotLogShrunkByTheScoreKeepsItsOffsetAndLeftEdge) {
    std::array<std::string, 64> input = withLog(logLine("top-left", -480, 8, 472, 100));
    input[3] = "type=score name=score anchor=top offset=0,8 size=440,56";
    HudFit const fit = fitHudLines(input, k_vw, k_vh);
    EXPECT_TRUE(fit.warnings.empty());
    HudRect const before = rectOfName(input, "eventlog", k_vw, k_vh);
    HudRect const score = rectOfName(fit.lines, "score", k_vw, k_vh);
    HudRect const log = rectOfName(fit.lines, "eventlog", k_vw, k_vh);
    EXPECT_FLOAT_EQ(log.x, before.x);
    EXPECT_FLOAT_EQ(log.w,
                    std::min(before.w, before.x + before.w - (score.x + score.w + k_fit_gap_px)));
    EXPECT_LT(log.w, before.w);
    HudElement const in = parseOk(input[2]);
    HudElement const out = parseOk(fit.lines[2]);
    EXPECT_EQ(out.pivot, HudAnchor::k_top_left);
    EXPECT_FLOAT_EQ(out.offset_x, in.offset_x);
    EXPECT_FLOAT_EQ(out.offset_y, in.offset_y);
}

// Bars too short to fit stay as authored; chat and the event log are placed against them.
TEST(FitHudLinesEventLogTest, UnfittableBarsLeaveChatAndTheLogPlacedAgainstTheUnchangedBars) {
    float const w = 1280.0f;
    float const h = 400.0f;
    std::array<std::string, 64> input = withLog(logLine("top-right", -8, 8, 300, 300));
    input[3] = "type=bar name=speed_l anchor=left offset=8,0 size=28,100 orientation=v stat=speed";
    input[4] = "type=chat name=chat anchor=top-left offset=300,204 size=200,100";
    HudFit const fit = fitHudLines(input, w, h);
    EXPECT_EQ(fit.lines[1], input[1]);
    EXPECT_EQ(fit.lines[3], input[3]);
    EXPECT_EQ(std::count(fit.warnings.begin(), fit.warnings.end(),
                         std::string("speed_r: no room at 1280x400")),
              1);
    HudRect const bar_l = rectOfName(input, "speed_l", w, h);
    HudRect const bar_r = rectOfName(input, "speed_r", w, h);
    EXPECT_FLOAT_EQ(rectOfName(fit.lines, "chat", w, h).x, bar_l.x + bar_l.w + k_fit_gap_px);
    HudRect const log = rectOfName(fit.lines, "eventlog", w, h);
    EXPECT_FLOAT_EQ(log.y + log.h, bar_r.y - k_caption_band_px - k_fit_gap_px);
}

TEST(FitHudLinesEventLogTest, IsIdempotentForEveryCaseAtEachSize) {
    std::vector<std::array<std::string, 64>> inputs{
        withLog(logLine("top-right", -8, 8, 300, 100)),
        withLog(logLine("top", -200, 8, 300, 600)),
        withLog(logLine("bottom-right", -8, 300, 300, 100)),
        withLog(logLine("top-right", -400, 8, 200, 100)),
    };
    std::array<std::string, 64> with_score = withLog(logLine("top-right", -8, 8, 600, 100));
    with_score[3] = "type=score name=score anchor=top offset=0,8 size=440,56";
    inputs.push_back(with_score);
    for (std::array<std::string, 64> const& input : inputs) {
        for (auto const& [w, h] : k_fit_sizes) {
            HudFit const once = fitHudLines(input, w, h);
            EXPECT_EQ(fitHudLines(once.lines, w, h).lines, once.lines) << input[2] << " " << w;
        }
    }
}

// -- shipped layout relations (defaultHudLines: the lines configs/default.hud.cfg carries, which
// //configs:shipped_hud_test checks) ------------------------------------------------------------

constexpr float k_border_px = 8.0f;  // the shipped layout's distance to the screen border

TEST(ShippedHudFileTest, IsTheFitsFixedPointAt1280x720WithoutWarnings) {
    std::array<std::string, 64> const input = defaultHudLines();
    HudFit const fit = fitHudLines(input, 1280.0f, 720.0f);
    EXPECT_EQ(fit.lines, input);
    EXPECT_TRUE(fit.warnings.empty());
}

TEST(ShippedHudFileTest, FittedOrNotHasNoOverlapWithASixRowBackdropAt16x9Sizes) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        expectNoOverlapWithSixRowBackdrop(input, w, h, "unfitted");
        expectNoOverlapWithSixRowBackdrop(fitHudLines(input, w, h).lines, w, h, "fitted");
    }
}

bool onLeft(HudAnchor a) {
    return a == HudAnchor::k_top_left || a == HudAnchor::k_left || a == HudAnchor::k_bottom_left;
}
bool onRight(HudAnchor a) {
    return a == HudAnchor::k_top_right || a == HudAnchor::k_right || a == HudAnchor::k_bottom_right;
}
bool onTop(HudAnchor a) {
    return a == HudAnchor::k_top_left || a == HudAnchor::k_top || a == HudAnchor::k_top_right;
}
bool onBottom(HudAnchor a) {
    return a == HudAnchor::k_bottom_left || a == HudAnchor::k_bottom ||
           a == HudAnchor::k_bottom_right;
}

TEST(ShippedHudFileTest, EverySizedElementKeepsTheBorderDistanceFittedOrNot) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        for (auto const& lines : {input, fitHudLines(input, w, h).lines}) {
            for (HudElement const& e : parseHudLayout(lines).elements) {
                if (!e.enabled || !isSized(e.type)) continue;
                HudRect const r = resolveHudRect(e, w, h, 0, 0);
                EXPECT_GE(r.x, k_border_px) << e.name << " at " << w << "x" << h;
                EXPECT_GE(r.y, k_border_px) << e.name << " at " << w << "x" << h;
                EXPECT_LE(r.x + r.w, w - k_border_px) << e.name << " at " << w << "x" << h;
                EXPECT_LE(r.y + r.h, h - k_border_px) << e.name << " at " << w << "x" << h;
            }
        }
    }
}

TEST(ShippedHudFileTest, BorderElementsTouchTheBorderLineOnTheirAnchoredSides) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        for (auto const& lines : {input, fitHudLines(input, w, h).lines}) {
            for (std::string_view const name : {"minimap", "status_box", "weapons_box", "speed_l",
                                                "speed_r", "compass", "score", "eventlog"}) {
                std::optional<std::size_t> const i = indexOfName(lines, name);
                ASSERT_TRUE(i.has_value()) << name;
                HudElement const e = parseOk(lines[*i]);
                HudRect const r = resolveHudRect(e, w, h, 0, 0);
                if (onLeft(e.anchor)) EXPECT_FLOAT_EQ(r.x, k_border_px) << name << " " << w;
                if (onRight(e.anchor))
                    EXPECT_FLOAT_EQ(r.x + r.w, w - k_border_px) << name << " " << w;
                if (onTop(e.anchor)) EXPECT_FLOAT_EQ(r.y, k_border_px) << name << " " << w;
                if (onBottom(e.anchor))
                    EXPECT_FLOAT_EQ(r.y + r.h, h - k_border_px) << name << " " << w;
            }
        }
    }
}

TEST(ShippedHudFileTest, FittedEventLogFillsTheTopRightCornerAboveSpeedRAndBesideTheScore) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        HudRect const log = rectOfName(fit.lines, "eventlog", w, h);
        HudRect const bar = rectOfName(fit.lines, "speed_r", w, h);
        HudRect const score = rectOfName(fit.lines, "score", w, h);
        EXPECT_FLOAT_EQ(log.y + log.h, bar.y - k_caption_band_px - k_fit_gap_px) << w << "x" << h;
        EXPECT_FLOAT_EQ(log.x + log.w, w - k_border_px) << w << "x" << h;
        EXPECT_FLOAT_EQ(log.y, k_border_px) << w << "x" << h;
        EXPECT_GE(log.x, score.x + score.w + k_fit_gap_px - 0.01f) << w << "x" << h;
    }
}

TEST(ShippedHudFileTest, StatusAndWeaponsBoxesAreEquallyWide) {
    std::array<std::string, 64> const input = defaultHudLines();
    EXPECT_FLOAT_EQ(rectOfName(input, "status_box", 1280, 720).w,
                    rectOfName(input, "weapons_box", 1280, 720).w);
}

TEST(ShippedHudFileTest, GameConfigDefaultsEqualDefaultHudLines) {
    EXPECT_EQ(hudLinesOf(GameConfig{}), defaultHudLines());
}

// The event log draws at the HUD caption size, and the eight lines the log keeps on screen
// (ui::k_event_log_max_visible) fit its box at that font's line pitch.
TEST(ShippedHudFileTest, EventLogUsesTheCaptionFontAndFitsEightLines) {
    std::array<std::string, 64> const file = defaultHudLines();
    std::optional<std::size_t> const index = indexOfName(file, "eventlog");
    ASSERT_TRUE(index.has_value());
    auto const parsed = parseHudElement(file[*index], *index);
    auto const* e = std::get_if<HudElement>(&parsed);
    ASSERT_NE(e, nullptr);
    EXPECT_FLOAT_EQ(e->font_px, k_hud_row_caption_font_px);
    for (auto const [w, h] : {std::pair{1280.0f, 720.0f}, std::pair{1920.0f, 1080.0f}}) {
        HudRect const log = rectOfName(file, "eventlog", w, h);
        EXPECT_LE(8.0f * (e->font_px + k_event_log_line_gap_px), log.h) << w << "x" << h;
    }
}

// `lines` with every debug_vectors element switched on.
std::array<std::string, 64> withDebugVectorsEnabled(std::array<std::string, 64> lines) {
    int found = 0;
    for (std::string& line : lines) {
        auto const parsed = parseHudElement(line, 0);
        auto const* e = std::get_if<HudElement>(&parsed);
        if (e == nullptr || e->type != HudElementType::k_debug_vectors) continue;
        HudElement on = *e;
        on.enabled = true;
        line = serializeHudElement(on);
        ++found;
    }
    EXPECT_EQ(found, 1) << "the shipped layout carries one debug_vectors element";
    return lines;
}

// `lines` as they draw while a player of `team` is followed (nullopt: none is): every element
// resolved, the lines that do not draw emptied.
std::array<std::string, 64> drawnLines(std::array<std::string, 64> lines,
                                       std::optional<std::uint8_t> team) {
    for (std::string& line : lines) {
        if (line.empty()) continue;
        std::optional<HudElement> const drawn = resolveFollowElement(parseOk(line), team);
        line = drawn ? serializeHudElement(*drawn) : std::string{};
    }
    return lines;
}

// The followed player's team list takes the debug box's place, so only the own view is clear.
TEST(ShippedHudFileTest, EnabledDebugVectorsOverlapsNothingInThePlayersOwnViewFittedOrNot) {
    std::array<std::string, 64> const input = withDebugVectorsEnabled(defaultHudLines());
    for (auto const& [w, h] : k_fit_sizes) {
        expectNoOverlapWithSixRowBackdrop(drawnLines(input, std::nullopt), w, h, "unfitted");
        expectNoOverlapWithSixRowBackdrop(drawnLines(fitHudLines(input, w, h).lines, std::nullopt),
                                          w, h, "fitted");
    }
}

TEST(ShippedHudFileTest, EnabledDebugVectorsEndsOneFitGapLeftOfSpeedRFittedOrNot) {
    std::array<std::string, 64> const input = withDebugVectorsEnabled(defaultHudLines());
    for (auto const& [w, h] : k_fit_sizes) {
        for (auto const& lines : {input, fitHudLines(input, w, h).lines}) {
            HudRect const dv = rectOfName(lines, "debug_vectors", w, h);
            HudRect const bar = rectOfName(lines, "speed_r", w, h);
            EXPECT_FLOAT_EQ(dv.x + dv.w, bar.x - k_fit_gap_px) << w << "x" << h;
        }
    }
}

// -- weaponsBackdropRect -----------------------------------------------------------------------

float backdropHeight(std::size_t rows) {
    return static_cast<float>(rows) * k_hud_row_pitch_px + 2.0f * k_hud_row_backdrop_margin_px;
}

// Rows a full loadout of `t` draws: its weapon positions plus melee plus arm.
std::size_t suitRows(suit::SuitType t) {
    return static_cast<std::size_t>(suit::weaponPositionCount(t)) + 2;
}

void expectBackdrop(HudRect const& in, std::size_t rows) {
    HudRect const out = weaponsBackdropRect(in, rows);
    EXPECT_FLOAT_EQ(out.x, in.x) << rows;
    EXPECT_FLOAT_EQ(out.w, in.w) << rows;
    EXPECT_FLOAT_EQ(out.y + out.h, in.y + in.h) << rows;
    EXPECT_FLOAT_EQ(out.h, backdropHeight(rows)) << rows;
}

TEST(WeaponsBackdropRectTest, EveryRowCountSetsTheHeightAndKeepsBottomXAndWidth) {
    HudRect const in{1056.0f, 536.0f, 216.0f, 176.0f};
    for (std::size_t rows = 1; rows <= k_hud_weapons_max_rows; ++rows) expectBackdrop(in, rows);
}

TEST(WeaponsBackdropRectTest, EachSuitsFullLoadoutRowCount) {
    HudRect const in{1056.0f, 536.0f, 216.0f, 176.0f};
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ASSERT_LE(suitRows(t), k_hud_weapons_max_rows);
        expectBackdrop(in, suitRows(t));
    }
}

TEST(WeaponsBackdropRectTest, ShrinksATallerRectGrowsAShorterOneKeepsAnExactOne) {
    std::size_t const rows = suitRows(suit::SuitType::k_medium);
    float const need = backdropHeight(rows);
    for (float const h : {need + 40.0f, need - 40.0f, need}) {
        HudRect const in{20.0f, 300.0f, 216.0f, h};
        expectBackdrop(in, rows);
    }
    HudRect const exact{20.0f, 300.0f, 216.0f, need};
    HudRect const out = weaponsBackdropRect(exact, rows);
    EXPECT_FLOAT_EQ(out.y, exact.y);
}

TEST(WeaponsBackdropRectTest, ZeroRowsIsZeroHeightAtTheBottomEdge) {
    HudRect const in{20.0f, 300.0f, 216.0f, 176.0f};
    HudRect const out = weaponsBackdropRect(in, 0);
    EXPECT_FLOAT_EQ(out.x, in.x);
    EXPECT_FLOAT_EQ(out.y, in.y + in.h);
    EXPECT_FLOAT_EQ(out.w, in.w);
    EXPECT_FLOAT_EQ(out.h, 0.0f);
}

// -- spectator defaults ------------------------------------------------------------------------

// The default spectator_element_* lines (GameConfig's, the same as configs/default.hud.cfg's,
// which //configs:shipped_hud_test checks).
std::array<std::string, 64> defaultSpectatorLines() {
    GameConfig const config;
    std::array<std::string, 64> lines{};
    std::string_view const prefix = "spectator_element_";
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (!field.key.starts_with(prefix)) continue;
        int const n = std::stoi(std::string(field.key.substr(prefix.size())));
        auto const* spec = std::get_if<StringField>(&field.spec);
        if (spec == nullptr || n < 1 || n > 64) continue;
        lines[static_cast<std::size_t>(n - 1)] = config.*(spec->member);
    }
    return lines;
}

TEST(SpectatorDefaultsTest, StatusBarsSitInsideTheStatusBoxBelowTheFirstTeamsList) {
    std::array<std::string, 64> const lines = defaultSpectatorLines();
    float const w = k_ui_reference_width;
    float const h = k_ui_reference_height;
    HudRect const list = rectOfName(lines, "team1", w, h);
    HudRect const box = rectOfName(lines, "status_box", w, h);
    EXPECT_GE(box.y, list.y + list.h);
    int bars = 0;
    for (HudElement const& e : parseHudLayout(lines).elements) {
        if (!e.enabled || e.type != HudElementType::k_bar || e.group != "status") continue;
        ++bars;
        HudRect const r = resolveHudRect(e, w, h, 0, 0);
        EXPECT_GE(r.x, box.x) << e.name;
        EXPECT_GE(r.y, box.y) << e.name;
        EXPECT_LE(r.x + r.w, box.x + box.w) << e.name;
        EXPECT_LE(r.y + r.h, box.y + box.h) << e.name;
    }
    EXPECT_EQ(bars, 3);
}

// -- the shipped layouts for a followed player ----------------------------------------------------

// The logical viewports of a 1280x720 and a 1920x1080 window.
constexpr std::array<std::pair<float, float>, 2> k_window_sizes{
    {{1280.0f, 720.0f}, {1536.0f, 864.0f}}};

constexpr std::array<std::optional<std::uint8_t>, 3> k_followed_teams{std::nullopt, std::uint8_t{1},
                                                                      std::uint8_t{2}};

constexpr std::array<std::string_view, 8> k_spectator_stack{
    "status_box", "shield", "health", "energy", "weapons_box", "weapons", "speed_bar", "chat"};

constexpr std::array<std::string_view, 4> k_pov_names{"pov_team", "pov_timeline", "pov_transport",
                                                      "pov_speed"};

float right(HudRect const& r) { return r.x + r.w; }
float bottom(HudRect const& r) { return r.y + r.h; }

// The one element of `lines` named `name`, enabled or not.
HudElement elementNamed(std::array<std::string, 64> const& lines, std::string_view name) {
    std::vector<HudElement> found;
    for (HudElement const& e : parseHudLayout(lines).elements) {
        if (e.name == name) found.push_back(e);
    }
    EXPECT_EQ(found.size(), 1U) << name;
    return found.empty() ? HudElement{} : found.front();
}

TEST(FollowedPlayerLayoutTest, PlayerLayoutHasNoOverlapAndKeepsTheBorderForAnyFollowedTeam) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_window_sizes) {
        for (auto const& source : {input, fitHudLines(input, w, h).lines}) {
            for (std::optional<std::uint8_t> const team : k_followed_teams) {
                SCOPED_TRACE(std::string(source == input ? "authored" : "fitted") + " team " +
                             std::to_string(team.value_or(0)));
                std::array<std::string, 64> const lines = drawnLines(source, team);
                expectNoOverlapWithSixRowBackdrop(lines, w, h, "player layout");
                for (HudElement const& e : parseHudLayout(lines).elements) {
                    if (!e.enabled || !isSized(e.type)) continue;
                    HudRect const r = resolveHudRect(e, w, h, 0, 0);
                    EXPECT_GE(r.x, k_border_px) << e.name << " at " << w;
                    EXPECT_GE(r.y, k_border_px) << e.name << " at " << w;
                    EXPECT_LE(right(r), w - k_border_px) << e.name << " at " << w;
                    EXPECT_LE(bottom(r), h - k_border_px) << e.name << " at " << w;
                }
            }
        }
    }
}

TEST(FollowedPlayerLayoutTest, FollowElementsDrawForEitherTeamAndNotWithoutAFollowedPlayer) {
    auto const expect_follow_only = [](std::array<std::string, 64> const& lines,
                                       std::string_view name) {
        HudElement const e = elementNamed(lines, name);
        EXPECT_TRUE(e.enabled) << name;
        EXPECT_FALSE(resolveFollowElement(e, std::nullopt).has_value()) << name;
        EXPECT_TRUE(resolveFollowElement(e, 1).has_value()) << name;
        EXPECT_TRUE(resolveFollowElement(e, 2).has_value()) << name;
    };
    for (std::string_view const name : k_spectator_stack) {
        if (name != "chat") expect_follow_only(defaultSpectatorLines(), name);
    }
    for (std::string_view const name : k_pov_names) expect_follow_only(defaultHudLines(), name);
    EXPECT_TRUE(resolveFollowElement(elementNamed(defaultSpectatorLines(), "chat"), std::nullopt));
}

TEST(FollowedPlayerLayoutTest, TeamTwoMirrorsTheStackAndTheChatAndMovesNothingElse) {
    HudLayout const layout = parseHudLayout(defaultSpectatorLines());
    for (auto const& [w, h] : k_window_sizes) {
        std::size_t mirrored = 0;
        for (HudElement const& e : layout.elements) {
            std::optional<HudElement> const one = resolveFollowElement(e, 1);
            std::optional<HudElement> const two = resolveFollowElement(e, 2);
            ASSERT_TRUE(one && two) << e.name;
            HudRect const a = resolveHudRect(*one, w, h, 0, 0);
            HudRect const b = resolveHudRect(*two, w, h, 0, 0);
            bool const moves =
                std::ranges::find(k_spectator_stack, e.name) != k_spectator_stack.end();
            if (moves) ++mirrored;
            EXPECT_NEAR(b.x, moves ? w - right(a) : a.x, 1e-3f) << e.name << " at " << w;
            EXPECT_FLOAT_EQ(b.y, a.y) << e.name << " at " << w;
            EXPECT_FLOAT_EQ(b.w, a.w) << e.name << " at " << w;
            EXPECT_FLOAT_EQ(b.h, a.h) << e.name << " at " << w;
        }
        EXPECT_EQ(mirrored, k_spectator_stack.size());
    }
}

TEST(FollowedPlayerLayoutTest, EachTeamsVoiceTimersSitBelowItsListWithinItsWidth) {
    HudLayout const layout = parseHudLayout(defaultSpectatorLines());
    for (auto const& [w, h] : k_window_sizes) {
        for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
            HudRect const list =
                rectOfName(defaultSpectatorLines(), team == 1 ? "team1" : "team2", w, h);
            int offense = 0;
            int defense = 0;
            for (HudElement const& e : layout.elements) {
                if (!e.enabled || e.type != HudElementType::k_voice_timers || e.team != team) {
                    continue;
                }
                ++(e.timers == HudTimerSide::k_offense ? offense : defense);
                HudRect const r = resolveHudRect(e, w, h, 0, 0);
                EXPECT_GE(r.y, bottom(list)) << e.name << " at " << w;
                EXPECT_GE(r.x, list.x) << e.name << " at " << w;
                EXPECT_LE(right(r), right(list)) << e.name << " at " << w;
            }
            EXPECT_EQ(offense, 1) << int{team};
            EXPECT_EQ(defense, 1) << int{team};
        }
    }
}

TEST(FollowedPlayerLayoutTest, TheStackSitsBelowTeamOnesTimersWithTheSpeedBarBesideIt) {
    std::array<std::string, 64> const lines = drawnLines(defaultSpectatorLines(), 1);
    for (auto const& [w, h] : k_window_sizes) {
        HudRect const status = rectOfName(lines, "status_box", w, h);
        HudRect const weapons = rectOfName(lines, "weapons_box", w, h);
        HudRect const speed = rectOfName(lines, "speed_bar", w, h);
        HudRect const timeline = rectOfName(lines, "timeline", w, h);
        for (std::string_view const name : {"team1_o", "team1_d"}) {
            EXPECT_GE(status.y, bottom(rectOfName(lines, name, w, h))) << name << " at " << w;
        }
        EXPECT_GE(weapons.y, bottom(status)) << w;
        // The drawn weapons box is as tall as its rows: the heavy's six still fit under the status.
        float const six_rows =
            weaponsBackdropHeight(k_hud_weapons_max_rows, elementNamed(lines, "weapons").font_px);
        EXPECT_GE(bottom(weapons) - six_rows, bottom(status)) << w;
        EXPECT_GE(speed.x, std::max(right(status), right(weapons))) << w;
        EXPECT_LE(right(speed), timeline.x) << w;
        EXPECT_GE(rectOfName(lines, "chat", w, h).x, right(timeline)) << w;
    }
}

TEST(FollowedPlayerLayoutTest, PovElementsSitLeftOfSpeedRAndAboveTheSixRowWeaponsBox) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_window_sizes) {
        for (auto const& source : {input, fitHudLines(input, w, h).lines}) {
            std::array<std::string, 64> const lines = drawnLines(source, 1);
            HudRect const list = rectOfName(lines, "pov_team", w, h);
            EXPECT_LE(right(list), rectOfName(lines, "speed_r", w, h).x) << w;
            float const backdrop_top =
                bottom(rectOfName(lines, "weapons_box", w, h)) - k_six_row_backdrop_h;
            for (std::string_view const name : {"pov_timeline", "pov_transport", "pov_speed"}) {
                HudRect const r = rectOfName(lines, name, w, h);
                EXPECT_GE(r.y, bottom(list)) << name << " at " << w;
                EXPECT_LE(bottom(r), backdrop_top) << name << " at " << w;
            }
        }
    }
}

// The clocks draw k_timeline_clock_gap_px outside the timeline's ends; five characters ("mm:ss")
// at the element's font, in the element's rows.
TEST(FollowedPlayerLayoutTest, TheTimelineClocksOverlapNothingForAnyFollowedTeam) {
    int timelines = 0;
    for (auto const& source : {defaultSpectatorLines(), defaultHudLines()}) {
        for (auto const& [w, h] : k_window_sizes) {
            for (std::optional<std::uint8_t> const team : k_followed_teams) {
                std::vector<HudElement> const elements =
                    parseHudLayout(drawnLines(source, team)).elements;
                for (HudElement const& t : elements) {
                    if (!t.enabled || t.type != HudElementType::k_timeline) continue;
                    ++timelines;
                    HudRect const r = resolveHudRect(t, w, h, 0, 0);
                    float const clock_w = 5.0f * monospaceCellWidth(t.font_px);
                    HudRect const left{r.x - k_timeline_clock_gap_px - clock_w, r.y, clock_w, r.h};
                    HudRect const after{right(r) + k_timeline_clock_gap_px, r.y, clock_w, r.h};
                    for (HudElement const& e : elements) {
                        if (!e.enabled || !isSized(e.type) || e.name == t.name) continue;
                        HudRect const other = resolveHudRect(e, w, h, 0, 0);
                        EXPECT_FALSE(intersects(left, other) || intersects(after, other))
                            << t.name << "'s clocks and " << e.name << " at " << w << " team "
                            << int{team.value_or(0)};
                    }
                }
            }
        }
    }
    // The spectator layout's for every team case, the player layout's while one is followed.
    EXPECT_EQ(timelines, 10);
}

TEST(FollowedPlayerLayoutTest, EveryShippedPlayerListShowsAtLeastEightRowsAtTheReference) {
    int lists = 0;
    for (auto const& lines : {defaultHudLines(), defaultSpectatorLines()}) {
        for (HudElement const& e : parseHudLayout(lines).elements) {
            if (!e.enabled || e.type != HudElementType::k_player_list) continue;
            ++lists;
            HudRect const r = resolveHudRect(e, k_ui_reference_width, k_ui_reference_height, 0, 0);
            EXPECT_GE(playerListCapacity(r, e.font_px), 8U) << e.name;
        }
    }
    EXPECT_EQ(lists, 3);
}

TEST(FollowedPlayerLayoutTest, SpectatorTopElementsEqualThePlayerLayouts) {
    for (std::string_view const name :
         {"score", "minimap", "eventlog", "queue", "banner", "match_strip", "fps", "ping"}) {
        EXPECT_EQ(serializeHudElement(elementNamed(defaultSpectatorLines(), name)),
                  serializeHudElement(elementNamed(defaultHudLines(), name)));
    }
}

// -- eventLogPlateRect -------------------------------------------------------------------------

constexpr HudRect k_log_rect{900.0f, 88.0f, 344.0f, 360.0f};

TEST(EventLogPlateRectTest, NoLinesGivesZeroSizeAtTheTopRightCorner) {
    HudRect const plate = eventLogPlateRect(k_log_rect, {}, 13.0f);
    EXPECT_FLOAT_EQ(plate.x, k_log_rect.x + k_log_rect.w);
    EXPECT_FLOAT_EQ(plate.y, k_log_rect.y);
    EXPECT_FLOAT_EQ(plate.w, 0.0f);
    EXPECT_FLOAT_EQ(plate.h, 0.0f);
}

TEST(EventLogPlateRectTest, OneShortLineHugsTheLineWithPaddingAndOneLineHeight) {
    std::array<float, 1> const widths{100.0f};
    HudRect const plate = eventLogPlateRect(k_log_rect, widths, 13.0f);
    EXPECT_FLOAT_EQ(plate.w, 100.0f + 2.0f * k_event_log_plate_pad_x_px);
    EXPECT_FLOAT_EQ(plate.h, 13.0f + k_event_log_line_gap_px);
    EXPECT_FLOAT_EQ(plate.x + plate.w, k_log_rect.x + k_log_rect.w);
    EXPECT_FLOAT_EQ(plate.y, k_log_rect.y);
}

TEST(EventLogPlateRectTest, TheWidestLineSetsTheWidthAndEveryLineAddsAHeight) {
    std::array<float, 3> const widths{40.0f, 120.0f, 80.0f};
    HudRect const plate = eventLogPlateRect(k_log_rect, widths, 13.0f);
    EXPECT_FLOAT_EQ(plate.w, 120.0f + 2.0f * k_event_log_plate_pad_x_px);
    EXPECT_FLOAT_EQ(plate.h, 3.0f * (13.0f + k_event_log_line_gap_px));
}

TEST(EventLogPlateRectTest, LinesWiderThanTheRectClampToItsWidth) {
    std::array<float, 2> const widths{50.0f, k_log_rect.w + 10.0f};
    HudRect const plate = eventLogPlateRect(k_log_rect, widths, 13.0f);
    EXPECT_FLOAT_EQ(plate.w, k_log_rect.w);
    EXPECT_FLOAT_EQ(plate.x, k_log_rect.x);
}

TEST(EventLogPlateRectTest, MoreLinesThanFitClampToTheRectHeight) {
    std::vector<float> const widths(100, 60.0f);
    HudRect const plate = eventLogPlateRect(k_log_rect, widths, 13.0f);
    EXPECT_FLOAT_EQ(plate.h, k_log_rect.h);
}

TEST(EventLogPlateRectTest, RightEdgeIsFlushAndThePlateStaysInsideTheRect) {
    for (std::size_t n = 0; n <= 40; n += 5) {
        for (float const width : {0.0f, 10.0f, 200.0f, 400.0f}) {
            std::vector<float> const widths(n, width);
            HudRect const plate = eventLogPlateRect(k_log_rect, widths, 13.0f);
            EXPECT_FLOAT_EQ(plate.x + plate.w, k_log_rect.x + k_log_rect.w) << n << " " << width;
            EXPECT_GE(plate.x, k_log_rect.x);
            EXPECT_GE(plate.y, k_log_rect.y);
            EXPECT_LE(plate.w, k_log_rect.w);
            EXPECT_LE(plate.y + plate.h, k_log_rect.y + k_log_rect.h);
        }
    }
}

// -- voiceMenuElement -----------------------------------------------------------

HudElement parsedOrFail(std::string_view line) {
    auto const parsed = parseHudElement(line, 0);
    EXPECT_TRUE(std::holds_alternative<HudElement>(parsed)) << line;
    return std::holds_alternative<HudElement>(parsed) ? std::get<HudElement>(parsed) : HudElement{};
}

TEST(VoiceMenuElementTest, ALayoutsVoiceMenuElementIsUsedEvenWhenDisabled) {
    std::array<std::string, 64> lines{};
    lines[1] = "type=voice_menu name=mine enabled=0 anchor=top-right offset=-10,10 size=200,90";
    HudLayout const layout = parseHudLayout(lines);
    ASSERT_TRUE(layout.errors.empty());
    ASSERT_EQ(layout.elements.size(), 1U);
    HudElement const e = voiceMenuElement(layout);
    EXPECT_EQ(e.type, HudElementType::k_voice_menu);
    EXPECT_FALSE(e.enabled);
    EXPECT_EQ(serializeHudElement(e), serializeHudElement(layout.elements[0]));
}

TEST(VoiceMenuElementTest, AnEnabledVoiceMenuWinsOverADisabledOneBeforeIt) {
    std::array<std::string, 64> lines{};
    lines[1] = "type=voice_menu name=off enabled=0 anchor=top-right offset=-10,10 size=200,90";
    lines[2] = "type=voice_menu name=on anchor=bottom-left offset=8,-136 size=300,100";
    HudLayout const layout = parseHudLayout(lines);
    ASSERT_TRUE(layout.errors.empty());
    ASSERT_EQ(layout.elements.size(), 2U);
    HudElement const e = voiceMenuElement(layout);
    EXPECT_TRUE(e.enabled);
    EXPECT_EQ(e.name, "on");
    EXPECT_EQ(serializeHudElement(e), serializeHudElement(layout.elements[1]));
}

TEST(VoiceMenuElementTest, TheDefaultLineCarriesTheStatusBoxStyle) {
    HudElement const e = voiceMenuElement(parseHudLayout(std::array<std::string, 64>{}));
    EXPECT_GT(e.bg.a, 0);
    EXPECT_GT(e.border_px, 0.0f);
    EXPECT_TRUE(e.team_border);
    EXPECT_TRUE(e.team_bg);
}

TEST(VoiceMenuElementTest, AVoiceMenuLineRequiresSize) {
    auto const parsed = parseHudElement("type=voice_menu name=v anchor=top-left offset=0,0", 0);
    ASSERT_TRUE(std::holds_alternative<HudParseError>(parsed));
}

TEST(VoiceMenuElementTest, ALayoutWithoutOneGetsTheDefaultLine) {
    std::array<std::string, 64> lines{};
    // No elements at all: no voice_menu among them.
    HudElement const e = voiceMenuElement(parseHudLayout(lines));
    EXPECT_EQ(e.type, HudElementType::k_voice_menu);
    EXPECT_EQ(serializeHudElement(e), serializeHudElement(parsedOrFail(k_default_voice_menu_line)));
}

TEST(VoiceMenuElementTest, TheShippedHudFilesElementIsTheDefault) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    bool found = false;
    for (HudElement const& e : layout.elements)
        found = found || e.type == HudElementType::k_voice_menu;
    EXPECT_TRUE(found) << "the default layout carries a voice_menu element";
    EXPECT_EQ(serializeHudElement(voiceMenuElement(layout)),
              serializeHudElement(parsedOrFail(k_default_voice_menu_line)));
}

// -- crosshairCentre / hasEnabledCrosshair -----------------------------------------------------

TEST(CrosshairCentreTest, WithoutAnOverrideItIsTheRectAnchorPointWhateverItsSize) {
    for (auto const [w, h] :
         std::vector<std::pair<float, float>>{{0.0f, 0.0f}, {40.0f, 10.0f}, {-5.0f, 300.0f}}) {
        HudPoint const c = crosshairCentre(HudRect{12.5f, -7.0f, w, h}, std::nullopt);
        EXPECT_FLOAT_EQ(c.x, 12.5f) << w << "x" << h;
        EXPECT_FLOAT_EQ(c.y, -7.0f) << w << "x" << h;
    }
}

TEST(CrosshairCentreTest, ASetOverrideWinsWhateverTheRect) {
    for (HudRect const rect :
         {HudRect{}, HudRect{640.0f, 360.0f, 0.0f, 0.0f}, HudRect{1.0f, 2.0f, 30.0f, 40.0f}}) {
        HudPoint const c = crosshairCentre(rect, HudPoint{900.0f, 33.25f});
        EXPECT_FLOAT_EQ(c.x, 900.0f);
        EXPECT_FLOAT_EQ(c.y, 33.25f);
    }
}

TEST(HasEnabledCrosshairTest, EmptyLayoutHasNone) {
    EXPECT_FALSE(hasEnabledCrosshair(HudLayout{}));
}

TEST(HasEnabledCrosshairTest, OnlyADisabledCrosshairCountsAsNone) {
    HudLayout layout;
    layout.elements.push_back(
        parsedOrFail("type=crosshair file=default anchor=center offset=0,0 enabled=0"));
    EXPECT_FALSE(hasEnabledCrosshair(layout));
}

TEST(HasEnabledCrosshairTest, OneEnabledCrosshairAmongOtherElementsCounts) {
    HudLayout layout;
    layout.elements.push_back(parsedOrFail("type=fps anchor=top-left offset=8,8"));
    layout.elements.push_back(
        parsedOrFail("type=crosshair file=default anchor=center offset=0,0 enabled=0"));
    layout.elements.push_back(parsedOrFail("type=crosshair file=default anchor=center offset=0,0"));
    layout.elements.push_back(parsedOrFail("type=ping anchor=top-right offset=-8,8"));
    EXPECT_TRUE(hasEnabledCrosshair(layout));
}

TEST(HasEnabledCrosshairTest, EnabledNonCrosshairElementsOnlyCountAsNone) {
    HudLayout layout;
    layout.elements.push_back(parsedOrFail("type=fps anchor=top-left offset=8,8"));
    layout.elements.push_back(parsedOrFail("type=ping anchor=top-right offset=-8,8"));
    EXPECT_FALSE(hasEnabledCrosshair(layout));
}

// -- hasEnabledElement ---------------------------------------------------------------------------

TEST(HasEnabledElementTest, EmptyLayoutHasNone) { EXPECT_FALSE(hasEnabledElement(HudLayout{})); }

TEST(HasEnabledElementTest, OnlyDisabledElementsCountAsNone) {
    HudLayout layout;
    layout.elements.push_back(parsedOrFail("type=fps anchor=top-left offset=8,8 enabled=0"));
    layout.elements.push_back(
        parsedOrFail("type=score anchor=top offset=0,8 size=440,56 enabled=0"));
    EXPECT_FALSE(hasEnabledElement(layout));
}

TEST(HasEnabledElementTest, OneEnabledAmongDisabledCounts) {
    HudLayout layout;
    layout.elements.push_back(parsedOrFail("type=fps anchor=top-left offset=8,8 enabled=0"));
    layout.elements.push_back(parsedOrFail("type=queue anchor=top offset=0,0 size=300,28"));
    layout.elements.push_back(parsedOrFail("type=ping anchor=top-right offset=-8,8 enabled=0"));
    EXPECT_TRUE(hasEnabledElement(layout));
}

TEST(HasEnabledElementTest, AnErrorsOnlyLayoutHasNone) {
    std::array<std::string, 64> lines{};
    lines[0] = "type=bogus anchor=top offset=0,0";
    lines[1] = "type=bar anchor=top-left offset=0,0 stat=health";
    HudLayout const layout = parseHudLayout(lines);
    ASSERT_EQ(layout.errors.size(), 2u);
    ASSERT_TRUE(layout.elements.empty());
    EXPECT_FALSE(hasEnabledElement(layout));
}

// -- the keymap element `keys` in the shipped layout --------------------------------------------

HudElement const* keymapNamedKeys(HudLayout const& layout) {
    for (HudElement const& e : layout.elements) {
        if (e.type == HudElementType::k_keymap && e.name == "keys") return &e;
    }
    return nullptr;
}

// Bottom-anchored, set=auto, and sized to the cap grid's own aspect for either set it resolves to.
TEST(KeymapElementTest, ShippedFileCarriesTheKeysElementBottomAtTheGridsAspect) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    EXPECT_TRUE(layout.errors.empty());
    HudElement const* keys = keymapNamedKeys(layout);
    ASSERT_NE(keys, nullptr);
    EXPECT_TRUE(keys->enabled);
    EXPECT_EQ(keys->anchor, HudAnchor::k_bottom);
    EXPECT_EQ(keys->keyset, HudKeySet::k_auto);
    for (HudKeySet const set : {HudKeySet::k_free, HudKeySet::k_slice}) {
        auto const [columns, rows] = keymapGrid(set);
        EXPECT_FLOAT_EQ(keys->width * static_cast<float>(rows),
                        keys->height * static_cast<float>(columns))
            << static_cast<int>(set);
    }
}

// -- offset= is optional (defaults to 0,0) -----------------------------------------

// One line per family without its offset= token; the same line with ` offset=0,0` appended must
// parse to an equal element.
TEST(ParseHudElementOffsetTest, AbsentOffsetEqualsExplicitZeroForEveryFamily) {
    for (char const* line : {
             "type=fps anchor=top-right",
             R"(type=text anchor=top-left text="hi there")",
             "type=panel anchor=bottom size=100,50",
             "type=bar anchor=left size=20,100 stat=health",
             "type=crosshair anchor=center file=default",
             "type=line anchor=center from=-11,0 to=-3,0 thickness=1.5 group=default",
         }) {
        HudElement const absent = parseOk(line);
        HudElement const zero = parseOk(std::string(line) + " offset=0,0");
        EXPECT_TRUE(sameElement(absent, zero)) << line;
        EXPECT_FLOAT_EQ(absent.offset_x, 0.0f) << line;
        EXPECT_FLOAT_EQ(absent.offset_y, 0.0f) << line;
    }
}

TEST(ParseHudElementOffsetTest, EveryTypeLineParsesEquallyWithItsOffsetZeroTokenRemoved) {
    for (TypeLine const& tl : typeLines()) {
        std::string line = tl.line;
        std::string const token = " offset=0,0";
        std::size_t const at = line.find(token);
        if (at == std::string::npos) continue;  // a line with a non-zero offset
        line.erase(at, token.size());
        HudElement const absent = parseOk(line);
        EXPECT_TRUE(sameElement(absent, parseOk(tl.line))) << line;
    }
}

TEST(ParseHudElementOffsetTest, GivenWellFormedOffsetIsParsed) {
    HudElement const e = parseOk("type=fps anchor=top-right offset=-12,7.5");
    EXPECT_FLOAT_EQ(e.offset_x, -12.0f);
    EXPECT_FLOAT_EQ(e.offset_y, 7.5f);
}

TEST(ParseHudElementOffsetTest, MalformedOffsetStillErrorsNamingOffset) {
    for (char const* line : {
             "type=fps anchor=top-right offset=4",
             "type=fps anchor=top-right offset=a,b",
             "type=fps anchor=top-right offset=1,2,3",
         }) {
        HudParseError const err = parseErr(line);
        EXPECT_NE(err.message.find("offset"), std::string::npos) << line << ": " << err.message;
    }
}

TEST(ParseHudElementOffsetTest, MissingAnchorErrorsWithAndWithoutOffset) {
    EXPECT_EQ(parseErr("type=fps offset=4,4").message, "missing required key: anchor");
    EXPECT_EQ(parseErr("type=fps").message, "missing required key: anchor");
}

TEST(ParseHudElementOffsetTest, OffsetlessElementRoundTripsAndSerializesAnOffset) {
    HudElement const e = parseOk("type=fps name=fps anchor=top-right");
    std::string const serialized = serializeHudElement(e);
    EXPECT_NE(serialized.find(" offset="), std::string::npos) << serialized;
    EXPECT_TRUE(sameElement(parseOk(serialized), e)) << serialized;
}

// Smoke: an offset-less fps line in a full 64-line layout draws flush in the top-right corner.
TEST(ParseHudElementOffsetTest, SmokeOffsetlessFpsLineSitsInTheTopRightCorner) {
    std::array<std::string, 64> lines = defaultHudLines();
    std::size_t slot = lines.size();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].empty()) {
            slot = i;
            break;
        }
    }
    ASSERT_LT(slot, lines.size()) << "no free line in the default layout";
    lines[slot] = "type=fps name=fps anchor=top-right";
    HudLayout const layout = parseHudLayout(lines);
    for (HudParseError const& err : layout.errors) {
        EXPECT_NE(err.line_index, slot) << err.message;
    }
    HudElement const* fps = nullptr;
    for (HudElement const& e : layout.elements) {
        if (e.type == HudElementType::k_fps && e.name == "fps" &&
            e.anchor == HudAnchor::k_top_right && e.offset_x == 0.0f && e.offset_y == 0.0f) {
            fps = &e;
        }
    }
    ASSERT_NE(fps, nullptr);
    for (auto const [vw, vh] : {std::pair{1280.0f, 720.0f}, std::pair{1920.0f, 1080.0f}}) {
        HudRect const r = resolveHudRect(*fps, vw, vh, /*content_w=*/72.0f, /*content_h=*/18.0f);
        EXPECT_FLOAT_EQ(r.x + r.w, vw) << vw;
        EXPECT_FLOAT_EQ(r.y, 0.0f) << vw;
        EXPECT_FLOAT_EQ(r.w, 72.0f);
        EXPECT_FLOAT_EQ(r.h, 18.0f);
    }
}

// -- shipped layout: canonical minimap lines ---------------------------------------------------

// The 64 values of the `<prefix>1..64` string fields of `config`, in field order.
std::array<std::string, 64> prefixedLinesOf(GameConfig const& config, std::string_view prefix) {
    std::array<std::string, 64> lines{};
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (!field.key.starts_with(prefix)) continue;
        int const n = std::stoi(std::string(field.key.substr(prefix.size())));
        auto const* spec = std::get_if<StringField>(&field.spec);
        if (spec == nullptr || n < 1 || n > 64) continue;
        lines[static_cast<std::size_t>(n - 1)] = config.*(spec->member);
    }
    return lines;
}

TEST(ShippedHudFileTest, EveryMinimapLineIsInCanonicalForm) {
    GameConfig const config;
    int minimaps = 0;
    for (std::string_view prefix : {"hud_element_", "spectator_element_"}) {
        for (std::string const& line : prefixedLinesOf(config, prefix)) {
            if (line.empty()) continue;
            HudElement const e = parseOk(line);
            if (e.type != HudElementType::k_minimap) continue;
            ++minimaps;
            EXPECT_EQ(serializeHudElement(e), line);
        }
    }
    EXPECT_GE(minimaps, 1);
}

// -- voice_timers ------------------------------------------------------------

constexpr char const* k_vt = "type=voice_timers anchor=top offset=0,0 size=200,60";

TEST(VoiceTimersGrammarTest, TimersOffenseAndDefenseParseToTheTwoSides) {
    HudElement const offense = parseOk(std::string(k_vt) + " timers=offense");
    EXPECT_EQ(offense.type, HudElementType::k_voice_timers);
    EXPECT_EQ(offense.timers, HudTimerSide::k_offense);
    EXPECT_EQ(parseOk(std::string(k_vt) + " timers=defense").timers, HudTimerSide::k_defense);
}

TEST(VoiceTimersGrammarTest, MissingTimersIsMissingRequiredKey) {
    EXPECT_EQ(parseErr(k_vt).message, "missing required key: timers");
}

TEST(VoiceTimersGrammarTest, UnknownTimersWordIsRejectedWithTheDocumentedMessage) {
    for (char const* word : {"both", "Offense", "1", "attack"}) {
        EXPECT_EQ(parseErr(std::string(k_vt) + " timers=" + word).message,
                  "timers must be offense or defense")
            << word;
    }
}

TEST(VoiceTimersGrammarTest, TimersOnAnotherTypeIsAnUnknownKey) {
    EXPECT_EQ(parseErr("type=panel anchor=top-left offset=0,0 size=100,50 timers=offense").message,
              "unknown key: timers");
    EXPECT_EQ(parseErr("type=voice_menu anchor=bottom-left offset=0,0 size=400,120 timers=defense")
                  .message,
              "unknown key: timers");
}

TEST(VoiceTimersGrammarTest, SizeIsRequired) {
    EXPECT_EQ(parseErr("type=voice_timers anchor=top offset=0,0 timers=offense").message,
              "missing required key: size");
}

TEST(VoiceTimersGrammarTest, BothSidesRoundTripThroughSerialize) {
    for (char const* side : {"offense", "defense"}) {
        HudElement const e = parseOk(std::string(k_vt) + " timers=" + side);
        std::string const text = serializeHudElement(e);
        EXPECT_NE(text.find(std::string("timers=") + side), std::string::npos) << text;
        EXPECT_TRUE(sameElement(e, parseOk(text))) << text;
    }
}

TEST(VoiceTimersGrammarTest, TimersIsSerializedRightAfterSize) {
    HudElement const e = parseOk(std::string(k_vt) + " bg=#00000070 border=1 timers=defense");
    std::string const text = serializeHudElement(e);
    std::size_t const size_at = text.find("size=");
    ASSERT_NE(size_at, std::string::npos) << text;
    std::size_t const next = text.find(' ', size_at);
    ASSERT_NE(next, std::string::npos) << text;
    EXPECT_EQ(text.substr(next + 1, std::string_view("timers=defense").size()), "timers=defense")
        << text;
}

TEST(VoiceTimersGrammarTest, NoOtherTypeEverSerializesTimers) {
    for (TypeLine const& t : typeLines()) {
        if (t.type == HudElementType::k_voice_timers) continue;
        EXPECT_EQ(serializeHudElement(parseOk(t.line)).find("timers="), std::string::npos)
            << t.line;
    }
}

TEST(VoiceTimersGrammarTest, TeamBorderAndTeamBgAreAcceptedAndRoundTrip) {
    HudElement const e =
        parseOk(std::string(k_vt) + " border=1 team_border=1 team_bg=1 timers=offense");
    EXPECT_TRUE(e.team_border);
    EXPECT_TRUE(e.team_bg);
    EXPECT_TRUE(sameElement(e, parseOk(serializeHudElement(e))));
}

std::vector<HudElement> enabledVoiceTimers(std::array<std::string, 64> const& lines) {
    std::vector<HudElement> out;
    for (HudElement const& e : parseHudLayout(lines).elements) {
        if (e.enabled && e.type == HudElementType::k_voice_timers) out.push_back(e);
    }
    return out;
}

TEST(VoiceTimersShippedTest, ShippedFileHasOneVoiceTimersElementPerSide) {
    std::vector<HudElement> const vt = enabledVoiceTimers(defaultHudLines());
    ASSERT_EQ(vt.size(), 2u);
    EXPECT_NE(vt[0].timers, vt[1].timers);
}

TEST(VoiceTimersShippedTest, OffenseBoxIsLeftOfDefenseBoxAndBothBelowTheScoreAtEachFitSize) {
    std::array<std::string, 64> const input = defaultHudLines();
    for (auto const& [w, h] : k_fit_sizes) {
        HudFit const fit = fitHudLines(input, w, h);
        std::optional<HudRect> offense;
        std::optional<HudRect> defense;
        std::optional<HudRect> score;
        for (HudElement const& e : parseHudLayout(fit.lines).elements) {
            if (!e.enabled) continue;
            HudRect const r = resolveHudRect(e, w, h, 0, 0);
            if (e.type == HudElementType::k_score && !score) score = r;
            if (e.type == HudElementType::k_voice_timers) {
                (e.timers == HudTimerSide::k_offense ? offense : defense) = r;
            }
        }
        ASSERT_TRUE(offense && defense && score) << w << "x" << h;
        EXPECT_LT(offense->x + offense->w, defense->x) << w << "x" << h;
        EXPECT_GE(offense->y, score->y + score->h) << w << "x" << h;
        EXPECT_GE(defense->y, score->y + score->h) << w << "x" << h;
    }
}

// -- extend=max_range ----------------------------------------------------------------

constexpr char const* k_plain_line =
    "type=line anchor=center offset=0,0 from=0,-6 to=0,46 thickness=2";

TEST(ExtendMaxRangeTest, AbsentByDefaultOnALine) {
    EXPECT_FALSE(parseOk(k_plain_line).extend_max_range);
}

TEST(ExtendMaxRangeTest, ParsesOnALine) {
    HudElement const e = parseOk(std::string(k_plain_line) + " extend=max_range");
    EXPECT_EQ(e.type, HudElementType::k_line);
    EXPECT_TRUE(e.extend_max_range);
}

TEST(ExtendMaxRangeTest, OnACircleOrTextIsAnError) {
    for (std::string const line :
         {std::string("type=circle anchor=center offset=0,0 radius=10 border=2 extend=max_range"),
          std::string(R"(type=text anchor=top-left offset=0,0 text="hi" extend=max_range)")}) {
        HudParseError const err = parseErr(line);
        EXPECT_NE(err.message.find("extend only applies to line"), std::string::npos)
            << err.message;
    }
}

TEST(ExtendMaxRangeTest, AnotherValueIsAnError) {
    HudParseError const err = parseErr(std::string(k_plain_line) + " extend=foo");
    EXPECT_NE(err.message.find("extend must be max_range"), std::string::npos) << err.message;
}

TEST(ExtendMaxRangeTest, AnotherValueOnANonLineReportsTheValueError) {
    HudParseError const err =
        parseErr("type=circle anchor=center offset=0,0 radius=10 border=2 extend=foo");
    EXPECT_NE(err.message.find("extend must be max_range"), std::string::npos) << err.message;
}

TEST(ExtendMaxRangeTest, RoundTripsThroughTheSerializer) {
    for (bool const extend : {false, true}) {
        HudElement const e =
            parseOk(std::string(k_plain_line) + (extend ? " extend=max_range" : ""));
        std::string const text = serializeHudElement(e);
        EXPECT_EQ(text.find("extend") != std::string::npos, extend) << text;
        HudElement const back = parseOk(text);
        EXPECT_TRUE(sameElement(back, e)) << text;
        EXPECT_EQ(back.extend_max_range, extend) << text;
        EXPECT_EQ(serializeHudElement(back), text);
    }
}

TEST(ExtendMaxRangeTest, OnlyTheGrenadeAndMortarShaftsOfTheDefaultsExtend) {
    CrosshairSet const set = defaultCrosshairSet();
    ASSERT_TRUE(set.errors.empty());
    int extending = 0;
    for (HudElement const& e : set.elements) {
        bool const shaft = e.name == "grenade_shaft" || e.name == "mortar_shaft";
        EXPECT_EQ(e.extend_max_range, shaft) << e.name;
        if (e.extend_max_range) ++extending;
    }
    EXPECT_EQ(extending, 2);
}

}  // namespace
}  // namespace unbound::render
