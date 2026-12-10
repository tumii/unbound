/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The chaingun spin-up (AgentSlots::spin_ns, the folded AgentPresentation::spin_rising,
// FireGateInputs:: spun_up) and the wrist-laser warm-up (kinematics/wrist_laser.hpp,
// AgentLook::laser_warmup_ns), from the pure helpers up to step(). Every expectation is a relation
// to weaponSpinup(w), k_laser_warmup_ns, slotSwitchDuration and k_physics_tick_ns, never a tuning
// literal.

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr NanosecondI64 k_tick = k_physics_tick_ns * ns;
constexpr std::size_t k_w1 = static_cast<std::size_t>(InventorySlot::k_weapon_1);
constexpr std::size_t k_w2 = static_cast<std::size_t>(InventorySlot::k_weapon_2);
constexpr std::size_t k_w3 = static_cast<std::size_t>(InventorySlot::k_weapon_3);
constexpr std::size_t k_w4 = static_cast<std::size_t>(InventorySlot::k_weapon_4);

GameMap flatMap() {
    GameMap map;
    map.width_m = 100.0;
    map.depth_m = 100.0;
    map.cell_size_m = 50.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);
    return map;
}

PlayerState agentOf(suit::SuitType suit) {
    PlayerState p;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.arm.items_ready = armCapacity(suit, p.live.arm.item);
    p.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    p.live.body.prev_position = p.live.body.position;
    for (std::size_t const s : {k_w1, k_w2, k_w3, k_w4})
        p.spawn.loadout.weapons[s] = WeaponType::k_none;
    return p;
}

// A light with `w` alone in weapon slot 2, selected, at rest (spin 0).
PlayerState chaingunner(WeaponType w) {
    PlayerState p = agentOf(suit::SuitType::k_light);
    p.spawn.loadout.weapons[k_w2] = w;
    p.live.slots.current = static_cast<std::uint8_t>(k_w2);
    return p;
}

// A heavy with a pistol in slot 1 (selected) and the mortar in slot 4, its large carrier.
PlayerState heavyWithMortar() {
    PlayerState p = agentOf(suit::SuitType::k_heavy);
    p.spawn.loadout.weapons[k_w1] = WeaponType::k_pistol;
    p.live.slots.magazine_rounds[k_w1] = magazineRounds(WeaponType::k_pistol);
    p.spawn.loadout.weapons[k_w4] = WeaponType::k_mortar;
    p.live.slots.current = static_cast<std::uint8_t>(k_w1);
    return p;
}

PlayerInputState holding(PlayerState const& p, bool fire) {
    PlayerInputState in;
    in.intents.select_slot = p.live.slots.current;
    in.controls.fire_held = fire;
    return in;
}

std::int64_t ticksOf(NanosecondI64 d) { return toNanos(d) / k_physics_tick_ns; }

// Steps `state` once at `now`, advancing `now` by a tick first.
AgentStep stepOnce(PlayerState const& state, PlayerInputState const& in, TickPoint& now,
                   GameMap const& map) {
    now = now + k_tick;
    return step(state, in, now, map);
}

// stepOnce, with the step folded into `presentation` (kinematics/presentation_fold.hpp): the
// presentation's `spin_rising` is the barrels' turning direction.
AgentStep stepFolded(PlayerState const& state, PlayerInputState const& in, TickPoint& now,
                     GameMap const& map, AgentPresentation& presentation) {
    AgentStep s = stepOnce(state, in, now, map);
    presentation = foldPresentation(presentation, state, s.state, &s.presentation, now);
    return s;
}

// --- fireGate ---

TEST(FireGateSpinTest, NotSpunUpClosesAnOtherwiseOpenGate) {
    FireGateInputs open;
    ASSERT_TRUE(fireGate(open));
    open.spun_up = false;
    EXPECT_FALSE(fireGate(open));
}

// --- step(): the spin rule ---

