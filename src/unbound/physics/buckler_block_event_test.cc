/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// stepWorld's BucklerBlockEvents and the buckler_blocked presentation sample, on the flat floor the
// way the app steps the world. Agent A raises a buckler (or holds a sword for the reference run
// that says which hits land and who they are credited to), agent B fires at it; A never fires, so
// the buckler stays up until a hit drops it. No weapon's damage or energy number is written here.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/payload_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr auto k_melee = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr auto k_side = static_cast<std::size_t>(InventorySlot::k_weapon_1);
NanosecondI64 const k_tick = k_physics_tick_ns * ns;
constexpr std::uint64_t k_a = 1;
constexpr std::uint64_t k_b = 2;
constexpr int k_raise_tick = 5;
// The first tick index whose step is at least k_buckler_setup past the raise.
int const k_setup_ticks = static_cast<int>(k_buckler_setup / k_tick);
int const k_fire_after_setup = k_raise_tick + k_setup_ticks + 10;
constexpr std::int32_t k_per_hp = k_buckler_energy_per_hitpoint;

std::uint16_t const k_yaw_plus_x = yawToQuantum(0.0);
std::uint16_t const k_yaw_minus_x = yawToQuantum(std::numbers::pi);

struct Scenario {
    suit::SuitType a_suit = suit::SuitType::k_heavy;
    WeaponType a_melee = WeaponType::k_buckler;
    bool a_faces_b = true;
    std::uint8_t a_team = 1;
    WeaponType b_weapon = WeaponType::k_pistol;
    std::int64_t apart_mm = 2500;
    double b_pitch_rad = 0.0;
    bool b_fires = true;
    // B keeps the trigger held from the fire tick on (a stream).
    bool b_holds_fire = false;
    int fire_tick = k_fire_after_setup;
    // An armed explosive mine owned by B appears touching A's front on the fire tick.
    bool mine = false;
    // From the fire tick until the first hit on A: A's pool is held at this value.
    std::optional<std::int32_t> a_energy;
    // From the fire tick on: A is spawn-held.
    bool a_held = false;
    // From the fire tick until the first hit: A has no shield and 1 armour.
    bool a_fragile = false;
    // From the fire tick until the first hit: A's shield is held at this value.
    std::optional<std::int32_t> a_shield;
    bool with_events = true;
    int ticks = 200;
};

struct Tick {
    TickPoint now;
    std::vector<BucklerBlockEvent> blocks;
    std::vector<DamageEvent> damage_on_a;
    std::optional<PresentationSample> a_sample;
    std::optional<PlayerState> a_after;
};

struct Trace {
    std::vector<Tick> ticks;
    WorldState world;
    WorldPresentation presentation;
};

void armB(PlayerState& p, WeaponType w) {
    if (w == WeaponType::k_boom_blaster) {
        for (std::size_t i = 1; i <= 4; ++i) {
            auto weapons = p.spawn.loadout.weapons;
            weapons[i] = w;
            if (holdClassForSlot(p.spawn.suit_type, static_cast<InventorySlot>(i), weapons) ==
                HoldClass::k_large) {
                p.spawn.loadout.weapons = weapons;
                p.live.slots.current = static_cast<std::uint8_t>(i);
                if (hasMagazine(w)) p.live.slots.magazine_rounds[i] = magazineRounds(w);
                return;
            }
        }
        ADD_FAILURE() << "no slot of the heavy holds the boom blaster";
        return;
    }
    p.spawn.loadout.weapons[k_side] = w;
    p.live.slots.magazine_rounds[k_side] = magazineRounds(w);
    p.live.slots.current = static_cast<std::uint8_t>(k_side);
}

PlayerState agentOf(std::uint64_t id, WeaponType melee, std::uint8_t team, std::int64_t x_mm,
                    suit::SuitType suit = suit::SuitType::k_heavy) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.spawn.team_id = team;
    p.spawn.loadout.weapons[k_melee] = melee;
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.grounded = true;
    p.live.body.position.x = exactLengthFromMm(x_mm);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

