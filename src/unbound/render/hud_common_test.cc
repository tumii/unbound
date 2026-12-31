/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_common.hpp"

#include <gtest/gtest.h>
#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/spectator_list.hpp"

// matchStripHasContent: the top-centre match strip has content only for a slice-wars front label
// a spectator's queue line or shootout next-round rows; `show` and the banner fields do not count.
namespace unbound::render {
namespace {

TEST(MatchStripHasContentTest, DefaultShownViewHasNoContent) {
    MatchHudView match;
    match.show = true;
    EXPECT_FALSE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, FrontLabelIsContent) {
    MatchHudView match;
    match.show = true;
    match.front_label = "front";
    EXPECT_TRUE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, SpectatingAloneIsNotContent) {
    MatchHudView match;
    match.show = true;
    match.spectating = true;
    EXPECT_FALSE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, BannerAloneIsNotContent) {
    MatchHudView match;
    match.show = true;
    match.banner_text = "round 1";
    match.banner_alpha = 1.0f;
    EXPECT_FALSE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, ShootoutLineRowsAreContent) {
    MatchHudView match;
    match.show = true;
    match.shootout_line_rows = {"CORE: Ann > Bob"};
    EXPECT_TRUE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, EmptyShootoutLineRowsAreNotContent) {
    MatchHudView match;
    match.show = true;
    match.shootout_line_rows.clear();
    EXPECT_FALSE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, IgnoresShow) {
    MatchHudView match;
    match.show = false;
    match.front_label = "front: slice 3/5";
    EXPECT_TRUE(matchStripHasContent(match));
}

// hitMarkerColor: the plain marker keeps k_hitmarker_color; a blocked one takes the buckler's rgb.
U8 channel(ImU32 c, int shift) { return static_cast<U8>((c >> shift) & 0xFF); }

TEST(HitMarkerColorTest, AnUnblockedHitIsTheHitMarkerColour) {
    EXPECT_EQ(hitMarkerColor(false), k_hitmarker_color);
}

TEST(HitMarkerColorTest, ABlockedHitIsTheBucklersRgbAtTheHitMarkerAlpha) {
    ImU32 const c = hitMarkerColor(true);
    Color const buckler = weapon::color(weapon::WeaponType::k_buckler);
    EXPECT_EQ(channel(c, IM_COL32_R_SHIFT), buckler.r);
    EXPECT_EQ(channel(c, IM_COL32_G_SHIFT), buckler.g);
    EXPECT_EQ(channel(c, IM_COL32_B_SHIFT), buckler.b);
    EXPECT_EQ(channel(c, IM_COL32_A_SHIFT), channel(k_hitmarker_color, IM_COL32_A_SHIFT));
}

TEST(HitMarkerColorTest, TheTwoColoursDiffer) {
    EXPECT_NE(hitMarkerColor(true), hitMarkerColor(false));
}

TEST(HitMarkerColorTest, ThePredictedColourDiffersFromBothConfirmedColours) {
    EXPECT_NE(k_hitmarker_predicted_color, hitMarkerColor(false));
    EXPECT_NE(k_hitmarker_predicted_color, hitMarkerColor(true));
}

// hitMarkersShown: each available stage shows for k_hitmarker_duration_ns after its own time.
constexpr std::int64_t k_t = 5'000'000'000;
constexpr std::int64_t k_d = k_hitmarker_duration_ns;
constexpr std::int64_t k_ms = 1'000'000;

HitConfirmation predictedAt(std::int64_t t) {
    HitConfirmation hit;
    hit.predicted_available = true;
    hit.predicted_at_ns = t;
    return hit;
}

HitConfirmation confirmedAt(std::int64_t t, bool blocked = false) {
    HitConfirmation hit;
    hit.available = true;
    hit.hit_at_ns = t;
    hit.blocked = blocked;
    return hit;
}

TEST(HitMarkersShownTest, ADefaultHitShowsNeither) {
    HitMarkersShown const shown = hitMarkersShown(HitConfirmation{}, k_t);
    EXPECT_FALSE(shown.predicted);
    EXPECT_FALSE(shown.confirmed);
}

TEST(HitMarkersShownTest, APredictedStageShowsForTheDuration) {
    HitConfirmation const hit = predictedAt(k_t);
    EXPECT_TRUE(hitMarkersShown(hit, k_t).predicted);
    EXPECT_TRUE(hitMarkersShown(hit, k_t + k_d - 1).predicted);
    EXPECT_FALSE(hitMarkersShown(hit, k_t + k_d).predicted);
    EXPECT_FALSE(hitMarkersShown(hit, k_t).confirmed);
}

TEST(HitMarkersShownTest, AConfirmedStageShowsForTheDuration) {
    HitConfirmation const hit = confirmedAt(k_t);
    EXPECT_TRUE(hitMarkersShown(hit, k_t).confirmed);
    EXPECT_TRUE(hitMarkersShown(hit, k_t + k_d - 1).confirmed);
    EXPECT_FALSE(hitMarkersShown(hit, k_t + k_d).confirmed);
    EXPECT_FALSE(hitMarkersShown(hit, k_t).predicted);
}

TEST(HitMarkersShownTest, EachStageAgesOnItsOwnTime) {
    HitConfirmation hit = confirmedAt(k_t + 100 * k_ms);
    hit.predicted_available = true;
    hit.predicted_at_ns = k_t;
    HitMarkersShown const both = hitMarkersShown(hit, k_t + 150 * k_ms);
    EXPECT_TRUE(both.predicted);
    EXPECT_TRUE(both.confirmed);
    HitMarkersShown const confirmed_only = hitMarkersShown(hit, k_t + k_d + 50 * k_ms);
    EXPECT_FALSE(confirmed_only.predicted);
    EXPECT_TRUE(confirmed_only.confirmed);
    HitMarkersShown const neither = hitMarkersShown(hit, k_t + k_d + 100 * k_ms);
    EXPECT_FALSE(neither.predicted);
    EXPECT_FALSE(neither.confirmed);
}

TEST(HitMarkersShownTest, AStageTimeAfterNowIsShown) {
    HitConfirmation hit = confirmedAt(k_t + k_ms);
    hit.predicted_available = true;
    hit.predicted_at_ns = k_t + k_ms;
    HitMarkersShown const shown = hitMarkersShown(hit, k_t);
    EXPECT_TRUE(shown.predicted);
    EXPECT_TRUE(shown.confirmed);
}

TEST(HitMarkersShownTest, AnUnavailableStageNeverShowsWhateverItsTime) {
    HitConfirmation hit;
    hit.predicted_at_ns = k_t;
    hit.hit_at_ns = k_t;
    HitMarkersShown const shown = hitMarkersShown(hit, k_t);
    EXPECT_FALSE(shown.predicted);
    EXPECT_FALSE(shown.confirmed);
}

TEST(HitMarkersShownTest, BlockedDoesNotChangeWhichStagesShow) {
    for (std::int64_t const now : {k_t, k_t + k_d - 1, k_t + k_d}) {
        HitConfirmation plain = confirmedAt(k_t, false);
        plain.predicted_available = true;
        plain.predicted_at_ns = k_t;
        HitConfirmation blocked = plain;
        blocked.blocked = true;
        HitMarkersShown const a = hitMarkersShown(plain, now);
        HitMarkersShown const b = hitMarkersShown(blocked, now);
        EXPECT_EQ(a.predicted, b.predicted);
        EXPECT_EQ(a.confirmed, b.confirmed);
    }
}

// drawScoreboard's spectators group, drawn into an ImGui context without a window: what the board
// covers and whether it takes the mouse.
class DrawScoreboardTest : public ::testing::Test {
   protected:
    static constexpr int k_width = 1280;
    static constexpr int k_height = 720;

