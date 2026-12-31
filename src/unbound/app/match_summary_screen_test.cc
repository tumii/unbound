/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/match_summary_screen.hpp"

#include <gtest/gtest.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/live_scoreboard.hpp"
#include "src/unbound/ui/match_summary_layout.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/spectator_list.hpp"

namespace unbound::app {
namespace {

TEST(HighlightHintTextTest, NamesTheSummaryKey) {
    EXPECT_EQ(highlightHintText("N"), "Esc / N / click: back to summary");
}

TEST(HighlightHintTextTest, AReboundLabelAppearsVerbatim) {
    EXPECT_EQ(highlightHintText("Keypad +"), "Esc / Keypad + / click: back to summary");
}

TEST(HighlightHintTextTest, AnEmptyLabelReadsUnbound) {
    EXPECT_EQ(highlightHintText(""), "Esc / unbound / click: back to summary");
}

// The boards drawn into an ImGui context without a window or a renderer: what they cover, where
// their text stands and what the mouse does to them.
class BoardDrawTest : public ::testing::Test {
   protected:
    using Draw = std::function<void()>;

    // One drawn triangle of a glyph: its box, its place in the font and what it is clipped to.
    struct Glyph {
        ImVec2 min;
        ImVec2 max;
        ImVec2 uv;
        ImVec4 clip;
        [[nodiscard]] ImVec2 centre() const {
            return {(min.x + max.x) / 2.0F, (min.y + max.y) / 2.0F};
        }
    };

    struct Picture {
        float left = 1e9F;
        float top = 1e9F;
        float right = -1e9F;
        float bottom = -1e9F;
        std::vector<Glyph> glyphs;
    };

    BoardDrawTest() { startRun(1280, 720); }
    ~BoardDrawTest() override { ImGui::DestroyContext(); }

    // A fresh ImGui context, as at the start of a run. Without anti-aliasing a shape covers its
    // own pixels only, and nothing but text is textured.
    void startRun(int width, int height) {
        m_width = width;
        m_height = height;
        if (ImGui::GetCurrentContext() != nullptr) ImGui::DestroyContext();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
        io.DeltaTime = 1.0F / 60.0F;
        ImGuiStyle& style = ImGui::GetStyle();
        style.AntiAliasedLines = false;
        style.AntiAliasedLinesUseTex = false;
        style.AntiAliasedFill = false;
        unsigned char* pixels = nullptr;
        int w = 0;
        int h = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    }

    Draw large(ui::MatchSummaryLayout layout, SpectatorList list, bool start_open = false) const {
        return [=, this] {
            drawLiveScoreboard(layout, list, start_open, ColorPalette{}, m_width, m_height);
        };
    }

    Draw tab(std::vector<ScoreRow> rows, SpectatorList list, ModeKind mode) const {
        return [=, this] {
            render::drawScoreboard(rows, {.list = list, .clickable = true}, mode, ColorPalette{},
                                   m_width, m_height);
        };
    }

    // Draws a few frames, so windows settle and queued input arrives, and returns the last one.
    static Picture picture(Draw const& draw) {
        for (int i = 0; i < 5; ++i) {
            ImGui::NewFrame();
            draw();
            ImGui::Render();
        }
        return lastFrame();
    }