PlayerState* findAgent(WorldState& w, std::uint64_t id) {
    for (PlayerState& p : w.agents)
        if (p.spawn.agent_id == id) return &p;
    return nullptr;
}

DeployableState armedMineTouching(PlayerState const& a) {
    DeployableState mine;
    mine.spawn.id = 77;
    mine.spawn.owner = k_b;
    mine.spawn.kind = DeployableKind::k_mine;
    mine.spawn.payload = weapon::PayloadType::k_explosive;
    mine.spawn.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    std::int64_t const x =
        static_cast<std::int64_t>(suit::describe(a.spawn.suit_type).radius.numerical_value_in(mm)) +
        150;
    mine.live.center = Vec3Point<ExactLength>{
        a.live.body.position.x + exactLengthFromMm(x), a.live.body.position.y,
        exactLengthFromMm(std::llround(bucklerCentreMm(a).z))};
    mine.spawn.mine_hovers = true;
    mine.live.hitpoints = k_mine_hitpoints;
    mine.spawn.hitpoints_max = k_mine_hitpoints;
    mine.live.mine_armed = true;
    mine.live.mine_arm_remaining_ns = 0 * ns;
    return mine;
}

Vec3Point<ExactLength> roundedMm(Vec3<double> const& v);

Trace runOf(Scenario const& r) {
    GameMap const map = flatFloor();
    WorldState w;
    w.rules.friendly_fire = false;
    w.agents = {agentOf(k_a, r.a_melee, r.a_team, 0, r.a_suit),
                agentOf(k_b, WeaponType::k_sword, 2, r.apart_mm)};
    armB(w.agents[1], r.b_weapon);
    Trace run;
    bool hit = false;
    for (int i = 0; i < r.ticks; ++i) {
        if (PlayerState* a = findAgent(w, k_a); a != nullptr && i >= r.fire_tick) {
            if (r.a_held) a->live.vitals.spawn_hold_remaining_ns = k_tick * 1000;
            if (!hit && r.a_energy) a->live.vitals.energy = *r.a_energy;
            if (!hit && r.a_shield) a->live.vitals.shield = *r.a_shield;
            if (!hit && r.a_fragile) {
                a->live.vitals.shield = 0;
                a->live.vitals.armor = 1;
            }
            if (r.mine && i == r.fire_tick) w.deployables.push_back(armedMineTouching(*a));
        }
        WorldInput input;
        for (PlayerState const& p : w.agents) {
            PlayerInputState in;
            in.controls.tick = w.tick + k_tick;
            if (p.spawn.agent_id == k_a) {
                in.controls.view_yaw = r.a_faces_b ? k_yaw_plus_x : k_yaw_minus_x;
                in.intents.melee_pressed = i == k_raise_tick;
                in.controls.melee_held = i >= k_raise_tick;
            } else {
                in.controls.view_yaw = k_yaw_minus_x;
                in.controls.view_pitch = pitchToQuantum(r.b_pitch_rad);
                // A level shot aims at A's capsule centre, whatever A's suit.
                if (PlayerState* a = findAgent(w, k_a); a != nullptr && r.b_pitch_rad == 0.0)
                    in.controls.aim_target = roundedMm(bucklerCentreMm(*a));
                bool const fire = r.b_fires && i == r.fire_tick;
                in.intents.fire_pressed = fire;
                in.controls.fire_held = fire || (r.b_fires && r.b_holds_fire && i >= r.fire_tick);
            }
            input.agent_inputs.push_back(AgentInput(in));
        }
        WorldState const before = w;
        WorldStepEvents events;
        w = stepWorld(w, input, map, nullptr, r.with_events ? &events : nullptr);
        run.presentation = foldWorldPresentation(run.presentation, before, w, events);
        Tick t;
        t.now = w.tick;
        t.blocks = events.buckler_blocks;
        for (DamageEvent const& e : events.damage)
            if (e.target_agent == k_a) t.damage_on_a.push_back(e);
        for (PresentationSample const& s : events.presentation)
            if (s.agent_id == k_a) t.a_sample = s;
        if (PlayerState* a = findAgent(w, k_a)) t.a_after = *a;
        hit = hit || !t.blocks.empty() || !t.damage_on_a.empty();
        run.ticks.push_back(t);
    }
    run.world = w;
    return run;
}