TEST(StepSpinTest, FromRestFireHeldGrowsByATickCappedAndFiresFirstOnTheSpunUpTick) {
    GameMap const map = flatMap();
    for (WeaponType const w :
         {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l}) {
        PlayerState state = chaingunner(w);
        std::int64_t const n = ticksOf(weaponSpinup(w));
        ASSERT_GT(n, 1) << weapon::name(w);
        TickPoint now = tickFromNanos(0);
        AgentPresentation presentation;
        for (std::int64_t i = 1; i <= n + 3; ++i) {
            AgentStep const s = stepFolded(state, holding(state, true), now, map, presentation);
            state = s.state;
            EXPECT_EQ(state.live.slots.spin_ns, std::min(i, n) * k_tick)
                << weapon::name(w) << " " << i;
            EXPECT_TRUE(presentation.spin_rising) << weapon::name(w) << " " << i;
            if (i < n) EXPECT_FALSE(s.output.fire_requested) << weapon::name(w) << " tick " << i;
            if (i == n) EXPECT_TRUE(s.output.fire_requested) << weapon::name(w) << " spun-up tick";
        }
    }
}

TEST(StepSpinTest, FeatheringResumesFireAfterAsManyHeldTicksAsItWasReleased) {
    GameMap const map = flatMap();
    WeaponType const w = WeaponType::k_chaingun_s;
    PlayerState state = chaingunner(w);
    state.live.slots.spin_ns = weaponSpinup(w);
    std::int64_t const released = ticksOf(weaponSpinup(w)) / 2;
    ASSERT_GT(released, ticksOf(weapon::describe(w).cooldown))
        << "test setup: the release must outlast the fire cooldown";

    TickPoint now = tickFromNanos(0);
    for (std::int64_t i = 0; i < released; ++i)
        state = stepOnce(state, holding(state, false), now, map).state;
    ASSERT_EQ(state.live.slots.spin_ns, weaponSpinup(w) - released * k_tick);
    ASSERT_EQ(state.live.slots.cooldown_remaining[k_w2], 0 * ns);

    for (std::int64_t i = 1; i <= released; ++i) {
        AgentStep const s = stepOnce(state, holding(state, true), now, map);
        state = s.state;
        EXPECT_EQ(s.output.fire_requested, i == released) << "held tick " << i;
    }
}

TEST(StepSpinTest, ReleasedMidSpinDecaysByATickToZeroAndNeverBelow) {
    GameMap const map = flatMap();
    PlayerState state = chaingunner(WeaponType::k_chaingun_m);
    TickPoint now = tickFromNanos(0);
    std::int64_t const held = ticksOf(weaponSpinup(WeaponType::k_chaingun_m)) / 2;
    for (std::int64_t i = 0; i < held; ++i)
        state = stepOnce(state, holding(state, true), now, map).state;
    ASSERT_EQ(state.live.slots.spin_ns, held * k_tick);

    AgentPresentation presentation;
    presentation.spin_rising = true;
    for (std::int64_t i = 1; i <= held + 5; ++i) {
        AgentStep const s = stepFolded(state, holding(state, false), now, map, presentation);
        state = s.state;
        EXPECT_EQ(state.live.slots.spin_ns, std::max<std::int64_t>(held - i, 0) * k_tick) << i;
        EXPECT_FALSE(presentation.spin_rising) << i;
        EXPECT_FALSE(s.output.fire_requested) << i;
    }
}

TEST(StepSpinTest, ASlotSwitchWithFireHeldRestartsTheSpinFromZero) {
    GameMap const map = flatMap();
    PlayerState state = chaingunner(WeaponType::k_chaingun_s);
    state.spawn.loadout.weapons[k_w3] = WeaponType::k_chaingun_m;
    state.live.slots.spin_ns = weaponSpinup(WeaponType::k_chaingun_s);
    AgentPresentation presentation;
    presentation.spin_rising = true;

    PlayerInputState in = holding(state, true);
    in.intents.select_slot = static_cast<std::uint8_t>(k_w3);
    TickPoint now = tickFromNanos(0);
    AgentStep const s = stepFolded(state, in, now, map, presentation);
    ASSERT_EQ(s.state.live.slots.current, static_cast<std::uint8_t>(k_w3));
    EXPECT_EQ(s.state.live.slots.spin_ns, k_tick) << "from 0, plus this held tick";
    EXPECT_TRUE(presentation.spin_rising);
    EXPECT_FALSE(s.output.fire_requested);
}

