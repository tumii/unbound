/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/spectator_rows.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/flag.hpp"

// spectator_rows.hpp's own Doxygen: buildSpectatorRows's candidate set, order, per-row
// resolution (fractions against the suit table, weapon, speed, flag status, dead rows, name
// fallbacks, followed) and weaponBadge's shape.
namespace unbound::ui {
namespace {

using weapon::WeaponType;

PlayerState agent(std::uint64_t id, std::uint8_t team,
                  suit::SuitType suit_type = suit::SuitType::k_light) {
    PlayerState s;
    s.spawn.agent_id = id;
    s.spawn.team_id = team;
    s.spawn.suit_type = suit_type;
    return s;
}

PlayerScore score(std::uint64_t id, std::uint8_t team, bool present = true, std::string name = "") {
    PlayerScore p;
    p.agent_id = id;
    p.team_id = team;
    p.present = present;
    p.name = std::move(name);
    return p;
}

std::vector<SpectatorRow> build(std::vector<PlayerState> const& agents,
                                std::vector<PlayerScore> const& stats,
                                std::vector<AgentIdentity> const& roster = {},
                                std::vector<FlagState> const& flags = {},
                                std::optional<std::uint64_t> followed = std::nullopt,
                                std::vector<SpectatorRow> const& previous = {}) {
    return buildSpectatorRows(agents, roster, stats, flags, followed, previous);
}

TEST(BuildSpectatorRowsTest, LivingAgentFractionsAgainstItsSuitMaximaWeaponAndSpeed) {
    PlayerState a = agent(7, 1, suit::SuitType::k_medium);
    auto const& suit_desc = suit::describe(suit::SuitType::k_medium);
    a.live.vitals.armor = suit_desc.armor / 2;
    a.live.vitals.energy = suit_desc.energy / 4;
    a.live.vitals.shield = k_shield_max_hitpoints / 5;
    a.live.body.velocity = Vec3<ExactSpeed>{3'000 * (mm / s), 0 * (mm / s), 4'000 * (mm / s)};
    std::vector<SpectatorRow> const rows = build({a}, {score(7, 1)});
    ASSERT_EQ(rows.size(), 1u);
    SpectatorRow const& r = rows[0];
    EXPECT_EQ(r.agent_id, 7u);
    EXPECT_EQ(r.team, 1);
    EXPECT_EQ(r.suit, suit::SuitType::k_medium);
    EXPECT_NEAR(r.health, static_cast<float>(a.live.vitals.armor) / suit_desc.armor, 1e-5);
    EXPECT_NEAR(r.energy, static_cast<float>(a.live.vitals.energy) / suit_desc.energy, 1e-5);
    EXPECT_NEAR(r.shield, static_cast<float>(a.live.vitals.shield) / k_shield_max_hitpoints, 1e-5);
    EXPECT_EQ(r.weapon, currentWeapon(a));
    EXPECT_EQ(r.weapon_badge, weaponBadge(currentWeapon(a)));
    EXPECT_NEAR(r.speed_mm_s, 5'000.0, 1.0);
    EXPECT_EQ(r.status, SpectatorStatus::k_none);
    EXPECT_FALSE(r.followed);
}

TEST(BuildSpectatorRowsTest, FractionsClampToOne) {
    PlayerState a = agent(1, 1);
    a.live.vitals.armor = suit::describe(a.spawn.suit_type).armor * 3;
    a.live.vitals.energy = suit::describe(a.spawn.suit_type).energy * 3;
    a.live.vitals.shield = k_shield_max_hitpoints * 3;
    std::vector<SpectatorRow> const rows = build({a}, {});
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_FLOAT_EQ(rows[0].health, 1.0f);
    EXPECT_FLOAT_EQ(rows[0].energy, 1.0f);
    EXPECT_FLOAT_EQ(rows[0].shield, 1.0f);
}

TEST(BuildSpectatorRowsTest, PresentStatsRowWithoutAgentIsDeadWithSuitFromPrevious) {
    SpectatorRow prev;
    prev.agent_id = 9;
    prev.suit = suit::SuitType::k_heavy;
    std::vector<SpectatorRow> const rows = build({}, {score(9, 2)}, {}, {}, std::nullopt, {prev});
    ASSERT_EQ(rows.size(), 1u);
    SpectatorRow const& r = rows[0];
    EXPECT_EQ(r.status, SpectatorStatus::k_dead);
    EXPECT_EQ(r.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(r.team, 2);
    EXPECT_FLOAT_EQ(r.health, 0.0f);
    EXPECT_FLOAT_EQ(r.shield, 0.0f);
    EXPECT_FLOAT_EQ(r.energy, 0.0f);
    EXPECT_EQ(r.weapon, WeaponType::k_none);
    EXPECT_EQ(r.weapon_badge, "");
    EXPECT_DOUBLE_EQ(r.speed_mm_s, 0.0);
}

TEST(BuildSpectatorRowsTest, DeadRowWithoutPreviousIsLight) {
    std::vector<SpectatorRow> const rows = build({}, {score(9, 2)});
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].suit, suit::SuitType::k_light);
}

TEST(BuildSpectatorRowsTest, FlagCarrierShowsThatFlagsTeam) {
    FlagState home;
    home.spawn.team_id = 1;
    home.live.phase = FlagPhase::k_home;
    home.live.holder = 5;
    FlagState carried;
    carried.spawn.team_id = 2;
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = 5;
    std::vector<SpectatorRow> const rows =
        build({agent(5, 1), agent(6, 1)}, {}, {}, {home, carried});
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].status, SpectatorStatus::k_flag);
    EXPECT_EQ(rows[0].flag_team, 2);
    EXPECT_EQ(rows[1].status, SpectatorStatus::k_none);
}

