#include "src/unbound/render/keycaps.hpp"

#include <gtest/gtest.h>

#include <utility>
#include <vector>

// render/keycaps.hpp's pure data functions: keymapCaps' two layouts (cell positions, action
// labels, key names, lit state) and keymapGrid. drawKeycaps itself is ImGui drawing code and is
// out of scope (the plan's test contract excludes ImGui output).
namespace unbound::render {
namespace {

HudKeyLabels sampleLabels() {
    HudKeyLabels labels;
    labels.move_left = "A";
    labels.move_right = "D";
    labels.move_forward = "W";
    labels.move_back = "S";
    labels.jump = "Space";
    labels.ski = "Left Ctrl";
    labels.jet = "Mouse Left";
    labels.attach = "E";
    labels.fire = "Mouse Right";
    return labels;
}

Keycap const* findAt(std::vector<Keycap> const& caps, int col, int row) {
    for (Keycap const& c : caps) {
        if (c.col == col && c.row == row) return &c;
    }
    return nullptr;
}

// -- k_free: 4x2, W A S D / JUMP SKI JET ATT ----------------------------------------------------

TEST(KeymapCapsTest, FreeSetHasEightCapsAtTheDocumentedGridCells) {
    HudKeyLevels levels;
    std::vector<Keycap> const caps = keymapCaps(HudKeySet::k_free, levels, sampleLabels());
    EXPECT_EQ(caps.size(), 8u);
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 4; ++col) {
            EXPECT_NE(findAt(caps, col, row), nullptr) << "col=" << col << " row=" << row;
        }
    }
}

// k_free's `label` is the ACTUALLY BOUND key (so a rebound action never shows a lying WASD-shaped
// glyph) and `key_name` is a short, static action tag -- the reverse of k_slice's own convention
// (see keymapCaps' own doc).
TEST(KeymapCapsTest, FreeSetLabelsAndKeyNamesMatchTheDocumentedRows) {
    HudKeyLabels const labels = sampleLabels();
    HudKeyLevels levels;
    std::vector<Keycap> const caps = keymapCaps(HudKeySet::k_free, levels, labels);

    struct Cell {
        int col, row;
        std::string_view label;
        char const* key_name;
    };
    std::vector<Cell> const cells = {
        {0, 0, labels.move_forward, "FWD"}, {1, 0, labels.move_left, "LEFT"},
        {2, 0, labels.move_back, "BACK"},   {3, 0, labels.move_right, "RIGHT"},
        {0, 1, labels.jump, "JUMP"},        {1, 1, labels.ski, "SKI"},
        {2, 1, labels.jet, "JET"},          {3, 1, labels.attach, "ATT"},
    };
    for (Cell const& cell : cells) {
        Keycap const* c = findAt(caps, cell.col, cell.row);
        ASSERT_NE(c, nullptr) << cell.key_name;
        EXPECT_EQ(c->label, cell.label) << cell.key_name;
        EXPECT_EQ(c->key_name, cell.key_name);
    }
}

TEST(KeymapCapsTest, FreeSetLitFollowsLevelsFieldByField) {
    HudKeyLevels levels;
    levels.move_forward = true;
    levels.ski = true;
    std::vector<Keycap> const caps = keymapCaps(HudKeySet::k_free, levels, sampleLabels());

    EXPECT_TRUE(findAt(caps, 0, 0)->lit);   // W == move_forward
    EXPECT_FALSE(findAt(caps, 1, 0)->lit);  // A == move_left
    EXPECT_FALSE(findAt(caps, 2, 0)->lit);  // S == move_back
    EXPECT_FALSE(findAt(caps, 3, 0)->lit);  // D == move_right
    EXPECT_FALSE(findAt(caps, 0, 1)->lit);  // JUMP
    EXPECT_TRUE(findAt(caps, 1, 1)->lit);   // SKI
    EXPECT_FALSE(findAt(caps, 2, 1)->lit);  // JET
    EXPECT_FALSE(findAt(caps, 3, 1)->lit);  // ATT
}

// -- k_slice: an inverted T (UP/LEFT/DOWN/RIGHT) plus JET ------------------------------------