    struct Extent {
        float left = k_width;
        float top = k_height;
        float right = 0.0F;
        float bottom = 0.0F;
        [[nodiscard]] float height() const { return bottom - top; }
    };

    DrawScoreboardTest() { startRun(); }
    ~DrawScoreboardTest() override { ImGui::DestroyContext(); }

    // A fresh ImGui context, as at the start of a run.
    static void startRun() {
        if (ImGui::GetCurrentContext() != nullptr) ImGui::DestroyContext();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(k_width, k_height);
        io.DeltaTime = 1.0F / 60.0F;
        unsigned char* pixels = nullptr;
        int w = 0;
        int h = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    }

    // Two teams of `per_team` players.
    static std::vector<ScoreRow> teams(int per_team) {
        std::vector<ScoreRow> rows;
        for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
            for (int i = 0; i < per_team; ++i) {
                ScoreRow row;
                row.name = "player_" + std::to_string(i);
                row.team_id = team;
                rows.push_back(row);
            }
        }
        return rows;
    }

    static SpectatorList watchers(int count) {
        SpectatorList list;
        list.total = static_cast<std::uint8_t>(count);
        for (int i = 0; i < std::min(count, 32); ++i) {
            list.names.push_back("watcher_" + std::to_string(i));
        }
        return list;
    }

