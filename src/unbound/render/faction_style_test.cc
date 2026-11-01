// render/faction_style.hpp against its Doxygen: the team to faction map, the array index and the
// style rows.
#include "src/unbound/render/faction_style.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <set>

#include "unbound/game/game_mode.hpp"

namespace unbound::render {
namespace {

constexpr std::array<Faction, k_faction_count> k_factions{Faction::k_merc, Faction::k_core,
                                                          Faction::k_deep};

static_assert(factionStyle(Faction::k_merc) == FactionStyle{});
static_assert(factionStyle(Faction::k_core) == FactionStyle{});
static_assert(factionStyle(Faction::k_deep) == FactionStyle{});
static_assert(factionOfTeam(1) == Faction::k_core);
static_assert(factionIndex(Faction::k_deep) == 2);

TEST(FactionIndexTest, EachFactionMapsToItsPosition) {
    EXPECT_EQ(factionIndex(Faction::k_merc), 0u);
    EXPECT_EQ(factionIndex(Faction::k_core), 1u);
    EXPECT_EQ(factionIndex(Faction::k_deep), 2u);
}

TEST(FactionIndexTest, IndicesAreDistinctAndBelowTheCount) {
    std::set<std::size_t> indices;
    for (Faction const faction : k_factions) {
        EXPECT_LT(factionIndex(faction), k_faction_count);
        indices.insert(factionIndex(faction));
    }
    EXPECT_EQ(indices.size(), k_faction_count);
}

TEST(FactionOfTeamTest, TeamOneIsCore) { EXPECT_EQ(factionOfTeam(1), Faction::k_core); }

TEST(FactionOfTeamTest, TeamTwoIsDeep) { EXPECT_EQ(factionOfTeam(2), Faction::k_deep); }

TEST(FactionOfTeamTest, TeamlessIsMerc) { EXPECT_EQ(factionOfTeam(0), Faction::k_merc); }

TEST(FactionOfTeamTest, PlaceholderTeamsAreMerc) {
    EXPECT_EQ(factionOfTeam(3), Faction::k_merc);
    EXPECT_EQ(factionOfTeam(4), Faction::k_merc);
}

TEST(FactionOfTeamTest, TheSpectatorSentinelIsMerc) {
    EXPECT_EQ(factionOfTeam(k_spectator_team), Faction::k_merc);
}

TEST(FactionOfTeamTest, OutOfRangeIdsAreMerc) {
    EXPECT_EQ(factionOfTeam(5), Faction::k_merc);
    EXPECT_EQ(factionOfTeam(100), Faction::k_merc);
    EXPECT_EQ(factionOfTeam(255), Faction::k_merc);
}

TEST(FactionOfTeamTest, TotalOverEveryIdOnlyOneAndTwoLeaveMerc) {
    for (int id = 0; id <= 255; ++id) {
        SCOPED_TRACE(id);
        auto const team = static_cast<std::uint8_t>(id);
        Faction const expected = id == 1   ? Faction::k_core
                                 : id == 2 ? Faction::k_deep
                                           : Faction::k_merc;
        EXPECT_EQ(factionOfTeam(team), expected);
    }
}

TEST(FactionStyleTest, EveryRowIsTheDefaultStyle) {
    for (Faction const faction : k_factions) {
        SCOPED_TRACE(factionIndex(faction));
        EXPECT_EQ(factionStyle(faction), FactionStyle{});
    }
}

TEST(FactionStyleTest, EveryRowHoldsTheDefaultMeshStyle) {
    for (Faction const faction : k_factions) {
        EXPECT_EQ(factionStyle(faction).mesh, SuitMeshStyle{});
    }
}

TEST(FactionStyleTest, TheDefaultSkinIsPlateMailOnEveryRow) {
    EXPECT_EQ(SuitMeshStyle{}.skin, SkinStyle::k_plate_mail);
    for (Faction const faction : k_factions) {
        EXPECT_EQ(factionStyle(faction).mesh.skin, SkinStyle::k_plate_mail);
    }
}

TEST(FactionStyleTest, DefaultStylesCompareEqual) {
    EXPECT_EQ(SuitMeshStyle{}, SuitMeshStyle{});
    EXPECT_EQ(FactionStyle{}, FactionStyle{});
}

}  // namespace
}  // namespace unbound::render