    // The glyphs in drawing order, and the box around everything drawn. A shape clipped to less
    // than the screen counts as far as its clip rectangle shows it; the screen's own rectangle
    // clips nothing here, so a window reaching over the edge is seen.
    static Picture lastFrame() {
        Picture out;
        ImVec2 const screen = ImGui::GetIO().DisplaySize;
        ImVec2 const white = ImGui::GetIO().Fonts->TexUvWhitePixel;
        for (ImDrawList const* list : ImGui::GetDrawData()->CmdLists) {
            for (ImDrawCmd const& cmd : list->CmdBuffer) {
                ImVec4 const clip = cmd.ClipRect;
                bool const whole_screen =
                    clip.x <= 0.0F && clip.y <= 0.0F && clip.z >= screen.x && clip.w >= screen.y;
                for (unsigned int i = 0; i + 2 < cmd.ElemCount; i += 3) {
                    Glyph shape{{1e9F, 1e9F}, {-1e9F, -1e9F}, {1e9F, 1e9F}, clip};
                    bool textured = false;
                    for (unsigned int k = 0; k < 3; ++k) {
                        ImDrawIdx const index =
                            list->IdxBuffer[static_cast<int>(cmd.IdxOffset + i + k)];
                        ImDrawVert const& v =
                            list->VtxBuffer[static_cast<int>(cmd.VtxOffset + index)];
                        shape.min = {std::min(shape.min.x, v.pos.x),
                                     std::min(shape.min.y, v.pos.y)};
                        shape.max = {std::max(shape.max.x, v.pos.x),
                                     std::max(shape.max.y, v.pos.y)};
                        shape.uv = {std::min(shape.uv.x, v.uv.x), std::min(shape.uv.y, v.uv.y)};
                        textured = textured || v.uv.x != white.x || v.uv.y != white.y;
                    }
                    if (textured) out.glyphs.push_back(shape);
                    ImVec2 lo = shape.min;
                    ImVec2 hi = shape.max;
                    if (!whole_screen) {
                        lo = {std::max(lo.x, clip.x), std::max(lo.y, clip.y)};
                        hi = {std::min(hi.x, clip.z), std::min(hi.y, clip.w)};
                        if (lo.x >= hi.x || lo.y >= hi.y) continue;
                    }
                    out.left = std::min(out.left, lo.x);
                    out.top = std::min(out.top, lo.y);
                    out.right = std::max(out.right, hi.x);
                    out.bottom = std::max(out.bottom, hi.y);
                }
            }
        }
        return out;
    }

    // The index of the first glyph that is another character in `b` than in `a`.
    static std::optional<std::size_t> firstChange(Picture const& a, Picture const& b) {
        for (std::size_t i = 0; i < std::min(a.glyphs.size(), b.glyphs.size()); ++i) {
            if (a.glyphs[i].uv.x != b.glyphs[i].uv.x || a.glyphs[i].uv.y != b.glyphs[i].uv.y) {
                return i;
            }
        }
        return std::nullopt;
    }

    static bool groupOpen() {
        ImGui::NewFrame();
        bool const open = render::spectatorGroupOpen(false);
        ImGui::Render();
        return open;
    }

    static void setGroupOpen(bool open) {
        ImGui::NewFrame();
        render::setSpectatorGroupOpen(open);
        ImGui::Render();
    }

    // Where the group's label shows on the closed and on the open board: its first glyph is the
    // "+" or "-" and the first one that differs. Empty when the label is not in sight. Leaves the
    // group closed.
    struct Label {
        ImVec2 closed;
        ImVec2 open;
        float closed_line = 0.0F;  // top of the label's next glyph, the same letter in both
        float open_line = 0.0F;
    };
    static std::optional<Label> findLabel(Draw const& draw) {
        setGroupOpen(false);
        Picture const closed = picture(draw);
        setGroupOpen(true);
        Picture const open = picture(draw);
        setGroupOpen(false);
        (void)picture(draw);
        std::optional<std::size_t> const at = firstChange(closed, open);
        if (!at || *at + 2 >= closed.glyphs.size()) return std::nullopt;
        // Two triangles per glyph.
        return Label{closed.glyphs[*at].centre(), open.glyphs[*at].centre(),
                     closed.glyphs[*at + 2].min.y, open.glyphs[*at + 2].min.y};
    }

    static void clickAt(ImVec2 at, Draw const& draw) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x, at.y);
        (void)picture(draw);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        (void)picture(draw);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        (void)picture(draw);
    }

    static void wheelDown(Draw const& draw) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(io.DisplaySize.x / 2.0F, io.DisplaySize.y / 2.0F);
        (void)picture(draw);
        for (int i = 0; i < 100; ++i) {
            io.AddMouseWheelEvent(0.0F, -5.0F);
            (void)picture(draw);
        }
    }

    // Two teams of `per_team` players.
    static std::vector<ScoreRow> teams(int per_team) {
        std::vector<ScoreRow> rows;
        for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
            for (int i = 0; i < per_team; ++i) {
                ScoreRow row;
                row.name = "player_" + std::to_string(i);
                row.team_id = team;
                row.kills = i;
                row.damage_dealt = 100'000 * team;
                row.score = 1'000 * i;
                rows.push_back(row);
            }
        }
        return rows;
    }

    static ui::MatchSummaryLayout layoutOf(std::vector<ScoreRow> const& rows,
                                           ModeKind mode = ModeKind::k_ctf) {
        return ui::layoutLiveScoreboard(rows, mode, {0, 3, 1, 0, 0});
    }

    static SpectatorList watchers(int count) {
        SpectatorList list;
        list.total = static_cast<std::uint8_t>(count);
        for (int i = 0; i < count; ++i) list.names.push_back("watcher_" + std::to_string(i));
        return list;
    }

    int m_width = 0;
    int m_height = 0;
};

