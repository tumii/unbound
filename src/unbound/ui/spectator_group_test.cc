/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/spectator_group.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "unbound/state/spectator_list.hpp"

// spectator_group.hpp's Doxygen: the group's label, its cells line by line, how many watchers the
// last cell counts and how many rows the group takes.
namespace unbound::ui {
namespace {

constexpr std::size_t k_cells = k_spectator_names_per_line * k_spectator_max_lines;

// `named` distinct names of `total` watchers.
SpectatorList watchers(std::size_t total, std::size_t named) {
    SpectatorList list;
    list.total = static_cast<std::uint8_t>(total);
    for (std::size_t i = 0; i < named; ++i) list.names.push_back("w" + std::to_string(i));
    return list;
}

std::vector<std::string> cellsOf(SpectatorList const& list) {
    std::vector<std::string> cells;
    for (auto const& line : spectatorGroupLines(list)) {
        cells.insert(cells.end(), line.begin(), line.end());
    }
    return cells;
}

// The cells are the first `shown` names in order, then, with `unlisted` above 0, the one cell that
// counts the rest; together they stand for everyone.
void expectCells(SpectatorList const& list, std::size_t shown, std::size_t unlisted) {
    SCOPED_TRACE("total " + std::to_string(list.total) + ", named " +
                 std::to_string(list.names.size()));
    std::vector<std::string> want(list.names.begin(),
                                  list.names.begin() + static_cast<std::ptrdiff_t>(shown));
    if (unlisted > 0) want.push_back("+" + std::to_string(unlisted) + " more");
    EXPECT_EQ(cellsOf(list), want);
    EXPECT_EQ(spectatorsUnlisted(list), unlisted);
    EXPECT_EQ(shown + unlisted, list.total);
}

TEST(SpectatorGroupLabelTest, ThePlusOrMinusSaysClosedOrOpenBeforeTheTotal) {
    EXPECT_EQ(spectatorGroupLabel(1, false), "+ Spectators: 1");
    EXPECT_EQ(spectatorGroupLabel(1, true), "- Spectators: 1");
    EXPECT_EQ(spectatorGroupLabel(12, false), "+ Spectators: 12");
    EXPECT_EQ(spectatorGroupLabel(12, true), "- Spectators: 12");
    EXPECT_EQ(spectatorGroupLabel(255, false), "+ Spectators: 255");
}

TEST(SpectatorGroupLinesTest, NobodyGivesNoLines) {
    EXPECT_TRUE(spectatorGroupLines(SpectatorList{}).empty());
    EXPECT_EQ(spectatorsUnlisted(SpectatorList{}), 0U);
}

TEST(SpectatorGroupLinesTest, EveryoneNamedAndFittingIsShownWithoutAMoreCell) {
    for (std::size_t const n :
         {std::size_t{1}, k_spectator_names_per_line, k_spectator_names_per_line + 1, k_cells}) {
        expectCells(watchers(n, n), n, 0);
    }
}

TEST(SpectatorGroupLinesTest, ALineBreaksAfterItsLastCell) {
    EXPECT_EQ(spectatorGroupLines(watchers(k_spectator_names_per_line, k_spectator_names_per_line))
                  .size(),
              1U);
    auto const lines = spectatorGroupLines(
        watchers(k_spectator_names_per_line + 1, k_spectator_names_per_line + 1));
    ASSERT_EQ(lines.size(), 2U);
    EXPECT_EQ(lines[1].size(), 1U);
}

TEST(SpectatorGroupLinesTest, OneMoreThanFitsGivesUpTheLastCellToCountTwo) {
    expectCells(watchers(k_cells + 1, k_cells + 1), k_cells - 1, 2);
}

TEST(SpectatorGroupLinesTest, WatchersWithoutANameAreCountedInTheMoreCell) {
    expectCells(watchers(5, 2), 2, 3);
    expectCells(watchers(k_cells + 10, 4), 4, k_cells + 6);
}

TEST(SpectatorGroupLinesTest, OneNameMissingFromAFullGroupIsOneMore) {
    expectCells(watchers(k_cells, k_cells - 1), k_cells - 1, 1);
}

TEST(SpectatorGroupLinesTest, NoNamesAtAllLeaveOnlyTheMoreCell) {
    expectCells(watchers(1, 0), 0, 1);
    expectCells(watchers(7, 0), 0, 7);
}

TEST(SpectatorGroupLinesTest, TheLargestTotalWithAFullNameListCountsTheRest) {
    expectCells(watchers(255, 32), k_cells - 1, 255 - (k_cells - 1));
}

TEST(SpectatorGroupLinesTest, EveryLineButTheLastIsFullNoneIsEmptyAndTheyFitTheMaximum) {
    for (std::size_t total = 1; total <= 255; ++total) {
        for (std::size_t const named : {std::size_t{0}, total / 2, total - 1, total}) {
            SCOPED_TRACE(std::to_string(named) + " named of " + std::to_string(total));
            auto const lines = spectatorGroupLines(watchers(total, named));
            ASSERT_FALSE(lines.empty());
            EXPECT_LE(lines.size(), k_spectator_max_lines);
            for (std::size_t i = 0; i + 1 < lines.size(); ++i) {
                EXPECT_EQ(lines[i].size(), k_spectator_names_per_line);
            }
            EXPECT_FALSE(lines.back().empty());
            EXPECT_LE(lines.back().size(), k_spectator_names_per_line);
        }
    }
}

TEST(SpectatorGroupLinesTest, NamesAreCopiedByteForByte) {
    SpectatorList list;
    list.names = {std::string("a\0b", 3), "100%s##x\n", "\xC3"};
    list.total = 3;
    EXPECT_EQ(cellsOf(list), list.names);
}

TEST(SpectatorGroupRowsTest, NobodyTakesNoRowOpenOrClosed) {
    EXPECT_EQ(spectatorGroupRows(SpectatorList{}, false), 0U);
    EXPECT_EQ(spectatorGroupRows(SpectatorList{}, true), 0U);
}

TEST(SpectatorGroupRowsTest, ClosedIsTheLabelAndOpenAddsEveryLineOfNames) {
    for (std::size_t const n : {std::size_t{1}, k_spectator_names_per_line + 1, k_cells + 1}) {
        SpectatorList const list = watchers(n, n);
        EXPECT_EQ(spectatorGroupRows(list, false), 1U) << n;
        EXPECT_EQ(spectatorGroupRows(list, true), 1 + spectatorGroupLines(list).size()) << n;
    }
}

}  // namespace
}  // namespace unbound::ui
