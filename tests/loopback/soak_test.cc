/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/// \file
/// \brief Three-minute soak of a joining client on the impaired loopback harness: 60 s each under
///   a clean link, a lossy link and a link with periodic outages, while two joiners fight four
///   bots, die and respawn. Holds the SoakMonitor counts to bounds. Tagged manual.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#include "tests/loopback/loopback_harness.hpp"
#include "tests/loopback/soak_monitor.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"

namespace unbound::loopback {
namespace {

using std::chrono::milliseconds;

constexpr char const* k_cycle =
    "look:0,-5@0,move:f:20000@0,ski:3000@500,jump@4000,jet:2000@4500,thrust_z:u:2000@4500,"
    "dash@7000,look:90,0@8000,fire@8500,fire@9500,fire@10500,jump@11000,dash@11300,"
    "look:180,0@12000,ski:3000@12500,jet:1500@16000,thrust_z:u:1500@16000,look:270,0@17500,"
    "fire_hold:1000@18000,jump@19000";

constexpr int k_soak_seconds = 60;

/// \brief Runs one 60 s condition and asserts the soak bounds.
/// \detail Two joiners ("joiner" on team 1, watched; "other" on team 2) play k_cycle against four
///   bots on `ubd_drop`, each suiciding every 15 s (the first at 12 s and 18 s) and respawned
///   when its body is gone. With `burst_ms > 0`, from 5 s every 10 s one direction of the watched
///   joiner's route is cut (loss 100 %) for `burst_ms`, up on even bursts, down on odd ones.
void runSoak(char const* label, Impairment link, int burst_ms) {
    HostSpec spec;
    spec.map_path = "maps/ubd_drop.map.ubd";
    spec.map_name = "ubd_drop";
    spec.mode = ModeKind::k_tdm;
    spec.bots = 4;
    spec.respawn_delay_s = 1.0;
    spec.seed = 7;
    std::unique_ptr<LoopbackHarness> h;
    try {
        h = std::make_unique<LoopbackHarness>(spec);
    } catch (std::exception const& e) {
        GTEST_SKIP() << e.what();
    }
    std::optional<std::size_t> const j = h->addClient("joiner", link, link, milliseconds(10000));
    ASSERT_TRUE(j.has_value()) << h->dump(1);
    std::optional<std::size_t> const k = h->addClient("other", link, link, milliseconds(10000));
    ASSERT_TRUE(k.has_value()) << h->dump(2);
    h->pickTeam(*j, 1);
    h->pickTeam(*k, 2);
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    ASSERT_TRUE(h->spawn(*j, 0.0, 0.0, loadout, milliseconds(10000))) << h->dump(*j);
    ASSERT_TRUE(h->spawn(*k, 0.0, 0.0, loadout, milliseconds(10000))) << h->dump(*k);

    int suicides = 0;
    int respawns = 0;
    int failed_respawns = 0;
    SoakCounts counts;
    std::vector<std::string> log;
    {
        SoakMonitor monitor(*h, *j);
        auto const start = std::chrono::steady_clock::now();
        auto next_cycle = start;
        auto next_suicide_j = start + std::chrono::seconds(12);
        auto next_suicide_k = start + std::chrono::seconds(18);
        auto next_burst = start + std::chrono::seconds(5);
        std::optional<std::chrono::steady_clock::time_point> burst_end;
        int bursts = 0;
        // ISSUE 26-12-22-49 The soak never sees a player without a body
        auto const respawn_if_gone = [&](std::size_t who) {
            if (h->view(who).local.has_body) return;
            if (h->spawn(who, 0.0, 0.0, loadout, milliseconds(5000))) {
                ++respawns;
            } else {
                ++failed_respawns;
            }
        };
        while (std::chrono::steady_clock::now() - start < std::chrono::seconds(k_soak_seconds)) {
            auto const now = std::chrono::steady_clock::now();
            if (now >= next_cycle) {
                ASSERT_EQ(h->play(*j, k_cycle), std::nullopt);
                ASSERT_EQ(h->play(*k, k_cycle), std::nullopt);
                next_cycle = now + std::chrono::seconds(20);
            }
            if (now >= next_suicide_j) {
                h->suicide(*j);
                ++suicides;
                next_suicide_j = now + std::chrono::seconds(15);
            }
            if (now >= next_suicide_k) {
                h->suicide(*k);
                ++suicides;
                next_suicide_k = now + std::chrono::seconds(15);
            }
            if (burst_ms > 0 && !burst_end && now >= next_burst) {
                Impairment cut = link;
                cut.loss_pct = 100.0;
                if (bursts % 2 == 0) {
                    h->setImpairment(*j, cut, link);
                } else {
                    h->setImpairment(*j, link, cut);
                }
                ++bursts;
                burst_end = now + milliseconds(burst_ms);
                next_burst = now + std::chrono::seconds(10);
            }
            if (burst_end && now >= *burst_end) {
                h->setImpairment(*j, link, link);
                burst_end.reset();
            }
            respawn_if_gone(*j);
            respawn_if_gone(*k);
            std::this_thread::sleep_for(milliseconds(10));
        }
        counts = monitor.counts();
        log = monitor.log();
    }

    std::printf("%s\n", formatSoakCounts(label, counts).c_str());
    std::printf("SOAK %s suicides=%d respawns=%d failed_respawns=%d\n", label, suicides, respawns,
                failed_respawns);
    for (std::string const& line : log) std::printf("SOAK %s LOG %s\n", label, line.c_str());

    double const ticks_per_s =
        counts.wall_ns > 0 ? static_cast<double>(counts.last_tick_ns - counts.first_tick_ns) / 1e7 /
                                 (static_cast<double>(counts.wall_ns) / 1e9)
                           : 0.0;
    EXPECT_EQ(counts.ego_excess.over[3], 0);
    EXPECT_EQ(counts.remote_excess.over[3], 0);
    EXPECT_EQ(counts.freezes, 0);
    EXPECT_EQ(counts.remote_stalls, 0);
    EXPECT_LE(counts.missed_ticks * 100, 5 * counts.pairs);
    EXPECT_GE(ticks_per_s, 97.0);
    EXPECT_LE(ticks_per_s, 103.0);
    EXPECT_GE(suicides, 7);
    EXPECT_GE(respawns, suicides - 1);
    EXPECT_EQ(failed_respawns, 0);
}

TEST(SoakTest, CleanLinkStaysSmooth) { runSoak("clean", Impairment{}, 0); }

TEST(SoakTest, LossyLinkStaysSmooth) {
    runSoak("lossy", Impairment{.delay_ms = 75, .jitter_ms = 25, .loss_pct = 10.0}, 0);
}

TEST(SoakTest, OutageBurstsStaySmooth) {
    runSoak("bursts", Impairment{.delay_ms = 40, .jitter_ms = 10, .loss_pct = 2.0}, 400);
}

}  // namespace
}  // namespace unbound::loopback
