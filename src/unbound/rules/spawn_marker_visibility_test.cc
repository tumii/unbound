/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spawn_marker_visibility.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/game/game_mode.hpp"

// spawn_marker_visibility.hpp's Doxygen: spectators and team-0 viewers see every marker, a team-0
// marker is seen by everyone, a numbered team sees its own and team 0 only.
namespace unbound {
namespace {

constexpr std::uint8_t k_spec = k_spectator_team;

static_assert(spawnMarkerVisibleTo(1, 1), "spawnMarkerVisibleTo is constexpr");

TEST(SpawnMarkerVisibilityTest, AViewerSeesItsOwnTeamsMarker) {
    EXPECT_TRUE(spawnMarkerVisibleTo(1, 1));
    EXPECT_TRUE(spawnMarkerVisibleTo(2, 2));
}

TEST(SpawnMarkerVisibilityTest, ANumberedViewerDoesNotSeeAnotherNumberedTeam) {
    EXPECT_FALSE(spawnMarkerVisibleTo(2, 1));
    EXPECT_FALSE(spawnMarkerVisibleTo(1, 2));
}

TEST(SpawnMarkerVisibilityTest, FourTeamsKeepEachSideApart) {
    EXPECT_FALSE(spawnMarkerVisibleTo(3, 4));
    EXPECT_FALSE(spawnMarkerVisibleTo(4, 3));
    EXPECT_TRUE(spawnMarkerVisibleTo(4, 4));
}

TEST(SpawnMarkerVisibilityTest, ATeamZeroMarkerIsSeenByEveryone) {
    EXPECT_TRUE(spawnMarkerVisibleTo(0, 1));
    EXPECT_TRUE(spawnMarkerVisibleTo(0, 4));
    EXPECT_TRUE(spawnMarkerVisibleTo(0, 0));
    EXPECT_TRUE(spawnMarkerVisibleTo(0, k_spec));
}

TEST(SpawnMarkerVisibilityTest, ATeamZeroViewerSeesEveryMarker) {
    EXPECT_TRUE(spawnMarkerVisibleTo(1, 0));
    EXPECT_TRUE(spawnMarkerVisibleTo(3, 0));
    EXPECT_TRUE(spawnMarkerVisibleTo(k_spec, 0));
}

TEST(SpawnMarkerVisibilityTest, ASpectatorSeesEveryMarker) {
    EXPECT_TRUE(spawnMarkerVisibleTo(1, k_spec));
    EXPECT_TRUE(spawnMarkerVisibleTo(2, k_spec));
    EXPECT_TRUE(spawnMarkerVisibleTo(k_spec, k_spec));
}

TEST(SpawnMarkerVisibilityTest, ASpectatorsMarkerIsHiddenFromNumberedTeams) {
    EXPECT_FALSE(spawnMarkerVisibleTo(k_spec, 1));
    EXPECT_FALSE(spawnMarkerVisibleTo(k_spec, 2));
}

}  // namespace
}  // namespace unbound