std::optional<std::size_t> firstBlockTick(Trace const& r) {
    for (std::size_t i = 0; i < r.ticks.size(); ++i)
        if (!r.ticks[i].blocks.empty()) return i;
    return std::nullopt;
}

std::optional<std::size_t> firstDamageTick(Trace const& r) {
    for (std::size_t i = 0; i < r.ticks.size(); ++i)
        if (!r.ticks[i].damage_on_a.empty()) return i;
    return std::nullopt;
}

std::size_t blockCount(Trace const& r) {
    std::size_t n = 0;
    for (Tick const& t : r.ticks) n += t.blocks.size();
    return n;
}

std::size_t damageCount(Trace const& r) {
    std::size_t n = 0;
    for (Tick const& t : r.ticks) n += t.damage_on_a.size();
    return n;
}

Vec3Point<ExactLength> roundedMm(Vec3<double> const& v) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(v.x)),
                                  exactLengthFromMm(std::llround(v.y)),
                                  exactLengthFromMm(std::llround(v.z))};
}

// Every block of `run` names A, is credited and named as the sword run's first hit on A is, and
// sits at A's buckler centre that tick.
void expectFieldsAsDocumented(Trace const& run, Trace const& sword, std::string_view what) {
    std::optional<std::size_t> const ref = firstDamageTick(sword);
    ASSERT_TRUE(ref.has_value()) << what << ": the reference hit lands";
    DamageEvent const& d = sword.ticks[*ref].damage_on_a.front();
    for (Tick const& t : run.ticks) {
        for (BucklerBlockEvent const& e : t.blocks) {
            EXPECT_EQ(e.target_agent, k_a) << what;
            EXPECT_EQ(e.source_owner, d.source_owner) << what;
            EXPECT_EQ(e.weapon, d.weapon) << what;
            EXPECT_GT(e.absorbed, 0) << what;
            ASSERT_TRUE(t.a_after.has_value()) << what;
            Vec3Point<ExactLength> const expected = roundedMm(bucklerCentreMm(*t.a_after));
            EXPECT_QUANTITY_EQ(e.position.x, expected.x) << what;
            EXPECT_QUANTITY_EQ(e.position.y, expected.y) << what;
            EXPECT_QUANTITY_EQ(e.position.z, expected.z) << what;
        }
    }
}

// The disc launcher aimed at the floor short of A: its splash alone reaches A.
constexpr double k_disc_floor_pitch_rad = -0.3;

// --- Each emitter, facing and past the setup ---

TEST(BucklerBlockEventTest, APistolDirectHitRaisesOneEventWithTheDocumentedFields) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        Trace const run = runOf({.a_suit = row.type});
        Trace const sword = runOf({.a_suit = row.type, .a_melee = WeaponType::k_sword});
        EXPECT_EQ(blockCount(run), 1U) << row.name;
        expectFieldsAsDocumented(run, sword, row.name);
        std::optional<std::size_t> const ref = firstDamageTick(sword);
        ASSERT_TRUE(ref.has_value()) << row.name;
        EXPECT_EQ(sword.ticks[*ref].damage_on_a.front().source_owner, k_b) << row.name;
    }
}