    // Draws the board for a few frames, so its auto-sized window settles, and returns what the
    // last one covers.
    static Extent draw(std::vector<ScoreRow> const& rows, SpectatorList const& list, bool clickable,
                       bool start_open) {
        for (int i = 0; i < 4; ++i) {
            ImGui::NewFrame();
            drawScoreboard(rows, {.list = list, .clickable = clickable, .start_open = start_open},
                           ModeKind::k_tdm, ColorPalette{}, k_width, k_height);
            ImGui::Render();
        }
        Extent extent;
        for (ImDrawList const* cmds : ImGui::GetDrawData()->CmdLists) {
            for (ImDrawVert const& v : cmds->VtxBuffer) {
                extent.left = std::min(extent.left, v.pos.x);
                extent.top = std::min(extent.top, v.pos.y);
                extent.right = std::max(extent.right, v.pos.x);
                extent.bottom = std::max(extent.bottom, v.pos.y);
            }
        }
        return extent;
    }
};

TEST_F(DrawScoreboardTest, TheBoardTakesTheMouseOnlyWhileClickable) {
    std::vector<ScoreRow> const rows = teams(3);
    SpectatorList const list = watchers(3);
    Extent const board = draw(rows, list, true, false);
    ASSERT_GT(board.height(), 0.0F);
    ImGui::GetIO().AddMousePosEvent((board.left + board.right) / 2.0F,
                                    (board.top + board.bottom) / 2.0F);
    (void)draw(rows, list, true, false);
    EXPECT_TRUE(ImGui::GetIO().WantCaptureMouse);
    (void)draw(rows, list, false, false);
    EXPECT_FALSE(ImGui::GetIO().WantCaptureMouse);
}

TEST_F(DrawScoreboardTest, WatchersAddAGroupUnderTheTeamsAndNobodyAddsNone) {
    std::vector<ScoreRow> const rows = teams(3);
    Extent const alone = draw(rows, watchers(0), false, false);
    Extent const watched = draw(rows, watchers(3), false, false);
    EXPECT_NEAR(watched.top, alone.top, 1.0F);
    EXPECT_GT(watched.bottom, alone.bottom);
}

TEST_F(DrawScoreboardTest, StartOpenShowsTheNamesOnTheRunsFirstBoard) {
    std::vector<ScoreRow> const rows = teams(3);
    float const open = draw(rows, watchers(3), false, true).height();
    startRun();
    EXPECT_GT(open, draw(rows, watchers(3), false, false).height());
}

TEST_F(DrawScoreboardTest, AFullOpenGroupUnderTwoFullTeamsStaysOnTheScreen) {
    Extent const board = draw(teams(16), watchers(40), false, true);
    EXPECT_LE(board.bottom, static_cast<float>(k_height) - k_scoreboard_bottom_margin_px);
}

// The open/closed state every board shares: one value per ImGui context.
class SpectatorGroupTest : public DrawScoreboardTest {
   protected:
    // What spectatorGroupOpen says in a frame of its own.
    static bool groupOpen(bool start_open) {
        ImGui::NewFrame();
        bool const open = spectatorGroupOpen(start_open);
        ImGui::Render();
        return open;
    }