TEST(StepSpinTest, ANonSpinupWeaponNeverSpinsAndFiresOnItsFirstPress) {
    GameMap const map = flatMap();
    PlayerState state = agentOf(suit::SuitType::k_light);
    state.spawn.loadout.weapons[k_w1] = WeaponType::k_pistol;
    state.live.slots.magazine_rounds[k_w1] = magazineRounds(WeaponType::k_pistol);
    state.live.slots.current = static_cast<std::uint8_t>(k_w1);
    ASSERT_EQ(weaponSpinup(WeaponType::k_pistol), 0 * ns);

    PlayerInputState pressed = holding(state, true);
    pressed.intents.fire_pressed = true;
    TickPoint now = tickFromNanos(0);
    AgentPresentation presentation;
    AgentStep s = stepFolded(state, pressed, now, map, presentation);
    EXPECT_TRUE(s.output.fire_requested) << "no spin-up: the first press fires at once";
    for (int i = 0; i < 20; ++i) {
        EXPECT_EQ(s.state.live.slots.spin_ns, 0 * ns) << i;
        EXPECT_FALSE(presentation.spin_rising) << i;
        s = stepFolded(s.state, holding(s.state, true), now, map, presentation);
    }
}

TEST(StepSpinTest, ASpawnHeldBodyDoesNotSpinWithFireHeld) {
    GameMap const map = flatMap();
    PlayerState state = chaingunner(WeaponType::k_chaingun_s);
    state.live.vitals.spawn_hold_remaining_ns = 3 * k_tick;
    state.spawn.hold_until_release = true;
    TickPoint now = tickFromNanos(0);
    AgentPresentation presentation;
    for (int i = 0; i < 10; ++i) {
        AgentStep const s = stepFolded(state, holding(state, true), now, map, presentation);
        state = s.state;
        ASSERT_GT(state.live.vitals.spawn_hold_remaining_ns, 0 * ns) << "test setup: still held";
        EXPECT_EQ(state.live.slots.spin_ns, 0 * ns) << i;
        EXPECT_FALSE(presentation.spin_rising) << i;
        EXPECT_FALSE(s.output.fire_requested) << i;
    }
}

// --- laserWanted / nextLaserWarmup / laserShown ---