using LiveScoreboardDrawTest = BoardDrawTest;

TEST_F(LiveScoreboardDrawTest, EverythingLiesInsideTheScreenInOneCentredWindow) {
    struct Screen {
        int width;
        int height;
    };
    for (Screen const screen : {Screen{1280, 720}, Screen{1920, 1080}, Screen{800, 500}}) {
        for (int const per_team : {3, 40}) {
            for (bool const open : {false, true}) {
                SCOPED_TRACE(testing::Message() << screen.width << "x" << screen.height << " "
                                                << per_team << " a team, open " << open);
                startRun(screen.width, screen.height);
                Picture const drawn = picture(large(layoutOf(teams(per_team)), watchers(20), open));
                ASSERT_FALSE(drawn.glyphs.empty());
                // Line ends carry float rounding far below a pixel.
                constexpr float k_rounding_px = 0.1F;
                EXPECT_GE(drawn.left, -k_rounding_px);
                EXPECT_GE(drawn.top, -k_rounding_px);
                EXPECT_LE(drawn.right, static_cast<float>(screen.width) + k_rounding_px);
                EXPECT_LE(drawn.bottom, static_cast<float>(screen.height) + k_rounding_px);
                EXPECT_LE(drawn.right - drawn.left, 1200.0F + k_rounding_px);
                EXPECT_LE(drawn.bottom - drawn.top, 640.0F + k_rounding_px);
                EXPECT_NEAR(drawn.left + drawn.right, static_cast<float>(screen.width), 4.0F);
                EXPECT_NEAR(drawn.top + drawn.bottom, static_cast<float>(screen.height), 4.0F);
            }
        }
    }
}

TEST_F(LiveScoreboardDrawTest, AClickOnTheLabelOpensTheGroupAndOneAtTheSameSpotClosesIt) {
    Draw const board = large(layoutOf(teams(3)), watchers(5));
    std::optional<Label> const label = findLabel(board);
    ASSERT_TRUE(label.has_value());
    std::size_t const closed_text = picture(board).glyphs.size();

    clickAt(label->closed, board);
    EXPECT_TRUE(groupOpen());
    EXPECT_GT(picture(board).glyphs.size(), closed_text) << "the names show";
    clickAt(label->closed, board);
    EXPECT_FALSE(groupOpen());
    EXPECT_EQ(picture(board).glyphs.size(), closed_text);
}

TEST_F(LiveScoreboardDrawTest, TheLabelStaysOnItsLineClosedAndOpen) {
    // Also where opening the group makes the content taller than the board.
    for (int const per_team : {1, 3, 6, 8, 10}) {
        SCOPED_TRACE(per_team);
        startRun(1280, 720);
        std::optional<Label> const label =
            findLabel(large(layoutOf(teams(per_team)), watchers(20)));
        if (per_team <= 3) ASSERT_TRUE(label.has_value());
        if (label) EXPECT_FLOAT_EQ(label->open_line, label->closed_line);
    }
}

TEST_F(LiveScoreboardDrawTest, TheWheelScrollsALongBoardDownToTheGroup) {
    Draw const board = large(layoutOf(teams(40)), watchers(20));
    ASSERT_FALSE(findLabel(board).has_value()) << "test setup: the group starts out of sight";
    wheelDown(board);

    std::optional<Label> const label = findLabel(board);
    ASSERT_TRUE(label.has_value());
    EXPECT_FLOAT_EQ(label->open_line, label->closed_line);
    std::size_t const closed_text = picture(board).glyphs.size();
    clickAt(label->closed, board);
    EXPECT_TRUE(groupOpen());
    EXPECT_GT(picture(board).glyphs.size(), closed_text) << "the names show without more scrolling";
}

TEST_F(LiveScoreboardDrawTest, TheGroupsFirstValueIsStartOpenOnce) {
    (void)picture(large(layoutOf(teams(3)), watchers(5), true));
    EXPECT_TRUE(groupOpen());
    (void)picture(large(layoutOf(teams(3)), watchers(5), false));
    EXPECT_TRUE(groupOpen()) << "a later first value is ignored";
}