    static void setGroupOpen(bool open) {
        ImGui::NewFrame();
        setSpectatorGroupOpen(open);
        ImGui::Render();
    }

    // The group drawn alone in a window: where it began and ended, and the label clicks it
    // reported over the frames drawn.
    struct GroupDraw {
        ImVec2 begin;
        float bottom = 0.0F;
        int clicks = 0;
    };

    static GroupDraw drawGroup(SpectatorList const& list, bool open) {
        GroupDraw drawn;
        for (int i = 0; i < 4; ++i) {
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(100.0F, 100.0F));
            ImGui::SetNextWindowSize(ImVec2(700.0F, 400.0F));
            ImGui::Begin("group");
            drawn.begin = ImGui::GetCursorScreenPos();
            if (drawSpectatorGroup(list, open)) ++drawn.clicks;
            drawn.bottom = ImGui::GetCursorScreenPos().y;
            ImGui::End();
            ImGui::Render();
        }
        return drawn;
    }

    // The label clicks reported while the left button goes down and up at `at`.
    static int clicksAt(ImVec2 at, SpectatorList const& list, bool open) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x, at.y);
        int clicks = drawGroup(list, open).clicks;
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        clicks += drawGroup(list, open).clicks;
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        return clicks + drawGroup(list, open).clicks;
    }
};

TEST_F(SpectatorGroupTest, TheFirstCallKeepsItsStartValue) {
    for (bool const start_open : {false, true}) {
        startRun();
        EXPECT_EQ(groupOpen(start_open), start_open);
        EXPECT_EQ(groupOpen(!start_open), start_open) << "a later start value is ignored";
    }
}

TEST_F(SpectatorGroupTest, ASetValueHoldsWhateverTheStartValueSays) {
    for (bool const open : {false, true}) {
        startRun();
        setGroupOpen(open);
        EXPECT_EQ(groupOpen(!open), open);
        setGroupOpen(!open);
        EXPECT_EQ(groupOpen(open), !open);
    }
}

TEST_F(SpectatorGroupTest, AFreshContextStartsAnew) {
    setGroupOpen(true);
    startRun();
    EXPECT_FALSE(groupOpen(false));
}

TEST_F(SpectatorGroupTest, TheTabBoardShowsTheSharedState) {
    std::vector<ScoreRow> const rows = teams(3);
    float const closed = draw(rows, watchers(3), false, false).height();
    setGroupOpen(true);
    EXPECT_GT(draw(rows, watchers(3), false, false).height(), closed);
    setGroupOpen(false);
    EXPECT_NEAR(draw(rows, watchers(3), false, true).height(), closed, 1.0F);
}

TEST_F(SpectatorGroupTest, OnlyAClickOnTheLabelIsReportedAndTheStateStays) {
    SpectatorList const list = watchers(3);
    ASSERT_FALSE(groupOpen(false));
    GroupDraw const closed = drawGroup(list, false);
    float const open_bottom = drawGroup(list, true).bottom;
    ASSERT_GT(open_bottom, closed.bottom) << "the names stand under the label";

    float const x = closed.begin.x + k_scoreboard_spectator_padding_x_px + 4.0F;
    ImVec2 const label(x, (closed.begin.y + closed.bottom) / 2.0F);
    ImVec2 const names(x, (closed.bottom + open_bottom) / 2.0F);
    EXPECT_EQ(clicksAt(label, list, false), 1);
    EXPECT_EQ(clicksAt(label, list, true), 1);
    EXPECT_EQ(clicksAt(names, list, true), 0);
    EXPECT_FALSE(groupOpen(true)) << "drawing the group does not change the state";
}

}  // namespace
}  // namespace unbound::render
