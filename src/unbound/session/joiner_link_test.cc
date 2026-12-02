/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/joiner_link.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "src/unbound/net/messages.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_id = 7;
constexpr std::uint64_t k_other_id = 9;
constexpr std::uint32_t k_gen = 3;
constexpr std::int64_t k_tick = 5'000'000'000;

/// A link that has adopted {k_id, k_gen, k_tick}.
JoinerLink adoptedLink() {
    JoinerLink link;
    EXPECT_TRUE(adoptWelcome(link, {k_id, k_gen, k_tick}).has_value());
    return link;
}

void expectLinkEq(JoinerLink const& a, JoinerLink const& b) {
    EXPECT_EQ(a.map_generation, b.map_generation);
    EXPECT_EQ(a.last_welcome_ns, b.last_welcome_ns);
    EXPECT_EQ(a.local_id, b.local_id);
    EXPECT_EQ(a.connection_lost, b.connection_lost);
    EXPECT_EQ(a.awaiting_map_welcome, b.awaiting_map_welcome);
    EXPECT_EQ(a.map_wait_hello_sent, b.map_wait_hello_sent);
}

TEST(JoinerLinkTest, FreshLinkAdoptsAFirstWelcomeAsFirstRealId) {
    JoinerLink link;
    auto const r = adoptWelcome(link, {k_id, 0, 0});
    ASSERT_TRUE(r.has_value());
    EXPECT_FALSE(r->was_reconnect);
    EXPECT_FALSE(r->was_map_change);
    EXPECT_TRUE(r->first_real_id);
    expectLinkEq(link, JoinerLink{0, 0, k_id, false, false, false});
}

TEST(JoinerLinkTest, FreshLinkGenerationZeroIsStaleAtMostMinusOneAndAdoptedAtZero) {
    JoinerLink at_minus_one;
    EXPECT_FALSE(adoptWelcome(at_minus_one, {k_id, 0, -1}).has_value());
    expectLinkEq(at_minus_one, JoinerLink{});
    JoinerLink below;
    EXPECT_FALSE(adoptWelcome(below, {k_id, 0, -2}).has_value());
    expectLinkEq(below, JoinerLink{});
    JoinerLink at_zero;
    EXPECT_TRUE(adoptWelcome(at_zero, {k_id, 0, 0}).has_value());
}

TEST(JoinerLinkTest, DuplicateWelcomeIsStaleAndLeavesLinkUnchanged) {
    JoinerLink link = adoptedLink();
    JoinerLink const before = link;
    EXPECT_FALSE(adoptWelcome(link, {k_id, k_gen, k_tick}).has_value());
    expectLinkEq(link, before);
}

TEST(JoinerLinkTest, ReorderedOlderWelcomeIsStale) {
    JoinerLink link = adoptedLink();
    JoinerLink const before = link;
    EXPECT_FALSE(adoptWelcome(link, {k_id, k_gen, k_tick - 1}).has_value());
    expectLinkEq(link, before);
}

TEST(JoinerLinkTest, NewerWelcomeOfSameGenerationKeepsWorld) {
    JoinerLink link = adoptedLink();
    auto const r = adoptWelcome(link, {k_id, k_gen, k_tick + 1});
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->keepsWorld());
    EXPECT_FALSE(r->first_real_id);
    EXPECT_EQ(link.last_welcome_ns, k_tick + 1);
}

TEST(JoinerLinkTest, NewGenerationAcceptsAnOlderTickAsMapChange) {
    JoinerLink link = adoptedLink();
    auto const r = adoptWelcome(link, {k_id, k_gen + 1, k_tick - 1000});
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->was_map_change);
    EXPECT_FALSE(r->was_reconnect);
    EXPECT_FALSE(r->keepsWorld());
    EXPECT_EQ(link.map_generation, k_gen + 1);
    EXPECT_EQ(link.last_welcome_ns, k_tick - 1000);
}

TEST(JoinerLinkTest, DeclaredOutageAcceptsAnOlderTickAsReconnect) {
    JoinerLink link = adoptedLink();
    link.connection_lost = true;
    auto const r = adoptWelcome(link, {k_id, k_gen, 0});
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->was_reconnect);
    EXPECT_FALSE(r->was_map_change);
    EXPECT_FALSE(r->keepsWorld());
    EXPECT_FALSE(link.connection_lost);
    EXPECT_EQ(link.last_welcome_ns, 0);
}

