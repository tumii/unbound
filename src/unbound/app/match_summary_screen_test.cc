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

#include "src/unbound/net/messages.hpp"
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

    // The glyphs of `a` that are another character in `b`.
    static std::vector<Glyph> changes(Picture const& a, Picture const& b) {
        EXPECT_EQ(a.glyphs.size(), b.glyphs.size());
        std::vector<Glyph> out;
        for (std::size_t i = 0; i < std::min(a.glyphs.size(), b.glyphs.size()); ++i) {
            if (a.glyphs[i].uv.x != b.glyphs[i].uv.x || a.glyphs[i].uv.y != b.glyphs[i].uv.y) {
                out.push_back(a.glyphs[i]);
            }
        }
        return out;
    }

    // `text` with another character in every place that draws one. Not '#': ImGui hides a label
    // from
    // "##" on.
    static std::string masked(std::string text) {
        std::replace_if(text.begin(), text.end(), [](char c) { return c != ' '; }, 'X');
        return text;
    }

    static bool insideItsClip(Glyph const& g) {
        return g.min.x >= g.clip.x && g.max.x <= g.clip.z && g.min.y >= g.clip.y &&
               g.max.y <= g.clip.w;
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
    // group closed. The lines are the top of the label's next glyph, the same letter in both.
    struct Label {
        ImVec2 closed;
        ImVec2 open;
        float closed_line = 0.0F;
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

    // Whether the wheel moves the board's content.
    static bool scrolls(Draw const& draw) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(io.DisplaySize.x / 2.0F, io.DisplaySize.y / 2.0F);
        Picture const before = picture(draw);
        io.AddMouseWheelEvent(0.0F, -5.0F);
        Picture const after = picture(draw);
        if (before.glyphs.size() != after.glyphs.size()) return true;
        for (std::size_t i = 0; i < before.glyphs.size(); ++i) {
            if (before.glyphs[i].min.y != after.glyphs[i].min.y) return true;
        }
        return false;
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
    // One more player a team until the label is out of sight, so the sizes run from content that
    // fits to content that the names make taller than the board.
    bool fitted = false;
    bool taller = false;
    for (int per_team = 1; per_team < 40; ++per_team) {
        SCOPED_TRACE(per_team);
        startRun(1280, 720);
        Draw const board = large(layoutOf(teams(per_team)), watchers(20));
        std::optional<Label> const label = findLabel(board);
        if (!label) break;
        EXPECT_FLOAT_EQ(label->open_line, label->closed_line);
        setGroupOpen(true);
        (scrolls(board) ? taller : fitted) = true;
    }
    EXPECT_TRUE(fitted);
    EXPECT_TRUE(taller);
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

// A one-digit cell is changed in place: the glyph that differs is that cell's. The match-end
// table's blocks stand under each other, so a column has one place; the large board's stand side by
// side, so every column of the right one is the left one's moved by the same distance.
TEST_F(BoardColumnsTest, BothTeamsStatColumnsLineUp) {
    std::vector<ScoreRow> rows = teams(1);
    rows[0].name = "a_far_longer_player_name";
    ui::MatchSummaryLayout layout = layoutOf(rows);
    ASSERT_EQ(layout.blocks.size(), 2U);
    std::array<std::vector<float>, 2> shifts;
    for (std::size_t column = 0; column < layout.columns.size(); ++column) {
        SCOPED_TRACE(layout.headers[column]);
        // Wide text in one block only, in another column than the measured one.
        for (ui::SummaryBlock& block : layout.blocks) {
            for (std::string& cell : block.players[0].cells) cell = "3";
        }
        layout.blocks[0].players[0].cells[(column + 1) % layout.columns.size()] = "123456";
        for (std::size_t board = 0; board < shifts.size(); ++board) {
            SCOPED_TRACE(board);
            Picture const plain = picture(bothBoards(layout)[board]);
            std::array<float, 2> x{};
            for (std::size_t b = 0; b < x.size(); ++b) {
                ui::MatchSummaryLayout changed = layout;
                changed.blocks[b].players[0].cells[column] = "4";
                std::vector<Glyph> const cell = changes(plain, picture(bothBoards(changed)[board]));
                ASSERT_FALSE(cell.empty()) << "block " << b;
                x[b] = cell.front().centre().x;
            }
            shifts[board].push_back(x[1] - x[0]);
        }
    }
    auto const& [large_board, match_end] = shifts;
    EXPECT_GT(large_board.front(), 0.0F);
    for (float const shift : large_board) EXPECT_NEAR(shift, large_board.front(), 0.5F);
    for (float const shift : match_end) EXPECT_NEAR(shift, 0.0F, 0.5F);
}

// Every letter of a header is changed in place to find it, in both blocks. Each must be drawn
// inside its clip and as large as in a table with that column alone, where nothing crowds it: a
// header that is cut or ends in an ellipsis loses letters or parts of them.
TEST_F(BoardColumnsTest, NoCtfHeaderIsCut) {
    auto const letters = [this](ui::MatchSummaryLayout const& layout, std::size_t column,
                                std::size_t board) {
        ui::MatchSummaryLayout changed = layout;
        changed.headers[column] = masked(changed.headers[column]);
        return changes(picture(bothBoards(layout)[board]), picture(bothBoards(changed)[board]));
    };
    for (std::array<int, 2> const screen : {std::array{1280, 720}, std::array{1920, 1080}}) {
        startRun(screen[0], screen[1]);
        ui::MatchSummaryLayout const layout = layoutOf(teams(3));
        for (std::size_t column = 0; column < layout.headers.size(); ++column) {
            std::string const& header = layout.headers[column];
            ui::MatchSummaryLayout alone = layout;
            alone.columns = {layout.columns[column]};
            alone.headers = {header};
            for (ui::SummaryBlock& block : alone.blocks) {
                for (ui::SummaryPlayer& p : block.players) p.cells = {"0"};
            }
            auto const drawn_letters = static_cast<std::size_t>(
                std::count_if(header.begin(), header.end(), [](char c) { return c != ' '; }));
            for (std::size_t board = 0; board < 2; ++board) {
                SCOPED_TRACE(testing::Message()
                             << screen[0] << " px, board " << board << ", " << header);
                std::vector<Glyph> const shown = letters(layout, column, board);
                std::vector<Glyph> const uncut = letters(alone, 0, board);
                // Two triangles a letter, two blocks.
                ASSERT_EQ(shown.size(), 4 * drawn_letters);
                ASSERT_EQ(uncut.size(), shown.size());
                for (std::size_t i = 0; i < shown.size(); ++i) {
                    EXPECT_TRUE(insideItsClip(shown[i])) << i;
                    EXPECT_NEAR(shown[i].max.x - shown[i].min.x, uncut[i].max.x - uncut[i].min.x,
                                0.1F);
                    EXPECT_NEAR(shown[i].max.y - shown[i].min.y, uncut[i].max.y - uncut[i].min.y,
                                0.1F);
                }
                // The large board's headers rise to the right, the match-end table's are level.
                ImVec2 const first = shown.front().centre();
                ImVec2 const last = shown[2 * drawn_letters - 2].centre();
                EXPECT_LT(first.x, last.x);
                if (board == 0) EXPECT_GT(shown.front().min.y, shown[2 * drawn_letters - 2].max.y);
            }
        }
    }
}

// --- how the large board arranges its blocks ----------------------------------------------

class BoardArrangementTest : public BoardDrawTest {
   protected:
    struct Box {
        float left = 1e9F;
        float top = 1e9F;
        float right = -1e9F;
        float bottom = -1e9F;
    };

    static Box around(std::vector<Glyph> const& glyphs) {
        Box box;
        for (Glyph const& g : glyphs) {
            box.left = std::min(box.left, g.min.x);
            box.top = std::min(box.top, g.min.y);
            box.right = std::max(box.right, g.max.x);
            box.bottom = std::max(box.bottom, g.max.y);
        }
        return box;
    }

    // The glyphs of `layout`'s board that `edit` changes.
    [[nodiscard]] std::vector<Glyph> edited(
        ui::MatchSummaryLayout const& layout, SpectatorList const& list,
        std::function<void(ui::MatchSummaryLayout&)> const& edit) const {
        ui::MatchSummaryLayout changed = layout;
        edit(changed);
        return changes(picture(large(layout, list)), picture(large(changed, list)));
    }

    // Around the first player's row of block `b`, from its name to its last cell.
    [[nodiscard]] Box firstRow(ui::MatchSummaryLayout const& layout, std::size_t b,
                               SpectatorList const& list = {}) const {
        std::vector<Glyph> const row = edited(layout, list, [b](ui::MatchSummaryLayout& l) {
            ui::SummaryPlayer& p = l.blocks[b].players[0];
            p.name = masked(p.name);
            for (std::string& cell : p.cells) cell = masked(cell);
        });
        EXPECT_FALSE(row.empty()) << "test setup: block " << b << "'s first row is out of sight";
        return around(row);
    }

    // Around the score in block `b`'s team line; the score is one digit below 9.
    [[nodiscard]] Box teamLine(ui::MatchSummaryLayout const& layout, std::size_t b) const {
        std::vector<Glyph> const score =
            edited(layout, {}, [b](ui::MatchSummaryLayout& l) { ++l.blocks[b].team_score; });
        EXPECT_FALSE(score.empty()) << "block " << b;
        return around(score);
    }

    // The board is centred, so a block over the full width crosses the screen's middle and one in
    // the left half does not.
    [[nodiscard]] bool overTheFullWidth(ui::MatchSummaryLayout const& layout,
                                        SpectatorList const& list = {}) const {
        float const middle = static_cast<float>(m_width) / 2.0F;
        Box const row = firstRow(layout, 0, list);
        EXPECT_LT(row.left, middle);
        return row.right > middle;
    }

    void expectStacked(ui::MatchSummaryLayout const& layout) const {
        std::vector<Box> rows;
        for (std::size_t b = 0; b < layout.blocks.size(); ++b) rows.push_back(firstRow(layout, b));
        for (std::size_t b = 0; b < rows.size(); ++b) {
            SCOPED_TRACE(b);
            EXPECT_LT(rows[b].left, static_cast<float>(m_width) / 2.0F);
            EXPECT_GT(rows[b].right, static_cast<float>(m_width) / 2.0F);
            if (b > 0) EXPECT_GT(rows[b].top, rows[b - 1].bottom);
        }
    }

    // One player on each of `team_ids`.
    static std::vector<ScoreRow> oneEach(std::vector<std::uint8_t> const& team_ids) {
        std::vector<ScoreRow> rows;
        for (std::uint8_t const team : team_ids) {
            ScoreRow row;
            row.name = "player_" + std::to_string(team);
            row.team_id = team;
            rows.push_back(row);
        }
        return rows;
    }

    // Two teams of `per_team` players with the longest names and long numbers.
    static std::vector<ScoreRow> fullNames(int per_team) {
        std::vector<ScoreRow> rows = teams(per_team);
        for (ScoreRow& row : rows) {
            row.name = std::string(k_max_player_name_bytes, 'W');
            row.kills = 123;
            row.deaths = 124;
            row.damage_dealt = 123'456;
            row.damage_taken = 123'457;
            row.score = 1'234'567;
        }
        return rows;
    }

    // Every letter of the first name of both blocks is drawn, inside its clip, at full width. The
    // names are one letter repeated.
    void expectNamesWhole(ui::MatchSummaryLayout const& layout) const {
        for (std::size_t b = 0; b < layout.blocks.size(); ++b) {
            SCOPED_TRACE(b);
            std::string const& name = layout.blocks[b].players[0].name;
            std::vector<Glyph> const letters = edited(layout, {}, [b](ui::MatchSummaryLayout& l) {
                l.blocks[b].players[0].name = masked(l.blocks[b].players[0].name);
            });
            // Two triangles a letter.
            ASSERT_EQ(letters.size(), 2 * name.size());
            for (Glyph const& g : letters) {
                EXPECT_TRUE(insideItsClip(g));
                EXPECT_NEAR(g.max.x - g.min.x, letters[0].max.x - letters[0].min.x, 0.1F);
            }
        }
    }
};

TEST_F(BoardArrangementTest, TwoNumberedTeamsStandSideBySideTheFirstOnTheLeft) {
    for (std::array<int, 2> const screen : {std::array{1280, 720}, std::array{1920, 1080}}) {
        for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_tdm, ModeKind::k_shootout}) {
            SCOPED_TRACE(testing::Message() << screen[0] << " px, " << modeName(mode));
            startRun(screen[0], screen[1]);
            ui::MatchSummaryLayout const layout = layoutOf(teams(3), mode);
            ASSERT_EQ(layout.blocks.size(), 2U);
            Box const left = firstRow(layout, 0);
            Box const right = firstRow(layout, 1);
            EXPECT_NEAR(left.top, right.top, 0.5F);
            EXPECT_LT(left.right, right.left);
            EXPECT_NEAR(teamLine(layout, 0).top, teamLine(layout, 1).top, 0.5F);
            EXPECT_LT(teamLine(layout, 0).right, right.left);
            EXPECT_GT(teamLine(layout, 1).left, left.right);

            // The slanted headers lean right, but not into the other team's table.
            std::vector<Glyph> const headers = edited(layout, {}, [](ui::MatchSummaryLayout& l) {
                for (std::string& header : l.headers) header = masked(header);
            });
            ASSERT_FALSE(headers.empty());
            auto const half = headers.begin() + static_cast<std::ptrdiff_t>(headers.size() / 2);
            Box const left_headers = around({headers.begin(), half});
            Box const right_headers = around({half, headers.end()});
            EXPECT_NEAR(left_headers.top, right_headers.top, 0.5F);
            EXPECT_LT(left_headers.right, right.left);
            EXPECT_GT(right_headers.left, right.left);
            EXPECT_LT(left_headers.bottom, left.top);
        }
    }
}