TEST_F(LiveScoreboardDrawTest, NobodyWatchingDrawsNoGroup) {
    Draw const alone = large(layoutOf(teams(3)), SpectatorList{});
    std::size_t const text = picture(alone).glyphs.size();
    ASSERT_GT(text, 0U);
    setGroupOpen(true);
    EXPECT_EQ(picture(alone).glyphs.size(), text);
    setGroupOpen(false);
    EXPECT_GT(picture(large(layoutOf(teams(3)), watchers(5))).glyphs.size(), text);
}

TEST_F(LiveScoreboardDrawTest, AMatchWithoutPlayersStillDrawsItsBoard) {
    for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_duel}) {
        SCOPED_TRACE(modeName(mode));
        EXPECT_FALSE(picture(large(layoutOf({}, mode), SpectatorList{})).glyphs.empty());
    }
}

TEST_F(LiveScoreboardDrawTest, ItTakesTheMouseButNoKey) {
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    Draw const board = large(layoutOf(teams(3)), watchers(5));
    std::optional<Label> const label = findLabel(board);
    ASSERT_TRUE(label.has_value());
    clickAt(label->closed, board);
    ASSERT_TRUE(groupOpen());
    (void)picture(board);
    EXPECT_TRUE(io.WantCaptureMouse);
    EXPECT_FALSE(io.WantCaptureKeyboard);

    for (ImGuiKey const key : {ImGuiKey_Space, ImGuiKey_Enter, ImGuiKey_DownArrow}) {
        io.AddKeyEvent(key, true);
        (void)picture(board);
        io.AddKeyEvent(key, false);
        (void)picture(board);
        EXPECT_TRUE(groupOpen()) << ImGui::GetKeyName(key);
    }
}

TEST_F(LiveScoreboardDrawTest, AVerdictAndAwardsAreNotDrawn) {
    ui::MatchSummaryLayout layout = layoutOf(teams(3));
    std::size_t const text = picture(large(layout, watchers(5))).glyphs.size();
    layout.verdict = "TEAM ONE WINS";
    layout.awards.push_back({.label = "Most midairs", .player = "player_1", .value = "3 midairs"});
    EXPECT_EQ(picture(large(layout, watchers(5))).glyphs.size(), text);
}

// --- the tables' columns, on the large board and on the match-end screen -----------------

class BoardColumnsTest : public BoardDrawTest {
   protected:
    [[nodiscard]] std::vector<Draw> bothBoards(ui::MatchSummaryLayout const& layout) const {
        return {large(layout, SpectatorList{}), [layout, this] {
                    (void)drawMatchSummaryScreen(layout, false, std::nullopt, false, "N",
                                                 ColorPalette{}, m_width, m_height);
                }};
    }
};

// A one-digit cell is changed in place: the glyph that differs is that cell's.
TEST_F(BoardColumnsTest, BothTeamsStatColumnsLineUp) {
    std::vector<ScoreRow> rows = teams(1);
    rows[0].name = "a_far_longer_player_name";
    ui::MatchSummaryLayout layout = layoutOf(rows);
    ASSERT_EQ(layout.blocks.size(), 2U);
    for (std::size_t column = 0; column < layout.columns.size(); ++column) {
        SCOPED_TRACE(layout.headers[column]);
        // Wide text in one block only, in another column than the measured one.
        for (ui::SummaryBlock& block : layout.blocks) {
            for (std::string& cell : block.players[0].cells) cell = "3";
        }
        layout.blocks[0].players[0].cells[(column + 1) % layout.columns.size()] = "1234567890";
        std::vector<Draw> const before = bothBoards(layout);
        for (std::size_t board = 0; board < before.size(); ++board) {
            SCOPED_TRACE(board);
            Picture const plain = picture(before[board]);
            std::array<float, 2> x{};
            for (std::size_t b = 0; b < x.size(); ++b) {
                ui::MatchSummaryLayout changed = layout;
                changed.blocks[b].players[0].cells[column] = "4";
                Picture const other = picture(bothBoards(changed)[board]);
                std::optional<std::size_t> const at = firstChange(plain, other);
                ASSERT_TRUE(at.has_value()) << "block " << b;
                x[b] = plain.glyphs[*at].centre().x;
            }
            EXPECT_NEAR(x[0], x[1], 0.5F);
        }
    }
}