TEST(KeymapCapsTest, SliceSetHasFiveCapsAtTheInvertedTPlusJetCells) {
    HudKeyLevels levels;
    std::vector<Keycap> const caps = keymapCaps(HudKeySet::k_slice, levels, sampleLabels());
    EXPECT_EQ(caps.size(), 5u);
    EXPECT_NE(findAt(caps, 1, 0), nullptr) << "UP";
    EXPECT_NE(findAt(caps, 0, 1), nullptr) << "LEFT";
    EXPECT_NE(findAt(caps, 1, 1), nullptr) << "DOWN";
    EXPECT_NE(findAt(caps, 2, 1), nullptr) << "RIGHT";
    EXPECT_NE(findAt(caps, 3, 1), nullptr) << "JET";
}

TEST(KeymapCapsTest, SliceSetLabelsAndKeyNamesMatchTheDocumentedCells) {
    HudKeyLabels const labels = sampleLabels();
    HudKeyLevels levels;
    std::vector<Keycap> const caps = keymapCaps(HudKeySet::k_slice, levels, labels);

    Keycap const* up = findAt(caps, 1, 0);
    Keycap const* left = findAt(caps, 0, 1);
    Keycap const* down = findAt(caps, 1, 1);
    Keycap const* right = findAt(caps, 2, 1);
    Keycap const* jet = findAt(caps, 3, 1);
    ASSERT_NE(up, nullptr);
    ASSERT_NE(left, nullptr);
    ASSERT_NE(down, nullptr);
    ASSERT_NE(right, nullptr);
    ASSERT_NE(jet, nullptr);

    EXPECT_EQ(up->label, "UP");
    EXPECT_EQ(up->key_name, labels.jump);
    EXPECT_EQ(left->label, "LEFT");
    EXPECT_EQ(left->key_name, labels.move_left);
    EXPECT_EQ(down->label, "DOWN");
    EXPECT_EQ(down->key_name, labels.ski);
    EXPECT_EQ(right->label, "RIGHT");
    EXPECT_EQ(right->key_name, labels.move_right);
    EXPECT_EQ(jet->label, "JET");
    EXPECT_EQ(jet->key_name, labels.jet);
}

TEST(KeymapCapsTest, SliceSetLitFollowsLevelsFieldByField) {
    HudKeyLevels levels;
    levels.jump = true;
    levels.move_right = true;
    std::vector<Keycap> const caps = keymapCaps(HudKeySet::k_slice, levels, sampleLabels());

    EXPECT_TRUE(findAt(caps, 1, 0)->lit);   // UP == jump
    EXPECT_FALSE(findAt(caps, 0, 1)->lit);  // LEFT == move_left
    EXPECT_FALSE(findAt(caps, 1, 1)->lit);  // DOWN == ski
    EXPECT_TRUE(findAt(caps, 2, 1)->lit);   // RIGHT == move_right
    EXPECT_FALSE(findAt(caps, 3, 1)->lit);  // JET
}

// -- keymapGrid ----------------------------------------------------------------------------

TEST(KeymapGridTest, BothSetsAreFourColumnsByTwoRows) {
    EXPECT_EQ(keymapGrid(HudKeySet::k_free), (std::pair<int, int>{4, 2}));
    EXPECT_EQ(keymapGrid(HudKeySet::k_slice), (std::pair<int, int>{4, 2}));
}

// -- resolveKeySet (PLAN-improve-first-half-of-tutorial) --------------------------------------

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
    levels.move_forward = true;

    std::vector<Keycap> const auto_caps = keymapCaps(HudKeySet::k_auto, levels, labels);
    EXPECT_EQ(auto_caps.size(), 8u);
    Keycap const* w = findAt(auto_caps, 0, 0);
    ASSERT_NE(w, nullptr);
    EXPECT_EQ(w->label, labels.move_forward);
    EXPECT_EQ(w->key_name, "FWD");
    EXPECT_TRUE(w->lit);
    EXPECT_EQ(findAt(auto_caps, 1, 1)->key_name, "SKI");  // present only in the free layout
}

}  // namespace
}  // namespace unbound::render
