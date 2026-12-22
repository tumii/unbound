/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A joiner's own predicted blast through the app's thread mains: the link from the host is cut
// before the shot, so the blast the joiner draws is the predicted one, and it names the same
// shooter and round as the blast the host simulates.
#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#include "src/unbound/shell/session_datums.hpp"
#include "tests/loopback/impair_relay.hpp"
#include "tests/loopback/loopback_harness.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/explosion.hpp"

namespace unbound::loopback {
namespace {

using std::chrono::milliseconds;

// The first explosion player `who` publishes within the budget.
std::optional<Explosion> firstBlast(LoopbackHarness const& h, std::size_t who) {
    std::optional<Explosion> blast;
    (void)h.waitFor(who, [&](SessionView const& v) {
        if (!v.explosions->empty()) blast = v.explosions->front();
        return blast.has_value();
    });
    return blast;
}

TEST(PredictedBlastTest, AJoinersOwnPredictedBlastCarriesItsAgentIdAndTheRoundsId) {
    std::unique_ptr<LoopbackHarness> h;
    try {
        h = std::make_unique<LoopbackHarness>(HostSpec{});
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    ASSERT_TRUE(h->addClient("one").has_value());
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    ASSERT_TRUE(h->pickTeam(0, 1));
    ASSERT_TRUE(h->spawn(0, 0.0, 0.0, loadout));
    ASSERT_TRUE(h->pickTeam(1, 2));
    ASSERT_TRUE(h->spawn(1, 40.0, 0.0, loadout));
    std::uint64_t const joiner = h->view(1).local.agent_id.value_or(0);
    ASSERT_NE(joiner, 0U);

    // Slot 3 of the medium's default loadout is its disc launcher; the shot goes into the ground.
    ASSERT_EQ(h->play(1, "switch:3@0,look:0,-60@0,fire@2500"), std::nullopt);
    std::this_thread::sleep_for(milliseconds(2300));
    ASSERT_TRUE(h->view(1).explosions->empty());
    h->setImpairment(1, {}, Impairment{.loss_pct = 100.0});

    std::optional<Explosion> const predicted = firstBlast(*h, 1);
    ASSERT_TRUE(predicted.has_value()) << h->dump(1);
    std::optional<Explosion> const authoritative = firstBlast(*h, 0);
    ASSERT_TRUE(authoritative.has_value()) << h->dump(0);

    EXPECT_EQ(predicted->owner, joiner);
    EXPECT_NE(predicted->projectile_id, 0U);
    EXPECT_EQ(predicted->projectile_id, authoritative->projectile_id);
    EXPECT_EQ(authoritative->owner, joiner);
}

}  // namespace
}  // namespace unbound::loopback