TEST(JoinerLinkTest, PendingMapWelcomeAcceptsAnOlderTickAsMapChangeAndFirstRealId) {
    JoinerLink link = adoptedLink();
    link.awaiting_map_welcome = true;
    link.local_id = k_unspawned_agent_id;
    auto const r = adoptWelcome(link, {k_id, k_gen, 0});
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->was_map_change);
    EXPECT_FALSE(r->was_reconnect);
    EXPECT_TRUE(r->first_real_id);
    EXPECT_FALSE(link.awaiting_map_welcome);
    EXPECT_EQ(link.local_id, k_id);
}

TEST(JoinerLinkTest, OutageAndPendingMapWelcomeSetBothFlags) {
    JoinerLink link = adoptedLink();
    link.connection_lost = true;
    link.awaiting_map_welcome = true;
    auto const r = adoptWelcome(link, {k_id, k_gen, 0});
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->was_reconnect);
    EXPECT_TRUE(r->was_map_change);
    EXPECT_FALSE(link.connection_lost);
    EXPECT_FALSE(link.awaiting_map_welcome);
}

TEST(JoinerLinkTest, MapWaitHelloSentIsClearedByAdoptionAndKeptByStaleWelcome) {
    JoinerLink link = adoptedLink();
    link.map_wait_hello_sent = true;
    EXPECT_FALSE(adoptWelcome(link, {k_id, k_gen, k_tick}).has_value());
    EXPECT_TRUE(link.map_wait_hello_sent);
    EXPECT_TRUE(adoptWelcome(link, {k_id, k_gen, k_tick + 1}).has_value());
    EXPECT_FALSE(link.map_wait_hello_sent);
}

struct FirstRealIdRow {
    std::uint64_t held;
    std::uint64_t welcomed;
    bool expected;
};

TEST(JoinerLinkTest, FirstRealIdOnlyFromUnspawnedToReal) {
    FirstRealIdRow const rows[] = {
        {k_unspawned_agent_id, k_id, true},
        {k_id, k_id, false},
        {k_id, k_other_id, false},
        {k_id, k_unspawned_agent_id, false},
        {k_unspawned_agent_id, k_unspawned_agent_id, false},
    };
    for (auto const& row : rows) {
        JoinerLink link = adoptedLink();
        link.local_id = row.held;
        auto const r = adoptWelcome(link, {row.welcomed, k_gen, k_tick + 1});
        ASSERT_TRUE(r.has_value());
        EXPECT_EQ(r->first_real_id, row.expected) << row.held << " -> " << row.welcomed;
        EXPECT_EQ(link.local_id, row.welcomed);
    }
}

TEST(JoinerLinkTest, UnspawnedIdWelcomeFollowsTheStalenessRule) {
    JoinerLink link;
    ASSERT_TRUE(adoptWelcome(link, {k_unspawned_agent_id, k_gen, k_tick}).has_value());
    JoinerLink const before = link;
    EXPECT_FALSE(adoptWelcome(link, {k_unspawned_agent_id, k_gen, k_tick}).has_value());
    expectLinkEq(link, before);
    EXPECT_TRUE(adoptWelcome(link, {k_unspawned_agent_id, k_gen, k_tick + 1}).has_value());
}

TEST(JoinerLinkTest, KeepsWorldOnlyWithoutReconnectOrMapChange) {
    for (bool reconnect : {false, true}) {
        for (bool map_change : {false, true}) {
            WelcomeAdoption a;
            a.was_reconnect = reconnect;
            a.was_map_change = map_change;
            EXPECT_EQ(a.keepsWorld(), !reconnect && !map_change);
        }
    }
}

TEST(JoinerLinkTest, AcceptsGameEventsOnlyOfTheHeldGeneration) {
    JoinerLink link = adoptedLink();
    EXPECT_TRUE(acceptsGameEvents(link, k_gen));
    EXPECT_FALSE(acceptsGameEvents(link, k_gen + 1));
    EXPECT_FALSE(acceptsGameEvents(link, k_gen - 1));
    ASSERT_TRUE(adoptWelcome(link, {k_id, k_gen + 1, 0}).has_value());
    EXPECT_TRUE(acceptsGameEvents(link, k_gen + 1));
    EXPECT_FALSE(acceptsGameEvents(link, k_gen));
}

}  // namespace
}  // namespace unbound
