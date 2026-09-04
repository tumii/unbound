#include "src/unbound/render/shield_regen.hpp"

#include <gtest/gtest.h>

#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"

// shieldRegenerating: per the header's \detail, true exactly when the no-damage gate is open
// (`last_damage` unset, or at least `k_shield_regen_delay` has elapsed since it) AND the shield is
// below `k_shield_max_hitpoints`. Both named constants come from physics/sim_constants.hpp, never a
// literal.
namespace unbound::render {
namespace {

constexpr std::int64_t k_delay_ns = toNanos(k_shield_regen_delay);

TEST(ShieldRegeneratingTest, NoDamageYetWithShieldBelowMaxRegens) {
    PlayerState state;
    state.last_damage = std::nullopt;
    state.shield = k_shield_max_hitpoints - 1;
    EXPECT_TRUE(shieldRegenerating(state));
}

TEST(ShieldRegeneratingTest, DamageWithinTheRegenDelayBlocksRegen) {
    PlayerState state;
    state.timestamp = tickFromNanos(k_delay_ns * 2);
    state.last_damage = tickFromNanos(toNanos(state.timestamp) - (k_delay_ns - 1));
    state.shield = k_shield_max_hitpoints - 1;
    EXPECT_FALSE(shieldRegenerating(state));
}

TEST(ShieldRegeneratingTest, DamagePastTheDelayWithShieldBelowMaxRegens) {
    PlayerState state;
    state.timestamp = tickFromNanos(k_delay_ns * 2);
    state.last_damage = tickFromNanos(toNanos(state.timestamp) - (k_delay_ns + 1));
    state.shield = k_shield_max_hitpoints - 1;
    EXPECT_TRUE(shieldRegenerating(state));
}

TEST(ShieldRegeneratingTest, ShieldAtMaxDoesNotRegenerateEvenWithTheGateFullyOpen) {
    PlayerState state;
    state.last_damage = std::nullopt;
    state.shield = k_shield_max_hitpoints;
    EXPECT_FALSE(shieldRegenerating(state));
}

// The header's "at least k_shield_regen_delay ... has elapsed" makes the boundary inclusive: an
// elapsed time exactly equal to the delay already counts as elapsed.
TEST(ShieldRegeneratingTest, ElapsedExactlyEqualToTheDelayRegens) {
    PlayerState state;
    state.timestamp = tickFromNanos(k_delay_ns * 2);
    state.last_damage = tickFromNanos(toNanos(state.timestamp) - k_delay_ns);
    state.shield = k_shield_max_hitpoints - 1;
    EXPECT_TRUE(shieldRegenerating(state));
}

}  // namespace
}  // namespace unbound::render