TEST(BucklerBlockEventTest, ADiscSplashRaisesOneEventWithTheDocumentedFields) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        Scenario const s{.a_suit = row.type,
                         .b_weapon = WeaponType::k_disc_launcher_s,
                         .apart_mm = 10'000,
                         .b_pitch_rad = k_disc_floor_pitch_rad};
        Scenario sw = s;
        sw.a_melee = WeaponType::k_sword;
        Trace const run = runOf(s);
        EXPECT_EQ(blockCount(run), 1U) << row.name;
        expectFieldsAsDocumented(run, runOf(sw), row.name);
    }
}

TEST(BucklerBlockEventTest, AMineBlastRaisesOneEventWithTheDocumentedFields) {
    Scenario const s{.b_fires = false, .mine = true};
    Scenario sw = s;
    sw.a_melee = WeaponType::k_sword;
    Trace const run = runOf(s);
    EXPECT_EQ(blockCount(run), 1U);
    expectFieldsAsDocumented(run, runOf(sw), "mine");
}

TEST(BucklerBlockEventTest, BoomBlasterPartsRaiseEventsWithTheDocumentedFields) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        Scenario const s{.a_suit = row.type, .b_weapon = WeaponType::k_boom_blaster};
        Scenario sw = s;
        sw.a_melee = WeaponType::k_sword;
        Trace const run = runOf(s);
        EXPECT_GE(blockCount(run), 1U) << row.name;
        expectFieldsAsDocumented(run, runOf(sw), row.name);
    }
}

// --- No event ---

TEST(BucklerBlockEventTest, AHitFromBehindRaisesNoEvent) {
    Trace const run = runOf({.a_faces_b = false});
    EXPECT_GT(damageCount(run), 0U) << "the round reaches the body";
    EXPECT_EQ(blockCount(run), 0U);
}

TEST(BucklerBlockEventTest, AHitDuringTheSetupRaisesNoEvent) {
    Trace const run = runOf({.fire_tick = k_raise_tick + 1});
    std::optional<std::size_t> const hit = firstDamageTick(run);
    ASSERT_TRUE(hit.has_value()) << "the round reaches the body";
    ASSERT_LT(static_cast<int>(*hit) - k_raise_tick, k_setup_ticks) << "test setup: within setup";
    EXPECT_EQ(blockCount(run), 0U);
}

TEST(BucklerBlockEventTest, ATeammateWithFriendlyFireOffRaisesNoEvent) {
    ASSERT_EQ(blockCount(runOf({})), 1U) << "test setup: the same round from an enemy is blocked";
    Trace const run = runOf({.a_team = 2});
    EXPECT_EQ(blockCount(run), 0U);
}

TEST(BucklerBlockEventTest, ASpawnHeldTargetRaisesNoEvent) {
    ASSERT_EQ(blockCount(runOf({})), 1U) << "test setup: the same round on a live A is blocked";
    Trace const run = runOf({.a_held = true});
    EXPECT_EQ(blockCount(run), 0U);
}

// --- Order and a partial block ---

