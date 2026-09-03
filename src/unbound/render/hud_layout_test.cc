#include "src/unbound/render/hud_layout.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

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
           a.keys == b.keys && a.text == b.text && a.stat == b.stat;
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

TEST(ParseHudElementTest, UnknownAnchorErrors) { parseErr("type=fps anchor=middle offset=0,0"); }

TEST(ParseHudElementTest, MalformedColourErrors) {
    parseErr(R"(type=text anchor=top-left offset=0,0 text=hi color=#12345)");
}

TEST(ParseHudElementTest, MalformedOffsetErrors) {
    parseErr("type=fps anchor=top-left offset=1,2,3");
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

// -- serializeHudElement ------------------------------------------------------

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

TEST(SerializeHudElementTest, OmitsColourTokensAtDefaultIncludesWhenSet) {
    HudElement const default_colour = parseOk("type=text anchor=top-left offset=0,0 text=hi");
    EXPECT_EQ(serializeHudElement(default_colour).find("color="), std::string::npos);

    HudElement const custom_colour =
        parseOk(R"(type=text anchor=top-left offset=0,0 text=hi color=#112233)");
    EXPECT_NE(serializeHudElement(custom_colour).find("color="), std::string::npos);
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

TEST(DefaultHudLinesTest, ContainsExactlyOneOfEachSingletonElementAndFourCenterLines) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    int weapons = 0, panel = 0, bar = 0, chat = 0, fps = 0, ping = 0, center_lines = 0;
    for (HudElement const& e : layout.elements) {
        switch (e.type) {
            case HudElementType::k_weapons:
                ++weapons;
                break;
            case HudElementType::k_panel:
                ++panel;
                break;
            case HudElementType::k_bar:
                ++bar;
                break;
            case HudElementType::k_chat:
                ++chat;
                break;
            case HudElementType::k_fps:
                ++fps;
                break;
            case HudElementType::k_ping:
                ++ping;
                break;
            case HudElementType::k_line:
                if (e.anchor == HudAnchor::k_center) ++center_lines;
                break;
            default:
                break;
        }
    }
    EXPECT_EQ(weapons, 1);
    EXPECT_EQ(panel, 1);
    EXPECT_EQ(bar, 4);
    EXPECT_EQ(chat, 1);
    EXPECT_EQ(fps, 1);
    EXPECT_EQ(ping, 1);
    EXPECT_EQ(center_lines, 4);
}

// Smoke: every default element resolves to a finite rect at two different viewports -- the
// fallback shape the plan's test contract asks for when there is no headless-ImGui harness to
// drive drawHudLayout end to end.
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

}  // namespace
}  // namespace unbound::render
