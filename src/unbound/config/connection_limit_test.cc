/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/config/connection_limit.hpp"

#include <optional>
#include <string>

#include "gtest/gtest.h"
#include "unbound/game/player_limit.hpp"

// The warning for player and spectator places that do not fit one session.
namespace unbound {
namespace {

TEST(ConnectionLimitWarningTest, ASumUpToTheConnectionLimitEarnsNone) {
    for (int const players :
         {k_max_connections - k_max_players_limit, k_max_players_limit / 2, k_max_players_limit}) {
        int const fitting = k_max_connections - players;
        EXPECT_EQ(connectionLimitWarning(players, fitting - 1), std::nullopt) << players;
        EXPECT_EQ(connectionLimitWarning(players, fitting), std::nullopt) << players;
    }
}

TEST(ConnectionLimitWarningTest, OneOverTheLimitNamesBothValuesAndThePlacesOffered) {
    for (int const players : {k_max_connections - k_max_players_limit + 1,
                              k_max_players_limit / 2 + 9, k_max_players_limit}) {
        int const spectators = k_max_connections - players + 1;
        EXPECT_EQ(connectionLimitWarning(players, spectators),
                  "max_players + max_spectators is over " + std::to_string(k_max_connections) +
                      " (" + std::to_string(players) + " + " + std::to_string(spectators) +
                      "): the server offers " +
                      std::to_string(spectatorPlaces(players, spectators)) + " spectator places");
    }
}

TEST(ConnectionLimitWarningTest, TheLargestPairWarnsOnOneLine) {
    std::optional<std::string> const warning =
        connectionLimitWarning(k_max_players_limit, k_max_players_limit);
    ASSERT_TRUE(warning.has_value());
    EXPECT_EQ(warning->find_first_of("\r\n"), std::string::npos) << *warning;
}

TEST(ConnectionLimitWarningTest, TheMostPlayersFitWithTheDefaultSpectatorsAndNotWithOneMore) {
    EXPECT_EQ(connectionLimitWarning(k_max_players_limit, k_default_max_spectators), std::nullopt);
    EXPECT_TRUE(
        connectionLimitWarning(k_max_players_limit, k_default_max_spectators + 1).has_value());
}

}  // namespace
}  // namespace unbound
