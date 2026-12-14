/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/spectator_hud_geometry.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"

// spectator_hud_geometry.hpp's own Doxygen: the monospace cells, the speed and clock texts, the
// player-list row layout, the timeline/transport/speed-dial rectangles, the team filter and
// spectatorHudHit's click routing.
namespace unbound::render {
namespace {

constexpr float k_eps = 1e-3f;

bool inside(HudRect const& inner, HudRect const& outer) {
    return inner.x >= outer.x - k_eps && inner.y >= outer.y - k_eps &&
           inner.x + inner.w <= outer.x + outer.w + k_eps &&
           inner.y + inner.h <= outer.y + outer.h + k_eps;
}

bool overlaps(HudRect const& a, HudRect const& b) {
    return a.x < b.x + b.w - k_eps && b.x < a.x + a.w - k_eps && a.y < b.y + b.h - k_eps &&
           b.y < a.y + a.h - k_eps;
}

float centreX(HudRect const& r) { return r.x + r.w / 2.0f; }
float centreY(HudRect const& r) { return r.y + r.h / 2.0f; }

HudElement parseOk(std::string const& line) {
    std::variant<HudElement, HudParseError> result = parseHudElement(line, 0);
    if (!std::holds_alternative<HudElement>(result)) {
        ADD_FAILURE() << "expected a clean parse for: " << line << " ("
                      << std::get<HudParseError>(result).message << ")";
        return HudElement{};
    }
    return std::get<HudElement>(result);
}

SpectatorRow row(std::uint64_t id, std::uint8_t team) {
    SpectatorRow r;
    r.agent_id = id;
    r.team = team;
    r.name = "p" + std::to_string(id);
    return r;
}

// -- monospaceCellXs ------------------------------------------------------------------

TEST(MonospaceCellXsTest, ZeroCellsIsEmpty) {
    EXPECT_TRUE(monospaceCellXs(10.0f, 7.0f, 0).empty());
}

TEST(MonospaceCellXsTest, CountCellsEquallySpacedStartingAtX) {
    float const cell_w = monospaceCellWidth(18.0f);
    std::vector<float> const xs = monospaceCellXs(40.0f, cell_w, 5);
    ASSERT_EQ(xs.size(), 5u);
    EXPECT_FLOAT_EQ(xs[0], 40.0f);
    for (std::size_t i = 1; i < xs.size(); ++i) EXPECT_NEAR(xs[i] - xs[i - 1], cell_w, k_eps);
}

TEST(MonospaceCellWidthTest, GrowsWithTheFont) {
    EXPECT_GT(monospaceCellWidth(20.0f), monospaceCellWidth(10.0f));
    EXPECT_GT(monospaceCellWidth(10.0f), 0.0f);
}

// -- spectatorSpeedText / playbackClockText -------------------------------------------------

TEST(SpectatorSpeedTextTest, AlwaysThreeCharactersRightAligned) {
    for (double mm_s : {0.0, 500.0, 12'000.0, 80'000.0, 1e9}) {
        EXPECT_EQ(spectatorSpeedText(mm_s, SpeedUnit::k_kmh).size(), k_speed_cells) << mm_s;
    }
    EXPECT_EQ(spectatorSpeedText(0.0, SpeedUnit::k_kmh), "  0");
}

TEST(SpectatorSpeedTextTest, RoundsTheConvertedSpeedAndClampsAt999AndZero) {
    double const mm_s = 12'345.0;
    long const expected = std::lround(speedInUnit(mm_s, SpeedUnit::k_ms));
    std::string const text = spectatorSpeedText(mm_s, SpeedUnit::k_ms);
    EXPECT_EQ(std::stol(text), expected) << text;
    EXPECT_EQ(spectatorSpeedText(1e12, SpeedUnit::k_kmh), "999");
    EXPECT_EQ(spectatorSpeedText(-5000.0, SpeedUnit::k_kmh), "  0");
}

TEST(PlaybackClockTextTest, MinutesUnpaddedSecondsTwoDigitsRoundedDown) {
    std::int64_t const s = 1'000'000'000;
    EXPECT_EQ(playbackClockText(0), "0:00");
    EXPECT_EQ(playbackClockText(5 * s + s / 2), "0:05");
    EXPECT_EQ(playbackClockText(61 * s), "1:01");
    EXPECT_EQ(playbackClockText(12 * 60 * s + 59 * s + s - 1), "12:59");
}

TEST(PlaybackClockTextTest, NegativeIsZero) {
    EXPECT_EQ(playbackClockText(-3'000'000'000), "0:00");
}

// -- playerListRows ---------------------------------------------------------------------

TEST(PlayerListRowsTest, RowsAreConsecutiveEqualHeightFullWidthAndInsideTheRect) {
    HudRect const rect{100.0f, 50.0f, 380.0f, 400.0f};
    std::vector<RowLayout> const rows = playerListRows(rect, 18.0f, 4);
    ASSERT_EQ(rows.size(), 4u);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        EXPECT_TRUE(inside(rows[i].row, rect)) << i;
        EXPECT_FLOAT_EQ(rows[i].row.x, rect.x);
        EXPECT_FLOAT_EQ(rows[i].row.w, rect.w);
        EXPECT_NEAR(rows[i].row.h, rows[0].row.h, k_eps);
        if (i > 0) EXPECT_NEAR(rows[i].row.y, rows[i - 1].row.y + rows[i - 1].row.h, k_eps);
    }
    EXPECT_GT(rows[0].row.y, rect.y) << "a title band sits above the first row";
}

TEST(PlayerListRowsTest, CountIsCappedByTheHeight) {
    HudRect const rect{0.0f, 0.0f, 380.0f, 120.0f};
    std::vector<RowLayout> const rows = playerListRows(rect, 18.0f, 50);
    EXPECT_LT(rows.size(), 50u);
    EXPECT_FALSE(rows.empty());
    for (RowLayout const& r : rows) EXPECT_TRUE(inside(r.row, rect));
    // One more row would not fit.
    float const row_h = rows.front().row.h;
    EXPECT_GT(rows.back().row.y + 2.0f * row_h, rect.y + rect.h + k_eps);
}

TEST(PlayerListRowsTest, FewerRowsRequestedThanFitGivesExactlyThose) {
    EXPECT_EQ(playerListRows(HudRect{0, 0, 380, 600}, 18.0f, 3).size(), 3u);
    EXPECT_TRUE(playerListRows(HudRect{0, 0, 380, 600}, 18.0f, 0).empty());
}

TEST(PlayerListRowsTest, PartsDoNotOverlapAndLieInsideTheRowInOrder) {
    HudRect const rect{20.0f, 30.0f, 380.0f, 240.0f};
    std::vector<RowLayout> const rows = playerListRows(rect, 18.0f, 3);
    ASSERT_FALSE(rows.empty());
    for (RowLayout const& r : rows) {
        std::array<HudRect, 5> const horizontal = {r.suit, r.name, r.health, r.weapon, r.speed};
        for (HudRect const& part :
             {r.suit, r.name, r.health, r.shield, r.energy, r.weapon, r.speed, r.status}) {
            EXPECT_TRUE(inside(part, r.row));
        }
        for (std::size_t i = 0; i < horizontal.size(); ++i) {
            EXPECT_LE(horizontal[i].x + horizontal[i].w,
                      (i + 1 < horizontal.size() ? horizontal[i + 1].x : r.status.x) + k_eps);
        }
        std::array<HudRect, 8> const all = {r.suit,   r.name,   r.health, r.shield,
                                            r.energy, r.weapon, r.speed,  r.status};
        for (std::size_t i = 0; i < all.size(); ++i) {
            for (std::size_t j = i + 1; j < all.size(); ++j) {
                EXPECT_FALSE(overlaps(all[i], all[j])) << i << " vs " << j;
            }
        }
        // Bars stack top to bottom.
        EXPECT_LE(r.health.y + r.health.h, r.shield.y + k_eps);
        EXPECT_LE(r.shield.y + r.shield.h, r.energy.y + k_eps);
        EXPECT_NEAR(r.status.x + r.status.w, r.row.x + r.row.w, k_eps);
    }
}

TEST(PlayerListRowsTest, WeaponAndSpeedFitTheirMonospaceCells) {
    float const font = 18.0f;
    std::vector<RowLayout> const rows = playerListRows(HudRect{0, 0, 380, 240}, font, 1);
    ASSERT_EQ(rows.size(), 1u);
    float const cell = monospaceCellWidth(font);
    EXPECT_GE(rows[0].weapon.w + k_eps, static_cast<float>(k_weapon_badge_cells) * cell);
    EXPECT_GE(rows[0].speed.w + k_eps, static_cast<float>(k_speed_cells) * cell);
}

TEST(PlayerListRowsTest, TooNarrowARowGivesTheNameZeroWidth) {
    std::vector<RowLayout> const rows = playerListRows(HudRect{0, 0, 20, 240}, 18.0f, 1);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_FLOAT_EQ(rows[0].name.w, 0.0f);
}

TEST(PlayerListRowsTest, NonPositiveFontGivesNoRows) {
    EXPECT_TRUE(playerListRows(HudRect{0, 0, 380, 600}, 0.0f, 3).empty());
    EXPECT_TRUE(playerListRows(HudRect{0, 0, 380, 600}, -4.0f, 3).empty());
}

TEST(PlayerListRowsTest, BadgeAndSpeedAreSeparatedByAtLeastOneMonospaceCell) {
    for (float font : {10.0f, 18.0f, 30.0f}) {
        std::vector<RowLayout> const rows = playerListRows(HudRect{0, 0, 600, 400}, font, 1);
        ASSERT_EQ(rows.size(), 1u) << font;
        float const gap = rows[0].speed.x - (rows[0].weapon.x + rows[0].weapon.w);
        EXPECT_GE(gap + k_eps, monospaceCellWidth(font)) << font;
    }
}

// -- playerListCapacity ---------------------------------------------------------------

TEST(PlayerListCapacityTest, EqualsTheRowsLaidOutWhenAtLeastThatManyAreRequested) {
    for (float h : {60.0f, 120.0f, 300.0f, 1000.0f}) {
        HudRect const rect{5.0f, 7.0f, 380.0f, h};
        std::size_t const cap = playerListCapacity(rect, 18.0f);
        EXPECT_EQ(playerListRows(rect, 18.0f, cap).size(), cap) << h;
        EXPECT_EQ(playerListRows(rect, 18.0f, cap + 5).size(), cap) << h;
        EXPECT_EQ(playerListRows(rect, 18.0f, 100).size(), cap) << h;
    }
}

TEST(PlayerListCapacityTest, TitleBandTakesOneRowAndRoomForLessThanTwoIsZero) {
    float const font = 18.0f;
    float const row_h = font * k_player_row_height_em;
    EXPECT_EQ(playerListCapacity(HudRect{0, 0, 380, 2.0f * row_h - 0.5f}, font), 0u);
    EXPECT_EQ(playerListCapacity(HudRect{0, 0, 380, 2.0f * row_h + 0.5f}, font), 1u);
    EXPECT_EQ(playerListCapacity(HudRect{0, 0, 380, 5.5f * row_h}, font), 4u);
    EXPECT_EQ(playerListCapacity(HudRect{0, 0, 380, 0.0f}, font), 0u);
}

TEST(PlayerListCapacityTest, NonPositiveFontIsZero) {
    EXPECT_EQ(playerListCapacity(HudRect{0, 0, 380, 600}, 0.0f), 0u);
    EXPECT_EQ(playerListCapacity(HudRect{0, 0, 380, 600}, -1.0f), 0u);
}

TEST(PlayerListCapacityTest, GrowsWithHeight) {
    std::size_t prev = 0;
    for (float h = 0.0f; h < 800.0f; h += 13.0f) {
        std::size_t const cap = playerListCapacity(HudRect{0, 0, 380, h}, 18.0f);
        EXPECT_GE(cap, prev) << h;
        prev = cap;
    }
    EXPECT_GT(prev, 0u);
}

// -- timelineLayout ----------------------------------------------------------------

TEST(TimelineLayoutTest, HandleAtTheBarEndsForZeroAndOneAndClamps) {
    HudRect const rect{100.0f, 600.0f, 800.0f, 30.0f};
    TimelineLayout const zero = timelineLayout(rect, 0.0);
    TimelineLayout const one = timelineLayout(rect, 1.0);
    EXPECT_FLOAT_EQ(zero.handle_x, zero.bar.x);
    EXPECT_FLOAT_EQ(one.handle_x, one.bar.x + one.bar.w);
    EXPECT_FLOAT_EQ(timelineLayout(rect, -2.0).handle_x, zero.handle_x);
    EXPECT_FLOAT_EQ(timelineLayout(rect, 7.0).handle_x, one.handle_x);
    EXPECT_FLOAT_EQ(timelineLayout(rect, std::numeric_limits<double>::quiet_NaN()).handle_x,
                    zero.handle_x);
    EXPECT_TRUE(inside(zero.bar, rect));
    EXPECT_FLOAT_EQ(zero.bar.w, rect.w);
}

TEST(TimelineLayoutTest, FractionAtInvertsTheHandleAndClamps) {
    HudRect const rect{100.0f, 600.0f, 800.0f, 30.0f};
    TimelineLayout const t = timelineLayout(rect, 0.25);
    EXPECT_NEAR(t.fractionAt(t.handle_x), 0.25, 1e-5);
    EXPECT_DOUBLE_EQ(t.fractionAt(rect.x - 50.0f), 0.0);
    EXPECT_DOUBLE_EQ(t.fractionAt(rect.x + rect.w + 50.0f), 1.0);
    TimelineLayout const flat = timelineLayout(HudRect{0, 0, 0, 10}, 0.5);
    EXPECT_DOUBLE_EQ(flat.fractionAt(3.0f), 0.0);
}

// -- transportButtons / speedDialParts --------------------------------------------------

TEST(TransportButtonsTest, FiveEqualAdjacentSquaresCentredInOrder) {
    for (HudRect const& rect : {HudRect{10, 20, 240, 36}, HudRect{0, 0, 100, 80}}) {
        std::array<HudRect, 5> const b = transportButtons(rect);
        for (std::size_t i = 0; i < b.size(); ++i) {
            EXPECT_NEAR(b[i].w, b[i].h, k_eps);
            EXPECT_NEAR(b[i].w, b[0].w, k_eps);
            EXPECT_TRUE(inside(b[i], rect)) << i;
            if (i > 0) EXPECT_NEAR(b[i].x, b[i - 1].x + b[i - 1].w, k_eps);
        }
        EXPECT_NEAR(centreX(b[2]), centreX(rect), k_eps);
        EXPECT_NEAR(centreY(b[2]), centreY(rect), k_eps);
    }
}

TEST(SpeedDialPartsTest, SquaresAtTheEndsLabelBetween) {
    HudRect const rect{50, 60, 150, 32};
    std::array<HudRect, 3> const p = speedDialParts(rect);
    EXPECT_FLOAT_EQ(p[0].x, rect.x);
    EXPECT_FLOAT_EQ(p[0].w, rect.h);
    EXPECT_FLOAT_EQ(p[2].w, rect.h);
    EXPECT_NEAR(p[2].x + p[2].w, rect.x + rect.w, k_eps);
    EXPECT_NEAR(p[1].x, p[0].x + p[0].w, k_eps);
    EXPECT_NEAR(p[1].x + p[1].w, p[2].x, k_eps);
    for (HudRect const& part : p) EXPECT_FLOAT_EQ(part.h, rect.h);
    EXPECT_GE(speedDialParts(HudRect{0, 0, 10, 32})[1].w, 0.0f);
}

// -- rowsForTeam ------------------------------------------------------------------

TEST(RowsForTeamTest, TeamZeroKeepsEveryRowOtherTeamsFilterInOrder) {
    std::vector<SpectatorRow> const rows = {row(1, 1), row(2, 2), row(3, 1), row(4, 2)};
    EXPECT_EQ(rowsForTeam(rows, 0).size(), 4u);
    std::vector<SpectatorRow> const one = rowsForTeam(rows, 1);
    ASSERT_EQ(one.size(), 2u);
    EXPECT_EQ(one[0].agent_id, 1u);
    EXPECT_EQ(one[1].agent_id, 3u);
    EXPECT_TRUE(rowsForTeam(rows, 3).empty());
}

// -- shownListRows ------------------------------------------------------------------

std::vector<std::uint64_t> ids(std::vector<SpectatorRow> const& rows) {
    std::vector<std::uint64_t> out;
    for (SpectatorRow const& r : rows) out.push_back(r.agent_id);
    return out;
}

TEST(ShownListRowsTest, WhenTheTeamFitsItIsRowsForTeam) {
    std::vector<SpectatorRow> const rows = {row(1, 1), row(2, 2), row(3, 1), row(4, 2)};
    EXPECT_EQ(ids(shownListRows(rows, 1, 2)), ids(rowsForTeam(rows, 1)));
    EXPECT_EQ(ids(shownListRows(rows, 1, 10)), ids(rowsForTeam(rows, 1)));
    EXPECT_EQ(ids(shownListRows(rows, 0, 4)), ids(rows));
}

TEST(ShownListRowsTest, OverflowKeepsTheFirstCapacityRowsInOrder) {
    std::vector<SpectatorRow> const rows = {row(1, 2), row(2, 1), row(3, 2), row(4, 2), row(5, 2)};
    EXPECT_EQ(ids(shownListRows(rows, 2, 2)), (std::vector<std::uint64_t>{1, 3}));
    EXPECT_EQ(ids(shownListRows(rows, 0, 3)), (std::vector<std::uint64_t>{1, 2, 3}));
}

TEST(ShownListRowsTest, CutOffFollowedRowReplacesTheLastShownRow) {
    std::vector<SpectatorRow> rows = {row(1, 1), row(2, 1), row(3, 1), row(4, 1), row(5, 1)};
    rows[3].followed = true;
    EXPECT_EQ(ids(shownListRows(rows, 1, 3)), (std::vector<std::uint64_t>{1, 2, 4}));
    EXPECT_EQ(ids(shownListRows(rows, 1, 1)), (std::vector<std::uint64_t>{4}));
}

TEST(ShownListRowsTest, VisibleFollowedRowChangesNothing) {
    std::vector<SpectatorRow> rows = {row(1, 1), row(2, 1), row(3, 1), row(4, 1)};
    rows[1].followed = true;
    EXPECT_EQ(ids(shownListRows(rows, 1, 2)), (std::vector<std::uint64_t>{1, 2}));
}

TEST(ShownListRowsTest, OnlyTheFirstFollowedRowIsKept) {
    std::vector<SpectatorRow> rows = {row(1, 1), row(2, 1), row(3, 1), row(4, 1), row(5, 1)};
    rows[3].followed = true;
    rows[4].followed = true;
    EXPECT_EQ(ids(shownListRows(rows, 1, 2)), (std::vector<std::uint64_t>{1, 4}));
}

TEST(ShownListRowsTest, FollowedRowOfAnotherTeamIsNotPulledIn) {
    std::vector<SpectatorRow> rows = {row(1, 1), row(2, 1), row(3, 1), row(9, 2)};
    rows[3].followed = true;
    EXPECT_EQ(ids(shownListRows(rows, 1, 2)), (std::vector<std::uint64_t>{1, 2}));
}

TEST(ShownListRowsTest, ZeroCapacityIsEmpty) {
    std::vector<SpectatorRow> rows = {row(1, 1), row(2, 1)};
    rows[1].followed = true;
    EXPECT_TRUE(shownListRows(rows, 1, 0).empty());
    EXPECT_TRUE(shownListRows({}, 0, 0).empty());
}

// -- spectatorHudHit ---------------------------------------------------------------

constexpr int k_w = 1920;
constexpr int k_h = 1080;

struct HitFixture {
    std::vector<SpectatorRow> rows = {row(10, 1), row(20, 2), row(11, 1), row(21, 2)};
    PlaybackView playback;
    HudState state;
    HudLayout layout;

    HitFixture() {
        playback.active = true;
        playback.start_ns = 1'000'000'000;
        playback.end_ns = 101'000'000'000;
        playback.position_ns = 5'000'000'000;
        state.spectator_rows = &rows;
        state.playback = &playback;
        layout.elements = {
            parseOk("type=player_list anchor=left pivot=left offset=12,0 size=380,300 team=2"),
            parseOk("type=timeline anchor=bottom offset=0,-12 size=900,28"),
            parseOk("type=transport anchor=bottom offset=0,-58 size=240,36"),
            parseOk("type=speed_dial anchor=bottom offset=300,-58 size=150,32"),
            parseOk("type=panel anchor=center offset=0,0 size=100,100"),
        };
    }

    HudRect rect(std::size_t i) const {
        return resolveHudRect(layout.elements[i], k_w, k_h, 0.0f, 0.0f);
    }

    std::optional<SpectatorHudAction> hit(float x, float y) const {
        return spectatorHudHit(layout, state, k_w, k_h, x, y);
    }
};

TEST(SpectatorHudHitTest, ARowCentreFollowsThatRowsAgentRespectingTheTeamFilter) {
    HitFixture f;
    HudElement const& list = f.layout.elements[0];
    std::vector<RowLayout> const laid =
        playerListRows(f.rect(0), list.font_px, rowsForTeam(f.rows, 2).size());
    ASSERT_EQ(laid.size(), 2u);
    std::array<std::uint64_t, 2> const expected = {20, 21};
    for (std::size_t i = 0; i < laid.size(); ++i) {
        auto const action = f.hit(centreX(laid[i].row), centreY(laid[i].row));
        ASSERT_TRUE(action.has_value()) << i;
        EXPECT_EQ(action->kind, SpectatorHudActionKind::k_follow);
        EXPECT_EQ(action->agent_id, expected[i]);
        EXPECT_EQ(action->element_index, 0u);
    }
}

TEST(SpectatorHudHitTest, TitleBandAndEmptySpaceBelowTheRowsDoNotHit) {
    HitFixture f;
    HudRect const r = f.rect(0);
    std::vector<RowLayout> const laid = playerListRows(r, f.layout.elements[0].font_px, 2);
    ASSERT_EQ(laid.size(), 2u);
    EXPECT_FALSE(f.hit(centreX(r), (r.y + laid[0].row.y) / 2.0f).has_value());
    EXPECT_FALSE(f.hit(centreX(r), r.y + r.h - 1.0f).has_value());
}

TEST(SpectatorHudHitTest, OverflowingListHitsTheShownRowsSoTheFollowedPlayerIsClickable) {
    HitFixture f;
    HudElement const& list = f.layout.elements[0];
    std::size_t const cap = playerListCapacity(f.rect(0), list.font_px);
    ASSERT_GE(cap, 2u);
    f.rows.clear();
    for (std::uint64_t i = 0; i < cap + 3; ++i) f.rows.push_back(row(100 + i, 2));
    f.rows.back().followed = true;
    std::vector<SpectatorRow> const shown = shownListRows(f.rows, 2, cap);
    ASSERT_EQ(shown.size(), cap);
    std::vector<RowLayout> const laid = playerListRows(f.rect(0), list.font_px, shown.size());
    ASSERT_EQ(laid.size(), cap);
    for (std::size_t i = 0; i < laid.size(); ++i) {
        auto const action = f.hit(centreX(laid[i].row), centreY(laid[i].row));
        ASSERT_TRUE(action.has_value()) << i;
        EXPECT_EQ(action->agent_id, shown[i].agent_id) << i;
    }
    auto const last = f.hit(centreX(laid.back().row), centreY(laid.back().row));
    ASSERT_TRUE(last.has_value());
    EXPECT_EQ(last->agent_id, f.rows.back().agent_id);
}

TEST(TimelineSeekNsTest, EndBeforeStartRunsBackwardsWithinEndAndStart) {
    HitFixture f;
    f.playback.start_ns = 50'000'000'000;
    f.playback.end_ns = 10'000'000'000;
    HudRect const r = f.rect(1);
    HudElement const& e = f.layout.elements[1];
    EXPECT_EQ(timelineSeekNs(e, f.playback, k_w, k_h, r.x - 100.0f), f.playback.start_ns);
    EXPECT_EQ(timelineSeekNs(e, f.playback, k_w, k_h, r.x + r.w + 100.0f), f.playback.end_ns);
    std::int64_t prev = f.playback.start_ns;
    for (int i = 1; i <= 10; ++i) {
        std::int64_t const ns =
            timelineSeekNs(e, f.playback, k_w, k_h, r.x + r.w * static_cast<float>(i) / 10.0f);
        EXPECT_LE(ns, prev) << i;
        EXPECT_GE(ns, f.playback.end_ns) << i;
        EXPECT_LE(ns, f.playback.start_ns) << i;
        prev = ns;
    }
}

TEST(SpectatorHudHitTest, NullRowsMakeThePlayerListNeverHit) {
    HitFixture f;
    std::vector<RowLayout> const laid = playerListRows(f.rect(0), f.layout.elements[0].font_px, 2);
    f.state.spectator_rows = nullptr;
    EXPECT_FALSE(f.hit(centreX(laid[0].row), centreY(laid[0].row)).has_value());
}

TEST(SpectatorHudHitTest, TimelineAtStartMiddleEndSeeksToStartMidpointEnd) {
    HitFixture f;
    TimelineLayout const t = timelineLayout(f.rect(1), 0.0);
    float const y = centreY(f.rect(1));
    auto const start = f.hit(t.bar.x, y);
    auto const mid = f.hit(t.bar.x + t.bar.w / 2.0f, y);
    auto const end = f.hit(t.bar.x + t.bar.w - 0.001f, y);
    ASSERT_TRUE(start && mid && end);
    for (auto const& a : {*start, *mid, *end}) {
        EXPECT_EQ(a.kind, SpectatorHudActionKind::k_seek);
        EXPECT_EQ(a.element_index, 1u);
    }
    auto const formula = [&](float x) {
        return f.playback.start_ns +
               std::llround(t.fractionAt(x) *
                            static_cast<double>(f.playback.end_ns - f.playback.start_ns));
    };
    EXPECT_EQ(start->ns, f.playback.start_ns);
    EXPECT_EQ(mid->ns, formula(t.bar.x + t.bar.w / 2.0f));
    EXPECT_EQ(end->ns, formula(t.bar.x + t.bar.w - 0.001f));
    EXPECT_LT(start->ns, mid->ns);
    EXPECT_LT(mid->ns, end->ns);
    EXPECT_LE(end->ns, f.playback.end_ns);
    EXPECT_EQ(mid->ns,
              timelineSeekNs(f.layout.elements[1], f.playback, k_w, k_h, t.bar.x + t.bar.w / 2.0f));
}

TEST(TimelineSeekNsTest, ClampsOutsideTheRectToStartAndEnd) {
    HitFixture f;
    HudRect const r = f.rect(1);
    EXPECT_EQ(timelineSeekNs(f.layout.elements[1], f.playback, k_w, k_h, r.x - 100.0f),
              f.playback.start_ns);
    EXPECT_EQ(timelineSeekNs(f.layout.elements[1], f.playback, k_w, k_h, r.x + r.w + 100.0f),
              f.playback.end_ns);
}

TEST(SpectatorHudHitTest, EachTransportButtonJumpsOrTogglesPause) {
    HitFixture f;
    std::array<HudRect, 5> const b = transportButtons(f.rect(2));
    for (std::size_t i = 0; i < b.size(); ++i) {
        auto const a = f.hit(centreX(b[i]), centreY(b[i]));
        ASSERT_TRUE(a.has_value()) << i;
        EXPECT_EQ(a->element_index, 2u);
        if (i == 2) {
            EXPECT_EQ(a->kind, SpectatorHudActionKind::k_toggle_pause);
        } else {
            EXPECT_EQ(a->kind, SpectatorHudActionKind::k_jump_by) << i;
            EXPECT_EQ(a->ns, k_transport_jump_ns[i]) << i;
        }
    }
    EXPECT_LT(k_transport_jump_ns[0], k_transport_jump_ns[1]);
    EXPECT_LT(k_transport_jump_ns[1], 0);
    EXPECT_EQ(k_transport_jump_ns[3], -k_transport_jump_ns[1]);
    EXPECT_EQ(k_transport_jump_ns[4], -k_transport_jump_ns[0]);
}

TEST(SpectatorHudHitTest, SpeedDialMinusLabelPlus) {
    HitFixture f;
    std::array<HudRect, 3> const p = speedDialLayout(f.rect(3)).buttons;
    std::array<SpectatorHudActionKind, 3> const expected = {SpectatorHudActionKind::k_slower,
                                                            SpectatorHudActionKind::k_reset_speed,
                                                            SpectatorHudActionKind::k_faster};
    for (std::size_t i = 0; i < p.size(); ++i) {
        auto const a = f.hit(centreX(p[i]), centreY(p[i]));
        ASSERT_TRUE(a.has_value()) << i;
        EXPECT_EQ(a->kind, expected[i]) << i;
        EXPECT_EQ(a->element_index, 3u);
    }
}

TEST(SpectatorHudHitTest, SpeedDialBarSetsTheSpeedAtTheFractionUnderThePress) {
    HitFixture f;
    SpeedDialLayout const dial = speedDialLayout(f.rect(3));
    // Interior points: the header does not say whether the bar's edges belong to it.
    for (double const fraction : {0.01, 0.25, 0.5, 0.99}) {
        float const x = dial.handleX(fraction);
        auto const a = f.hit(x, centreY(dial.bar));
        ASSERT_TRUE(a.has_value()) << fraction;
        EXPECT_EQ(a->kind, SpectatorHudActionKind::k_set_speed) << fraction;
        EXPECT_NEAR(a->fraction, dial.fractionAt(x), 1e-9) << fraction;
        EXPECT_NEAR(a->fraction, fraction, 1e-4) << fraction;
        EXPECT_EQ(a->element_index, 3u);
    }
}

// -- speedDialLayout / speedBarFraction ----------------------------------------------------

TEST(SpeedDialLayoutTest, ButtonRowOnTopBarBelowSpanningTheRect) {
    HudRect const rect{50, 60, 150, 40};
    SpeedDialLayout const l = speedDialLayout(rect);
    HudRect const row{rect.x, rect.y, rect.w, rect.h * k_speed_dial_row_share};
    std::array<HudRect, 3> const expected = speedDialParts(row);
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_FLOAT_EQ(l.buttons[i].x, expected[i].x) << i;
        EXPECT_FLOAT_EQ(l.buttons[i].y, expected[i].y) << i;
        EXPECT_FLOAT_EQ(l.buttons[i].w, expected[i].w) << i;
        EXPECT_FLOAT_EQ(l.buttons[i].h, expected[i].h) << i;
        EXPECT_TRUE(inside(l.buttons[i], rect)) << i;
        EXPECT_FALSE(overlaps(l.buttons[i], l.bar)) << i;
    }
    EXPECT_FLOAT_EQ(l.bar.x, rect.x);
    EXPECT_FLOAT_EQ(l.bar.w, rect.w);
    EXPECT_FLOAT_EQ(l.bar.y, rect.y + row.h);
    EXPECT_NEAR(l.bar.y + l.bar.h, rect.y + rect.h, k_eps);
    EXPECT_GT(k_speed_dial_row_share, 0.0f);
    EXPECT_LT(k_speed_dial_row_share, 1.0f);
}

TEST(SpeedDialLayoutTest, HandleAtTheBarEndsClampsAndNaNIsZero) {
    SpeedDialLayout const l = speedDialLayout(HudRect{100, 600, 300, 40});
    EXPECT_FLOAT_EQ(l.handleX(0.0), l.bar.x);
    EXPECT_FLOAT_EQ(l.handleX(1.0), l.bar.x + l.bar.w);
    EXPECT_FLOAT_EQ(l.handleX(0.5), l.bar.x + (0.5f * l.bar.w));
    EXPECT_FLOAT_EQ(l.handleX(-2.0), l.bar.x);
    EXPECT_FLOAT_EQ(l.handleX(9.0), l.bar.x + l.bar.w);
    EXPECT_FLOAT_EQ(l.handleX(std::numeric_limits<double>::quiet_NaN()), l.bar.x);
}

TEST(SpeedDialLayoutTest, FractionAtInvertsTheHandleClampsAndAFlatBarIsZero) {
    SpeedDialLayout const l = speedDialLayout(HudRect{100, 600, 300, 40});
    EXPECT_NEAR(l.fractionAt(l.handleX(0.3)), 0.3, 1e-5);
    EXPECT_DOUBLE_EQ(l.fractionAt(l.bar.x - 40.0f), 0.0);
    EXPECT_DOUBLE_EQ(l.fractionAt(l.bar.x + l.bar.w + 40.0f), 1.0);
    SpeedDialLayout const flat = speedDialLayout(HudRect{0, 0, 0, 40});
    EXPECT_DOUBLE_EQ(flat.fractionAt(5.0f), 0.0);
}

TEST(SpeedBarFractionTest, IsTheLayoutsFractionAtXOfTheResolvedElementAtAnyY) {
    HitFixture f;
    HudElement const& dial = f.layout.elements[3];
    SpeedDialLayout const l = speedDialLayout(f.rect(3));
    for (float const x : {l.bar.x - 100.0f, l.bar.x, l.handleX(0.6), l.bar.x + l.bar.w + 100.0f}) {
        EXPECT_DOUBLE_EQ(speedBarFraction(dial, k_w, k_h, x), l.fractionAt(x)) << x;
    }
    // Not an element-type check: a timeline element resolves the same way.
    HudElement const& timeline = f.layout.elements[1];
    SpeedDialLayout const lt = speedDialLayout(f.rect(1));
    EXPECT_DOUBLE_EQ(speedBarFraction(timeline, k_w, k_h, lt.handleX(0.2)),
                     lt.fractionAt(lt.handleX(0.2)));
}

TEST(SpectatorHudHitTest, PlaybackAbsentOrInactiveDisablesPlaybackElementsNotRows) {
    for (bool absent : {true, false}) {
        HitFixture f;
        if (absent) {
            f.state.playback = nullptr;
        } else {
            f.playback.active = false;
        }
        EXPECT_FALSE(f.hit(centreX(f.rect(1)), centreY(f.rect(1))).has_value());
        std::array<HudRect, 5> const b = transportButtons(f.rect(2));
        EXPECT_FALSE(f.hit(centreX(b[2]), centreY(b[2])).has_value());
        SpeedDialLayout const dial = speedDialLayout(f.rect(3));
        EXPECT_FALSE(f.hit(centreX(dial.buttons[1]), centreY(dial.buttons[1])).has_value());
        EXPECT_FALSE(f.hit(centreX(dial.bar), centreY(dial.bar)).has_value());
        std::vector<RowLayout> const laid =
            playerListRows(f.rect(0), f.layout.elements[0].font_px, 2);
        auto const a = f.hit(centreX(laid[0].row), centreY(laid[0].row));
        ASSERT_TRUE(a.has_value());
        EXPECT_EQ(a->kind, SpectatorHudActionKind::k_follow);
    }
}

TEST(SpectatorHudHitTest, ADisabledElementIsNotHit) {
    HitFixture f;
    f.layout.elements[1].enabled = false;
    EXPECT_FALSE(f.hit(centreX(f.rect(1)), centreY(f.rect(1))).has_value());
}

TEST(SpectatorHudHitTest, OverlappingElementsTheLaterOneWins) {
    HitFixture f;
    // A timeline over the transport's exact rect, placed after it.
    f.layout.elements.push_back(parseOk("type=timeline anchor=bottom offset=0,-58 size=240,36"));
    std::array<HudRect, 5> const b = transportButtons(f.rect(2));
    auto const a = f.hit(centreX(b[0]), centreY(b[0]));
    ASSERT_TRUE(a.has_value());
    EXPECT_EQ(a->kind, SpectatorHudActionKind::k_seek);
    EXPECT_EQ(a->element_index, f.layout.elements.size() - 1);
}

TEST(SpectatorHudHitTest, OtherElementTypesNeitherHitNorBlock) {
    HitFixture f;
    HudRect const panel = f.rect(4);
    EXPECT_FALSE(f.hit(centreX(panel), centreY(panel)).has_value());
    // A later panel over the timeline does not block it.
    f.layout.elements.push_back(parseOk("type=panel anchor=bottom offset=0,-12 size=900,28"));
    auto const a = f.hit(centreX(f.rect(1)), centreY(f.rect(1)));
    ASSERT_TRUE(a.has_value());
    EXPECT_EQ(a->kind, SpectatorHudActionKind::k_seek);
}

TEST(SpectatorHudHitTest, OutsideEveryElementIsNullopt) {
    HitFixture f;
    EXPECT_FALSE(f.hit(k_w - 2.0f, 2.0f).has_value());
}

// -- timelineLabelOrigin ------------------------------------------------------------------

constexpr float k_disp_w = 1280.0f;
constexpr float k_disp_h = 720.0f;

TEST(TimelineLabelOriginTest, WithRoomAboveTheLabelSitsAboveTheRectByTheGap) {
    HudRect const rect{100.0f, 400.0f, 600.0f, 24.0f};
    HudPoint const p = timelineLabelOrigin(400.0f, 80.0f, 16.0f, rect, k_disp_w, k_disp_h);
    EXPECT_FLOAT_EQ(p.y, rect.y - k_timeline_label_gap_px - 16.0f);
    EXPECT_FLOAT_EQ(p.x, 400.0f - 40.0f);
}

TEST(TimelineLabelOriginTest, ARectAtTheTopPutsTheLabelBelowIt) {
    HudRect const rect{100.0f, 0.0f, 600.0f, 24.0f};
    HudPoint const p = timelineLabelOrigin(400.0f, 80.0f, 16.0f, rect, k_disp_w, k_disp_h);
    EXPECT_FLOAT_EQ(p.y, rect.y + rect.h + k_timeline_label_gap_px);
}

TEST(TimelineLabelOriginTest, ARectAtTheBottomKeepsTheLabelAbove) {
    HudRect const rect{100.0f, k_disp_h - 24.0f, 600.0f, 24.0f};
    HudPoint const p = timelineLabelOrigin(400.0f, 80.0f, 16.0f, rect, k_disp_w, k_disp_h);
    EXPECT_FLOAT_EQ(p.y, rect.y - k_timeline_label_gap_px - 16.0f);
    EXPECT_LT(p.y + 16.0f, rect.y);
}

TEST(TimelineLabelOriginTest, AboveIsChosenExactlyWhenItStartsAtOrBelowTheTopEdge) {
    float const h = 16.0f;
    float const fits_y = k_timeline_label_gap_px + h;  // above lands exactly on y = 0
    HudRect const at_edge{0.0f, fits_y, 100.0f, 24.0f};
    EXPECT_FLOAT_EQ(timelineLabelOrigin(50.0f, 20.0f, h, at_edge, k_disp_w, k_disp_h).y, 0.0f);
    HudRect const one_in{0.0f, fits_y + 1.0f, 100.0f, 24.0f};
    EXPECT_FLOAT_EQ(timelineLabelOrigin(50.0f, 20.0f, h, one_in, k_disp_w, k_disp_h).y, 1.0f);
    HudRect const one_out{0.0f, fits_y - 1.0f, 100.0f, 24.0f};
    EXPECT_FLOAT_EQ(timelineLabelOrigin(50.0f, 20.0f, h, one_out, k_disp_w, k_disp_h).y,
                    one_out.y + one_out.h + k_timeline_label_gap_px);
}

TEST(TimelineLabelOriginTest, ALabelWiderThanTheDisplayStartsAtZero) {
    HudRect const rect{0.0f, 400.0f, 600.0f, 24.0f};
    for (float const marker : {0.0f, 300.0f, k_disp_w}) {
        EXPECT_FLOAT_EQ(
            timelineLabelOrigin(marker, k_disp_w + 50.0f, 16.0f, rect, k_disp_w, k_disp_h).x, 0.0f)
            << marker;
    }
}

TEST(TimelineLabelOriginTest, MarkersAtTheDisplayEdgesKeepTheLabelInside) {
    HudRect const rect{0.0f, 400.0f, k_disp_w, 24.0f};
    float const w = 80.0f;
    EXPECT_FLOAT_EQ(timelineLabelOrigin(0.0f, w, 16.0f, rect, k_disp_w, k_disp_h).x, 0.0f);
    EXPECT_FLOAT_EQ(timelineLabelOrigin(k_disp_w, w, 16.0f, rect, k_disp_w, k_disp_h).x,
                    k_disp_w - w);
    // One pixel inside either clamp is unclamped.
    EXPECT_FLOAT_EQ(timelineLabelOrigin(w / 2.0f + 1.0f, w, 16.0f, rect, k_disp_w, k_disp_h).x,
                    1.0f);
    EXPECT_FLOAT_EQ(
        timelineLabelOrigin(k_disp_w - w / 2.0f - 1.0f, w, 16.0f, rect, k_disp_w, k_disp_h).x,
        k_disp_w - w - 1.0f);
    // One pixel outside is clamped.
    EXPECT_FLOAT_EQ(timelineLabelOrigin(w / 2.0f - 1.0f, w, 16.0f, rect, k_disp_w, k_disp_h).x,
                    0.0f);
    EXPECT_FLOAT_EQ(
        timelineLabelOrigin(k_disp_w - w / 2.0f + 1.0f, w, 16.0f, rect, k_disp_w, k_disp_h).x,
        k_disp_w - w);
}

TEST(TimelineLabelOriginTest, BelowIsClampedInsideTheDisplayBottom) {
    HudRect const rect{0.0f, 2.0f, 600.0f, k_disp_h};  // no room above, below runs off the bottom
    HudPoint const p = timelineLabelOrigin(300.0f, 80.0f, 16.0f, rect, k_disp_w, k_disp_h);
    EXPECT_FLOAT_EQ(p.y, k_disp_h - 16.0f);
}

TEST(TimelineLabelOriginTest, ALabelTallerThanTheDisplayStartsAtZero) {
    for (float const rect_y : {0.0f, 10.0f, 400.0f, k_disp_h - 24.0f}) {
        HudRect const rect{0.0f, rect_y, 600.0f, 24.0f};
        EXPECT_FLOAT_EQ(
            timelineLabelOrigin(300.0f, 80.0f, k_disp_h + 10.0f, rect, k_disp_w, k_disp_h).y, 0.0f)
            << rect_y;
    }
}

TEST(TimelineLabelOriginTest, AFittingLabelIsAlwaysInsideTheDisplay) {
    for (float const rect_y : {0.0f, 3.0f, 19.0f, 20.0f, 21.0f, 360.0f, k_disp_h - 24.0f}) {
        for (float const marker :
             {-50.0f, 0.0f, 1.0f, 640.0f, k_disp_w - 1.0f, k_disp_w, 2000.0f}) {
            HudRect const rect{0.0f, rect_y, k_disp_w, 24.0f};
            HudPoint const p = timelineLabelOrigin(marker, 120.0f, 16.0f, rect, k_disp_w, k_disp_h);
            EXPECT_TRUE(
                inside(HudRect{p.x, p.y, 120.0f, 16.0f}, HudRect{0.0f, 0.0f, k_disp_w, k_disp_h}))
                << rect_y << " " << marker;
        }
    }
}

// -- teamlessSpectatorLayout --------------------------------------------------------------

// The whole element as its serialized line: serializeHudElement round-trips every field a parse
// produces, so equal lines mean equal elements.
void expectSameElement(HudElement const& got, HudElement const& want, std::size_t i) {
    EXPECT_EQ(serializeHudElement(got), serializeHudElement(want)) << "element " << i;
}

// `want` with the fields the promotion changes set as the contract says.
HudElement promoted(HudElement want) {
    want.team = 0;
    want.team_bg = false;
    want.team_border = false;
    return want;
}

HudElement disabled(HudElement want) {
    want.enabled = false;
    return want;
}

HudLayout layoutOf(std::vector<std::string> const& lines) {
    HudLayout l;
    for (std::string const& line : lines) {
        l.elements.push_back(parseOk(line));
    }
    return l;
}

void expectElements(HudLayout const& got, std::vector<HudElement> const& want) {
    ASSERT_EQ(got.elements.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        expectSameElement(got.elements[i], want[i], i);
        EXPECT_EQ(got.elements[i].enabled, want[i].enabled) << i;
    }
}

TEST(TeamlessSpectatorLayoutTest, DefaultLikeLayoutPromotesTheLastListAndDisablesTheFirst) {
    HudLayout const in = layoutOf({
        "type=score name=score anchor=top offset=0,12 size=520,40",
        "type=player_list name=team1 anchor=left pivot=left offset=12,20 size=380,240 team=1 "
        "bg=#00000080 border=2 team_border=1 team_bg=1",
        "type=player_list name=team2 anchor=right pivot=right offset=-12,20 size=380,240 team=2 "
        "bg=#00000080 border=2 team_border=1 team_bg=1 font=20",
        "type=eventlog name=eventlog anchor=top-right offset=-12,60 size=420,180",
        "type=timeline anchor=bottom offset=0,-12 size=900,28",
    });
    HudLayout const out = teamlessSpectatorLayout(in);
    expectElements(out, {in.elements[0], disabled(in.elements[1]), promoted(in.elements[2]),
                         in.elements[3], in.elements[4]});
    HudElement const& list = out.elements[2];
    EXPECT_TRUE(list.enabled);
    EXPECT_EQ(list.team, 0);
    EXPECT_FALSE(list.team_bg);
    EXPECT_FALSE(list.team_border);
    EXPECT_EQ(list.name, "team2");
    EXPECT_EQ(list.anchor, in.elements[2].anchor);
    EXPECT_EQ(list.offset_x, in.elements[2].offset_x);
    EXPECT_EQ(list.width, in.elements[2].width);
    EXPECT_EQ(list.font_px, in.elements[2].font_px);
    EXPECT_EQ(list.bg, in.elements[2].bg);
    EXPECT_FALSE(out.elements[1].enabled);
}

TEST(TeamlessSpectatorLayoutTest, ASingleEnabledListIsPromoted) {
    HudLayout const in = layoutOf({
        "type=score anchor=top offset=0,12 size=520,40",
        "type=player_list anchor=left offset=12,20 size=380,240 team=1 team_bg=1 team_border=1",
    });
    expectElements(teamlessSpectatorLayout(in), {in.elements[0], promoted(in.elements[1])});
}

TEST(TeamlessSpectatorLayoutTest, ADisabledLastListLeavesTheEarlierEnabledOnePromoted) {
    HudLayout in = layoutOf({
        "type=player_list anchor=left offset=12,20 size=380,240 team=1 team_bg=1",
        "type=player_list anchor=right offset=-12,20 size=380,240 team=2 team_bg=1",
    });
    in.elements[1].enabled = false;
    HudLayout const out = teamlessSpectatorLayout(in);
    expectElements(out, {promoted(in.elements[0]), in.elements[1]});
    EXPECT_TRUE(out.elements[0].enabled);
    EXPECT_FALSE(out.elements[1].enabled);
}

TEST(TeamlessSpectatorLayoutTest, OfThreeListsOnlyTheLastIsPromoted) {
    HudLayout const in = layoutOf({
        "type=player_list anchor=left offset=12,20 size=380,240 team=1 team_border=1",
        "type=player_list anchor=center offset=0,20 size=380,240 team=2 team_border=1",
        "type=player_list anchor=right offset=-12,20 size=380,240 team=3 team_border=1",
    });
    expectElements(teamlessSpectatorLayout(in),
                   {disabled(in.elements[0]), disabled(in.elements[1]), promoted(in.elements[2])});
}

TEST(TeamlessSpectatorLayoutTest, NoListOrOnlyDisabledListsLeavesTheLayoutUnchanged) {
    HudLayout const none = layoutOf({
        "type=score anchor=top offset=0,12 size=520,40",
        "type=timeline anchor=bottom offset=0,-12 size=900,28",
    });
    expectElements(teamlessSpectatorLayout(none), none.elements);

    HudLayout off = layoutOf({
        "type=player_list anchor=left offset=12,20 size=380,240 team=1 team_bg=1",
        "type=player_list anchor=right offset=-12,20 size=380,240 team=2 team_bg=1",
    });
    off.elements[0].enabled = false;
    off.elements[1].enabled = false;
    expectElements(teamlessSpectatorLayout(off), off.elements);

    expectElements(teamlessSpectatorLayout(HudLayout{}), {});
}

TEST(TeamlessSpectatorLayoutTest, AListAlreadyOnTeamZeroIsPromotedLikeAnyOther) {
    HudLayout const in = layoutOf({
        "type=player_list anchor=left offset=12,20 size=380,240 team=1",
        "type=player_list anchor=right offset=-12,20 size=380,240 team=0 team_bg=1 team_border=1",
    });
    expectElements(teamlessSpectatorLayout(in),
                   {disabled(in.elements[0]), promoted(in.elements[1])});
}

TEST(TeamlessSpectatorLayoutTest, ErrorsAreCopied) {
    HudLayout in = layoutOf({"type=player_list anchor=left offset=12,20 size=380,240 team=1"});
    in.errors = {HudParseError{.line_index = 3, .message = "bad"},
                 HudParseError{.line_index = 7, .message = "worse"}};
    HudLayout const out = teamlessSpectatorLayout(in);
    ASSERT_EQ(out.errors.size(), 2u);
    EXPECT_EQ(out.errors[0].line_index, 3u);
    EXPECT_EQ(out.errors[0].message, "bad");
    EXPECT_EQ(out.errors[1].line_index, 7u);
    EXPECT_EQ(out.errors[1].message, "worse");
}

TEST(TeamlessSpectatorLayoutTest, PressesFollowOnThePromotedListAndMissTheDisabledOne) {
    std::vector<SpectatorRow> rows = {row(10, 0), row(11, 0)};
    HudState state;
    state.spectator_rows = &rows;
    HudLayout const out = teamlessSpectatorLayout(layoutOf({
        "type=player_list anchor=left pivot=left offset=12,0 size=380,300 team=1",
        "type=player_list anchor=right pivot=right offset=-12,0 size=380,300 team=2",
    }));
    auto rect_of = [&](std::size_t i) {
        return resolveHudRect(out.elements[i], k_w, k_h, 0.0f, 0.0f);
    };
    std::vector<RowLayout> const laid =
        playerListRows(rect_of(1), out.elements[1].font_px, rows.size());
    ASSERT_EQ(laid.size(), 2u);
    auto const action =
        spectatorHudHit(out, state, k_w, k_h, centreX(laid[0].row), centreY(laid[0].row));
    ASSERT_TRUE(action.has_value());
    EXPECT_EQ(action->kind, SpectatorHudActionKind::k_follow);
    EXPECT_EQ(action->agent_id, 10u);

    std::vector<RowLayout> const hidden =
        playerListRows(rect_of(0), out.elements[0].font_px, rows.size());
    ASSERT_FALSE(hidden.empty());
    for (RowLayout const& r : hidden) {
        EXPECT_FALSE(spectatorHudHit(out, state, k_w, k_h, centreX(r.row), centreY(r.row)));
    }
}

}  // namespace
}  // namespace unbound::render