// The last letter of a header is changed in place to find it. It must be drawn inside its clip
// and as wide as in a table with that column alone, where nothing crowds it.
TEST_F(BoardColumnsTest, NoCtfHeaderIsCut) {
    auto const last_letter = [this](ui::MatchSummaryLayout const& layout, std::size_t column,
                                    std::size_t board) -> std::optional<Glyph> {
        ui::MatchSummaryLayout changed = layout;
        changed.headers[column].back() = '#';
        Picture const plain = picture(bothBoards(layout)[board]);
        std::optional<std::size_t> const at =
            firstChange(plain, picture(bothBoards(changed)[board]));
        return at ? std::optional(plain.glyphs[*at]) : std::nullopt;
    };
    for (std::array<int, 2> const screen : {std::array{1280, 720}, std::array{1920, 1080}}) {
        startRun(screen[0], screen[1]);
        ui::MatchSummaryLayout const layout = layoutOf(teams(3));
        for (std::size_t column = 0; column < layout.headers.size(); ++column) {
            ui::MatchSummaryLayout alone = layout;
            alone.columns = {layout.columns[column]};
            alone.headers = {layout.headers[column]};
            for (ui::SummaryBlock& block : alone.blocks) {
                for (ui::SummaryPlayer& p : block.players) p.cells = {"0"};
            }
            for (std::size_t board = 0; board < 2; ++board) {
                SCOPED_TRACE(testing::Message() << screen[0] << " px, board " << board << ", "
                                                << layout.headers[column]);
                std::optional<Glyph> const last = last_letter(layout, column, board);
                std::optional<Glyph> const uncut = last_letter(alone, 0, board);
                ASSERT_TRUE(last.has_value()) << "the last letter is not drawn";
                ASSERT_TRUE(uncut.has_value());
                EXPECT_GE(last->min.x, last->clip.x);
                EXPECT_LE(last->max.x, last->clip.z);
                EXPECT_NEAR(last->max.x - last->min.x, uncut->max.x - uncut->min.x, 0.1F);
            }
        }
    }
}

// --- both boards in one run ---------------------------------------------------------------

TEST_F(BoardDrawTest, AClickOnTheLargeBoardOpensTheTabBoardsGroup) {
    std::vector<ScoreRow> const rows = teams(3);
    Draw const large_board = large(layoutOf(rows), watchers(5));
    Draw const tab_board = tab(rows, watchers(5), ModeKind::k_ctf);
    std::size_t const closed_text = picture(tab_board).glyphs.size();
    std::optional<Label> const label = findLabel(large_board);
    ASSERT_TRUE(label.has_value());

    clickAt(label->closed, large_board);
    EXPECT_GT(picture(tab_board).glyphs.size(), closed_text);
    clickAt(label->closed, large_board);
    EXPECT_EQ(picture(tab_board).glyphs.size(), closed_text);
}

TEST_F(BoardDrawTest, AClickOnTheTabBoardOpensTheLargeBoardsGroup) {
    std::vector<ScoreRow> const rows = teams(3);
    Draw const large_board = large(layoutOf(rows), watchers(5));
    Draw const tab_board = tab(rows, watchers(5), ModeKind::k_ctf);
    std::size_t const closed_text = picture(large_board).glyphs.size();
    std::optional<Label> const label = findLabel(tab_board);
    ASSERT_TRUE(label.has_value());

    clickAt(label->closed, tab_board);
    EXPECT_GT(picture(large_board).glyphs.size(), closed_text);
    std::optional<Label> const again = findLabel(tab_board);
    ASSERT_TRUE(again.has_value());
    setGroupOpen(true);
    (void)picture(tab_board);
    clickAt(again->open, tab_board);
    EXPECT_EQ(picture(large_board).glyphs.size(), closed_text);
}

// The plan's end-to-end scenario: a CTF match's rows through the layout onto the large board,
// then the Tab board, in one context.
TEST_F(BoardDrawTest, ACtfMatchDrawsOnTheLargeBoardThenOnTheTabBoard) {
    std::vector<ScoreRow> rows = teams(8);
    rows[2].present = false;
    ui::MatchSummaryLayout const layout = layoutOf(rows);
    ASSERT_EQ(layout.blocks.size(), 2U);
    Picture const large_drawn = picture(large(layout, watchers(5), true));
    Picture const tab_drawn = picture(tab(rows, watchers(5), ModeKind::k_ctf));
    for (Picture const* drawn : {&large_drawn, &tab_drawn}) {
        EXPECT_FALSE(drawn->glyphs.empty());
        EXPECT_GE(drawn->top, 0.0F);
        EXPECT_LE(drawn->bottom, static_cast<float>(m_height));
    }
    EXPECT_TRUE(groupOpen());
}

}  // namespace
}  // namespace unbound::app