TEST(LaserWantedTest, OffTheLargeCarrierItIsTheLaserKeyAlone) {
    PlayerState p = heavyWithMortar();
    TickPoint const now = tickFromNanos(1'000'000'000);
    ASSERT_FALSE(guidedCarrierCurrent(p));
    for (bool const on : {false, true}) {
        for (bool const off : {false, true}) {
            p.live.look.laser_on = on;
            p.live.look.guided = !off;
            EXPECT_EQ(laserWanted(p, now), on) << on << off;
        }
    }
}

TEST(LaserWantedTest, OnTheLargeCarrierItWaitsForTheDrawAndTheLatch) {
    PlayerState p = heavyWithMortar();
    p.live.slots.current = static_cast<std::uint8_t>(k_w4);
    ASSERT_TRUE(guidedCarrierCurrent(p));
    NanosecondI64 const draw =
        slotSwitchDuration(p.spawn.suit_type, p.spawn.loadout.weapons, InventorySlot::k_weapon_4);
    TickPoint const switched = tickFromNanos(1'000'000'000);
    p.live.look.laser_on = false;
    p.live.look.guided = true;

    EXPECT_TRUE(laserWanted(p, switched)) << "no switched_at: drawn";
    p.live.slots.switched_at = switched;
    EXPECT_FALSE(laserWanted(p, switched));
    EXPECT_FALSE(laserWanted(p, switched + draw - 1 * ns));
    EXPECT_TRUE(laserWanted(p, switched + draw));
    EXPECT_TRUE(laserWanted(p, switched + draw + k_tick));
    p.live.look.guided = false;
    EXPECT_FALSE(laserWanted(p, switched + draw));
    p.live.slots.switched_at.reset();
    EXPECT_FALSE(laserWanted(p, switched));
}

TEST(NextLaserWarmupTest, WantedGrowsByDtAndReachesTheCapAfterExactlyTheWarmupTicks) {
    PlayerState p = agentOf(suit::SuitType::k_medium);
    p.live.look.laser_on = true;
    TickPoint const now = tickFromNanos(0);
    std::int64_t const n = ticksOf(k_laser_warmup_ns);
    for (std::int64_t i = 1; i <= n + 2; ++i) {
        p.live.look.laser_warmup_ns = nextLaserWarmup(p, now, k_tick);
        if (i < n) EXPECT_LT(p.live.look.laser_warmup_ns, k_laser_warmup_ns) << i;
        EXPECT_EQ(p.live.look.laser_warmup_ns, std::min(i, n) * k_tick) << i;
    }
    EXPECT_EQ(p.live.look.laser_warmup_ns, k_laser_warmup_ns);
}

TEST(NextLaserWarmupTest, NotWantedDropsToZeroFromAnyValue) {
    PlayerState p = agentOf(suit::SuitType::k_medium);
    p.live.look.laser_on = false;
    for (NanosecondI64 const prev : {NanosecondI64{0 * ns}, k_tick, k_laser_warmup_ns}) {
        p.live.look.laser_warmup_ns = prev;
        EXPECT_EQ(nextLaserWarmup(p, tickFromNanos(0), k_tick), 0 * ns);
    }
}

TEST(LaserShownTest, BelowTheWarmupItIsOffWhateverTheFlags) {
    for (bool const large : {false, true}) {
        PlayerState p = heavyWithMortar();
        if (large) p.live.slots.current = static_cast<std::uint8_t>(k_w4);
        p.live.look.laser_warmup_ns = k_laser_warmup_ns - k_tick;
        for (bool const on : {false, true}) {
            for (bool const off : {false, true}) {
                p.live.look.laser_on = on;
                p.live.look.guided = !off;
                EXPECT_FALSE(laserShown(p)) << large << on << off;
            }
        }
    }
}

TEST(LaserShownTest, AtTheWarmupItFollowsTheSmallOrLargeRule) {
    for (bool const large : {false, true}) {
        PlayerState p = heavyWithMortar();
        if (large) p.live.slots.current = static_cast<std::uint8_t>(k_w4);
        p.live.look.laser_warmup_ns = k_laser_warmup_ns;
        for (bool const on : {false, true}) {
            for (bool const off : {false, true}) {
                p.live.look.laser_on = on;
                p.live.look.guided = !off;
                EXPECT_EQ(laserShown(p), large ? !off : on) << large << on << off;
            }
        }
    }
}

// --- step(): the wrist laser ---

TEST(StepLaserTest, HeldLaserShowsOnTheWarmupTickAndDropsTheTickItIsReleased) {
    GameMap const map = flatMap();
    PlayerState state = agentOf(suit::SuitType::k_medium);
    PlayerInputState in;
    in.controls.laser_held = true;
    TickPoint now = tickFromNanos(0);
    std::int64_t const n = ticksOf(k_laser_warmup_ns);
    for (std::int64_t i = 1; i <= n; ++i) {
        state = stepOnce(state, in, now, map).state;
        EXPECT_EQ(laserShown(state), i == n) << "held tick " << i;
    }
    in.controls.laser_held = false;
    state = stepOnce(state, in, now, map).state;
    EXPECT_FALSE(laserShown(state));
    EXPECT_EQ(state.live.look.laser_warmup_ns, 0 * ns);
}

TEST(StepLaserTest, AHeavysLargeWeaponLasersFromTheWarmupTickCountingTheDrawFinishedTick) {
    GameMap const map = flatMap();
    PlayerState state = heavyWithMortar();
    state.live.look.guided = true;
    NanosecondI64 const draw = slotSwitchDuration(
        state.spawn.suit_type, state.spawn.loadout.weapons, InventorySlot::k_weapon_4);
    ASSERT_EQ(toNanos(draw) % k_physics_tick_ns, 0) << "test setup: a whole-tick draw";

    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(k_w4);
    TickPoint now = tickFromNanos(0);
    state = stepOnce(state, in, now, map).state;
    ASSERT_TRUE(guidedCarrierCurrent(state));
    ASSERT_TRUE(state.live.slots.switched_at.has_value());
    TickPoint const drawn = *state.live.slots.switched_at + draw;
    std::int64_t const n = ticksOf(k_laser_warmup_ns);
    TickPoint const first_shown = drawn + (n - 1) * k_tick;

    EXPECT_FALSE(laserShown(state));
    while (now < first_shown + 2 * k_tick) {
        state = stepOnce(state, in, now, map).state;
        EXPECT_EQ(laserShown(state), now >= first_shown) << toNanos(now - drawn) << " ns past draw";
    }
}

}  // namespace
}  // namespace unbound
