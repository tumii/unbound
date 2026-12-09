/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/keycaps.hpp"

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/view_state.hpp"

// render/keycaps.hpp's pure data functions: keymapCaps' two sets (cell positions, action
// labels, key names, lit state) and keymapGrid. drawKeycaps itself is ImGui drawing code and is
// out of scope.
namespace unbound::render {
namespace {

HudKeyLabels sampleLabels() {
    HudKeyLabels labels;
    labels.up = "U";
    labels.jump = "J";
    labels.down = "Dn";
    labels.ski = "Sk";
    labels.jet = "Jt";
    labels.move_left = "A";
    labels.move_right = "D";
    labels.move_forward = "W";
    labels.move_back = "S";
    labels.fire = "F";
    labels.reload = "R";
    labels.mark = "M";
    return labels;
}

Keycap const* findAt(std::vector<Keycap> const& caps, int col, int row) {
    for (Keycap const& c : caps) {
        if (c.col == col && c.row == row) return &c;
    }
    return nullptr;
}

struct Cell {
    int col, row;
    std::string HudKeyLabels::* label;
    bool HudKeyLevels::* level;
    char const* tag;
    bool free_only;
};

std::vector<Cell> const& documentedCells() {
    static std::vector<Cell> const k_cells = {
        {0, 0, &HudKeyLabels::up, &HudKeyLevels::up, "UP", false},
        {1, 0, &HudKeyLabels::jump, &HudKeyLevels::jump, "JUMP", false},
        {4, 0, &HudKeyLabels::move_forward, &HudKeyLevels::move_forward, "FWD", true},
        {7, 0, &HudKeyLabels::fire, &HudKeyLevels::fire, "FIRE", false},
        {8, 0, &HudKeyLabels::jet, &HudKeyLevels::jet, "JET", false},
        {0, 1, &HudKeyLabels::down, &HudKeyLevels::down, "DOWN", false},
        {1, 1, &HudKeyLabels::ski, &HudKeyLevels::ski, "SKI", false},
        {3, 1, &HudKeyLabels::move_left, &HudKeyLevels::move_left, "LEFT", false},
        {4, 1, &HudKeyLabels::move_back, &HudKeyLevels::move_back, "BACK", true},
        {5, 1, &HudKeyLabels::move_right, &HudKeyLevels::move_right, "RIGHT", false},
        {7, 1, &HudKeyLabels::reload, &HudKeyLevels::reload, "RELOAD", false},
        {8, 1, &HudKeyLabels::mark, &HudKeyLevels::mark, "MARK", false},
    };
    return k_cells;
}

// -- k_free: twelve caps, bound key big, tag small -------------------------------------------

TEST(KeymapCapsTest, FreeSetLabelsAndKeyNamesMatchTheDocumentedCells) {
    HudKeyLabels const labels = sampleLabels();
    std::vector<Keycap> const caps = keymapCaps(HudKeySet::k_free, HudKeyLevels{}, labels);
    EXPECT_EQ(caps.size(), 12u);
    for (Cell const& cell : documentedCells()) {
        Keycap const* c = findAt(caps, cell.col, cell.row);
        ASSERT_NE(c, nullptr) << cell.tag;
        EXPECT_EQ(c->label, labels.*cell.label) << cell.tag;
        EXPECT_EQ(c->key_name, cell.tag);
    }
}

TEST(KeymapCapsTest, FreeSetLitFollowsLevelsFieldByField) {
    for (Cell const& lit_cell : documentedCells()) {
        HudKeyLevels levels;
        levels.*lit_cell.level = true;
        std::vector<Keycap> const caps = keymapCaps(HudKeySet::k_free, levels, sampleLabels());
        for (Cell const& cell : documentedCells()) {
            EXPECT_EQ(findAt(caps, cell.col, cell.row)->lit, &cell == &lit_cell)
                << lit_cell.tag << " set, checking " << cell.tag;
        }
    }
}

// -- k_slice: the same cells without FWD/BACK, tag big, bound key small ----------------------

TEST(KeymapCapsTest, SliceSetLabelsAndKeyNamesMatchTheDocumentedCells) {
    HudKeyLabels const labels = sampleLabels();
    std::vector<Keycap> const caps = keymapCaps(HudKeySet::k_slice, HudKeyLevels{}, labels);
    EXPECT_EQ(caps.size(), 10u);
    for (Cell const& cell : documentedCells()) {
        Keycap const* c = findAt(caps, cell.col, cell.row);
        if (cell.free_only) {
            EXPECT_EQ(c, nullptr) << cell.tag;
            continue;
        }
        ASSERT_NE(c, nullptr) << cell.tag;
        EXPECT_EQ(c->label, cell.tag);
        EXPECT_EQ(c->key_name, labels.*cell.label) << cell.tag;
    }
}

TEST(KeymapCapsTest, SliceSetLitFollowsLevelsFieldByField) {
    for (Cell const& lit_cell : documentedCells()) {
        HudKeyLevels levels;
        levels.*lit_cell.level = true;
        std::vector<Keycap> const caps = keymapCaps(HudKeySet::k_slice, levels, sampleLabels());
        for (Keycap const& cap : caps) {
            bool const is_lit_cell = cap.col == lit_cell.col && cap.row == lit_cell.row;
            EXPECT_EQ(cap.lit, is_lit_cell) << lit_cell.tag << " set, checking " << cap.label;
        }
    }
}

// -- keymapGrid ----------------------------------------------------------------------------

TEST(KeymapGridTest, EverySetIsNineColumnsByTwoRows) {
    EXPECT_EQ(keymapGrid(HudKeySet::k_free), (std::pair<int, int>{9, 2}));
    EXPECT_EQ(keymapGrid(HudKeySet::k_slice), (std::pair<int, int>{9, 2}));
    EXPECT_EQ(keymapGrid(HudKeySet::k_auto), (std::pair<int, int>{9, 2}));
}

// -- resolveKeySet --------------------------------------

TEST(ResolveKeySetTest, FreeStaysFreeRegardlessOfSliceView) {
    EXPECT_EQ(resolveKeySet(HudKeySet::k_free, true), HudKeySet::k_free);
    EXPECT_EQ(resolveKeySet(HudKeySet::k_free, false), HudKeySet::k_free);
}

TEST(ResolveKeySetTest, SliceStaysSliceRegardlessOfSliceView) {
    EXPECT_EQ(resolveKeySet(HudKeySet::k_slice, true), HudKeySet::k_slice);
    EXPECT_EQ(resolveKeySet(HudKeySet::k_slice, false), HudKeySet::k_slice);
}

TEST(ResolveKeySetTest, AutoResolvesToSliceWhenSliceViewElseFree) {
    EXPECT_EQ(resolveKeySet(HudKeySet::k_auto, true), HudKeySet::k_slice);
    EXPECT_EQ(resolveKeySet(HudKeySet::k_auto, false), HudKeySet::k_free);
}

// -- keymapCaps(k_auto, ...): documented fallback, behaves as k_free -------------------------

TEST(KeymapCapsTest, AutoSetBehavesAsTheFreeSet) {
    HudKeyLabels const labels = sampleLabels();
    HudKeyLevels levels;
    levels.jump = true;
    std::vector<Keycap> const auto_caps = keymapCaps(HudKeySet::k_auto, levels, labels);
    std::vector<Keycap> const free_caps = keymapCaps(HudKeySet::k_free, levels, labels);
    ASSERT_EQ(auto_caps.size(), free_caps.size());
    for (std::size_t i = 0; i < auto_caps.size(); ++i) {
        EXPECT_EQ(auto_caps[i].label, free_caps[i].label);
        EXPECT_EQ(auto_caps[i].key_name, free_caps[i].key_name);
        EXPECT_EQ(auto_caps[i].lit, free_caps[i].lit);
        EXPECT_EQ(auto_caps[i].col, free_caps[i].col);
        EXPECT_EQ(auto_caps[i].row, free_caps[i].row);
    }
}

// --- fitTextWithEllipsis ---

float tenPxPerByte(std::string const& s) { return 10.0f * static_cast<float>(s.size()); }

TEST(FitTextWithEllipsisTest, TextThatFitsIsReturnedUnchanged) {
    EXPECT_EQ(fitTextWithEllipsis("Bart", 40.0f, tenPxPerByte), "Bart");
    EXPECT_EQ(fitTextWithEllipsis("Bart", 100.0f, tenPxPerByte), "Bart");
}

TEST(FitTextWithEllipsisTest, TooLongTextKeepsTheLongestPrefixThatFitsWithTheEllipsis) {
    std::string const fitted = fitTextWithEllipsis("Bartholomew", 70.0f, tenPxPerByte);
    EXPECT_EQ(fitted, "Bart...");
    EXPECT_LE(tenPxPerByte(fitted), 70.0f);
}

TEST(FitTextWithEllipsisTest, OnlyTheEllipsisOrNothingWhenRoomIsTight) {
    EXPECT_EQ(fitTextWithEllipsis("Bartholomew", 35.0f, tenPxPerByte), "...");
    EXPECT_EQ(fitTextWithEllipsis("Bartholomew", 29.0f, tenPxPerByte), "");
}

TEST(FitTextWithEllipsisTest, NeverCutsInsideAMultiByteCharacter) {
    std::string const name = "B\xC3\xA4r\xC3\xA4";
    for (float width = 30.0f; width < tenPxPerByte(name); width += 10.0f) {
        std::string const fitted = fitTextWithEllipsis(name, width, tenPxPerByte);
        ASSERT_TRUE(fitted.ends_with("...")) << width;
        std::string const prefix = fitted.substr(0, fitted.size() - 3);
        EXPECT_TRUE(name.starts_with(prefix)) << width;
        if (!prefix.empty()) {
            EXPECT_NE(static_cast<unsigned char>(prefix.back()), 0xC3u) << width;
        }
        EXPECT_LE(tenPxPerByte(fitted), width);
    }
}

}  // namespace
}  // namespace unbound::render
