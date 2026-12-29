/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/player_limit.hpp"

#include <algorithm>
#include <limits>

#include "gtest/gtest.h"

namespace unbound {
namespace {

constexpr int k_lowest = std::numeric_limits<int>::min();
constexpr int k_highest = std::numeric_limits<int>::max();

TEST(PlayerLimitTest, TheDefaultSpectatorsFitBesideTheMostPlayers) {
    EXPECT_EQ(spectatorPlaces(k_max_players_limit, k_default_max_spectators),
              k_default_max_spectators);
}

TEST(PlayerLimitTest, SpectatorsAreLoweredOnlyWhenTheSumPassesTheMostConnections) {
    for (int const players :
         {k_max_connections / 2, k_max_players_limit - 1, k_max_players_limit}) {
        SCOPED_TRACE(players);
        int const room = k_max_connections - players;
        EXPECT_EQ(spectatorPlaces(players, room - 1), room - 1);
        EXPECT_EQ(spectatorPlaces(players, room), room);
        EXPECT_EQ(spectatorPlaces(players, room + 1), room);
        EXPECT_EQ(spectatorPlaces(players, k_highest), room);
    }
}

TEST(PlayerLimitTest, FewPlayersLeaveNoMoreSpectatorPlacesThanThePlayerLimit) {
    for (int const players : {0, 1}) {
        EXPECT_EQ(spectatorPlaces(players, k_max_players_limit), k_max_players_limit);
        EXPECT_EQ(spectatorPlaces(players, k_max_players_limit + 1), k_max_players_limit);
        EXPECT_EQ(spectatorPlaces(players, k_highest), k_max_players_limit);
    }
}

TEST(PlayerLimitTest, NoneOrANegativeNumberOfSpectatorsIsNone) {
    for (int const players : {k_lowest, 0, 1, k_max_players_limit, k_highest}) {
        for (int const spectators : {k_lowest, -1, 0}) {
            EXPECT_EQ(spectatorPlaces(players, spectators), 0) << players << " and " << spectators;
        }
    }
}

TEST(PlayerLimitTest, PlayersOutOfRangeCountAsTheNearestEnd) {
    for (int const spectators : {1, k_default_max_spectators, k_max_connections, k_highest}) {
        for (int const players : {k_lowest, -1}) {
            EXPECT_EQ(spectatorPlaces(players, spectators), spectatorPlaces(0, spectators));
        }
        for (int const players : {k_max_players_limit + 1, k_highest}) {
            EXPECT_EQ(spectatorPlaces(players, spectators),
                      spectatorPlaces(k_max_players_limit, spectators));
        }
    }
}

TEST(PlayerLimitTest, PlayersAndSpectatorsNeverPassTheMostConnections) {
    for (int players = -1; players <= k_max_players_limit + 1; ++players) {
        int const clamped = std::clamp(players, 0, k_max_players_limit);
        for (int spectators = -1; spectators <= k_max_connections + 1; ++spectators) {
            int const places = spectatorPlaces(players, spectators);
            ASSERT_GE(places, 0) << players << " and " << spectators;
            ASSERT_LE(places, std::max(spectators, 0)) << players << " and " << spectators;
            ASSERT_LE(clamped + places, k_max_connections) << players << " and " << spectators;
        }
    }
}

}  // namespace
}  // namespace unbound
