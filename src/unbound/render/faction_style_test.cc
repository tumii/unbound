/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

static_assert(factionStyle(Faction::k_merc).mesh.skin == SkinStyle::k_hex_lattice);
static_assert(factionStyle(Faction::k_core).mesh.skin == SkinStyle::k_rough_skin);
static_assert(factionStyle(Faction::k_deep).mesh.skin == SkinStyle::k_plate_mail);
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

TEST(FactionStyleTest, EveryRowDiffersFromTheDefaultOnlyInSkinHelmetArmourAndLimbs) {
    for (Faction const faction : k_factions) {
        SCOPED_TRACE(factionIndex(faction));
        FactionStyle expected{};
        expected.mesh.skin = factionStyle(faction).mesh.skin;
        expected.mesh.helmet = factionStyle(faction).mesh.helmet;
        if (faction == Faction::k_merc) expected.mesh.armour = ArmourStyle::k_faceted_plates;
        if (faction == Faction::k_core) {
            expected.mesh.armour = ArmourStyle::k_grown_muscle;
            expected.arms = RobotArmStyle::k_tentacle;
            expected.thrusters = ThrusterStyle::k_tentacle_stalk;
        }
        if (faction == Faction::k_deep) {
            expected.arms = RobotArmStyle::k_telescoping;
            expected.aux_arms = AuxArmStyle::k_telescoping;
            expected.thrusters = ThrusterStyle::k_antenna_stalk;
        }
        EXPECT_EQ(factionStyle(faction), expected);
    }
}

TEST(FactionStyleTest, EachFactionWearsItsSkin) {
    EXPECT_EQ(SuitMeshStyle{}.skin, SkinStyle::k_plate_mail);
    EXPECT_EQ(factionStyle(Faction::k_merc).mesh.skin, SkinStyle::k_hex_lattice);
    EXPECT_EQ(factionStyle(Faction::k_core).mesh.skin, SkinStyle::k_rough_skin);
    EXPECT_EQ(factionStyle(Faction::k_deep).mesh.skin, SkinStyle::k_plate_mail);
}

TEST(FactionStyleTest, EachFactionWearsItsHelmet) {
    EXPECT_EQ(SuitMeshStyle{}.helmet, HelmetStyle::k_compound_optics);
    EXPECT_EQ(factionStyle(Faction::k_core).mesh.helmet, HelmetStyle::k_twin_domes);
    EXPECT_EQ(factionStyle(Faction::k_merc).mesh.helmet, HelmetStyle::k_slit_visor);
    EXPECT_EQ(factionStyle(Faction::k_deep).mesh.helmet, HelmetStyle::k_compound_optics);
}

TEST(FactionStyleTest, EachFactionWearsItsArmour) {
    EXPECT_EQ(SuitMeshStyle{}.armour, ArmourStyle::k_scale_plates);
    EXPECT_EQ(factionStyle(Faction::k_merc).mesh.armour, ArmourStyle::k_faceted_plates);
    EXPECT_EQ(factionStyle(Faction::k_core).mesh.armour, ArmourStyle::k_grown_muscle);
    EXPECT_EQ(factionStyle(Faction::k_deep).mesh.armour, ArmourStyle::k_scale_plates);
}

TEST(FactionStyleTest, EachFactionDrawsItsArms) {
    EXPECT_EQ(FactionStyle{}.arms, RobotArmStyle::k_jointed);
    EXPECT_EQ(factionStyle(Faction::k_core).arms, RobotArmStyle::k_tentacle);
    EXPECT_EQ(factionStyle(Faction::k_merc).arms, RobotArmStyle::k_jointed);
    EXPECT_EQ(factionStyle(Faction::k_deep).arms, RobotArmStyle::k_telescoping);
}

TEST(FactionStyleTest, OnlyDeepTelescopesItsAuxiliaryArms) {
    EXPECT_EQ(FactionStyle{}.aux_arms, AuxArmStyle::k_striped_tube);
    EXPECT_EQ(factionStyle(Faction::k_core).aux_arms, AuxArmStyle::k_striped_tube);
    EXPECT_EQ(factionStyle(Faction::k_merc).aux_arms, AuxArmStyle::k_striped_tube);
    EXPECT_EQ(factionStyle(Faction::k_deep).aux_arms, AuxArmStyle::k_telescoping);
}

TEST(FactionStyleTest, EachFactionDrawsItsThrusters) {
    EXPECT_EQ(FactionStyle{}.thrusters, ThrusterStyle::k_orb);
    EXPECT_EQ(factionStyle(Faction::k_merc).thrusters, ThrusterStyle::k_orb);
    EXPECT_EQ(factionStyle(Faction::k_core).thrusters, ThrusterStyle::k_tentacle_stalk);
    EXPECT_EQ(factionStyle(Faction::k_deep).thrusters, ThrusterStyle::k_antenna_stalk);
}

TEST(FactionStyleTest, DefaultStylesCompareEqual) {
    EXPECT_EQ(SuitMeshStyle{}, SuitMeshStyle{});
    EXPECT_EQ(FactionStyle{}, FactionStyle{});
}

}  // namespace
}  // namespace unbound::render