TEST_F(BoardArrangementTest, AnyOtherBlocksStackInLayoutOrder) {
    startRun(1920, 1080);
    for (std::vector<std::uint8_t> const& team_ids :
         {std::vector<std::uint8_t>{1}, {1, 2, 3}, {1, 2, 0}, {1, 0}}) {
        SCOPED_TRACE(testing::PrintToString(team_ids));
        ui::MatchSummaryLayout const layout = layoutOf(oneEach(team_ids), ModeKind::k_tdm);
        ASSERT_EQ(layout.blocks.size(), team_ids.size());
        expectStacked(layout);
    }
    for (ModeKind const mode : {ModeKind::k_duel, ModeKind::k_ffa}) {
        SCOPED_TRACE(modeName(mode));
        std::vector<std::uint8_t> const team_ids = mode == ModeKind::k_duel
                                                       ? std::vector<std::uint8_t>{1, 2}
                                                       : std::vector<std::uint8_t>{0};
        expectStacked(layoutOf(oneEach(team_ids), mode));
    }
}

TEST_F(BoardArrangementTest, TheLongestNamesAreWholeInBothHalves) {
    for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_tdm}) {
        SCOPED_TRACE(modeName(mode));
        ui::MatchSummaryLayout const layout = layoutOf(fullNames(3), mode);
        EXPECT_FALSE(overTheFullWidth(layout));
        expectNamesWhole(layout);
    }
}

// From a wide screen down to the first one on which the teams stack: short names stack with the
// longest ones, neither the rows nor the group count, and names are whole on either side.
TEST_F(BoardArrangementTest, OnlyTheWidthDecidesAndTheTurnToStackingCutsNoName) {
    for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_tdm}) {
        SCOPED_TRACE(modeName(mode));
        bool stacked = false;
        for (int width = 1280; width > 500 && !stacked; width -= 4) {
            SCOPED_TRACE(width);
            startRun(width, 720);
            ui::MatchSummaryLayout const longest = layoutOf(fullNames(1), mode);
            stacked = overTheFullWidth(longest);
            expectNamesWhole(longest);
            if (stacked) expectStacked(longest);
            for (int const per_team : {1, 40}) {
                std::vector<ScoreRow> rows = fullNames(per_team);
                for (ScoreRow& row : rows) row.name = "short";
                for (bool const open : {false, true}) {
                    SCOPED_TRACE(testing::Message() << per_team << " a team, open " << open);
                    setGroupOpen(open);
                    EXPECT_EQ(overTheFullWidth(layoutOf(rows, mode), watchers(20)), stacked);
                }
            }
        }
        EXPECT_TRUE(stacked) << "no screen was too narrow";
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