Scenario discDirect() { return {.b_weapon = WeaponType::k_disc_launcher_s, .apart_mm = 10'000}; }

TEST(BucklerBlockEventTest, ADiscDirectHitIsBlockedBeforeItsOwnContactBlast) {
    // A pool too small for the direct hit: only the first damage instance meets a raised buckler.
    Scenario low = discDirect();
    low.a_energy = 3 * k_per_hp;
    Scenario down = discDirect();
    down.a_melee = WeaponType::k_sword;
    Trace const run = runOf(low);
    Trace const sword = runOf(down);
    std::optional<std::size_t> const i = firstBlockTick(run);
    ASSERT_TRUE(i.has_value());
    std::optional<std::size_t> const j = firstDamageTick(sword);
    ASSERT_TRUE(j.has_value());
    auto amount_of = [](Tick const& t, DamageSource src) {
        std::int32_t sum = 0;
        int n = 0;
        for (DamageEvent const& e : t.damage_on_a)
            if (e.source == src) sum += e.amount, ++n;
        return n > 0 ? std::optional<std::int32_t>(sum) : std::nullopt;
    };
    ASSERT_TRUE(amount_of(sword.ticks[*j], DamageSource::k_projectile).has_value())
        << "test setup: the disc hits A directly";
    ASSERT_TRUE(amount_of(sword.ticks[*j], DamageSource::k_explosion).has_value())
        << "test setup: its contact blast lands in the same tick";
    ASSERT_EQ(run.ticks[*i].blocks.size(), 1U);
    EXPECT_TRUE(run.ticks[*i].blocks.front().dropped);
    // The blocked instance is the direct hit: its body share is smaller than without the buckler.
    std::optional<std::int32_t> const direct = amount_of(run.ticks[*i], DamageSource::k_projectile);
    ASSERT_TRUE(direct.has_value());
    EXPECT_LT(*direct, *amount_of(sword.ticks[*j], DamageSource::k_projectile));
}

// A full pool takes the direct hit and its contact blast whole: two events, the direct hit's
// first. In the reference run (buckler turned away) the shield covers the direct hit whole, so
// its first DamageEvent amount is the direct hit's hitpoints unreduced; the blast meets what is
// left of the shield and the rest is armour-reduced, so the second event is checked through the
// energy sum instead.
TEST(BucklerBlockEventTest, AFullPoolBlocksADiscDirectHitThenItsContactBlast) {
    Scenario const full = discDirect();
    Scenario quiet = full;
    quiet.b_fires = false;
    Scenario down = full;
    down.a_faces_b = false;
    down.a_shield = 100 * PlayerState{}.live.vitals.shield;
    Trace const run = runOf(full);
    Trace const still = runOf(quiet);
    Trace const sword = runOf(down);
    std::optional<std::size_t> const i = firstBlockTick(run);
    ASSERT_TRUE(i.has_value());
    std::optional<std::size_t> const j = firstDamageTick(sword);
    ASSERT_TRUE(j.has_value());
    ASSERT_EQ(*i, *j) << "the same impact tick";
    std::vector<DamageEvent> const& ref = sword.ticks[*j].damage_on_a;
    ASSERT_EQ(ref.size(), 2U) << "test setup: a direct hit and its contact blast";
    ASSERT_EQ(ref[0].source, DamageSource::k_projectile);
    ASSERT_EQ(ref[1].source, DamageSource::k_explosion);
    std::vector<BucklerBlockEvent> const& blocks = run.ticks[*i].blocks;
    ASSERT_EQ(blocks.size(), 2U);
    EXPECT_EQ(blocks[0].absorbed, ref[0].amount) << "the direct hit first";
    EXPECT_GT(blocks[1].absorbed, 0) << "then its contact blast";
    EXPECT_FALSE(blocks[0].dropped);
    EXPECT_TRUE(run.ticks[*i].damage_on_a.empty());
    ASSERT_TRUE(run.ticks[*i].a_after.has_value());
    ASSERT_TRUE(still.ticks[*i].a_after.has_value());
    EXPECT_EQ(
        still.ticks[*i].a_after->live.vitals.energy - run.ticks[*i].a_after->live.vitals.energy,
        (blocks[0].absorbed + blocks[1].absorbed) * k_per_hp);
}

TEST(BucklerBlockEventTest, APartialBlockRaisesTheEventAndADamageEventAndDrops) {
    Trace const run = runOf({.a_energy = 3 * k_per_hp});
    std::optional<std::size_t> const i = firstBlockTick(run);
    ASSERT_TRUE(i.has_value());
    Tick const& t = run.ticks[*i];
    ASSERT_EQ(t.blocks.size(), 1U);
    EXPECT_TRUE(t.blocks.front().dropped);
    EXPECT_GT(t.blocks.front().absorbed, 0);
    EXPECT_FALSE(t.damage_on_a.empty()) << "the rest reached the body";
    ASSERT_TRUE(t.a_after.has_value());
    EXPECT_FALSE(t.a_after->live.melee.deployed);
}

TEST(BucklerBlockEventTest, AWholeBlockWithPoolToSpareKeepsTheBucklerUpAndRaisesNoDamageEvent) {
    Trace const full = runOf({});
    std::optional<std::size_t> const i = firstBlockTick(full);
    ASSERT_TRUE(i.has_value());
    EXPECT_FALSE(full.ticks[*i].blocks.front().dropped);
    EXPECT_TRUE(full.ticks[*i].damage_on_a.empty());
}

// --- Presentation ---

void expectSampleExactlyOnBlockTicks(Trace const& run, std::string_view what) {
    for (std::size_t i = 0; i < run.ticks.size(); ++i) {
        Tick const& t = run.ticks[i];
        bool blocked = false;
        for (BucklerBlockEvent const& e : t.blocks) blocked = blocked || e.target_agent == k_a;
        if (!t.a_after.has_value()) continue;
        ASSERT_TRUE(t.a_sample.has_value()) << what << " tick " << i;
        EXPECT_EQ(t.a_sample->buckler_blocked, blocked) << what << " tick " << i;
    }
}

TEST(BucklerBlockEventTest, TheWieldersSampleIsBucklerBlockedExactlyOnBlockTicks) {
    Trace const pistol = runOf({});
    ASSERT_TRUE(firstBlockTick(pistol).has_value());
    expectSampleExactlyOnBlockTicks(pistol, "pistol");
    Trace const boom = runOf({.b_weapon = WeaponType::k_boom_blaster});
    ASSERT_TRUE(firstBlockTick(boom).has_value());
    expectSampleExactlyOnBlockTicks(boom, "boom blaster");
    Trace const behind = runOf({.a_faces_b = false});
    expectSampleExactlyOnBlockTicks(behind, "from behind");
}

TEST(BucklerBlockEventTest, AWielderKilledInTheBlockTickHasNoSample) {
    Scenario s = discDirect();
    s.a_energy = 3 * k_per_hp;
    s.a_fragile = true;
    Trace const run = runOf(s);
    std::optional<std::size_t> const i = firstBlockTick(run);
    ASSERT_TRUE(i.has_value());
    EXPECT_FALSE(run.ticks[*i].a_after.has_value()) << "test setup: the rest kills A";
    EXPECT_FALSE(run.ticks[*i].a_sample.has_value());
}

// --- Blocks never change the state ---

TEST(BucklerBlockEventTest, StepWorldWithoutEventsReturnsTheSameWorld) {
    for (Scenario s : {Scenario{}, discDirect()}) {
        s.ticks = 120;
        Trace const with = runOf(s);
        ASSERT_GT(blockCount(with), 0U);
        s.with_events = false;
        Trace const without = runOf(s);
        EXPECT_EQ(serializeWorldState(with.world), serializeWorldState(without.world));
    }
}

// --- Smoke: one pistol round at a raised, facing buckler ---

TEST(BucklerBlockEventSmokeTest, APistolRoundAtAFacingBucklerIsOneBlockEventAndAPresentationStamp) {
    Trace const quiet = runOf({.b_fires = false});
    Trace const facing = runOf({});
    std::optional<std::size_t> const i = firstBlockTick(facing);
    ASSERT_TRUE(i.has_value());
    Tick const& t = facing.ticks[*i];
    ASSERT_EQ(t.blocks.size(), 1U);
    EXPECT_EQ(t.blocks.front().source_owner, k_b);
    EXPECT_EQ(t.blocks.front().target_agent, k_a);
    EXPECT_EQ(t.blocks.front().weapon, WeaponType::k_pistol);
    EXPECT_TRUE(t.damage_on_a.empty());
    EXPECT_EQ(damageCount(facing), 0U);
    ASSERT_TRUE(t.a_after.has_value());
    ASSERT_TRUE(quiet.ticks[*i].a_after.has_value());
    EXPECT_EQ(t.a_after->live.vitals.shield, quiet.ticks[*i].a_after->live.vitals.shield);
    EXPECT_EQ(t.a_after->live.vitals.armor, quiet.ticks[*i].a_after->live.vitals.armor);
    EXPECT_EQ(quiet.ticks[*i].a_after->live.vitals.energy - t.a_after->live.vitals.energy,
              t.blocks.front().absorbed * k_per_hp);
    EXPECT_EQ(presentationOf(facing.presentation, k_a).last_buckler_block, t.now);
    EXPECT_FALSE(presentationOf(quiet.presentation, k_a).last_buckler_block.has_value());
}

// --- buckler_broke: the pool against the hit ---

// The hitpoints one pistol round takes off a raised buckler with pool to spare.
std::int32_t pistolAbsorbed() {
    Trace const full = runOf({});
    std::optional<std::size_t> const i = firstBlockTick(full);
    EXPECT_TRUE(i.has_value());
    if (!i.has_value()) return 0;
    EXPECT_EQ(full.ticks[*i].blocks.size(), 1U);
    EXPECT_FALSE(full.ticks[*i].blocks.front().dropped) << "test setup: a full pool holds";
    return full.ticks[*i].blocks.front().absorbed;
}

// Whether any step of `run` gave A a sample with buckler_broke, and whether each sample's flag is
// the OR of `dropped` over that step's events on A.
bool brokeAndMatchesDropped(Trace const& run, std::string_view what) {
    bool broke = false;
    for (std::size_t i = 0; i < run.ticks.size(); ++i) {
        Tick const& t = run.ticks[i];
        if (!t.a_sample.has_value()) continue;
        bool dropped = false;
        for (BucklerBlockEvent const& e : t.blocks)
            dropped = dropped || (e.target_agent == k_a && e.dropped);
        EXPECT_EQ(t.a_sample->buckler_broke, dropped) << what << " tick " << i;
        if (t.a_sample->buckler_broke) EXPECT_TRUE(t.a_sample->buckler_blocked) << what;
        broke = broke || t.a_sample->buckler_broke;
    }
    return broke;
}

TEST(BucklerBrokeSampleTest, APoolAboveTheHitsCostDoesNotBreak) {
    std::int32_t const d = pistolAbsorbed();
    ASSERT_GT(d, 0);
    // A second's passive drain of margin: the tick's own drain cannot bring the pool down to the
    // hit's cost.
    Trace const run = runOf({.a_energy = d * k_per_hp + k_buckler_drain_per_second});
    ASSERT_TRUE(firstBlockTick(run).has_value());
    EXPECT_FALSE(brokeAndMatchesDropped(run, "above"));
}

TEST(BucklerBrokeSampleTest, APoolExactlyTheHitsCostBreaks) {
    std::int32_t const d = pistolAbsorbed();
    ASSERT_GT(d, 0);
    Trace const run = runOf({.a_energy = d * k_per_hp});
    ASSERT_TRUE(firstBlockTick(run).has_value());
    EXPECT_TRUE(brokeAndMatchesDropped(run, "exact"));
}

TEST(BucklerBrokeSampleTest, APoolOneBelowTheHitsCostBreaks) {
    std::int32_t const d = pistolAbsorbed();
    ASSERT_GT(d, 0);
    Trace const run = runOf({.a_energy = d * k_per_hp - 1});
    ASSERT_TRUE(firstBlockTick(run).has_value());
    EXPECT_TRUE(brokeAndMatchesDropped(run, "one below"));
}

TEST(BucklerBrokeSampleTest, APoolOfOneDoesNotBreak) {
    Trace const run = runOf({.a_energy = 1});
    EXPECT_FALSE(brokeAndMatchesDropped(run, "pool of one"));
}

TEST(BucklerBrokeSampleTest, ADiscWhoseBlastBreaksAfterACoveredDirectHitBreaks) {
    Trace const full = runOf(discDirect());
    std::optional<std::size_t> const i = firstBlockTick(full);
    ASSERT_TRUE(i.has_value());
    ASSERT_EQ(full.ticks[*i].blocks.size(), 2U) << "test setup: direct hit then contact blast";
    std::int32_t const direct = full.ticks[*i].blocks[0].absorbed;
    ASSERT_GT(full.ticks[*i].blocks[1].absorbed, 1) << "test setup: the blast costs > 1 hitpoint";
    Scenario s = discDirect();
    s.a_energy = (direct + 1) * k_per_hp;  // covers the direct hit, not the blast
    Trace const run = runOf(s);
    std::optional<std::size_t> const j = firstBlockTick(run);
    ASSERT_TRUE(j.has_value());
    Tick const& t = run.ticks[*j];
    ASSERT_EQ(t.blocks.size(), 2U);
    EXPECT_FALSE(t.blocks[0].dropped) << "the direct hit is covered";
    EXPECT_TRUE(t.blocks[1].dropped) << "the blast breaks it";
    ASSERT_TRUE(t.a_sample.has_value());
    EXPECT_TRUE(t.a_sample->buckler_broke);
    EXPECT_TRUE(brokeAndMatchesDropped(run, "disc"));
}

TEST(BucklerBrokeSampleTest, AWielderKilledByTheBreakingHitHasNoSample) {
    Scenario s = discDirect();
    s.a_energy = 3 * k_per_hp;
    s.a_fragile = true;
    Trace const run = runOf(s);
    std::optional<std::size_t> const i = firstBlockTick(run);
    ASSERT_TRUE(i.has_value());
    bool dropped = false;
    for (BucklerBlockEvent const& e : run.ticks[*i].blocks) dropped = dropped || e.dropped;
    ASSERT_TRUE(dropped) << "test setup: the hit breaks the buckler";
    EXPECT_FALSE(run.ticks[*i].a_after.has_value()) << "test setup: the rest kills A";
    EXPECT_FALSE(run.ticks[*i].a_sample.has_value());
}

// --- Smoke: a chaingun stream breaks a light wielder's buckler ---

TEST(BucklerBrokeSmokeTest, AChaingunStreamBreaksALightBucklerAndTheFoldStampsThatTick) {
    Trace const run = runOf({.a_suit = suit::SuitType::k_light,
                             .b_weapon = WeaponType::k_chaingun_s,
                             .b_holds_fire = true,
                             .ticks = 600});
    std::optional<std::size_t> brk;
    for (std::size_t i = 0; i < run.ticks.size() && !brk; ++i)
        for (BucklerBlockEvent const& e : run.ticks[i].blocks)
            if (e.target_agent == k_a && e.dropped) brk = i;
    ASSERT_TRUE(brk.has_value()) << "the stream breaks the buckler";
    Tick const& t = run.ticks[*brk];
    ASSERT_TRUE(t.a_sample.has_value()) << "test setup: A survives the break";
    EXPECT_TRUE(t.a_sample->buckler_broke);
    EXPECT_TRUE(t.a_sample->buckler_blocked);
    for (std::size_t i = 0; i < *brk; ++i)
        if (run.ticks[i].a_sample.has_value())
            EXPECT_FALSE(run.ticks[i].a_sample->buckler_broke) << "tick " << i;
    // Fold only up to the break so later blocks cannot move the stamp.
    Scenario cut{.a_suit = suit::SuitType::k_light,
                 .b_weapon = WeaponType::k_chaingun_s,
                 .b_holds_fire = true,
                 .ticks = static_cast<int>(*brk) + 1};
    Trace const upto = runOf(cut);
    EXPECT_EQ(presentationOf(upto.presentation, k_a).last_buckler_break, t.now);
    EXPECT_FALSE(
        presentationOf(runOf({.b_fires = false}).presentation, k_a).last_buckler_break.has_value());
}

}  // namespace
}  // namespace unbound
