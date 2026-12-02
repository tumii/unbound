/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/shield_regen.hpp"

#include <gtest/gtest.h>

#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/state/agent.hpp"

// shieldRegenerating: per the header's \detail, true exactly when the no-damage gate is open
// (`last_damage` unset, or at least `k_shield_regen_delay` has elapsed since it) AND the shield is
// below `k_shield_max_hitpoints`. Both named constants come from unbound/game/shield.hpp, never a
// literal.
namespace unbound::render {
namespace {

constexpr std::int64_t k_delay_ns = toNanos(k_shield_regen_delay);

TEST(ShieldRegeneratingTest, NoDamageYetWithShieldBelowMaxRegens) {
    TickPoint now = tickFromNanos(0);
    PlayerState state;
    state.live.vitals.last_damage = std::nullopt;
    state.live.vitals.shield = k_shield_max_hitpoints - 1;
    EXPECT_TRUE(shieldRegenerating(state, now));
}

TEST(ShieldRegeneratingTest, DamageWithinTheRegenDelayBlocksRegen) {
    TickPoint now = tickFromNanos(0);
    PlayerState state;
    now = tickFromNanos(k_delay_ns * 2);
    state.live.vitals.last_damage = tickFromNanos(toNanos(now) - (k_delay_ns - 1));
    state.live.vitals.shield = k_shield_max_hitpoints - 1;
    EXPECT_FALSE(shieldRegenerating(state, now));
}

TEST(ShieldRegeneratingTest, DamagePastTheDelayWithShieldBelowMaxRegens) {
    TickPoint now = tickFromNanos(0);
    PlayerState state;
    now = tickFromNanos(k_delay_ns * 2);
    state.live.vitals.last_damage = tickFromNanos(toNanos(now) - (k_delay_ns + 1));
    state.live.vitals.shield = k_shield_max_hitpoints - 1;
    EXPECT_TRUE(shieldRegenerating(state, now));
}

TEST(ShieldRegeneratingTest, ShieldAtMaxDoesNotRegenerateEvenWithTheGateFullyOpen) {
    TickPoint now = tickFromNanos(0);
    PlayerState state;
    state.live.vitals.last_damage = std::nullopt;
    state.live.vitals.shield = k_shield_max_hitpoints;
    EXPECT_FALSE(shieldRegenerating(state, now));
}

// The header's "at least k_shield_regen_delay ... has elapsed" makes the boundary inclusive: an
// elapsed time exactly equal to the delay already counts as elapsed.
TEST(ShieldRegeneratingTest, ElapsedExactlyEqualToTheDelayRegens) {
    TickPoint now = tickFromNanos(0);
    PlayerState state;
    now = tickFromNanos(k_delay_ns * 2);
    state.live.vitals.last_damage = tickFromNanos(toNanos(now) - k_delay_ns);
    state.live.vitals.shield = k_shield_max_hitpoints - 1;
    EXPECT_TRUE(shieldRegenerating(state, now));
}

// The primitive overload (shield, shield_max, last_damage, now): the
// PlayerState overload above forwards to it with
// (state.live.vitals.shield, k_shield_max_hitpoints, state.live.vitals.last_damage, now)
// -- shared by a deployable's own shield indicator too. Mirrors every case
// above at the primitive level, plus the shield_max <= 0 (no shield at all)
// case a deployable can reach that a player never does.

TEST(ShieldRegeneratingPrimitiveTest, NoDamageYetWithShieldBelowMaxRegens) {
    EXPECT_TRUE(shieldRegenerating(499, 500, std::nullopt, tickFromNanos(0)));
}

TEST(ShieldRegeneratingPrimitiveTest, DamageWithinTheRegenDelayBlocksRegen) {
    TickPoint const now = tickFromNanos(k_delay_ns * 2);
    EXPECT_FALSE(shieldRegenerating(499, 500, tickFromNanos(toNanos(now) - (k_delay_ns - 1)), now));
}

TEST(ShieldRegeneratingPrimitiveTest, DamagePastTheDelayWithShieldBelowMaxRegens) {
    TickPoint const now = tickFromNanos(k_delay_ns * 2);
    EXPECT_TRUE(shieldRegenerating(499, 500, tickFromNanos(toNanos(now) - (k_delay_ns + 1)), now));
}

TEST(ShieldRegeneratingPrimitiveTest, ElapsedExactlyEqualToTheDelayRegens) {
    TickPoint const now = tickFromNanos(k_delay_ns * 2);
    EXPECT_TRUE(shieldRegenerating(499, 500, tickFromNanos(toNanos(now) - k_delay_ns), now));
}

TEST(ShieldRegeneratingPrimitiveTest, ShieldAtMaxDoesNotRegenerateEvenWithTheGateFullyOpen) {
    EXPECT_FALSE(shieldRegenerating(500, 500, std::nullopt, tickFromNanos(0)));
}

// shield_max <= 0 (no shield at all -- a deployable's own reachable case, per
// the primitive's own doc comment) is always false, however open the gate.
TEST(ShieldRegeneratingPrimitiveTest, ZeroShieldMaxIsNeverRegenerating) {
    EXPECT_FALSE(shieldRegenerating(0, 0, std::nullopt, tickFromNanos(0)));
}

}  // namespace
}  // namespace unbound::render