TEST(BuildSpectatorRowsTest, AZoneFlagsCarrierShowsTheZonesOwner) {
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}}) {
        SCOPED_TRACE(int{owner});
        FlagState carried;
        carried.spawn.team_id = 0;
        carried.spawn.zone_index = 0;
        carried.live.owner_team = owner;
        carried.live.phase = FlagPhase::k_carried;
        carried.live.holder = 5;
        std::vector<SpectatorRow> const rows = build({agent(5, 2)}, {}, {}, {carried});
        ASSERT_EQ(rows.size(), 1u);
        EXPECT_EQ(rows[0].status, SpectatorStatus::k_flag);
        EXPECT_EQ(rows[0].flag_team, owner);
    }
}

TEST(BuildSpectatorRowsTest, SpectatorsAreExcluded) {
    std::vector<SpectatorRow> const rows =
        build({agent(1, k_spectator_team), agent(2, 1)}, {score(3, k_spectator_team)});
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].agent_id, 2u);
}

TEST(BuildSpectatorRowsTest, StatsTeamWinsOverAgentTeam) {
    std::vector<SpectatorRow> const rows = build({agent(1, 1)}, {score(1, k_spectator_team)});
    EXPECT_TRUE(rows.empty());
}

TEST(BuildSpectatorRowsTest, SortedByTeamThenAgentId) {
    std::vector<SpectatorRow> const rows =
        build({agent(30, 2), agent(10, 1), agent(40, 1)}, {score(20, 2), score(5, 2)});
    std::vector<std::pair<int, std::uint64_t>> got;
    for (SpectatorRow const& r : rows) got.emplace_back(r.team, r.agent_id);
    std::vector<std::pair<int, std::uint64_t>> const expected = {
        {1, 10}, {1, 40}, {2, 5}, {2, 20}, {2, 30}};
    EXPECT_EQ(got, expected);
}

TEST(BuildSpectatorRowsTest, NameFallsBackFromRosterToStatsToBotName) {
    AgentIdentity tag;
    tag.agent_id = 1;
    tag.name = "rostered";
    std::vector<SpectatorRow> const rows = build(
        {agent(1, 1), agent(2, 1), agent(3, 1, suit::SuitType::k_heavy)},
        {score(1, 1, true, "statsname1"), score(2, 1, true, "statsname2"), score(3, 1)}, {tag});
    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows[0].name, "rostered");
    EXPECT_EQ(rows[1].name, "statsname2");
    EXPECT_EQ(rows[2].name, std::string(botDisplayName(suit::SuitType::k_heavy)));
}

TEST(BuildSpectatorRowsTest, FollowedMarksOnlyThatAgent) {
    std::vector<SpectatorRow> const rows = build({agent(1, 1), agent(2, 1)}, {}, {}, {}, 2);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_FALSE(rows[0].followed);
    EXPECT_TRUE(rows[1].followed);
}

TEST(BuildSpectatorRowsTest, NonPresentStatsRowIsNotListedEvenWithAnAgent) {
    std::vector<SpectatorRow> const rows =
        build({agent(1, 1)}, {score(1, 1, false), score(2, 1, false)});
    EXPECT_TRUE(rows.empty());
}

// -- weaponBadge ------------------------------------------------------------------

TEST(WeaponBadgeTest, NoneIsEmpty) { EXPECT_EQ(weaponBadge(WeaponType::k_none), ""); }

TEST(WeaponBadgeTest, EveryWeaponIsUpperLettersOptionallySpaceAndSizeClass) {
    for (int i = 1; i < static_cast<int>(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        std::string const badge = weaponBadge(w);
        std::string_view const family = weapon::describe(w).family;
        std::string_view const name = weapon::describe(w).name;
        SCOPED_TRACE(std::string(name));
        ASSERT_FALSE(badge.empty());
        EXPECT_LE(badge.size(), render::k_weapon_badge_cells);
        std::size_t const letters = std::min<std::size_t>(3, family.size());
        for (std::size_t c = 0; c < letters; ++c) {
            EXPECT_EQ(badge[c], std::toupper(static_cast<unsigned char>(family[c])));
        }
        bool const sized = name.size() == family.size() + 2 &&
                           name.substr(0, family.size()) == family && name[family.size()] == '_' &&
                           (name.back() == 's' || name.back() == 'm' || name.back() == 'l');
        if (sized) {
            ASSERT_EQ(badge.size(), letters + 2);
            EXPECT_EQ(badge[letters], ' ');
            EXPECT_EQ(badge[letters + 1], std::toupper(static_cast<unsigned char>(name.back())));
        } else {
            EXPECT_EQ(badge.size(), letters);
        }
    }
}

TEST(WeaponBadgeTest, ExamplesFromTheDoc) {
    EXPECT_EQ(weaponBadge(WeaponType::k_disc_launcher_m), "DIS M");
    EXPECT_EQ(weaponBadge(WeaponType::k_pistol), "PIS");
}

}  // namespace
}  // namespace unbound::ui
