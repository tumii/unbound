/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/serialization.hpp"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/sync/byte_delta.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Round-trip: serialize -> deserialize must reproduce every authoritative
// field exactly. A deliberately
// varied fixture exercises both optional branches, non-zero cooldowns, multiple
// agents/projectiles/explosions, and a non-axis slice.
namespace unbound {
namespace {

// Every snapshot section plus the loadouts (what the Welcome carries).
constexpr SnapshotSections k_with_loadouts =
    SnapshotSections::k_full | SnapshotSections::k_loadouts;

// Fingerprints of the *serialized* fields, as exact integers (doubles bit-cast)
// so equality is unambiguous.
void appendOptTick(std::vector<std::int64_t>& sig, std::optional<TickPoint> const& o) {
    sig.push_back(o.has_value() ? 1 : 0);
    sig.push_back(o.has_value() ? toNanos(*o) : 0);
}

void appendVec3d(std::vector<std::int64_t>& sig, Vec3d const& v) {
    sig.push_back(std::bit_cast<std::int64_t>(v.x));
    sig.push_back(std::bit_cast<std::int64_t>(v.y));
    sig.push_back(std::bit_cast<std::int64_t>(v.z));
}

void appendPlayer(std::vector<std::int64_t>& sig, PlayerState const& p) {
    sig.push_back(static_cast<std::int64_t>(p.spawn.agent_id));
    sig.push_back(static_cast<std::int64_t>(p.live.projectiles_spawned));
    sig.push_back(toMillimeters(p.live.body.position.x));
    sig.push_back(toMillimeters(p.live.body.position.y));
    sig.push_back(toMillimeters(p.live.body.position.z));
    sig.push_back(toMillimeters(p.live.body.prev_position.x));
    sig.push_back(toMillimeters(p.live.body.prev_position.y));
    sig.push_back(toMillimeters(p.live.body.prev_position.z));
    sig.push_back(p.live.body.velocity.x.numerical_value_in(mm / s));
    sig.push_back(p.live.body.velocity.y.numerical_value_in(mm / s));
    sig.push_back(p.live.body.velocity.z.numerical_value_in(mm / s));
    sig.push_back(p.live.vitals.energy);
    sig.push_back(p.live.vitals.armor);
    sig.push_back(p.live.vitals.shield);
    appendOptTick(sig, p.live.vitals.last_damage);
    sig.push_back(static_cast<std::int64_t>(p.spawn.suit_type));
    sig.push_back(p.live.body.grounded ? 1 : 0);
    sig.push_back(p.spawn.team_id);
    sig.push_back(p.live.body.ski_locked ? 1 : 0);
    sig.push_back(std::llround(p.live.body.ski_normal.x * k_attach_normal_scale));
    sig.push_back(std::llround(p.live.body.ski_normal.y * k_attach_normal_scale));
    sig.push_back(std::llround(p.live.body.ski_normal.z * k_attach_normal_scale));
    sig.push_back(p.live.body.ski_lock_drain_millis);
    sig.push_back(p.live.body.jetting ? 1 : 0);
    sig.push_back(p.live.body.skiing ? 1 : 0);
    for (weapon::WeaponType const& w : p.spawn.loadout.weapons)
        sig.push_back(static_cast<std::int64_t>(w));
    sig.push_back(p.live.slots.current);
    for (NanosecondI64 const& c : p.live.slots.cooldown_remaining) sig.push_back(toNanos(c));
}

std::vector<std::int64_t> signature(WorldState const& w) {
    std::vector<std::int64_t> sig;
    sig.push_back(toNanos(w.tick));
    appendVec3d(sig, w.rules.slice.origin);
    appendVec3d(sig, w.rules.slice.direction);
    sig.push_back(static_cast<std::int64_t>(w.agents.size()));
    for (PlayerState const& a : w.agents) appendPlayer(sig, a);
    sig.push_back(static_cast<std::int64_t>(w.projectiles.size()));
    for (ProjectileState const& p : w.projectiles) {
        sig.push_back(static_cast<std::int64_t>(p.spawn.id));
        sig.push_back(static_cast<std::int64_t>(p.spawn.owner));
        sig.push_back(toNanos(p.spawn.spawn_timestamp));
        sig.push_back(toMillimeters(p.live.position.x));
        sig.push_back(toMillimeters(p.live.position.z));
        sig.push_back(p.live.velocity.x.numerical_value_in(mm / s));
        sig.push_back(static_cast<std::int64_t>(p.spawn.weapon));
        sig.push_back(p.live.should_despawn ? 1 : 0);
    }
    sig.push_back(static_cast<std::int64_t>(w.explosions.size()));
    for (Explosion const& e : w.explosions) {
        sig.push_back(toMillimeters(e.position.x));
        sig.push_back(static_cast<std::int64_t>(e.source_weapon));
        sig.push_back(toNanos(e.spawn_timestamp));
    }
    return sig;
}

PlayerState makeAgentAlpha() {
    PlayerState p;
    p.spawn.agent_id = 7;
    p.live.projectiles_spawned = 42;
    p.live.body.position = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 8901 * mm};
    p.live.body.prev_position = Vec3Point<ExactLength>{1200 * mm, -560 * mm, 8800 * mm};
    p.live.body.velocity = Vec3<ExactSpeed>{340 * (mm / s), -12 * (mm / s), 5678 * (mm / s)};
    p.live.vitals.energy = 815;
    p.live.vitals.armor = 273;
    p.live.vitals.shield = 199;
    p.live.vitals.last_damage = tickFromNanos(1'100'000'000);  // present branch
    p.spawn.suit_type = suit::SuitType::k_heavy;
    p.spawn.team_id = 2;
    p.live.body.grounded = true;
    p.live.body.ski_normal = Vec3<double>{0.6, 0.0, 0.8};  // on-grid, so it round-trips exactly
    p.live.body.ski_lock_drain_millis = 734;
    p.live.body.jetting = false;
    p.live.body.skiing = true;
    // A full heavy loadout, equipped on its large slot -- exercises every slot and a mixed
    // (non-uniform) cooldown array.
    p.spawn.loadout.weapons = {
        weapon::WeaponType::k_sword,      weapon::WeaponType::k_shotgun,
        weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_mortar,     weapon::WeaponType::k_none};
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    p.live.slots.cooldown_remaining[0] = 10'000'000 * ns;
    p.live.slots.cooldown_remaining[2] = 250'000'000 * ns;
    return p;
}

PlayerState makeAgentBeta() {
    PlayerState p;
    p.spawn.agent_id = 9;
    p.live.body.position = Vec3Point<ExactLength>{-4000 * mm, 0 * mm, 100 * mm};
    p.live.body.prev_position = p.live.body.position;
    p.spawn.suit_type = suit::SuitType::k_light;
    p.spawn.team_id = k_spectator_team;  // the sentinel must survive alongside a numbered team
    // A ski lock on a wall, so a round trip has to carry the lock and the heading.
    p.live.body.ski_locked = true;
    p.live.body.ski_normal = Vec3<double>{-1.0, 0.0, 0.0};
    p.live.body.ski_heading = Vec3<double>{0.0, 1.0, 0.0};
    p.live.vitals.last_damage = std::nullopt;  // absent branch
    return p;
}

WorldState makeVariedWorld() {
    WorldState w;
    w.tick = tickFromNanos(1'230'000'000);
    w.rules.slice = Slice{Vec3d{500.0, -250.0, 0.0}, Vec3d{0.6, 0.8, 0.0}};  // non-axis
    w.agents = {makeAgentAlpha(), makeAgentBeta()};

    ProjectileState grenade;
    grenade.spawn.id = (7ULL << 32) | 41;
    grenade.spawn.owner = 7;
    grenade.spawn.spawn_timestamp = tickFromNanos(1'000'000'000);
    grenade.live.position = Vec3Point<ExactLength>{2000 * mm, 10 * mm, 3000 * mm};
    grenade.live.prev_position = Vec3Point<ExactLength>{1990 * mm, 10 * mm, 3050 * mm};
    grenade.live.velocity = Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), -5000 * (mm / s)};
    grenade.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    grenade.live.should_despawn = true;

    ProjectileState round;
    round.spawn.id = (7ULL << 32) | 42;
    round.spawn.owner = 7;
    round.spawn.spawn_timestamp = tickFromNanos(1'200'000'000);
    round.live.position = Vec3Point<ExactLength>{2500 * mm, 0 * mm, 3200 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{9000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);

    w.projectiles = {grenade, round};

    Explosion boom;
    boom.position = Vec3Point<ExactLength>{2000 * mm, 10 * mm, 3000 * mm};
    boom.source_weapon = weapon::k_default_arm_throw;
    boom.spawn_timestamp = tickFromNanos(1'230'000'000);
    w.explosions = {boom};
    return w;
}

TEST(SerializationTest, WorldStateRoundTrips) {
    WorldState const original = makeVariedWorld();
    std::vector<std::byte> const bytes = serializeWorldState(original, k_with_loadouts);
    WorldState const restored = deserializeWorldState(bytes);
    EXPECT_EQ(signature(restored), signature(original));
}

// An agent whose arm fires `arm_weapon`, so the arm item agrees and only fitsArmSlot can object.
WorldState worldWithFiredArmWeapon(weapon::WeaponType arm_weapon) {
    WorldState w = makeVariedWorld();
    w.agents.front().spawn.arm_weapon = arm_weapon;
    w.agents.front().live.arm.item = ArmItem::k_weapon;
    return w;
}

TEST(SerializationTest, AnAgentWithASideArmAsArmWeaponFailsToDecode) {
    std::size_t side_arms = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.category != weapon::WeaponCategoryType::k_side_arm) continue;
        ++side_arms;
        std::vector<std::byte> const bytes =
            serializeWorldState(worldWithFiredArmWeapon(d.type), k_with_loadouts);
        EXPECT_THROW((void)deserializeWorldState(bytes), std::runtime_error)
            << weapon::name(d.type);
    }
    EXPECT_GT(side_arms, 0U);
}

TEST(SerializationTest, AnAgentWithASmallGunAsArmWeaponRoundTrips) {
    std::size_t small_guns = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.category != weapon::WeaponCategoryType::k_small) continue;
        ++small_guns;
        WorldState const restored = deserializeWorldState(
            serializeWorldState(worldWithFiredArmWeapon(d.type), k_with_loadouts));
        EXPECT_EQ(restored.agents.front().spawn.arm_weapon, d.type) << weapon::name(d.type);
        EXPECT_EQ(restored.agents.front().live.arm.item, ArmItem::k_weapon) << weapon::name(d.type);
    }
    EXPECT_GT(small_guns, 0U);
}

// The ski field's lock, normal and heading are authoritative
// movement state the next tick reads, so a client rebuilding an agent from a snapshot must get
// them back exactly.
TEST(SerializationTest, SupportAndSkiStateSurviveASnapshot) {
    WorldState const original = makeVariedWorld();
    WorldState const restored = deserializeWorldState(serializeWorldState(original));
    ASSERT_EQ(restored.agents.size(), original.agents.size());
    for (std::size_t i = 0; i < restored.agents.size(); ++i) {
        EXPECT_EQ(restored.agents[i].live.body.ski_locked, original.agents[i].live.body.ski_locked);
        EXPECT_EQ(restored.agents[i].live.body.ski_normal.x,
                  original.agents[i].live.body.ski_normal.x);
        EXPECT_EQ(restored.agents[i].live.body.ski_heading.y,
                  original.agents[i].live.body.ski_heading.y);
    }
    EXPECT_NE(restored.agents.front().live.body.ski_locked,
              restored.agents.back().live.body.ski_locked);
}

// The ski heading, the lock and the lock-drain remainder are
// authoritative state step() reads next tick; on-grid headings round-trip exactly, zero stays zero.
TEST(SerializationTest, SkiHeadingLockAndDrainSurviveASnapshot) {
    for (Vec3<double> const heading : {Vec3<double>{0.6, -0.8, 0.0}, Vec3<double>{0.0, 0.0, 0.0},
                                       Vec3<double>{-0.28, 0.0, 0.96}}) {
        for (bool const locked : {false, true}) {
            WorldState original = makeVariedWorld();
            original.agents.front().live.body.ski_heading = heading;
            original.agents.front().live.body.ski_locked = locked;
            original.agents.front().live.body.ski_lock_drain_millis = locked ? 999 : 1;
            WorldState const restored = deserializeWorldState(serializeWorldState(original));
            ASSERT_EQ(restored.agents.size(), original.agents.size());
            for (std::size_t i = 0; i < restored.agents.size(); ++i) {
                AgentBody const& want = original.agents[i].live.body;
                AgentBody const& got = restored.agents[i].live.body;
                EXPECT_DOUBLE_EQ(got.ski_heading.x, want.ski_heading.x) << i;
                EXPECT_DOUBLE_EQ(got.ski_heading.y, want.ski_heading.y) << i;
                EXPECT_DOUBLE_EQ(got.ski_heading.z, want.ski_heading.z) << i;
                EXPECT_EQ(got.ski_locked, want.ski_locked) << i;
                EXPECT_EQ(got.ski_lock_drain_millis, want.ski_lock_drain_millis) << i;
            }
        }
    }
}

// AgentBody::jet_thrust_dir rides the snapshot on its grid: assorted grid directions (zero, axis
// units, a diagonal) come back exactly in a full and a lean snapshot, and re-encode to the same
// bytes.
TEST(SerializationTest, JetThrustDirSurvivesFullAndLeanSnapshotsExactly) {
    std::vector<Vec3<double>> const dirs = {
        Vec3<double>{0.0, 0.0, 0.0},       Vec3<double>{1.0, 0.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0},      Vec3<double>{0.0, 0.0, 1.0},
        Vec3<double>{0.7071, 0.0, 0.7071}, Vec3<double>{-0.5774, 0.5774, -0.5774}};
    WorldState original = makeVariedWorld();
    PlayerState const base = original.agents.front();
    original.agents.clear();
    for (std::size_t i = 0; i < dirs.size(); ++i) {
        PlayerState agent = base;
        agent.spawn.agent_id = 100 + i;
        agent.live.body.jetting = i != 0;
        agent.live.body.jet_thrust_dir = dirs[i];
        original.agents.push_back(agent);
    }
    for (SnapshotSections const sections :
         {SnapshotSections::k_full, SnapshotSections::k_agents_only}) {
        std::vector<std::byte> const bytes = serializeWorldState(original, sections);
        WorldState const restored = deserializeWorldState(bytes);
        ASSERT_EQ(restored.agents.size(), dirs.size());
        for (std::size_t i = 0; i < dirs.size(); ++i) {
            Vec3<double> const got = restored.agents[i].live.body.jet_thrust_dir;
            EXPECT_EQ(got.x, dirs[i].x) << i;
            EXPECT_EQ(got.y, dirs[i].y) << i;
            EXPECT_EQ(got.z, dirs[i].z) << i;
            EXPECT_EQ(restored.agents[i].live.body.jetting, original.agents[i].live.body.jetting);
        }
        EXPECT_EQ(serializeWorldState(restored, sections), bytes);
    }
}

// step() never reads jet_thrust_dir (agent.hpp): two prev states differing only in it step,
// under the same jetting input, to states whose snapshot bytes are equal.
TEST(SerializationTest, StepIgnoresThePreviousJetThrustDir) {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);

    PlayerState zero;
    zero.spawn.suit_type = suit::SuitType::k_medium;
    zero.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 3000 * mm};
    zero.live.body.prev_position = zero.live.body.position;
    zero.live.body.jetting = true;
    zero.live.vitals.energy = suit::describe(suit::SuitType::k_medium).energy;
    PlayerState unit = zero;
    unit.live.body.jet_thrust_dir = Vec3<double>{0.0, 1.0, 0.0};

    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.move_forward = true;
    in.controls.thrust_z = 1;
    in.controls.view_yaw = yawToQuantum(1.0);
    TickPoint const now = tickFromNanos(10'000'000);
    auto const bytes_of = [](PlayerState const& s) {
        WorldState w;
        w.agents = {s};
        return serializeWorldState(w);
    };
    EXPECT_EQ(bytes_of(step(zero, in, now, map, freeHeading()).state),
              bytes_of(step(unit, in, now, map, freeHeading()).state));
}

// The attach work drives the hum on every machine, so a snapshot carries it.
TEST(SerializationTest, AttachWorkSurvivesASnapshot) {
    for (std::uint16_t const work :
         {std::uint16_t{0}, std::uint16_t{1}, std::uint16_t{1234}, std::uint16_t{65'535}}) {
        WorldState original = makeVariedWorld();
        original.agents.front().live.body.ski_locked = true;
        original.agents.front().live.body.attach_work_mm_s = work;
        WorldState const restored = deserializeWorldState(serializeWorldState(original));
        ASSERT_EQ(restored.agents.size(), original.agents.size());
        for (std::size_t i = 0; i < restored.agents.size(); ++i) {
            EXPECT_EQ(restored.agents[i].live.body.attach_work_mm_s,
                      original.agents[i].live.body.attach_work_mm_s)
                << i;
        }
    }
}

// team_id is the only sim state the damage path reads that a client cannot
// derive, so it must survive a snapshot exactly -- numbered team, no team and
// the spectator sentinel alike -- and a value outside that set is rejected.
TEST(SerializationTest, TeamIdSurvivesASnapshotAndIsRangeChecked) {
    WorldState const original = makeVariedWorld();
    WorldState const restored = deserializeWorldState(serializeWorldState(original));
    ASSERT_EQ(restored.agents.size(), original.agents.size());
    EXPECT_EQ(restored.agents[0].spawn.team_id, original.agents[0].spawn.team_id);
    EXPECT_EQ(restored.agents[1].spawn.team_id,
              k_spectator_team);  // the sentinel itself, not just "some value"

    WorldState no_team = original;
    no_team.agents[0].spawn.team_id = 0;
    no_team.agents[1].spawn.team_id = 0;
    WorldState const no_team_restored = deserializeWorldState(serializeWorldState(no_team));
    EXPECT_EQ(no_team_restored.agents[0].spawn.team_id, 0);

    // Locate the first agent's team byte by diffing two snapshots that differ
    // in nothing else, then forge an impossible team there: decoding must
    // reject the whole snapshot rather than hand the sim an unknown team.
    std::vector<std::byte> bytes = serializeWorldState(original);
    WorldState probe = original;
    probe.agents[0].spawn.team_id = 1;
    std::vector<std::byte> const probe_bytes = serializeWorldState(probe);
    ASSERT_EQ(bytes.size(), probe_bytes.size());
    std::size_t team_byte = bytes.size();
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i] != probe_bytes[i]) {
            team_byte = i;
            break;
        }
    }
    ASSERT_LT(team_byte, bytes.size());
    bytes[team_byte] = std::byte{static_cast<std::uint8_t>(k_max_teams + 1)};
    EXPECT_THROW((void)deserializeWorldState(bytes), std::runtime_error);
}

// A suit byte of k_count is rejected; k_count - 1 decodes. The byte is found by diffing two
// snapshots that differ only in the first agent's suit.
TEST(SerializationTest, SuitByteAtCountIsRejectedAndTheLastSuitDecodes) {
    WorldState light = makeVariedWorld();
    light.agents[0].spawn.suit_type = suit::SuitType::k_light;
    WorldState medium = light;
    medium.agents[0].spawn.suit_type = suit::SuitType::k_medium;
    std::vector<std::byte> const bytes = serializeWorldState(light);
    std::vector<std::byte> const probe = serializeWorldState(medium);
    ASSERT_EQ(bytes.size(), probe.size());
    std::size_t suit_byte = bytes.size();
    int differing = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i] != probe[i]) {
            suit_byte = i;
            ++differing;
        }
    }
    ASSERT_EQ(differing, 1) << "test setup: the suit is one wire byte";

    std::vector<std::byte> bad = bytes;
    bad[suit_byte] = static_cast<std::byte>(toUnderlying(suit::SuitType::k_count));
    EXPECT_THROW((void)deserializeWorldState(bad), std::runtime_error);

    std::vector<std::byte> last = bytes;
    last[suit_byte] = static_cast<std::byte>(toUnderlying(suit::SuitType::k_count) - 1);
    WorldState const restored = deserializeWorldState(last);
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(restored.agents[0].spawn.suit_type,
              static_cast<suit::SuitType>(toUnderlying(suit::SuitType::k_count) - 1));
}

// A lean snapshot carries agents only; projectiles/explosions are omitted and
// the reported sections say so, while a full snapshot round-trips everything.
TEST(SerializationTest, LeanSnapshotOmitsProjectilesAndExplosions) {
    WorldState const original = makeVariedWorld();

    SnapshotSections lean_sections{};
    std::vector<std::byte> const lean =
        serializeWorldState(original, SnapshotSections::k_agents_only);
    WorldState const lean_restored = deserializeWorldState(lean, &lean_sections);
    EXPECT_EQ(lean_sections, SnapshotSections::k_agents_only);
    EXPECT_EQ(lean_restored.agents.size(), original.agents.size());
    EXPECT_TRUE(lean_restored.projectiles.empty());
    EXPECT_TRUE(lean_restored.explosions.empty());

    SnapshotSections full_sections{};
    std::vector<std::byte> const full = serializeWorldState(original, k_with_loadouts);
    WorldState const full_restored = deserializeWorldState(full, &full_sections);
    EXPECT_EQ(full_sections, k_with_loadouts);
    EXPECT_EQ(signature(full_restored), signature(original));

    // The lean encoding is smaller -- it carries no projectile/explosion bodies.
    EXPECT_LT(lean.size(), full.size());
}

TEST(SerializationTest, WorldInputRoundTrips) {
    WorldInput original;
    PlayerInputState ego;
    ego.controls.tick = tickFromNanos(990'000'000);
    ego.controls.move_right = true;
    ego.controls.move_forward = true;  // free-heading second axis
    ego.controls.jet_held = true;
    ego.controls.thrust_z = -1;
    ego.intents.jump_pressed = true;
    ego.controls.ski_held = true;
    ego.controls.attach_held = true;
    ego.intents.dash_pressed = true;
    ego.controls.fire_held = true;
    ego.intents.fire_pressed = true;
    ego.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    ego.controls.aim_target = Vec3Point<ExactLength>{12345 * mm, -678 * mm, 90 * mm};
    ego.controls.view_yaw = 40000;    // arbitrary heading past the half circle
    ego.controls.view_pitch = -5000;  // arbitrary negative (downward) pitch
    original.agent_inputs.push_back(ego);
    original.agent_inputs.push_back(PlayerInputState{});  // a default (bot) input

    std::vector<std::byte> const bytes = serializeWorldInput(original);
    WorldInput const restored = deserializeWorldInput(bytes);

    ASSERT_EQ(restored.agent_inputs.size(), original.agent_inputs.size());
    for (std::size_t i = 0; i < original.agent_inputs.size(); ++i) {
        PlayerInputState const a{original.agent_inputs[i].controls,
                                 std::get<PlayerIntents>(original.agent_inputs[i].decisions)};
        ASSERT_TRUE(std::holds_alternative<PlayerIntents>(restored.agent_inputs[i].decisions));
        PlayerInputState const b{restored.agent_inputs[i].controls,
                                 std::get<PlayerIntents>(restored.agent_inputs[i].decisions)};
        EXPECT_EQ(toNanos(a.controls.tick), toNanos(b.controls.tick));
        EXPECT_EQ(a.controls.move_left, b.controls.move_left);
        EXPECT_EQ(a.controls.move_right, b.controls.move_right);
        EXPECT_EQ(a.controls.move_forward, b.controls.move_forward);
        EXPECT_EQ(a.controls.move_back, b.controls.move_back);
        EXPECT_EQ(a.controls.jet_held, b.controls.jet_held);
        EXPECT_EQ(a.controls.thrust_z, b.controls.thrust_z);
        EXPECT_EQ(a.intents.jump_pressed, b.intents.jump_pressed);
        EXPECT_EQ(a.controls.ski_held, b.controls.ski_held);
        EXPECT_EQ(a.controls.attach_held, b.controls.attach_held);
        EXPECT_EQ(a.intents.dash_pressed, b.intents.dash_pressed);
        EXPECT_EQ(a.controls.fire_held, b.controls.fire_held);
        EXPECT_EQ(a.intents.fire_pressed, b.intents.fire_pressed);
        EXPECT_EQ(a.intents.select_slot, b.intents.select_slot);
        EXPECT_EQ(toMillimeters(a.controls.aim_target->x), toMillimeters(b.controls.aim_target->x));
        EXPECT_EQ(toMillimeters(a.controls.aim_target->y), toMillimeters(b.controls.aim_target->y));
        EXPECT_EQ(toMillimeters(a.controls.aim_target->z), toMillimeters(b.controls.aim_target->z));
        EXPECT_EQ(a.controls.view_yaw, b.controls.view_yaw);
        EXPECT_EQ(a.controls.view_pitch, b.controls.view_pitch);
    }
}

// The single-input wire pair (serializePlayerInput/deserializePlayerInput,
// used for the per-connection input message) round-trips every command field
// including the negative thrust_z branch.
TEST(SerializationTest, PlayerInputStateRoundTripsEveryCommandField) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(555'000'000);
    in.controls.move_left = true;
    in.controls.move_right = false;
    in.controls.move_forward = true;
    in.controls.move_back = false;
    in.controls.jet_held = true;
    in.controls.thrust_z = -1;
    in.intents.jump_pressed = true;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.intents.dash_pressed = true;
    in.controls.aim_target = Vec3Point<ExactLength>{4321 * mm, -12 * mm, 999 * mm};
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.view_yaw = 12345;
    in.controls.view_pitch = -4000;

    PlayerInputState const out = deserializePlayerInput(serializePlayerInput(in));

    EXPECT_EQ(toNanos(out.controls.tick), toNanos(in.controls.tick));
    EXPECT_EQ(out.controls.move_left, in.controls.move_left);
    EXPECT_EQ(out.controls.move_right, in.controls.move_right);
    EXPECT_EQ(out.controls.move_forward, in.controls.move_forward);
    EXPECT_EQ(out.controls.move_back, in.controls.move_back);
    EXPECT_EQ(out.controls.jet_held, in.controls.jet_held);
    EXPECT_EQ(out.controls.thrust_z, in.controls.thrust_z);
    EXPECT_EQ(out.intents.jump_pressed, in.intents.jump_pressed);
    EXPECT_EQ(out.controls.ski_held, in.controls.ski_held);
    EXPECT_EQ(out.controls.attach_held, in.controls.attach_held);
    EXPECT_EQ(out.intents.dash_pressed, in.intents.dash_pressed);
    EXPECT_EQ(toMillimeters(out.controls.aim_target->x), toMillimeters(in.controls.aim_target->x));
    EXPECT_EQ(toMillimeters(out.controls.aim_target->y), toMillimeters(in.controls.aim_target->y));
    EXPECT_EQ(toMillimeters(out.controls.aim_target->z), toMillimeters(in.controls.aim_target->z));
    EXPECT_EQ(out.controls.fire_held, in.controls.fire_held);
    EXPECT_EQ(out.intents.fire_pressed, in.intents.fire_pressed);
    EXPECT_EQ(out.intents.select_slot, in.intents.select_slot);
    EXPECT_EQ(out.controls.view_yaw, in.controls.view_yaw);
    EXPECT_EQ(out.controls.view_pitch, in.controls.view_pitch);
}

// The V laser is one control bit on the input wire; both values survive the
// single-input pair and the world-input pair.
TEST(SerializationTest, LaserHeldRoundTripsBothValues) {
    for (bool const held : {false, true}) {
        PlayerInputState in;
        in.controls.tick = tickFromNanos(555'000'000);
        // The neighbouring bit differs, so the two cannot alias.
        in.controls.attach_held = !held;
        in.controls.laser_held = held;
        PlayerInputState const out = deserializePlayerInput(serializePlayerInput(in));
        EXPECT_EQ(out.controls.laser_held, held);
        EXPECT_EQ(out.controls.attach_held, !held);

        WorldInput world;
        world.agent_inputs.push_back(in);
        WorldInput const restored = deserializeWorldInput(serializeWorldInput(world));
        ASSERT_EQ(restored.agent_inputs.size(), 1u);
        EXPECT_EQ(restored.agent_inputs[0].controls.laser_held, held);
    }
}

// AgentLook::laser_on rides the snapshot so every viewer draws the laser; both
// values survive a full snapshot, per agent.
TEST(SerializationTest, LaserOnRoundTripsInAFullSnapshot) {
    for (bool const on : {false, true}) {
        WorldState original = makeVariedWorld();
        ASSERT_GE(original.agents.size(), 2u);
        original.agents.front().live.look.laser_on = on;
        original.agents.back().live.look.laser_on = !on;
        WorldState const restored =
            deserializeWorldState(serializeWorldState(original, k_with_loadouts));
        ASSERT_EQ(restored.agents.size(), original.agents.size());
        EXPECT_EQ(restored.agents.front().live.look.laser_on, on);
        EXPECT_EQ(restored.agents.back().live.look.laser_on, !on);
    }
}

// AgentLook::large_laser_off rides the snapshot,
// independently of laser_on, in a full and a delta snapshot.
TEST(SerializationTest, LargeLaserOffRoundTripsInAFullSnapshot) {
    for (bool const off : {false, true}) {
        for (bool const on : {false, true}) {
            WorldState original = makeVariedWorld();
            ASSERT_GE(original.agents.size(), 2u);
            original.agents.front().live.look.large_laser_off = off;
            original.agents.front().live.look.laser_on = on;
            original.agents.back().live.look.large_laser_off = !off;
            WorldState const restored =
                deserializeWorldState(serializeWorldState(original, k_with_loadouts));
            ASSERT_EQ(restored.agents.size(), original.agents.size());
            EXPECT_EQ(restored.agents.front().live.look.large_laser_off, off);
            EXPECT_EQ(restored.agents.front().live.look.laser_on, on);
            EXPECT_EQ(restored.agents.back().live.look.large_laser_off, !off);
        }
    }
}

TEST(SerializationTest, LargeLaserOffRoundTripsInADeltaSnapshot) {
    for (bool const off : {false, true}) {
        WorldState base = makeVariedWorld();
        base.agents.front().live.look.large_laser_off = !off;
        WorldState target = base;
        target.agents.front().live.look.large_laser_off = off;
        std::vector<std::byte> const base_bytes = serializeWorldState(base);
        std::vector<std::byte> const delta =
            encodeByteDelta(base_bytes, serializeWorldState(target));
        WorldState const restored = deserializeWorldState(decodeByteDelta(base_bytes, delta));
        ASSERT_EQ(restored.agents.size(), target.agents.size());
        EXPECT_EQ(restored.agents.front().live.look.large_laser_off, off);
    }
}

// spawn.hold_until_release rides the snapshot; both values survive, per agent.
TEST(SerializationTest, HoldUntilReleaseRoundTripsBothValues) {
    for (bool const on : {false, true}) {
        WorldState original = makeVariedWorld();
        ASSERT_GE(original.agents.size(), 2u);
        original.agents.front().live.vitals.spawn_hold_remaining_ns = 10'000'000 * ns;
        original.agents.front().spawn.hold_until_release = on;
        original.agents.back().spawn.hold_until_release = !on;
        WorldState const restored = deserializeWorldState(serializeWorldState(original));
        ASSERT_EQ(restored.agents.size(), original.agents.size());
        EXPECT_EQ(restored.agents.front().spawn.hold_until_release, on);
        EXPECT_EQ(restored.agents.back().spawn.hold_until_release, !on);
    }
}

// The flag is a u8 of 0 or 1; any other value rejects the snapshot. The byte is
// found by diffing two snapshots that differ only in the first agent's flag.
TEST(SerializationTest, HoldUntilReleaseByteOtherThanZeroOrOneIsRejected) {
    WorldState off = makeVariedWorld();
    off.agents.front().spawn.hold_until_release = false;
    WorldState on = off;
    on.agents.front().spawn.hold_until_release = true;
    std::vector<std::byte> const bytes = serializeWorldState(off);
    std::vector<std::byte> const probe = serializeWorldState(on);
    ASSERT_EQ(bytes.size(), probe.size());
    std::size_t flag_byte = bytes.size();
    int differing = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i] != probe[i]) {
            flag_byte = i;
            ++differing;
        }
    }
    ASSERT_EQ(differing, 1) << "test setup: the flag is one wire byte";
    for (std::uint8_t const bad_value : {std::uint8_t{2}, std::uint8_t{255}}) {
        std::vector<std::byte> bad = bytes;
        bad[flag_byte] = std::byte{bad_value};
        EXPECT_THROW((void)deserializeWorldState(bad), std::runtime_error) << int{bad_value};
    }
}

// The spin and the laser warm-up ride the snapshot, per agent.
TEST(SerializationTest, SpinAndLaserWarmupRoundTrip) {
    {
        WorldState original = makeVariedWorld();
        ASSERT_GE(original.agents.size(), 2u);
        original.agents.front().live.slots.spin_ns = 370'000'000 * ns;
        original.agents.front().live.look.laser_warmup_ns = 30'000'000 * ns;
        original.agents.back().live.slots.spin_ns = 10'000'000 * ns;
        original.agents.back().live.look.laser_warmup_ns = 100'000'000 * ns;
        WorldState const restored =
            deserializeWorldState(serializeWorldState(original, k_with_loadouts));
        ASSERT_EQ(restored.agents.size(), original.agents.size());
        for (std::size_t i : {std::size_t{0}, original.agents.size() - 1}) {
            EXPECT_EQ(restored.agents[i].live.slots.spin_ns, original.agents[i].live.slots.spin_ns)
                << i;
            EXPECT_EQ(restored.agents[i].live.look.laser_warmup_ns,
                      original.agents[i].live.look.laser_warmup_ns)
                << i;
        }
    }
}

// The fire level is a control now: it survives the input encoding in both states.
TEST(SerializationTest, ControlsFireHeldRoundTripsBothValues) {
    for (bool const held : {false, true}) {
        PlayerInputState in;
        in.controls.fire_held = held;
        EXPECT_EQ(deserializePlayerInput(serializePlayerInput(in)).controls.fire_held, held);
    }
}

// The delta snapshot is a byte delta of the encoded world against the acked base: a laser
// switching on or off between base and target decodes to the target's value.
TEST(SerializationTest, LaserOnRoundTripsInADeltaSnapshot) {
    for (bool const on : {false, true}) {
        WorldState base = makeVariedWorld();
        base.agents.front().live.look.laser_on = !on;
        WorldState target = base;
        target.agents.front().live.look.laser_on = on;
        std::vector<std::byte> const base_bytes = serializeWorldState(base);
        std::vector<std::byte> const delta =
            encodeByteDelta(base_bytes, serializeWorldState(target));
        WorldState const restored = deserializeWorldState(decodeByteDelta(base_bytes, delta));
        ASSERT_EQ(restored.agents.size(), target.agents.size());
        EXPECT_EQ(restored.agents.front().live.look.laser_on, on);
        EXPECT_EQ(restored.agents.back().live.look.laser_on,
                  target.agents.back().live.look.laser_on);
    }
}

TEST(SerializationTest, TruncatedBufferThrows) {
    std::vector<std::byte> bytes = serializeWorldState(makeVariedWorld());
    bytes.resize(bytes.size() / 2);
    EXPECT_THROW(deserializeWorldState(bytes), std::runtime_error);
    EXPECT_THROW(deserializeWorldState({}), std::runtime_error);  // empty -> bad magic/underflow
}

TEST(SerializationTest, WrongMagicThrows) {
    std::vector<std::byte> const input_bytes = serializeWorldInput(WorldInput{});
    EXPECT_THROW(deserializeWorldState(input_bytes), std::runtime_error);
}

// The format-version byte sits at buffer offset 4, right after the 4-byte
// magic (k_snapshot_format_version's own doc comment); a stale (or future)
// version there must be rejected outright -- no backward-compat reader.
TEST(SerializationTest, StaleFormatVersionThrows) {
    WorldState const world = makeVariedWorld();
    std::vector<std::byte> bytes = serializeWorldState(world, SnapshotSections::k_full);
    ASSERT_GT(bytes.size(), 4u);

    std::vector<std::byte> stale = bytes;
    stale[4] = std::byte{static_cast<std::uint8_t>(k_snapshot_format_version - 1)};
    EXPECT_THROW((void)deserializeWorldState(stale), std::runtime_error);

    // The untouched buffer still decodes fine -- the byte patched above really
    // is the version, not some other field that happens to also reject.
    SnapshotSections sections{};
    WorldState const restored = deserializeWorldState(bytes, &sections);
    EXPECT_EQ(sections, SnapshotSections::k_full);
    EXPECT_EQ(toNanos(restored.tick), toNanos(world.tick));
}

// A forged element count must be rejected BEFORE reserve() -- 0xFFFFFFFF would
// otherwise attempt a multi-GB allocation from one hostile datagram. An empty
// world ends in exactly three u32 counts (agents, projectiles, explosions), so
// the agent count sits 12 bytes from the end -- layout-robust patching.
TEST(SerializationTest, ImplausibleElementCountThrowsInsteadOfAllocating) {
    std::vector<std::byte> bytes = serializeWorldState(WorldState{});
    ASSERT_GE(bytes.size(), 12u);
    std::size_t const agent_count_offset = bytes.size() - 12;
    for (int i = 0; i < 4; ++i) bytes[agent_count_offset + i] = std::byte{0xFF};
    EXPECT_THROW(deserializeWorldState(bytes), std::runtime_error);
}

// The session-clamp announcement round-trips both branches: a present plane
// (origin + direction reproduced exactly) and its absence (free heading).
TEST(SerializationTest, MovementConstraintRoundTripsClamped) {
    Slice plane;
    plane.origin = Vec3d{1234.0, -567.0, 0.0};
    plane.direction = Vec3d{0.6, 0.8, 0.0};
    MovementConstraint const got =
        deserializeMovementConstraint(serializeMovementConstraint(clampedTo(plane)));
    ASSERT_TRUE(got.clamped());
    EXPECT_EQ(std::bit_cast<std::int64_t>(got.slice().origin.x),
              std::bit_cast<std::int64_t>(plane.origin.x));
    EXPECT_EQ(std::bit_cast<std::int64_t>(got.slice().origin.y),
              std::bit_cast<std::int64_t>(plane.origin.y));
    EXPECT_EQ(std::bit_cast<std::int64_t>(got.slice().direction.x),
              std::bit_cast<std::int64_t>(plane.direction.x));
    EXPECT_EQ(std::bit_cast<std::int64_t>(got.slice().direction.y),
              std::bit_cast<std::int64_t>(plane.direction.y));
}

TEST(SerializationTest, MovementConstraintRoundTripsFreeHeading) {
    MovementConstraint const got =
        deserializeMovementConstraint(serializeMovementConstraint(freeHeading()));
    EXPECT_FALSE(got.clamped());
}

// --- The arm's PlayerState/PlayerInputState fields. ---

TEST(SerializationTest, ArmFieldsRoundTrip) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.arm.charge_ns = 123'000'000 * ns;
    world.agents[0].live.arm.cooldown_remaining = 456'000'000 * ns;
    world.agents[0].live.arm.item = ArmItem::k_grenade;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(toNanos(restored.agents[0].live.arm.charge_ns), 123'000'000);
    EXPECT_EQ(toNanos(restored.agents[0].live.arm.cooldown_remaining), 456'000'000);
    EXPECT_EQ(restored.agents[0].live.arm.item, ArmItem::k_grenade);
}

TEST(SerializationTest, PlayerInputThrowHeldRoundTrips) {
    PlayerInputState held;
    held.intents.throw_held = true;
    EXPECT_TRUE(deserializePlayerInput(serializePlayerInput(held)).intents.throw_held);

    PlayerInputState released;
    released.intents.throw_held = false;
    EXPECT_FALSE(deserializePlayerInput(serializePlayerInput(released)).intents.throw_held);
}

// checkedWeapon accepts every legal weapon::WeaponType byte (an arm throwable and k_none included,
// though neither is ever carried in a validated slot in practice -- see validateLoadout) and
// rejects the very next one.
TEST(SerializationTest, WeaponByteAcceptsArmThrowAndRejectsOnePastIt) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].spawn.loadout.weapons[0] = weapon::k_default_arm_throw;
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world, k_with_loadouts))
                  .agents[0]
                  .spawn.loadout.weapons[0],
              weapon::k_default_arm_throw);

    world.agents[0].spawn.loadout.weapons[0] = static_cast<weapon::WeaponType>(
        toUnderlying(weapon::WeaponType::k_count));  // one past k_none
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world, k_with_loadouts)),
                 std::runtime_error);
}

// k_none (the last legal weapon::WeaponType byte,
// toUnderlying(weapon::WeaponType::k_count) - 1) still round-trips and
// toUnderlying(weapon::WeaponType::k_count) itself (one past it) is still rejected.
TEST(SerializationTest, WeaponByteAcceptsKNoneAndRejectsKWeaponTypeCount) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].spawn.loadout.weapons[0] = weapon::WeaponType::k_none;
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world, k_with_loadouts))
                  .agents[0]
                  .spawn.loadout.weapons[0],
              weapon::WeaponType::k_none);

    world.agents[0].spawn.loadout.weapons[0] =
        static_cast<weapon::WeaponType>(toUnderlying(weapon::WeaponType::k_count));
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world, k_with_loadouts)),
                 std::runtime_error);
}

// A the shuriken projectile fired from a k_shuriken_launcher_l round-trips its weapon, and with it
// its body.
TEST(SerializationTest, ShurikenProjectileWeaponRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].spawn.weapon = weapon::WeaponType::k_shuriken_launcher_l;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.projectiles.empty());
    EXPECT_EQ(projectileBody(restored.projectiles[0]), weapon::ProjectileType::k_disc);
    EXPECT_EQ(restored.projectiles[0].spawn.weapon, weapon::WeaponType::k_shuriken_launcher_l);
}

// A shockwave part's hit list and bounce count round-trip, empty and full.
TEST(SerializationTest, ShockwaveHitsRoundTripEmptyAndFull) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].spawn.weapon = weapon::WeaponType::k_boom_blaster;
    WorldState const empty = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(empty.projectiles.empty());
    EXPECT_EQ(empty.projectiles[0].live.shockwave_hits, ShockwaveHits{});

    ShockwaveHits full;
    for (std::size_t i = 0; i < full.agents.size(); ++i) full.agents[i] = 1000 + i;
    full.agent_count = static_cast<std::uint8_t>(full.agents.size());
    for (std::size_t i = 0; i < full.flags.size(); ++i) full.flags[i] = (1ULL << 62) + i;
    full.flag_count = static_cast<std::uint8_t>(full.flags.size());
    full.bounces = 3;
    world.projectiles[0].live.shockwave_hits = full;
    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.projectiles.empty());
    EXPECT_EQ(restored.projectiles[0].live.shockwave_hits, full);
    EXPECT_EQ(restored.projectiles[0].spawn.weapon, weapon::WeaponType::k_boom_blaster);
}

// The encoder writes a count above its array's capacity as the capacity.
TEST(SerializationTest, ShockwaveHitsCountsAboveCapacityAreWrittenAsTheCapacity) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].spawn.weapon = weapon::WeaponType::k_boom_blaster;
    ShockwaveHits& hits = world.projectiles[0].live.shockwave_hits;
    for (std::size_t i = 0; i < hits.agents.size(); ++i) hits.agents[i] = 500 + i;
    for (std::size_t i = 0; i < hits.flags.size(); ++i) hits.flags[i] = 900 + i;
    hits.agent_count = 200;
    hits.flag_count = 200;
    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.projectiles.empty());
    ShockwaveHits const& got = restored.projectiles[0].live.shockwave_hits;
    EXPECT_EQ(got.agent_count, weapon::k_shockwave_max_pushes);
    EXPECT_EQ(got.flag_count, k_max_teams);
    EXPECT_EQ(got.agents, hits.agents);
    EXPECT_EQ(got.flags, hits.flags);
}

namespace {
// The offset of the first occurrence of `value`'s little-endian bytes in `bytes`.
std::optional<std::size_t> findU64(std::vector<std::byte> const& bytes, std::uint64_t value) {
    for (std::size_t i = 0; i + 8 <= bytes.size(); ++i) {
        bool match = true;
        for (std::size_t b = 0; b < 8 && match; ++b) {
            match = bytes[i + b] == static_cast<std::byte>((value >> (8 * b)) & 0xFF);
        }
        if (match) return i;
    }
    return std::nullopt;
}
}  // namespace

// A wire count above capacity (forged: the byte before the first id) is rejected.
TEST(SerializationTest, ShockwaveHitsCountsAboveCapacityAreRejectedOnDecode) {
    std::uint64_t const agent_mark = 0x5A5A'1234'5678'9ABCULL;
    std::uint64_t const flag_mark = 0x3C3C'8765'4321'0FEDULL;
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].spawn.weapon = weapon::WeaponType::k_boom_blaster;
    ShockwaveHits& hits = world.projectiles[0].live.shockwave_hits;
    hits.agents[0] = agent_mark;
    hits.agent_count = 1;
    hits.flags[0] = flag_mark;
    hits.flag_count = 1;
    std::vector<std::byte> const good = serializeWorldState(world);
    ASSERT_NO_THROW((void)deserializeWorldState(good));
    std::optional<std::size_t> const agent_at = findU64(good, agent_mark);
    std::optional<std::size_t> const flag_at = findU64(good, flag_mark);
    ASSERT_TRUE(agent_at.has_value() && *agent_at > 0);
    ASSERT_TRUE(flag_at.has_value() && *flag_at > 0);
    ASSERT_EQ(good[*agent_at - 1], std::byte{1});
    ASSERT_EQ(good[*flag_at - 1], std::byte{1});

    std::vector<std::byte> agents_over = good;
    agents_over[*agent_at - 1] = static_cast<std::byte>(weapon::k_shockwave_max_pushes + 1);
    EXPECT_THROW((void)deserializeWorldState(agents_over), std::runtime_error);

    std::vector<std::byte> flags_over = good;
    flags_over[*flag_at - 1] = static_cast<std::byte>(k_max_teams + 1);
    EXPECT_THROW((void)deserializeWorldState(flags_over), std::runtime_error);
}

// Any other round carries no hit-list bytes: its encoding does not depend on the field.
TEST(SerializationTest, NonShockwaveRoundsCarryNoHitList) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].spawn.weapon = weapon::WeaponType::k_disc_launcher_s;
    world.projectiles[0].live.shockwave_hits = ShockwaveHits{};
    std::vector<std::byte> const plain = serializeWorldState(world);
    world.projectiles[0].live.shockwave_hits.agents[0] = 5;
    world.projectiles[0].live.shockwave_hits.agent_count = 1;
    world.projectiles[0].live.shockwave_hits.bounces = 2;
    EXPECT_EQ(serializeWorldState(world), plain);
}

// A loadout carrying a k_shuriken_launcher_l in the large slot round-trips.
TEST(SerializationTest, LoadoutWithShurikenLauncherLRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_shuriken_launcher_l;

    WorldState const restored = deserializeWorldState(serializeWorldState(world, k_with_loadouts));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(restored.agents[0]
                  .spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_shuriken_launcher_l);
}

// k_shock_baton (inserted directly before an arm throwable, growing
// toUnderlying(weapon::WeaponType::k_count) 27 -> 28) round-trips both as a plain weapon byte and
// as the melee slot's own occupant.
TEST(SerializationTest, WeaponByteAcceptsShockBaton) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].spawn.loadout.weapons[0] = weapon::WeaponType::k_shock_baton;
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world, k_with_loadouts))
                  .agents[0]
                  .spawn.loadout.weapons[0],
              weapon::WeaponType::k_shock_baton);
}

TEST(SerializationTest, LoadoutWithShockBatonInTheMeleeSlotRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_baton;

    WorldState const restored = deserializeWorldState(serializeWorldState(world, k_with_loadouts));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(
        restored.agents[0].spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
        weapon::WeaponType::k_shock_baton);
}

// current_slot indexes straight into weapons[]/slot_cooldown_remaining[] downstream, so a byte
// at or past k_inventory_slot_count must be rejected rather than flowing into UB.
TEST(SerializationTest, CurrentSlotAtOrPastInventoryCountThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world)).agents[0].live.slots.current,
              static_cast<std::uint8_t>(InventorySlot::k_weapon_4));

    world.agents[0].live.slots.current = static_cast<std::uint8_t>(k_inventory_slot_count);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// slots.switched_at drives the swap animation and rides the wire like slots.current.
TEST(SerializationTest, SlotSwitchFieldsSurviveASnapshot) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.slots.switched_at = tickFromNanos(90'000'000);

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(restored.agents[0].live.slots.switched_at, tickFromNanos(90'000'000));
}

// ArmItem has exactly one legal value today (k_grenade == 0), so unlike the
// weapon byte above there is no second legal value to diff a baseline
// against. Instead: diff two snapshots that differ ONLY in the adjacent,
// multi-byte arm.cooldown_remaining to find where that field ends, then scan
// a small window right after it for the byte that is both currently legal
// (0) AND -- unlike a plain bool or another field's own legal range --
// rejects being forged one past it. That is exactly the signature
// k_arm_item_count's own wire-decode range check (arm_item.hpp's own
// Doxygen) leaves.
// --- The swing state fields on PlayerState + melee_pressed on
// PlayerInputState. ---

TEST(SerializationTest, MeleeFieldsRoundTrip) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.melee.swing_remaining_ns = 123'000'000 * ns;
    world.agents[0].live.melee.cooldown_remaining = 456'000'000 * ns;
    world.agents[0].live.melee.swing_yaw = 65535;  // the max uint16 -- an exact boundary value

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(toNanos(restored.agents[0].live.melee.swing_remaining_ns), 123'000'000);
    EXPECT_EQ(toNanos(restored.agents[0].live.melee.cooldown_remaining), 456'000'000);
    EXPECT_EQ(restored.agents[0].live.melee.swing_yaw, 65535);
}

// ---------------------------------------------------------------------------
// AgentLive::melee.swing_pitch, range-checked like view_pitch via the same checkedViewPitch.
// ---------------------------------------------------------------------------

TEST(SerializationTest, MeleeSwingPitchRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.melee.swing_pitch = -1000;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(restored.agents[0].live.melee.swing_pitch, -1000);
}

TEST(SerializationTest, MeleeSwingPitchOutOfRangeThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.melee.swing_pitch =
        static_cast<std::int16_t>(k_pitch_quarter_turn_units + 1);  // 16385

    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, MeleeSwingPitchAtTheQuarterTurnBoundsSurvives) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.melee.swing_pitch = k_pitch_quarter_turn_units;
    WorldState const positive = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(positive.agents.empty());
    EXPECT_EQ(positive.agents[0].live.melee.swing_pitch, k_pitch_quarter_turn_units);

    world.agents[0].live.melee.swing_pitch = static_cast<std::int16_t>(-k_pitch_quarter_turn_units);
    WorldState const negative = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(negative.agents.empty());
    EXPECT_EQ(negative.agents[0].live.melee.swing_pitch, -k_pitch_quarter_turn_units);
}

TEST(SerializationTest, PlayerInputMeleePressedRoundTrips) {
    PlayerInputState pressed;
    pressed.intents.melee_pressed = true;
    EXPECT_TRUE(deserializePlayerInput(serializePlayerInput(pressed)).intents.melee_pressed);

    PlayerInputState released;
    released.intents.melee_pressed = false;
    EXPECT_FALSE(deserializePlayerInput(serializePlayerInput(released)).intents.melee_pressed);
}

TEST(SerializationTest, ArmItemAcceptsGrenadeAndRejectsOnePastIt) {
    WorldState a = makeVariedWorld();
    ASSERT_FALSE(a.agents.empty());
    a.agents[0].live.arm.cooldown_remaining = 111'000'000 * ns;
    WorldState b = a;
    b.agents[0].live.arm.cooldown_remaining = 222'000'000 * ns;

    std::vector<std::byte> const bytes_a = serializeWorldState(a);
    std::vector<std::byte> const bytes_b = serializeWorldState(b);
    ASSERT_EQ(bytes_a.size(), bytes_b.size());

    std::size_t diff_end = bytes_a.size();
    bool found_diff = false;
    for (std::size_t i = 0; i < bytes_a.size(); ++i) {
        if (bytes_a[i] != bytes_b[i]) {
            diff_end = i + 1;
            found_diff = true;
        }
    }
    ASSERT_TRUE(found_diff) << "arm_cooldown_remaining never changed the wire bytes";

    std::optional<std::size_t> arm_item_byte;
    for (std::size_t candidate = diff_end; candidate < diff_end + 16 && candidate < bytes_a.size();
         ++candidate) {
        if (bytes_a[candidate] != std::byte{0}) continue;
        std::vector<std::byte> forged = bytes_a;
        forged[candidate] = static_cast<std::byte>(k_arm_item_count);  // one past the last value
        bool threw = false;
        try {
            (void)deserializeWorldState(forged);
        } catch (std::runtime_error const&) {
            threw = true;
        }
        if (threw) {
            arm_item_byte = candidate;
            break;
        }
    }
    ASSERT_TRUE(arm_item_byte.has_value())
        << "no byte right after arm_cooldown_remaining rejected being forged past k_arm_item_count";
}

// ---------------------------------------------------------------------------
// PlayerState's grenade pouch fields, and the
// weapon::ImpactBehavior/weapon::PayloadType/ProjectileMotion wire-decode range checks
// (weapon::ImpactBehavior::k_count/
// weapon::PayloadType::k_count/k_projectile_motion_count).
// ---------------------------------------------------------------------------

TEST(SerializationTest, PlayerArmWeaponAndPouchFieldsRoundTrip) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].spawn.arm_weapon = weapon::WeaponType::k_mine_impulse;
    world.agents[0].live.arm.items_ready = 2;
    world.agents[0].live.arm.refill_remaining_ns = 3'456'000'000 * ns;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(restored.agents[0].spawn.arm_weapon, weapon::WeaponType::k_mine_impulse);
    EXPECT_EQ(restored.agents[0].live.arm.items_ready, 2);
    EXPECT_EQ(toNanos(restored.agents[0].live.arm.refill_remaining_ns), 3'456'000'000);
}

TEST(SerializationTest, PlayerArmWeaponByteRejectsOnePastTheLastWeapon) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].spawn.arm_weapon = weapon::WeaponType::k_count;
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, ProjectileGrenadeFieldsRoundTrip) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].spawn.weapon = weapon::WeaponType::k_thumper;
    world.projectiles[0].live.motion = ProjectileMotion::k_stuck;
    world.projectiles[0].live.armed_remaining_ns = 1'500'000'000 * ns;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.projectiles.empty());
    EXPECT_EQ(restored.projectiles[0].spawn.weapon, weapon::WeaponType::k_thumper);
    EXPECT_EQ(restored.projectiles[0].live.motion, ProjectileMotion::k_stuck);
    EXPECT_EQ(toNanos(restored.projectiles[0].live.armed_remaining_ns), 1'500'000'000);
}

// ProjectileLive::left_map_at rides the wire, empty and set alike.
TEST(SerializationTest, ProjectileLeftMapAtRoundTripsWithAndWithoutAValue) {
    WorldState world = makeVariedWorld();
    ASSERT_GE(world.projectiles.size(), 2u);
    world.projectiles[0].live.left_map_at = tickFromNanos(1'220'000'000);
    world.projectiles[1].live.left_map_at.reset();

    WorldState const restored = deserializeWorldState(serializeWorldState(world, k_with_loadouts));
    ASSERT_GE(restored.projectiles.size(), 2u);
    ASSERT_TRUE(restored.projectiles[0].live.left_map_at.has_value());
    EXPECT_EQ(*restored.projectiles[0].live.left_map_at, tickFromNanos(1'220'000'000));
    EXPECT_FALSE(restored.projectiles[1].live.left_map_at.has_value());
    EXPECT_EQ(signature(restored), signature(world));
}

// A buffer cut anywhere, the field's presence byte and tick included, is rejected rather than
// decoded short.
TEST(SerializationTest, TruncationInsideProjectileLeftMapAtThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    for (ProjectileState& p : world.projectiles) p.live.left_map_at = tickFromNanos(1'200'000'000);
    std::vector<std::byte> const full = serializeWorldState(world);
    for (std::size_t n = 0; n < full.size(); ++n) {
        std::vector<std::byte> const cut(full.begin(),
                                         full.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)deserializeWorldState(cut), std::runtime_error) << "cut at " << n;
    }
}

TEST(SerializationTest, ProjectileWeaponByteAcceptsArmThrowAndRejectsOnePastIt) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].spawn.weapon = weapon::k_default_arm_throw;
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world)).projectiles[0].spawn.weapon,
              weapon::k_default_arm_throw);

    world.projectiles[0].spawn.weapon =
        static_cast<weapon::WeaponType>(toUnderlying(weapon::WeaponType::k_count));
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// PLAN/fix (a dead firer's splash ignores friendly fire): ProjectileSpawn::owner_team
// rides the wire under the same value space as AgentSpawn::team_id (its own field comment: "The
// firer's AgentSpawn::team_id") -- a numbered team and the spectator sentinel alike round-trip.
TEST(SerializationTest, ProjectileOwnerTeamRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_GE(world.projectiles.size(), 2u);
    world.projectiles[0].spawn.owner_team = 3;
    world.projectiles[1].spawn.owner_team = k_spectator_team;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_GE(restored.projectiles.size(), 2u);
    EXPECT_EQ(restored.projectiles[0].spawn.owner_team, 3);
    EXPECT_EQ(restored.projectiles[1].spawn.owner_team, k_spectator_team);
}

// A team byte outside the legal set (not 0, not [1, k_max_teams], not k_spectator_team) must be
// rejected rather than handed to the sim, exactly like AgentSpawn::team_id's own range check
// (TeamIdSurvivesASnapshotAndIsRangeChecked above).
TEST(SerializationTest, ProjectileOwnerTeamOnePastMaxTeamsThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].spawn.owner_team = static_cast<std::uint8_t>(k_max_teams + 1);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// ProjectileSpawn::origin rides the wire for rounds of several kinds, a negative and a
// wire-maximum coordinate included.
TEST(SerializationTest, ProjectileOriginRoundTripsForRoundsOfSeveralKinds) {
    WorldState world = makeVariedWorld();
    ASSERT_GE(world.projectiles.size(), 2u);
    ProjectileState disc = world.projectiles[0];
    disc.spawn.id = 9001;
    disc.spawn.weapon = weapon::WeaponType::k_disc_launcher_s;
    world.projectiles.push_back(disc);
    std::vector<Vec3Point<ExactLength>> const origins{
        Vec3Point<ExactLength>{-12'345 * mm, 6789 * mm, -1 * mm},
        Vec3Point<ExactLength>{k_max_wire_coordinate_mm * mm, -k_max_wire_coordinate_mm * mm,
                               1'000'000 * mm},
        Vec3Point<ExactLength>{0 * mm, -987'654 * mm, 42 * mm},
    };
    for (std::size_t i = 0; i < world.projectiles.size(); ++i) {
        world.projectiles[i].spawn.origin = origins[i % origins.size()];
    }
    WorldState const restored = deserializeWorldState(serializeWorldState(world, k_with_loadouts));
    ASSERT_EQ(restored.projectiles.size(), world.projectiles.size());
    for (std::size_t i = 0; i < world.projectiles.size(); ++i) {
        Vec3Point<ExactLength> const& want = world.projectiles[i].spawn.origin;
        Vec3Point<ExactLength> const& got = restored.projectiles[i].spawn.origin;
        EXPECT_QUANTITY_EQ(got.x, want.x) << "round " << i;
        EXPECT_QUANTITY_EQ(got.y, want.y) << "round " << i;
        EXPECT_QUANTITY_EQ(got.z, want.z) << "round " << i;
    }
}

// A buffer whose version byte is 84, not k_snapshot_format_version, is rejected.
TEST(SerializationTest, AFormat84BufferIsRejected) {
    std::vector<std::byte> bytes = serializeWorldState(makeVariedWorld(), SnapshotSections::k_full);
    ASSERT_GT(bytes.size(), 4u);
    bytes[4] = std::byte{84};
    EXPECT_THROW((void)deserializeWorldState(bytes), std::runtime_error);
}

TEST(SerializationTest, ProjectileMotionByteAcceptsHoverAndRejectsOnePastIt) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].live.motion = ProjectileMotion::k_hover;
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world)).projectiles[0].live.motion,
              ProjectileMotion::k_hover);

    world.projectiles[0].live.motion = static_cast<ProjectileMotion>(k_projectile_motion_count);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// An attached round's motion, agent and offset ride
// the snapshot.
TEST(SerializationTest, AttachedProjectileRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    ProjectileState& p = world.projectiles[0];
    p.spawn.weapon = weapon::WeaponType::k_imploder_s;
    p.live.motion = ProjectileMotion::k_attached;
    p.live.attached_agent = 9;
    p.live.attach_offset = Vec3<ExactLength>{-120 * mm, 35 * mm, 880 * mm};
    p.live.armed_remaining_ns = 300'000'000 * ns;

    WorldState const restored = deserializeWorldState(serializeWorldState(world, k_with_loadouts));
    ASSERT_FALSE(restored.projectiles.empty());
    ProjectileState const& r = restored.projectiles[0];
    EXPECT_EQ(r.live.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(r.live.attached_agent, 9u);
    EXPECT_EQ(toMillimeters(r.live.attach_offset.x), -120);
    EXPECT_EQ(toMillimeters(r.live.attach_offset.y), 35);
    EXPECT_EQ(toMillimeters(r.live.attach_offset.z), 880);
    EXPECT_EQ(toNanos(r.live.armed_remaining_ns), 300'000'000);
    EXPECT_EQ(signature(restored), signature(world));
}

TEST(SerializationTest, AttachOffsetBeyondTheWireBoundThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].live.motion = ProjectileMotion::k_attached;
    world.projectiles[0].live.attach_offset =
        Vec3<ExactLength>{0 * mm, 0 * mm, k_max_wire_coordinate_mm * mm};
    EXPECT_NO_THROW((void)deserializeWorldState(serializeWorldState(world)));

    world.projectiles[0].live.attach_offset =
        Vec3<ExactLength>{0 * mm, 0 * mm, (k_max_wire_coordinate_mm + 1) * mm};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
    world.projectiles[0].live.attach_offset =
        Vec3<ExactLength>{-(k_max_wire_coordinate_mm + 1) * mm, 0 * mm, 0 * mm};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// --- Wire range bounds: +-bound decodes, +-(bound + 1) throws, on every axis ---------------

// Calls `decode_with(v)` for v in {+bound, -bound} (expects no throw) and {+(bound+1),
// -(bound+1)} (expects std::runtime_error), on each axis 0..2.
template <typename DecodeWith>
void expectBoundOnEveryAxis(std::int64_t bound, DecodeWith decode_with) {
    for (int axis = 0; axis < 3; ++axis) {
        for (std::int64_t const sign : {std::int64_t{1}, std::int64_t{-1}}) {
            EXPECT_NO_THROW(decode_with(axis, sign * bound)) << "axis " << axis << " sign " << sign;
            EXPECT_THROW(decode_with(axis, sign * (bound + 1)), std::runtime_error)
                << "axis " << axis << " sign " << sign;
        }
    }
}

Vec3Point<ExactLength> pointWith(int axis, std::int64_t v) {
    Vec3Point<ExactLength> p{10 * mm, -20 * mm, 30 * mm};
    (axis == 0 ? p.x : axis == 1 ? p.y : p.z) = v * mm;
    return p;
}

Vec3<ExactLength> offsetWith(int axis, std::int64_t v) {
    Vec3<ExactLength> p{10 * mm, -20 * mm, 30 * mm};
    (axis == 0 ? p.x : axis == 1 ? p.y : p.z) = v * mm;
    return p;
}

Vec3<ExactSpeed> velocityWith(int axis, std::int64_t v) {
    Vec3<ExactSpeed> p{10 * (mm / s), -20 * (mm / s), 30 * (mm / s)};
    (axis == 0 ? p.x : axis == 1 ? p.y : p.z) = v * (mm / s);
    return p;
}

TEST(SerializationTest, AgentPositionComponentIsBoundedOnTheWire) {
    expectBoundOnEveryAxis(k_max_wire_coordinate_mm, [](int axis, std::int64_t v) {
        WorldState world = makeVariedWorld();
        world.agents[0].live.body.position = pointWith(axis, v);
        (void)deserializeWorldState(serializeWorldState(world));
    });
}

TEST(SerializationTest, ProjectileVelocityComponentIsBoundedOnTheWire) {
    expectBoundOnEveryAxis(k_max_wire_speed_mm_s, [](int axis, std::int64_t v) {
        WorldState world = makeVariedWorld();
        world.projectiles[1].live.velocity = velocityWith(axis, v);
        (void)deserializeWorldState(serializeWorldState(world));
    });
}

TEST(SerializationTest, AttachOffsetComponentIsBoundedOnTheWire) {
    expectBoundOnEveryAxis(k_max_wire_coordinate_mm, [](int axis, std::int64_t v) {
        WorldState world = makeVariedWorld();
        world.projectiles[0].live.motion = ProjectileMotion::k_attached;
        world.projectiles[0].live.attach_offset = offsetWith(axis, v);
        (void)deserializeWorldState(serializeWorldState(world));
    });
}

TEST(SerializationTest, ControlsAimTargetComponentIsBoundedInEveryInputDecoder) {
    expectBoundOnEveryAxis(k_max_wire_coordinate_mm, [](int axis, std::int64_t v) {
        PlayerControls c;
        c.aim_target = pointWith(axis, v);
        (void)deserializePlayerControls(serializePlayerControls({c}));
    });
    expectBoundOnEveryAxis(k_max_wire_coordinate_mm, [](int axis, std::int64_t v) {
        PlayerInputState in;
        in.controls.aim_target = pointWith(axis, v);
        (void)deserializePlayerInput(serializePlayerInput(in));
    });
    expectBoundOnEveryAxis(k_max_wire_coordinate_mm, [](int axis, std::int64_t v) {
        PlayerInputState in;
        in.controls.aim_target = pointWith(axis, v);
        WorldInput w;
        w.agent_inputs.push_back(in);
        (void)deserializeWorldInput(serializeWorldInput(w));
    });
}

// A WorldInput carrying one authored k_fire action with the given basis.
WorldInput inputWithAction(LaunchBasis const& basis) {
    AgentAction a;
    a.kind = ActionKind::k_fire;
    a.seq = 1;
    a.basis = basis;
    WorldInput w;
    w.agent_inputs.emplace_back(PlayerControls{}, std::vector<AgentAction>{a});
    return w;
}

TEST(SerializationTest, ActionBasisOriginAndShooterVelocityAreBoundedInAWorldInput) {
    expectBoundOnEveryAxis(k_max_wire_coordinate_mm, [](int axis, std::int64_t v) {
        LaunchBasis b;
        b.origin = pointWith(axis, v);
        (void)deserializeWorldInput(serializeWorldInput(inputWithAction(b)));
    });
    expectBoundOnEveryAxis(k_max_wire_speed_mm_s, [](int axis, std::int64_t v) {
        LaunchBasis b;
        b.shooter_velocity = velocityWith(axis, v);
        (void)deserializeWorldInput(serializeWorldInput(inputWithAction(b)));
    });
}

TEST(SerializationTest, ExplosionSourceWeaponRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.explosions.empty());
    world.explosions[0].source_weapon = weapon::WeaponType::k_grenade_bouncy_impulse;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.explosions.empty());
    EXPECT_EQ(restored.explosions[0].source_weapon, weapon::WeaponType::k_grenade_bouncy_impulse);
}

// Wire 29 -- weapon::PayloadType::k_shock round-trips on every
// carrier (AgentSpawn::arm_weapon, ProjectileSpawn::weapon, DeployableSpawn::payload), plus
// AgentLive::vitals.overcharge_remaining_ns.

TEST(SerializationTest, PlayerShockArmWeaponRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].spawn.arm_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(weapon::payload(restored.agents[0].spawn.arm_weapon), weapon::PayloadType::k_shock);
}

TEST(SerializationTest, ProjectileOfAShockWeaponRoundTripsItsShockPayload) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].spawn.weapon = weapon::WeaponType::k_grenade_sticky_shock;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.projectiles.empty());
    EXPECT_EQ(projectilePayload(restored.projectiles[0]), weapon::PayloadType::k_shock);
}

TEST(SerializationTest, PlayerOverchargeRemainingNsRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.vitals.overcharge_remaining_ns = 1'750'000'000 * ns;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(toNanos(restored.agents[0].live.vitals.overcharge_remaining_ns), 1'750'000'000);
}

// AgentLive::body.jump_cooldown_remaining rides right
// after the dash-flash countdown, range-checked non-negative like
// spawn_hold_remaining_ns/overcharge_remaining_ns (deserializeWorldState's own doc).
TEST(SerializationTest, PlayerJumpCooldownRemainingRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.body.jump_cooldown_remaining = 850'000'000 * ns;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(toNanos(restored.agents[0].live.body.jump_cooldown_remaining), 850'000'000);
}

TEST(SerializationTest, NegativeJumpCooldownRemainingThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.body.jump_cooldown_remaining = -1 * ns;

    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, ExplosionOfAShockWeaponRoundTripsItsShockPayload) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.explosions.empty());
    world.explosions[0].source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.explosions.empty());
    EXPECT_EQ(explosionPayload(restored.explosions[0]), weapon::PayloadType::k_shock);
}

// The wire-decode range check every weapon::WeaponType carrier shares: a byte at
// weapon::WeaponType::k_count is rejected -- checked here on Explosion::source_weapon.
TEST(SerializationTest, ExplosionSourceWeaponByteAtOrPastCountThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.explosions.empty());
    world.explosions[0].source_weapon = weapon::WeaponType::k_count;
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// ---------------------------------------------------------------------------
// WorldState::deployables, `k_deployables` section
// (0b100).
// ---------------------------------------------------------------------------

namespace {

DeployableState makeDeployableAlpha() {
    DeployableState d;
    d.spawn.id = 1001;
    d.spawn.owner = 7;
    d.spawn.team_id = 2;
    d.live.center = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 8901 * mm};
    d.spawn.half_extents = Vec3<ExactLength>{500 * mm, 600 * mm, 700 * mm};
    d.spawn.yaw = 16384;  // a quarter turn
    d.live.hitpoints = 80;
    d.spawn.hitpoints_max = 100;
    d.live.shield = 30;
    d.spawn.shield_max = 50;
    d.live.last_damage = tickFromNanos(1'100'000'000);  // present branch
    return d;
}

DeployableState makeDeployableBeta() {
    DeployableState d;
    d.spawn.id = 1002;
    d.spawn.owner = 0;  // world-owned
    d.spawn.team_id = 0;
    d.live.center = Vec3Point<ExactLength>{-2000 * mm, 0 * mm, 0 * mm};
    d.spawn.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 300 * mm};
    d.live.hitpoints = 1;
    d.spawn.hitpoints_max = 1;
    d.live.shield = 0;
    d.spawn.shield_max = 0;             // no shield at all
    d.live.last_damage = std::nullopt;  // absent branch
    return d;
}

DeployableState makeDeployableGamma() {
    DeployableState d;
    d.spawn.id = 1003;
    d.spawn.owner = 7;
    d.spawn.team_id = k_spectator_team;  // the same wire-legal sentinel a player's team_id carries
    d.live.center = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    d.spawn.half_extents = Vec3<ExactLength>{100 * mm, 100 * mm, 100 * mm};
    d.live.hitpoints = 250;
    d.spawn.hitpoints_max = 250;  // boundary: hitpoints == hitpoints_max
    d.live.shield = 500;
    d.spawn.shield_max = 500;  // boundary: shield == shield_max
    return d;
}

void appendDeployable(std::vector<std::int64_t>& sig, DeployableState const& d) {
    sig.push_back(static_cast<std::int64_t>(d.spawn.id));
    sig.push_back(static_cast<std::int64_t>(d.spawn.owner));
    sig.push_back(d.spawn.team_id);
    sig.push_back(toMillimeters(d.live.center.x));
    sig.push_back(toMillimeters(d.live.center.y));
    sig.push_back(toMillimeters(d.live.center.z));
    sig.push_back(toMillimeters(d.spawn.half_extents.x));
    sig.push_back(toMillimeters(d.spawn.half_extents.y));
    sig.push_back(toMillimeters(d.spawn.half_extents.z));
    sig.push_back(d.spawn.yaw);
    sig.push_back(d.live.hitpoints);
    sig.push_back(d.spawn.hitpoints_max);
    sig.push_back(d.live.shield);
    sig.push_back(d.spawn.shield_max);
    appendOptTick(sig, d.live.last_damage);
}

}  // namespace

TEST(SerializationTest, DeployablesRoundTripThroughAFullSnapshot) {
    WorldState world = makeVariedWorld();
    world.deployables = {makeDeployableAlpha(), makeDeployableBeta(), makeDeployableGamma()};

    SnapshotSections sections{};
    WorldState const restored =
        deserializeWorldState(serializeWorldState(world, SnapshotSections::k_full), &sections);
    EXPECT_EQ(sections, SnapshotSections::k_full);

    ASSERT_EQ(restored.deployables.size(), world.deployables.size());
    for (std::size_t i = 0; i < world.deployables.size(); ++i) {
        std::vector<std::int64_t> expected;
        std::vector<std::int64_t> actual;
        appendDeployable(expected, world.deployables[i]);
        appendDeployable(actual, restored.deployables[i]);
        EXPECT_EQ(actual, expected) << "deployable " << i;
    }
}

// Deployables ride only in a full snapshot: an agents-only snapshot carries
// none, exactly like the projectiles/explosions precedent.
TEST(SerializationTest, AgentsOnlySnapshotOmitsDeployablesButFullCarriesThem) {
    WorldState world = makeVariedWorld();
    world.deployables = {makeDeployableAlpha()};

    SnapshotSections lean_sections{};
    WorldState const lean_restored = deserializeWorldState(
        serializeWorldState(world, SnapshotSections::k_agents_only), &lean_sections);
    EXPECT_EQ(lean_sections, SnapshotSections::k_agents_only);
    EXPECT_TRUE(lean_restored.deployables.empty());

    SnapshotSections full_sections{};
    WorldState const full_restored =
        deserializeWorldState(serializeWorldState(world, SnapshotSections::k_full), &full_sections);
    EXPECT_EQ(full_sections, SnapshotSections::k_full);
    ASSERT_EQ(full_restored.deployables.size(), 1u);
    EXPECT_EQ(full_restored.deployables[0].spawn.id, 1001u);
}

// deserializeWorldState rejects each documented invalid-deployable class,
// one violated field at a time.
TEST(SerializationTest, ANonPositiveHalfExtentThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.half_extents.x = 0 * mm;
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// Half extents travel as i32 per axis: the largest i32 decodes on every axis.
TEST(SerializationTest, DeployableHalfExtentAtTheI32LimitRoundTrips) {
    constexpr std::int64_t k_max = std::numeric_limits<std::int32_t>::max();
    for (int axis = 0; axis < 3; ++axis) {
        WorldState world = makeVariedWorld();
        DeployableState d = makeDeployableAlpha();
        (axis == 0   ? d.spawn.half_extents.x
         : axis == 1 ? d.spawn.half_extents.y
                     : d.spawn.half_extents.z) = k_max * mm;
        world.deployables = {d};
        WorldState const got = deserializeWorldState(serializeWorldState(world));
        ASSERT_EQ(got.deployables.size(), 1U);
        Vec3<ExactLength> const& h = got.deployables[0].spawn.half_extents;
        EXPECT_EQ(toMillimeters(axis == 0 ? h.x : axis == 1 ? h.y : h.z), k_max) << axis;
    }
}

// DeployableSpawn::payload: the three grenade payloads are the only values the decoder accepts.
TEST(SerializationTest, DeployablePayloadAcceptsTheGrenadePayloadsAndRejectsAnyOther) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    for (weapon::PayloadType const p :
         {weapon::PayloadType::k_explosive, weapon::PayloadType::k_impulse,
          weapon::PayloadType::k_shock}) {
        d.spawn.payload = p;
        world.deployables = {d};
        EXPECT_EQ(deserializeWorldState(serializeWorldState(world)).deployables[0].spawn.payload,
                  p);
    }
    for (weapon::PayloadType const p :
         {weapon::PayloadType::k_none, weapon::PayloadType::k_kinetic,
          weapon::PayloadType::k_deployable_protector, weapon::PayloadType::k_count}) {
        d.spawn.payload = p;
        world.deployables = {d};
        EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error)
            << static_cast<int>(p);
    }
}

TEST(SerializationTest, HitpointsMaxBelowOneThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.hitpoints_max = 0;
    d.live.hitpoints = 0;
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, HitpointsAboveHitpointsMaxThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.hitpoints_max = 100;
    d.live.hitpoints = 101;
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, NegativeShieldMaxThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    // shield_max is stored as a signed field on the wire; forging a negative
    // value there must be rejected rather than silently accepted.
    d.live.shield = 0;
    d.spawn.shield_max = -1;
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, ShieldAboveShieldMaxThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.shield_max = 50;
    d.live.shield = 51;
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// ---------------------------------------------------------------------------
// AgentLive::vitals.spawn_hold_remaining_ns.
// ---------------------------------------------------------------------------

TEST(SerializationTest, SpawnHoldRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.vitals.spawn_hold_remaining_ns = 250'000'000 * ns;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(toNanos(restored.agents[0].live.vitals.spawn_hold_remaining_ns), 250'000'000);
}

TEST(SerializationTest, NegativeSpawnHoldThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.vitals.spawn_hold_remaining_ns = -1 * ns;

    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, NegativeShieldThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.shield_max = 50;
    d.live.shield = -1;
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// ---------------------------------------------------------------------------
// AgentLive::look.view_yaw/view_pitch.
// ---------------------------------------------------------------------------

TEST(SerializationTest, ViewAnglesSurviveASnapshot) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.look.view_yaw = 40000;
    world.agents[0].live.look.view_pitch = -1000;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(restored.agents[0].live.look.view_yaw, 40000);
    EXPECT_EQ(restored.agents[0].live.look.view_pitch, -1000);
}

// deserializeWorldState's own doc comment: a decoded view_pitch outside
// [-k_pitch_quarter_turn_units, +k_pitch_quarter_turn_units] throws.
TEST(SerializationTest, ViewPitchOutOfRangeThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.look.view_pitch = k_pitch_quarter_turn_units + 1;  // 16385

    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, ViewPitchAtTheQuarterTurnBoundsSurvives) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.look.view_pitch = k_pitch_quarter_turn_units;
    WorldState const positive = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(positive.agents.empty());
    EXPECT_EQ(positive.agents[0].live.look.view_pitch, k_pitch_quarter_turn_units);

    world.agents[0].live.look.view_pitch = static_cast<std::int16_t>(-k_pitch_quarter_turn_units);
    WorldState const negative = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(negative.agents.empty());
    EXPECT_EQ(negative.agents[0].live.look.view_pitch, -k_pitch_quarter_turn_units);
}

// ---------------------------------------------------------------------------
// DeployableKind and the mine/protector per-kind fields,
// WorldState::next_deployable_id, DeployableLive::aim_yaw_rate (the protector's turn-rate-limited
// yaw's own carried rate), DeployableLive::burst_remaining (the protector's
// rounds-owed-at-the-last-hittable-point counter), the sixth (arm) inventory slot,
// AgentLive::grapple.anchor/grapple.remaining_ns, and WorldState::flags/flag_return_ns.
// ---------------------------------------------------------------------------

// The exact version number is not the contract (it is bumped on every wire-layout change); what
// matters is that a buffer freshly encoded at the CURRENT version decodes without throwing.
TEST(SerializationTest, SnapshotFormatVersionDecodesTheCurrentEncode) {
    WorldState const world = makeVariedWorld();
    EXPECT_NO_THROW(deserializeWorldState(serializeWorldState(world)));
}

TEST(SerializationTest, NextDeployableIdRoundTrips) {
    WorldState world = makeVariedWorld();
    world.next_deployable_id = 9;
    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    EXPECT_EQ(restored.next_deployable_id, 9u);
}

// world_state.hpp's own doc comment: "starts at 1, never 0" -- a forged 0 must be rejected.
TEST(SerializationTest, NextDeployableIdBelowOneThrows) {
    WorldState world = makeVariedWorld();
    world.next_deployable_id = 0;
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// The Test contract's own fixture: a mine (armed, nearest 1234, the
// arm-timer/alert fields, mine_hovers) and a protector (aim,
// cooldown, rounds_fired 7, burst_remaining 2) round-trip every one of their per-kind fields.
TEST(SerializationTest, MineAndProtectorPerKindFieldsRoundTrip) {
    WorldState world = makeVariedWorld();

    DeployableState mine = makeDeployableAlpha();
    mine.spawn.kind = DeployableKind::k_mine;
    mine.spawn.payload = weapon::PayloadType::k_impulse;
    mine.live.mine_armed = true;
    mine.live.mine_nearest_mm = 1234;
    mine.live.mine_arm_remaining_ns = 0 * ns;
    mine.live.mine_armed_at = tickFromNanos(2'500'000'000);
    mine.live.mine_alert = true;
    mine.spawn.mine_hovers = true;

    DeployableState protector = makeDeployableBeta();
    protector.spawn.kind = DeployableKind::k_protector_turret;
    protector.live.aim_yaw = 12345;
    protector.live.aim_pitch = -2000;
    protector.live.aim_yaw_rate = -4321;
    protector.live.fire_cooldown_remaining_ns = 33'000'000 * ns;
    protector.live.rounds_fired = 7;
    protector.live.burst_remaining = 2;

    world.deployables = {mine, protector};
    world.next_deployable_id = 9;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_EQ(restored.deployables.size(), 2u);

    DeployableState const& r_mine = restored.deployables[0];
    EXPECT_EQ(r_mine.spawn.kind, DeployableKind::k_mine);
    EXPECT_EQ(r_mine.spawn.payload, weapon::PayloadType::k_impulse);
    EXPECT_TRUE(r_mine.live.mine_armed);
    EXPECT_EQ(r_mine.live.mine_nearest_mm, 1234);
    EXPECT_EQ(r_mine.live.mine_arm_remaining_ns, 0 * ns);
    EXPECT_EQ(r_mine.live.mine_armed_at, tickFromNanos(2'500'000'000));
    EXPECT_TRUE(r_mine.live.mine_alert);
    EXPECT_TRUE(r_mine.spawn.mine_hovers);

    DeployableState const& r_protector = restored.deployables[1];
    EXPECT_EQ(r_protector.spawn.kind, DeployableKind::k_protector_turret);
    EXPECT_EQ(r_protector.live.aim_yaw, 12345);
    EXPECT_EQ(r_protector.live.aim_pitch, -2000);
    EXPECT_EQ(r_protector.live.aim_yaw_rate, -4321);
    EXPECT_EQ(toNanos(r_protector.live.fire_cooldown_remaining_ns), 33'000'000);
    EXPECT_EQ(r_protector.live.rounds_fired, 7u);
    EXPECT_EQ(r_protector.live.burst_remaining, 2u);

    EXPECT_EQ(restored.next_deployable_id, 9u);
}

TEST(SerializationTest, DeployableKindByteAcceptsProtectorAndRejectsOnePastIt) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_protector_turret;
    world.deployables = {d};
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world)).deployables[0].spawn.kind,
              DeployableKind::k_protector_turret);

    d.spawn.kind = static_cast<DeployableKind>(k_deployable_kind_count);
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, DeployablePayloadByteAcceptsKineticAndRejectsOnePastIt) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_mine;
    d.spawn.payload = weapon::PayloadType::k_impulse;
    world.deployables = {d};
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world)).deployables[0].spawn.payload,
              weapon::PayloadType::k_impulse);

    d.spawn.payload = weapon::PayloadType::k_count;
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// A mine's own blast payload round-trips k_shock too, not just
// k_impulse (the pre-existing case above).
TEST(SerializationTest, DeployablePayloadRoundTripsShock) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_mine;
    d.spawn.payload = weapon::PayloadType::k_shock;
    world.deployables = {d};

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.deployables.empty());
    EXPECT_EQ(restored.deployables[0].spawn.payload, weapon::PayloadType::k_shock);
}

TEST(SerializationTest, DeployableMineNearestMmNegativeThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_mine;
    d.live.mine_armed = true;
    d.live.mine_nearest_mm = -1;
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// mine_alert is range-checked like
// mine_armed. A C++ `bool` can only ever be true/false, so the only way to observe the wire's own
// range check is to locate `mine_alert`'s own byte by diffing two otherwise-identical encodings
// that differ in nothing but that one field -- guaranteed to be exactly one byte apart per this
// module's own "little-endian, fixed-width encoding" doc comment (serialization.hpp) -- and forge
// a value neither `false` (0) nor `true` (1) there.
TEST(SerializationTest, DeployableMineAlertByteRejectsAnythingOtherThanZeroOrOne) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_mine;
    d.live.mine_armed = true;
    d.live.mine_alert = false;
    world.deployables = {d};
    std::vector<std::byte> const alert_false = serializeWorldState(world);

    d.live.mine_alert = true;
    world.deployables = {d};
    std::vector<std::byte> const alert_true = serializeWorldState(world);

    ASSERT_EQ(alert_false.size(), alert_true.size());
    std::size_t diff_index = alert_false.size();
    int diff_count = 0;
    for (std::size_t i = 0; i < alert_false.size(); ++i) {
        if (alert_false[i] != alert_true[i]) {
            diff_index = i;
            ++diff_count;
        }
    }
    ASSERT_EQ(diff_count, 1) << "mine_alert must land in exactly one fixed-width wire byte";
    EXPECT_EQ(alert_false[diff_index], std::byte{0});
    EXPECT_EQ(alert_true[diff_index], std::byte{1});

    std::vector<std::byte> garbage = alert_true;
    garbage[diff_index] = std::byte{2};
    EXPECT_THROW((void)deserializeWorldState(garbage), std::runtime_error);
}

// mine_hovers is range-checked 0/1 like
// mine_alert. Same technique as DeployableMineAlertByteRejectsAnythingOtherThanZeroOrOne above:
// locate mine_hovers's own byte by diffing two otherwise-identical encodings that differ in
// nothing but that one field, then forge a value neither 0 nor 1 there.
TEST(SerializationTest, DeployableMineHoversByteRejectsAnythingOtherThanZeroOrOne) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_mine;
    d.spawn.mine_hovers = false;
    world.deployables = {d};
    std::vector<std::byte> const hovers_false = serializeWorldState(world);

    d.spawn.mine_hovers = true;
    world.deployables = {d};
    std::vector<std::byte> const hovers_true = serializeWorldState(world);

    ASSERT_EQ(hovers_false.size(), hovers_true.size());
    std::size_t diff_index = hovers_false.size();
    int diff_count = 0;
    for (std::size_t i = 0; i < hovers_false.size(); ++i) {
        if (hovers_false[i] != hovers_true[i]) {
            diff_index = i;
            ++diff_count;
        }
    }
    ASSERT_EQ(diff_count, 1) << "mine_hovers must land in exactly one fixed-width wire byte";
    EXPECT_EQ(hovers_false[diff_index], std::byte{0});
    EXPECT_EQ(hovers_true[diff_index], std::byte{1});

    std::vector<std::byte> garbage = hovers_true;
    garbage[diff_index] = std::byte{2};
    EXPECT_THROW((void)deserializeWorldState(garbage), std::runtime_error);
}

TEST(SerializationTest, AFallingAndARestingDeployableRoundTripFallingAndFallVelocity) {
    WorldState world = makeVariedWorld();
    DeployableState falling = makeDeployableAlpha();
    falling.live.falling = true;
    falling.live.fall_velocity = Vec3<ExactSpeed>{1234 * mm / s, -567 * mm / s, -89'012 * mm / s};
    DeployableState resting = makeDeployableBeta();
    resting.live.falling = false;
    resting.live.fall_velocity = Vec3<ExactSpeed>{};
    world.deployables = {falling, resting};

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_EQ(restored.deployables.size(), 2U);
    EXPECT_TRUE(restored.deployables[0].live.falling);
    EXPECT_EQ(restored.deployables[0].live.fall_velocity.x, falling.live.fall_velocity.x);
    EXPECT_EQ(restored.deployables[0].live.fall_velocity.y, falling.live.fall_velocity.y);
    EXPECT_EQ(restored.deployables[0].live.fall_velocity.z, falling.live.fall_velocity.z);
    EXPECT_FALSE(restored.deployables[1].live.falling);
    EXPECT_EQ(restored.deployables[1].live.fall_velocity.x, 0 * mm / s);
    EXPECT_EQ(restored.deployables[1].live.fall_velocity.y, 0 * mm / s);
    EXPECT_EQ(restored.deployables[1].live.fall_velocity.z, 0 * mm / s);
}

namespace {

// The index of the single byte two equal-sized encodings differ in, or `a.size()` when they do not
// differ in exactly one byte.
std::size_t singleDifferingByte(std::vector<std::byte> const& a, std::vector<std::byte> const& b) {
    if (a.size() != b.size()) return a.size();
    std::size_t index = a.size();
    int count = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i] != b[i]) {
            index = i;
            ++count;
        }
    }
    return count == 1 ? index : a.size();
}

}  // namespace

TEST(SerializationTest, DeployableFallingByteRejectsAnythingOtherThanZeroOrOne) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.live.falling = false;
    world.deployables = {d};
    std::vector<std::byte> const resting = serializeWorldState(world);
    d.live.falling = true;
    world.deployables = {d};
    std::vector<std::byte> const falling = serializeWorldState(world);

    std::size_t const i = singleDifferingByte(resting, falling);
    ASSERT_LT(i, resting.size()) << "falling must land in exactly one wire byte";
    EXPECT_EQ(resting[i], std::byte{0});
    EXPECT_EQ(falling[i], std::byte{1});

    std::vector<std::byte> garbage = falling;
    garbage[i] = std::byte{2};
    EXPECT_THROW((void)deserializeWorldState(garbage), std::runtime_error);
}

TEST(SerializationTest, DeployableFallVelocityWithoutFallingIsRejected) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.live.falling = false;
    world.deployables = {d};
    std::vector<std::byte> const resting = serializeWorldState(world);
    d.live.falling = true;
    world.deployables = {d};
    std::vector<std::byte> const falling_still = serializeWorldState(world);
    std::size_t const i = singleDifferingByte(resting, falling_still);
    ASSERT_LT(i, resting.size());

    // A falling record with a velocity decodes; the same record with the falling byte cleared does
    // not.
    d.live.fall_velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -5000 * mm / s};
    world.deployables = {d};
    std::vector<std::byte> moving = serializeWorldState(world);
    ASSERT_EQ(moving[i], std::byte{1});
    EXPECT_NO_THROW((void)deserializeWorldState(moving));
    moving[i] = std::byte{0};
    EXPECT_THROW((void)deserializeWorldState(moving), std::runtime_error);
}

TEST(SerializationTest, DeployableAimPitchOutOfRangeThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_protector_turret;
    d.live.aim_pitch = static_cast<std::int16_t>(k_pitch_quarter_turn_units + 1);
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, DeployableAimYawRateOutOfRangeThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_protector_turret;
    d.live.aim_yaw_rate = std::numeric_limits<std::int32_t>::max();
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, DeployableFireCooldownRemainingNegativeThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_protector_turret;
    d.live.fire_cooldown_remaining_ns = -1 * ns;
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, DeployableBurstRemainingAboveTheDocumentedCapThrows) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_protector_turret;
    d.live.burst_remaining = extension<weapon::Protector>(weapon::WeaponType::k_protector)
                                 ->burst_shots_after_target_lost +
                             1;
    world.deployables = {d};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// Boundary: exactly the documented cap (the value `stepProtector` itself tops `burst_remaining`
// up to, deployable.hpp's own field doc) is legal and survives the round trip -- only one past it
// is rejected (previous test).
TEST(SerializationTest, DeployableBurstRemainingAtTheDocumentedCapRoundTrips) {
    WorldState world = makeVariedWorld();
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_protector_turret;
    d.live.burst_remaining = extension<weapon::Protector>(weapon::WeaponType::k_protector)
                                 ->burst_shots_after_target_lost;
    world.deployables = {d};
    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_EQ(restored.deployables.size(), 1u);
    EXPECT_EQ(restored.deployables[0].live.burst_remaining,
              extension<weapon::Protector>(weapon::WeaponType::k_protector)
                  ->burst_shots_after_target_lost);
}

// ---------------------------------------------------------------------------
// The marker turret kind, `marked_agent` (u8 presence 0/1, then the u64
// id), and the aim_yaw_rate bound of twice the deployable's own kind's turn-rate limit.
// ---------------------------------------------------------------------------

DeployableState markerTurretFixture() {
    DeployableState d = makeDeployableAlpha();
    d.spawn.kind = DeployableKind::k_marker_turret;
    d.live.aim_yaw = 23456;
    d.live.aim_pitch = 1500;
    d.live.aim_yaw_rate = -1000;
    return d;
}

TEST(SerializationTest, AMarkerTurretWithAndWithoutAMarkedAgentRoundTrips) {
    WorldState world = makeVariedWorld();
    DeployableState unmarked = markerTurretFixture();
    DeployableState marked = markerTurretFixture();
    marked.spawn.id = unmarked.spawn.id + 1;
    marked.live.marked_agent = 0x0123'4567'89ab'cdefULL;
    world.deployables = {unmarked, marked};
    world.next_deployable_id = marked.spawn.id + 1;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_EQ(restored.deployables.size(), 2u);
    for (DeployableState const& r : restored.deployables) {
        EXPECT_EQ(r.spawn.kind, DeployableKind::k_marker_turret);
        EXPECT_EQ(r.live.aim_yaw, 23456);
        EXPECT_EQ(r.live.aim_pitch, 1500);
        EXPECT_EQ(r.live.aim_yaw_rate, -1000);
    }
    EXPECT_FALSE(restored.deployables[0].live.marked_agent.has_value());
    EXPECT_EQ(restored.deployables[1].live.marked_agent,
              std::optional<std::uint64_t>{0x0123'4567'89ab'cdefULL});
}

// The presence byte is the first byte where an unmarked and a marked encoding of the same world
// differ (0 vs 1); any other value there is rejected.
TEST(SerializationTest, MarkedAgentPresenceByteRejectsAnythingOtherThanZeroOrOne) {
    WorldState world = makeVariedWorld();
    DeployableState d = markerTurretFixture();
    world.deployables = {d};
    std::vector<std::byte> const unmarked = serializeWorldState(world);
    d.live.marked_agent = 7;
    world.deployables = {d};
    std::vector<std::byte> const marked = serializeWorldState(world);

    std::size_t first_diff = 0;
    while (first_diff < unmarked.size() && unmarked[first_diff] == marked[first_diff]) {
        ++first_diff;
    }
    ASSERT_LT(first_diff, unmarked.size());
    EXPECT_EQ(unmarked[first_diff], std::byte{0});
    EXPECT_EQ(marked[first_diff], std::byte{1});

    std::vector<std::byte> garbage = unmarked;
    garbage[first_diff] = std::byte{2};
    EXPECT_THROW((void)deserializeWorldState(garbage), std::runtime_error);
}

// `tracked_agent` rides every deployable after `marked_agent`,
// independently of it.
TEST(SerializationTest, TrackedAgentSetAndEmptyRoundTripIndependentlyOfMarkedAgent) {
    WorldState world = makeVariedWorld();
    DeployableState untracked = markerTurretFixture();
    DeployableState tracked = markerTurretFixture();
    tracked.spawn.id = untracked.spawn.id + 1;
    tracked.live.tracked_agent = 0xfedc'ba98'7654'3210ULL;
    DeployableState both = markerTurretFixture();
    both.spawn.id = untracked.spawn.id + 2;
    both.live.tracked_agent = 5;
    both.live.marked_agent = 6;
    world.deployables = {untracked, tracked, both};
    world.next_deployable_id = both.spawn.id + 1;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_EQ(restored.deployables.size(), 3u);
    EXPECT_FALSE(restored.deployables[0].live.tracked_agent.has_value());
    EXPECT_EQ(restored.deployables[1].live.tracked_agent,
              std::optional<std::uint64_t>{0xfedc'ba98'7654'3210ULL});
    EXPECT_FALSE(restored.deployables[1].live.marked_agent.has_value());
    EXPECT_EQ(restored.deployables[2].live.tracked_agent, std::optional<std::uint64_t>{5u});
    EXPECT_EQ(restored.deployables[2].live.marked_agent, std::optional<std::uint64_t>{6u});
}

// The tracked presence byte is the first byte where an untracked and a tracked encoding of the
// same world differ (0 vs 1); a 2 there is rejected.
TEST(SerializationTest, TrackedAgentPresenceByteRejectsAnythingOtherThanZeroOrOne) {
    WorldState world = makeVariedWorld();
    DeployableState d = markerTurretFixture();
    world.deployables = {d};
    std::vector<std::byte> const untracked = serializeWorldState(world);
    d.live.tracked_agent = 7;
    world.deployables = {d};
    std::vector<std::byte> const tracked = serializeWorldState(world);

    std::size_t first_diff = 0;
    while (first_diff < untracked.size() && untracked[first_diff] == tracked[first_diff]) {
        ++first_diff;
    }
    ASSERT_LT(first_diff, untracked.size());
    EXPECT_EQ(untracked[first_diff], std::byte{0});
    EXPECT_EQ(tracked[first_diff], std::byte{1});

    std::vector<std::byte> garbage = untracked;
    garbage[first_diff] = std::byte{2};
    EXPECT_THROW((void)deserializeWorldState(garbage), std::runtime_error);
}

TEST(SerializationTest, MarkerTurretKindAndMarkerArmItemDecode) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.arm.item = ArmItem::k_marker_turret;
    world.agents[0].spawn.arm_weapon = weapon::WeaponType::k_marker;
    world.deployables = {markerTurretFixture()};
    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    EXPECT_EQ(restored.agents[0].live.arm.item, ArmItem::k_marker_turret);
    EXPECT_EQ(restored.agents[0].spawn.arm_weapon, weapon::WeaponType::k_marker);
    EXPECT_EQ(restored.deployables[0].spawn.kind, DeployableKind::k_marker_turret);
}

// Per kind: a rate just inside twice the kind's own turn-rate limit decodes, one just past it is
// rejected -- for the marker (Marker's limit) and the protector (Protector's).
TEST(SerializationTest, AimYawRateBoundIsTwiceTheOwnKindsTurnRateLimit) {
    struct KindLimit {
        DeployableKind kind;
        double rate_max_rad_per_s;
    };
    for (KindLimit const k :
         {KindLimit{
              DeployableKind::k_marker_turret,
              extension<weapon::Marker>(weapon::WeaponType::k_marker)->turn_rate_max_rad_per_s},
          KindLimit{DeployableKind::k_protector_turret,
                    extension<weapon::Protector>(weapon::WeaponType::k_protector)
                        ->turn_rate_max_rad_per_s}}) {
        double const bound = 2.0 * angleUnitsPerSecondFromRadians(k.rate_max_rad_per_s);
        WorldState world = makeVariedWorld();
        DeployableState d = makeDeployableAlpha();
        d.spawn.kind = k.kind;
        for (std::int32_t const sign : {1, -1}) {
            d.live.aim_yaw_rate = sign * static_cast<std::int32_t>(std::floor(bound) - 1.0);
            world.deployables = {d};
            EXPECT_NO_THROW((void)deserializeWorldState(serializeWorldState(world)))
                << static_cast<int>(k.kind) << " sign " << sign;
            d.live.aim_yaw_rate = sign * static_cast<std::int32_t>(std::ceil(bound) + 1.0);
            world.deployables = {d};
            EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)),
                         std::runtime_error)
                << static_cast<int>(k.kind) << " sign " << sign;
        }
    }
}

// ---------------------------------------------------------------------------
// The sixth (arm) inventory slot, PlayerState's
// grapple.anchor/grapple.remaining_ns, and the k_rail_slug/k_railgun/k_grapple
// wire-decode range checks.
// ---------------------------------------------------------------------------

TEST(SerializationTest, ArmSlotWeaponCurrentSlotAndGrappleFieldsRoundTrip) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    world.agents[0].live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    world.agents[0].live.grapple.anchor = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 890 * mm};
    world.agents[0].live.grapple.remaining_ns = 123 * ns;

    WorldState const restored = deserializeWorldState(serializeWorldState(world, k_with_loadouts));
    ASSERT_FALSE(restored.agents.empty());
    PlayerState const& agent = restored.agents.front();
    EXPECT_EQ(agent.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_railgun);
    EXPECT_EQ(agent.live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_arm));
    EXPECT_EQ(toMillimeters(agent.live.grapple.anchor.x), 1234);
    EXPECT_EQ(toMillimeters(agent.live.grapple.anchor.y), -567);
    EXPECT_EQ(toMillimeters(agent.live.grapple.anchor.z), 890);
    EXPECT_EQ(toNanos(agent.live.grapple.remaining_ns), 123);
}

TEST(SerializationTest, NegativeGrappleRemainingThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.grapple.remaining_ns = -1 * ns;
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// arm_item.hpp's own range check: k_grapple (3) is the last legal ArmItem value, so it must
// round-trip; k_arm_item_count (4) -- one past it -- must be rejected.
TEST(SerializationTest, ArmItemAcceptsGrappleAndRejectsKArmItemCount) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.arm.item = ArmItem::k_grapple;
    world.agents[0].spawn.arm_weapon = weapon::WeaponType::k_grapple;
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world)).agents[0].live.arm.item,
              ArmItem::k_grapple);

    world.agents[0].live.arm.item = static_cast<ArmItem>(k_arm_item_count);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// ---------------------------------------------------------------------------
// WorldState::flags/flag_return_ns (an unconditional, post-deployables section every
// snapshot carries regardless of SnapshotSections) and its return countdown.
// ---------------------------------------------------------------------------

namespace {

FlagState makeFlagAlpha() {
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.spawn.stand = Vec3Point<ExactLength>{-5000 * mm, 1234 * mm, 100 * mm};
    flag.live.position = flag.spawn.stand;
    flag.live.phase = FlagPhase::k_home;
    return flag;
}

FlagState makeFlagBeta() {
    FlagState flag;
    flag.spawn.team_id = 2;
    flag.spawn.stand = Vec3Point<ExactLength>{6000 * mm, -321 * mm, 0 * mm};
    flag.live.position = Vec3Point<ExactLength>{500 * mm, 500 * mm, 0 * mm};
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 7;
    return flag;
}

FlagState makeFlagGamma() {
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.spawn.stand = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    flag.live.position = Vec3Point<ExactLength>{2000 * mm, -750 * mm, 3200 * mm};
    flag.live.velocity = Vec3<ExactSpeed>{100 * (mm / s), -50 * (mm / s), -900 * (mm / s)};
    flag.live.phase = FlagPhase::k_flying;
    flag.live.return_remaining_ns = 4'500'000'000 * ns;
    return flag;
}

FlagState makeFlagDelta() {
    FlagState flag;
    flag.spawn.team_id = 2;
    flag.spawn.stand = Vec3Point<ExactLength>{1000 * mm, 1000 * mm, 0 * mm};
    flag.live.position = Vec3Point<ExactLength>{1200 * mm, 1200 * mm, 0 * mm};
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.return_remaining_ns = 7'000'000'000 * ns;
    return flag;
}

void appendFlag(std::vector<std::int64_t>& sig, FlagState const& f) {
    sig.push_back(f.spawn.team_id);
    sig.push_back(static_cast<std::int64_t>(f.live.phase));
    sig.push_back(toMillimeters(f.spawn.stand.x));
    sig.push_back(toMillimeters(f.spawn.stand.y));
    sig.push_back(toMillimeters(f.spawn.stand.z));
    sig.push_back(toMillimeters(f.live.position.x));
    sig.push_back(toMillimeters(f.live.position.y));
    sig.push_back(toMillimeters(f.live.position.z));
    sig.push_back(f.live.velocity.x.numerical_value_in(mm / s));
    sig.push_back(f.live.velocity.y.numerical_value_in(mm / s));
    sig.push_back(f.live.velocity.z.numerical_value_in(mm / s));
    sig.push_back(static_cast<std::int64_t>(f.live.holder));
    sig.push_back(toNanos(f.live.return_remaining_ns));
}

}  // namespace

// Every phase round-trips exactly, alongside a carrier's arm_item/arm_weapon and the world's own
// flag_return_ns -- the plan's own fixture (Test contract).
TEST(SerializationTest, FlagsInEveryPhaseAndTheCarriersArmRoundTrip) {
    WorldState world = makeVariedWorld();
    world.rules.flag_return_ns = 12'000'000'000 * ns;
    world.flags = {makeFlagAlpha(), makeFlagBeta(), makeFlagGamma(), makeFlagDelta()};
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.arm.item = ArmItem::k_flag;
    world.agents[0].spawn.arm_weapon = weapon::WeaponType::k_protector;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));

    EXPECT_EQ(toNanos(restored.rules.flag_return_ns), 12'000'000'000);
    ASSERT_EQ(restored.flags.size(), world.flags.size());
    for (std::size_t i = 0; i < world.flags.size(); ++i) {
        std::vector<std::int64_t> expected;
        std::vector<std::int64_t> actual;
        appendFlag(expected, world.flags[i]);
        appendFlag(actual, restored.flags[i]);
        EXPECT_EQ(actual, expected) << "flag " << i;
    }
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(restored.agents[0].live.arm.item, ArmItem::k_flag);
    EXPECT_EQ(restored.agents[0].spawn.arm_weapon, weapon::WeaponType::k_protector);
}

// FlagLive::plant_normal on the k_attach_normal_scale grid, and its default, round-trip
// bit-identically.
TEST(SerializationTest, FlagPlantNormalOnTheGridRoundTripsBitIdentically) {
    std::vector<Vec3<double>> const normals = {
        {0.6, 0.0, 0.8}, {0.0, -0.5, 0.866}, FlagLive{}.plant_normal};
    WorldState world = makeVariedWorld();
    world.flags.clear();
    for (Vec3<double> const& n : normals) {
        FlagState flag = makeFlagAlpha();
        flag.live.plant_normal = n;
        world.flags.push_back(flag);
    }

    WorldState const restored = deserializeWorldState(serializeWorldState(world));

    ASSERT_EQ(restored.flags.size(), normals.size());
    for (std::size_t i = 0; i < normals.size(); ++i) {
        EXPECT_EQ(restored.flags[i].live.plant_normal.x, normals[i].x) << i;
        EXPECT_EQ(restored.flags[i].live.plant_normal.y, normals[i].y) << i;
        EXPECT_EQ(restored.flags[i].live.plant_normal.z, normals[i].z) << i;
    }
}

// Flags ride even a lean (agents-only) snapshot -- a carried flag moves every tick, so it can
// never be an optional section the way projectiles/explosions/deployables are.
TEST(SerializationTest, LeanAgentsOnlySnapshotStillCarriesFlags) {
    WorldState world = makeVariedWorld();
    world.flags = {makeFlagBeta()};

    SnapshotSections sections{};
    WorldState const restored = deserializeWorldState(
        serializeWorldState(world, SnapshotSections::k_agents_only), &sections);
    EXPECT_EQ(sections, SnapshotSections::k_agents_only);

    ASSERT_EQ(restored.flags.size(), 1u);
    EXPECT_EQ(restored.flags[0].spawn.team_id, 2);
    EXPECT_EQ(restored.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(restored.flags[0].live.holder, 7u);
}

TEST(SerializationTest, FlagReturnNsNegativeThrows) {
    WorldState world = makeVariedWorld();
    world.rules.flag_return_ns = -1 * ns;
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// flag.hpp's own range check: k_dropped (3) is the last legal FlagPhase value, so it must
// round-trip; k_flag_phase_count (4) -- one past it -- must be rejected.
TEST(SerializationTest, FlagPhaseAcceptsDroppedAndRejectsKFlagPhaseCount) {
    WorldState world = makeVariedWorld();
    world.flags = {makeFlagDelta()};
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world)).flags[0].live.phase,
              FlagPhase::k_dropped);

    world.flags[0].live.phase = static_cast<FlagPhase>(k_flag_phase_count);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// The flag team byte: team 0 (the MERC flag) and every numbered team up to k_max_teams
// round-trip; above k_max_teams, the spectator byte 255 included, the snapshot is rejected.
TEST(SerializationTest, FlagTeamZeroRoundTrips) {
    WorldState world = makeVariedWorld();
    world.flags = {makeFlagAlpha()};
    world.flags[0].spawn.team_id = 0;
    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_EQ(restored.flags.size(), 1U);
    EXPECT_EQ(restored.flags[0].spawn.team_id, 0);
}

TEST(SerializationTest, FlagTeamEveryNumberedTeamRoundTrips) {
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        WorldState world = makeVariedWorld();
        world.flags = {makeFlagAlpha()};
        world.flags[0].spawn.team_id = team;
        WorldState const restored = deserializeWorldState(serializeWorldState(world));
        ASSERT_EQ(restored.flags.size(), 1U);
        EXPECT_EQ(restored.flags[0].spawn.team_id, team) << "team " << int{team};
    }
}

TEST(SerializationTest, FlagTeamSpectatorByteThrows) {
    WorldState world = makeVariedWorld();
    world.flags = {makeFlagAlpha()};
    world.flags[0].spawn.team_id = 255;
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// Smoke: flags seeded from a map's team 0 flag_stand objective, as local play seeds them,
// survive a snapshot round trip unchanged.
TEST(SerializationTest, TeamZeroFlagSeededFromAMapObjectiveRoundTrips) {
    GameMap map = flatFloor();
    map.objectives.push_back(MapObjective{.kind = ObjectiveKind::k_flag_stand,
                                          .team_id = 0,
                                          .x_mm = 1200.0,
                                          .y_mm = -800.0,
                                          .z_mm = 0.0});
    WorldState world = makeVariedWorld();
    world.flags = initialFlags(map);
    ASSERT_EQ(world.flags.size(), 1U);
    ASSERT_EQ(world.flags[0].spawn.team_id, 0);

    WorldState const restored = deserializeWorldState(serializeWorldState(world));

    ASSERT_EQ(restored.flags.size(), 1U);
    std::vector<std::int64_t> expected;
    std::vector<std::int64_t> actual;
    appendFlag(expected, world.flags[0]);
    appendFlag(actual, restored.flags[0]);
    EXPECT_EQ(actual, expected);
}

TEST(SerializationTest, FlagTeamOnePastMaxTeamsThrows) {
    WorldState world = makeVariedWorld();
    world.flags = {makeFlagAlpha()};
    world.flags[0].spawn.team_id = static_cast<std::uint8_t>(k_max_teams + 1);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, FlagReturnRemainingNegativeThrows) {
    WorldState world = makeVariedWorld();
    FlagState flag = makeFlagGamma();
    flag.live.return_remaining_ns = -1 * ns;
    world.flags = {flag};
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// A recorded presentation (SnapshotSections::k_presentation, replay only) round-trips every
// field of every agent and flag entry; on-grid ski axes round-trip exactly.
TEST(SerializationTest, PresentationSectionRoundTrips) {
    WorldState world = makeVariedWorld();
    world.flags = {makeFlagAlpha(), makeFlagBeta()};
    WorldPresentation presentation;
    AgentPresentation& alpha = presentation.agents[world.agents[0].spawn.agent_id];
    alpha.ski_axis = Vec3<double>{0.6, -0.8, 0.0};
    alpha.ski_preparing = true;
    alpha.structure_supported = true;
    alpha.last_dash_at = tickFromNanos(1'200'000'000);
    alpha.last_shield_block = tickFromNanos(1'150'000'000);
    alpha.last_buckler_block = tickFromNanos(1'100'000'000);
    alpha.last_buckler_break = tickFromNanos(1'050'000'000);
    alpha.last_damage_yaw = yawToQuantum(std::numbers::pi / 3.0);
    alpha.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    alpha.spin_rising = true;
    AgentPresentation& beta = presentation.agents[world.agents[1].spawn.agent_id];
    beta.ski_lock_assisting = true;
    presentation.flags.resize(2);
    presentation.flags[0].grabbed_at = tickFromNanos(7'650'000'000);
    presentation.flags[0].grabbed_from = Vec3Point<ExactLength>{-1234 * mm, 5678 * mm, 90 * mm};

    SnapshotSections const sections = SnapshotSections::k_full | SnapshotSections::k_presentation;
    SnapshotSections sections_out = SnapshotSections::k_full;
    WorldPresentation restored;
    (void)deserializeWorldState(serializeWorldState(world, sections, &presentation), &sections_out,
                                &restored);

    EXPECT_EQ(sections_out, sections);
    ASSERT_EQ(restored.agents.size(), 2u);
    AgentPresentation const& got = restored.agents.at(world.agents[0].spawn.agent_id);
    EXPECT_DOUBLE_EQ(got.ski_axis.x, 0.6);
    EXPECT_DOUBLE_EQ(got.ski_axis.y, -0.8);
    EXPECT_DOUBLE_EQ(got.ski_axis.z, 0.0);
    EXPECT_TRUE(got.ski_preparing);
    EXPECT_FALSE(got.ski_lock_assisting);
    EXPECT_TRUE(got.structure_supported);
    EXPECT_EQ(got.last_dash_at, alpha.last_dash_at);
    EXPECT_EQ(got.last_shield_block, alpha.last_shield_block);
    EXPECT_EQ(got.last_buckler_block, alpha.last_buckler_block);
    EXPECT_EQ(got.last_buckler_break, alpha.last_buckler_break);
    EXPECT_EQ(got.last_damage_yaw, alpha.last_damage_yaw);
    EXPECT_EQ(got.previous_slot, alpha.previous_slot);
    EXPECT_TRUE(got.spin_rising);
    AgentPresentation const& got_beta = restored.agents.at(world.agents[1].spawn.agent_id);
    EXPECT_TRUE(got_beta.ski_lock_assisting);
    EXPECT_FALSE(got_beta.last_dash_at.has_value());
    EXPECT_FALSE(got_beta.last_shield_block.has_value());
    EXPECT_FALSE(got_beta.last_buckler_block.has_value());
    EXPECT_FALSE(got_beta.last_buckler_break.has_value());
    ASSERT_EQ(restored.flags.size(), 2u);
    ASSERT_TRUE(restored.flags[0].grabbed_at.has_value());
    EXPECT_EQ(*restored.flags[0].grabbed_at, *presentation.flags[0].grabbed_at);
    EXPECT_EQ(toMillimeters(restored.flags[0].grabbed_from.x), -1234);
    EXPECT_EQ(toMillimeters(restored.flags[0].grabbed_from.y), 5678);
    EXPECT_EQ(toMillimeters(restored.flags[0].grabbed_from.z), 90);
    EXPECT_FALSE(restored.flags[1].grabbed_at.has_value());
}

// A snapshot without k_presentation decodes an empty presentation.
TEST(SerializationTest, ASnapshotWithoutThePresentationSectionDecodesNone) {
    WorldPresentation restored;
    restored.agents[1] = AgentPresentation{};
    (void)deserializeWorldState(serializeWorldState(makeVariedWorld()), nullptr, &restored);
    EXPECT_TRUE(restored.agents.empty());
    EXPECT_TRUE(restored.flags.empty());
}

// A recorded presentation's previous_slot is range-checked like its state counterpart.
TEST(SerializationTest, PresentationOutOfRangeSlotThrows) {
    WorldState const world = makeVariedWorld();
    SnapshotSections const sections = SnapshotSections::k_full | SnapshotSections::k_presentation;
    WorldPresentation presentation;
    AgentPresentation& alpha = presentation.agents[world.agents[0].spawn.agent_id];
    alpha.previous_slot = static_cast<std::uint8_t>(k_inventory_slot_count);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world, sections, &presentation)),
                 std::runtime_error);
}

/// A presentation with an entry for the first agent and one flag.
WorldPresentation somePresentation(WorldState const& world) {
    WorldPresentation presentation;
    AgentPresentation& p = presentation.agents[world.agents[0].spawn.agent_id];
    p.last_dash_at = tickFromNanos(1'200'000'000);
    p.spin_rising = true;
    presentation.flags.resize(1);
    presentation.flags[0].grabbed_at = tickFromNanos(900'000'000);
    return presentation;
}

// "No other section ever carries presentation": the network sections encode the same bytes whether
// or not a presentation is handed in, and decode no presentation.
TEST(SerializationTest, NetworkSectionsNeverCarryAGivenPresentation) {
    WorldState world = makeVariedWorld();
    world.flags = {makeFlagAlpha()};
    WorldPresentation const presentation = somePresentation(world);
    for (SnapshotSections const sections : {SnapshotSections::k_full, k_with_loadouts}) {
        std::vector<std::byte> const bytes = serializeWorldState(world, sections, &presentation);
        EXPECT_EQ(bytes, serializeWorldState(world, sections));
        WorldPresentation restored = presentation;
        SnapshotSections decoded{};
        (void)deserializeWorldState(bytes, &decoded, &restored);
        EXPECT_FALSE(hasSection(decoded, SnapshotSections::k_presentation));
        EXPECT_TRUE(restored.agents.empty());
        EXPECT_TRUE(restored.flags.empty());
    }
}

// The presentation section does not change the decoded world: with and without it the world
// re-encodes to the network bytes, and with it the whole buffer re-encodes identically.
TEST(SerializationTest, ThePresentationSectionLeavesTheWorldUnchangedAndReEncodesIdentically) {
    WorldState world = makeVariedWorld();
    world.flags = {makeFlagAlpha()};
    WorldPresentation const presentation = somePresentation(world);
    SnapshotSections const recorded = k_with_loadouts | SnapshotSections::k_presentation;
    std::vector<std::byte> const bytes = serializeWorldState(world, recorded, &presentation);
    WorldPresentation restored;
    WorldState const decoded = deserializeWorldState(bytes, nullptr, &restored);
    EXPECT_EQ(serializeWorldState(decoded, k_with_loadouts),
              serializeWorldState(world, k_with_loadouts));
    EXPECT_EQ(serializeWorldState(decoded, recorded, &restored), bytes);
    // Without presentation_out the carried presentation is dropped; the world still decodes.
    EXPECT_EQ(serializeWorldState(deserializeWorldState(bytes), k_with_loadouts),
              serializeWorldState(world, k_with_loadouts));
}

// A decoder rejects any version byte but its own -- the previous format and the next alike --
// with the presentation section too.
TEST(SerializationTest, AdjacentFormatVersionsAreRejectedWithThePresentationSection) {
    WorldState const world = makeVariedWorld();
    WorldPresentation const presentation = somePresentation(world);
    std::vector<std::byte> const bytes = serializeWorldState(
        world, SnapshotSections::k_full | SnapshotSections::k_presentation, &presentation);
    ASSERT_GT(bytes.size(), 4u);
    for (int delta : {-1, 1}) {
        std::vector<std::byte> other = bytes;
        other[4] = std::byte{static_cast<std::uint8_t>(k_snapshot_format_version + delta)};
        EXPECT_THROW((void)deserializeWorldState(other), std::runtime_error) << delta;
    }
    EXPECT_NO_THROW((void)deserializeWorldState(bytes));
}

// A flying flag and its flag projectile round-trip, and so
// does `launches`; a k_flag_throw projectile whose id is not a flag id is rejected.
namespace {

ProjectileState flagProjectileOf(FlagState const& flag, std::size_t index) {
    ProjectileState p;
    p.spawn.id = flagProjectileId(index, flag.live.launches);
    p.spawn.weapon = weapon::WeaponType::k_flag_throw;
    p.spawn.owner = 7;
    p.spawn.owner_team = 0;
    p.live.position = flag.live.position;
    p.live.position.z += 40 * mm;
    p.live.prev_position = p.live.position;
    p.live.velocity = flag.live.velocity;
    return p;
}

}  // namespace

TEST(SerializationTest, AFlyingFlagAndItsProjectileRoundTripWithLaunches) {
    WorldState world = makeVariedWorld();
    FlagState flying = makeFlagGamma();
    flying.live.launches = 0xFFFF'FFFEu;
    FlagState dropped = makeFlagDelta();
    dropped.live.launches = 3;
    world.flags = {flying, dropped};
    world.projectiles.push_back(flagProjectileOf(flying, 0));

    WorldState const restored = deserializeWorldState(serializeWorldState(world));

    ASSERT_EQ(restored.flags.size(), 2u);
    EXPECT_EQ(restored.flags[0].live.launches, 0xFFFF'FFFEu);
    EXPECT_EQ(restored.flags[1].live.launches, 3u);
    EXPECT_EQ(restored.flags[0].live.phase, FlagPhase::k_flying);
    bool found = false;
    for (ProjectileState const& p : restored.projectiles) {
        if (p.spawn.id != flagProjectileId(0, flying.live.launches)) continue;
        found = true;
        EXPECT_EQ(p.spawn.weapon, weapon::WeaponType::k_flag_throw);
        EXPECT_EQ(p.spawn.owner, 7u);
        EXPECT_EQ(toMillimeters(p.live.position.x),
                  toMillimeters(world.projectiles.back().live.position.x));
        EXPECT_EQ(toMillimeters(p.live.position.z),
                  toMillimeters(world.projectiles.back().live.position.z));
        EXPECT_EQ(p.live.velocity.z.numerical_value_in(mm / s),
                  flying.live.velocity.z.numerical_value_in(mm / s));
    }
    EXPECT_TRUE(found) << "the flag projectile did not survive the round trip";
}

TEST(SerializationTest, AFlagThrowProjectileWithANonFlagIdThrows) {
    WorldState world = makeVariedWorld();
    FlagState flying = makeFlagGamma();
    world.flags = {flying};
    ProjectileState p = flagProjectileOf(flying, 0);
    p.spawn.id = (std::uint64_t{3} << 32) | 1;  // an agent-minted id: bit 62 clear
    world.projectiles.push_back(p);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);

    world.projectiles.back().spawn.id =
        flagProjectileId(0, 0) | (std::uint64_t{1} << 63);  // bit 63
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// ---------------------------------------------------------------------------
// AgentLive::grapple.target/grapple.target_id/grapple.attach_length_mm.
// ---------------------------------------------------------------------------

TEST(SerializationTest, GrappleTetherFieldsRoundTripForAnAgentTarget) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.grapple.target = GrappleTargetKind::k_agent;
    world.agents[0].live.grapple.target_id = 7;
    world.agents[0].live.grapple.attach_length_mm = 12345;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    PlayerState const& agent = restored.agents.front();
    EXPECT_EQ(agent.live.grapple.target, GrappleTargetKind::k_agent);
    EXPECT_EQ(agent.live.grapple.target_id, 7u);
    EXPECT_EQ(agent.live.grapple.attach_length_mm, 12345);
}

TEST(SerializationTest, GrappleTetherFieldsRoundTripForAFlagTarget) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.grapple.target = GrappleTargetKind::k_flag;
    world.agents[0].live.grapple.target_id = 2;
    world.agents[0].live.grapple.attach_length_mm = 8000;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    PlayerState const& agent = restored.agents.front();
    EXPECT_EQ(agent.live.grapple.target, GrappleTargetKind::k_flag);
    EXPECT_EQ(agent.live.grapple.target_id, 2u);
    EXPECT_EQ(agent.live.grapple.attach_length_mm, 8000);
}

// grapple_state.hpp's own range check: k_flag (3) is the last legal GrappleTargetKind value, so it
// must round-trip; k_grapple_target_kind_count (4) -- one past it -- must be rejected.
TEST(SerializationTest, GrappleTargetAcceptsFlagAndRejectsKGrappleTargetKindCount) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.grapple.target = GrappleTargetKind::k_flag;
    EXPECT_EQ(deserializeWorldState(serializeWorldState(world)).agents[0].live.grapple.target,
              GrappleTargetKind::k_flag);

    world.agents[0].live.grapple.target =
        static_cast<GrappleTargetKind>(k_grapple_target_kind_count);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, NegativeGrappleAttachLengthThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.grapple.attach_length_mm = -1;
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

// ---------------------------------------------------------------------------
// AgentLive::grapple.pivot_count/grapple.pivots.
// ---------------------------------------------------------------------------

TEST(SerializationTest, GrapplePivotFieldsRoundTrip) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    AgentGrapple& grapple = world.agents[0].live.grapple;
    grapple.phase = GrapplePhase::k_attached;
    grapple.pivot_count = 2;
    grapple.pivots[0] = RopePivot{RopePivotKind::k_edge,
                                  3,
                                  7,
                                  -1,
                                  1'570'796,
                                  Vec3Point<ExactLength>{1000 * mm, -2000 * mm, 3000 * mm},
                                  Vec3Point<ExactLength>{1010 * mm, -2000 * mm, 2990 * mm}};
    grapple.pivots[1] = RopePivot{RopePivotKind::k_round,
                                  1,
                                  0,
                                  1,
                                  12'566'371,
                                  Vec3Point<ExactLength>{4000 * mm, 5000 * mm, -6000 * mm},
                                  Vec3Point<ExactLength>{4100 * mm, 5000 * mm, -6000 * mm}};

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    AgentGrapple const& got = restored.agents.front().live.grapple;
    EXPECT_EQ(got.phase, GrapplePhase::k_attached);
    EXPECT_EQ(got.pivot_count, 2);
    EXPECT_TRUE(got.pivots[0] == grapple.pivots[0]);
    EXPECT_TRUE(got.pivots[1] == grapple.pivots[1]);
}

// serialization.hpp's own doc comment: a decoded grapple.pivot_count above k_rope_max_pivots
// throws. The boundary itself (== k_rope_max_pivots) is exercised by the round-trip above.
TEST(SerializationTest, GrapplePivotCountAboveMaxPivotsThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.grapple.pivot_count = static_cast<std::uint8_t>(k_rope_max_pivots + 1);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

TEST(SerializationTest, FlyingHookRoundTripsItsVelocityAndTimer) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    AgentGrapple& grapple = world.agents[0].live.grapple;
    grapple.phase = GrapplePhase::k_flying;
    grapple.anchor = Vec3Point<ExactLength>{1234 * mm, -5678 * mm, 910 * mm};
    grapple.hook_velocity = Vec3<ExactSpeed>{-80'000 * mm / s, 12'345 * mm / s, -987 * mm / s};
    grapple.remaining_ns = 250'000'000 * ns;

    AgentGrapple const got =
        deserializeWorldState(serializeWorldState(world)).agents[0].live.grapple;
    EXPECT_EQ(got.phase, GrapplePhase::k_flying);
    EXPECT_QUANTITY_EQ(grapple.anchor.x, got.anchor.x);
    EXPECT_QUANTITY_EQ(grapple.anchor.y, got.anchor.y);
    EXPECT_QUANTITY_EQ(grapple.anchor.z, got.anchor.z);
    EXPECT_QUANTITY_EQ(grapple.hook_velocity.x, got.hook_velocity.x);
    EXPECT_QUANTITY_EQ(grapple.hook_velocity.y, got.hook_velocity.y);
    EXPECT_QUANTITY_EQ(grapple.hook_velocity.z, got.hook_velocity.z);
    EXPECT_EQ(got.remaining_ns, grapple.remaining_ns);
}

TEST(SerializationTest, RetractingHookRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    AgentGrapple& grapple = world.agents[0].live.grapple;
    grapple.phase = GrapplePhase::k_retracting;
    grapple.anchor = Vec3Point<ExactLength>{-300 * mm, 400 * mm, 500 * mm};
    grapple.remaining_ns = 100'000'000 * ns;

    AgentGrapple const got =
        deserializeWorldState(serializeWorldState(world)).agents[0].live.grapple;
    EXPECT_EQ(got.phase, GrapplePhase::k_retracting);
    EXPECT_QUANTITY_EQ(grapple.anchor.x, got.anchor.x);
    EXPECT_EQ(got.remaining_ns, grapple.remaining_ns);
}

TEST(SerializationTest, GrapplePhaseAtOrPastTheCountThrows) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.grapple.phase = static_cast<GrapplePhase>(k_grapple_phase_count);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error);
}

namespace {

WorldState worldWithOnePivot(RopePivot const& pivot) {
    WorldState world = makeVariedWorld();
    AgentGrapple& grapple = world.agents[0].live.grapple;
    grapple.phase = GrapplePhase::k_attached;
    grapple.pivot_count = 1;
    grapple.pivots[0] = pivot;
    return world;
}

RopePivot validEdgePivot() {
    return RopePivot{RopePivotKind::k_edge,
                     0,
                     4,
                     1,
                     500'000,
                     Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm},
                     Vec3Point<ExactLength>{10 * mm, 0 * mm, 0 * mm}};
}

}  // namespace

TEST(SerializationTest, PivotKindAtOrPastTheCountThrows) {
    RopePivot pivot = validEdgePivot();
    ASSERT_NO_THROW((void)deserializeWorldState(serializeWorldState(worldWithOnePivot(pivot))));
    pivot.kind = static_cast<RopePivotKind>(k_rope_pivot_kind_count);
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(worldWithOnePivot(pivot))),
                 std::runtime_error);
}

TEST(SerializationTest, PivotWindingOutsideMinusOneToOneThrows) {
    for (std::int8_t const winding : {std::int8_t{2}, std::int8_t{-2}}) {
        RopePivot pivot = validEdgePivot();
        pivot.winding = winding;
        EXPECT_THROW((void)deserializeWorldState(serializeWorldState(worldWithOnePivot(pivot))),
                     std::runtime_error)
            << int{winding};
    }
}

TEST(SerializationTest, NegativePivotWrappedAngleThrows) {
    RopePivot pivot = validEdgePivot();
    pivot.wrapped_urad = -1;
    EXPECT_THROW((void)deserializeWorldState(serializeWorldState(worldWithOnePivot(pivot))),
                 std::runtime_error);
}

// ---------------------------------------------------------------------------
// AgentLive::slots.magazine_rounds/magazine_reload_remaining, PlayerInputState::
// reload_pressed, the weapon::ProjectileType values (k_bolt/the imploder bolt), and the
// impaler weapon::WeaponType rows.
// ---------------------------------------------------------------------------

TEST(SerializationTest, MagazineFieldsRoundTrip) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.slots.magazine_rounds[0] = 4;
    world.agents[0].live.slots.magazine_rounds[2] = 0;
    world.agents[0].live.slots.magazine_reload_remaining[2] = 987'000'000 * ns;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(restored.agents[0].live.slots.magazine_rounds[0], 4);
    EXPECT_EQ(restored.agents[0].live.slots.magazine_rounds[2], 0);
    EXPECT_EQ(toNanos(restored.agents[0].live.slots.magazine_reload_remaining[2]), 987'000'000);
}

TEST(SerializationTest, PlayerInputReloadPressedRoundTrips) {
    PlayerInputState pressed;
    pressed.intents.reload_pressed = true;
    EXPECT_TRUE(deserializePlayerInput(serializePlayerInput(pressed)).intents.reload_pressed);

    PlayerInputState released;
    released.intents.reload_pressed = false;
    EXPECT_FALSE(deserializePlayerInput(serializePlayerInput(released)).intents.reload_pressed);
}

// A the imploder bolt projectile fired from a k_imploder_l round-trips its weapon, and with it
// its body.
TEST(SerializationTest, BoltExProjectileWeaponRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.projectiles.empty());
    world.projectiles[0].spawn.weapon = weapon::WeaponType::k_imploder_l;

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_FALSE(restored.projectiles.empty());
    EXPECT_EQ(projectileBody(restored.projectiles[0]), weapon::ProjectileType::k_bolt);
    EXPECT_EQ(restored.projectiles[0].spawn.weapon, weapon::WeaponType::k_imploder_l);
}

// A loadout carrying a k_impaler_l in the large slot round-trips
// (an impaler row inside toUnderlying(weapon::WeaponType::k_count)).
TEST(SerializationTest, LoadoutWithImpalerLRoundTrips) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_impaler_l;

    WorldState const restored = deserializeWorldState(serializeWorldState(world, k_with_loadouts));
    ASSERT_FALSE(restored.agents.empty());
    EXPECT_EQ(restored.agents[0]
                  .spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_impaler_l);
}

// An agent carrying the revolver in its side-arm slot, mid reload, and a revolver round in flight
// survive a snapshot.
TEST(SerializationTest, ARevolverCarrierAndARevolverRoundRoundTrip) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    ASSERT_FALSE(world.projectiles.empty());
    constexpr std::size_t k_side = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    world.agents[0].spawn.loadout.weapons[k_side] = weapon::WeaponType::k_revolver;
    world.agents[0].live.slots.current = static_cast<std::uint8_t>(k_side);
    world.agents[0].live.slots.magazine_rounds[k_side] = 2;
    world.agents[0].live.slots.magazine_reload_remaining[k_side] = 1'000 * ns;
    world.projectiles[0].spawn.weapon = weapon::WeaponType::k_revolver;

    WorldState const restored = deserializeWorldState(serializeWorldState(world, k_with_loadouts));
    EXPECT_EQ(signature(restored), signature(world));
    ASSERT_FALSE(restored.agents.empty());
    ASSERT_FALSE(restored.projectiles.empty());
    EXPECT_EQ(restored.agents[0].spawn.loadout.weapons[k_side], weapon::WeaponType::k_revolver);
    EXPECT_EQ(restored.agents[0].live.slots.magazine_rounds[k_side], 2);
    EXPECT_EQ(restored.agents[0].live.slots.magazine_reload_remaining[k_side], 1'000 * ns);
    EXPECT_EQ(restored.projectiles[0].spawn.weapon, weapon::WeaponType::k_revolver);
    EXPECT_EQ(projectileBody(restored.projectiles[0]),
              weapon::describe(weapon::WeaponType::k_revolver).projectile);
}

// --- The weapon is a projectile's, an agent's arm's and a blast's
// whole identity on the wire (deserializeWorldState's own range checks). ---

// One projectile of every weapon that fires a body, one agent per legal arm weapon (fitsArmSlot,
// with its own arm item and with k_flag) and one explosion per exploding weapon all survive a
// snapshot.
TEST(SerializationTest, EveryProjectileWeaponArmWeaponAndExplosionWeaponRoundTrips) {
    WorldState world = makeVariedWorld();
    PlayerState const agent_template = world.agents[0];
    world.agents.clear();
    world.projectiles.clear();
    world.explosions.clear();
    std::uint32_t next_id = 1;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.firing.pellets > 0 && d.projectile != weapon::ProjectileType::k_none) {
            ProjectileState p;
            p.spawn.id = next_id;
            p.spawn.owner = 7;
            p.spawn.weapon = d.type;
            world.projectiles.push_back(p);
        }
        if (fitsArmSlot(d.type)) {  // AgentSpawn::arm_weapon's documented legal set
            PlayerState a = agent_template;
            a.spawn.agent_id = next_id;
            a.spawn.arm_weapon = d.type;
            a.live.arm.item = armItemForWeapon(d.type);
            world.agents.push_back(a);
            a.live.arm.item = ArmItem::k_flag;  // a carried flag is legal with any arm weapon
            world.agents.push_back(a);
        }
        if (hasExtension<weapon::Explosion>(d.type)) {
            Explosion e;
            e.source_weapon = d.type;
            world.explosions.push_back(e);
        }
        ++next_id;
    }
    ASSERT_FALSE(world.projectiles.empty());
    ASSERT_FALSE(world.agents.empty());
    ASSERT_FALSE(world.explosions.empty());

    WorldState const restored = deserializeWorldState(serializeWorldState(world, k_with_loadouts));
    EXPECT_EQ(signature(restored), signature(world));
    ASSERT_EQ(restored.agents.size(), world.agents.size());
    for (std::size_t i = 0; i < world.agents.size(); ++i) {
        EXPECT_EQ(restored.agents[i].spawn.arm_weapon, world.agents[i].spawn.arm_weapon)
            << weapon::name(world.agents[i].spawn.arm_weapon);
        EXPECT_EQ(restored.agents[i].live.arm.item, world.agents[i].live.arm.item)
            << weapon::name(world.agents[i].spawn.arm_weapon);
    }
}

// deserializeWorldState's @throws: an arm_weapon that does not fit the arm slot is rejected.
TEST(SerializationTest, PlayerArmWeaponThatDoesNotFitTheArmSlotIsRejected) {
    int checked = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (fitsArmSlot(d.type)) continue;
        ++checked;
        WorldState world = makeVariedWorld();
        world.agents[0].spawn.arm_weapon = d.type;
        world.agents[0].live.arm.item = armItemForWeapon(d.type);
        EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error)
            << d.name;
    }
    EXPECT_GT(checked, 0);
}

// deserializeWorldState's @throws: an arm_item other than k_flag must be armItemForWeapon of the
// arm_weapon; every mismatching item is rejected.
TEST(SerializationTest, PlayerArmItemThatDoesNotMatchTheArmWeaponIsRejected) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (!fitsArmSlot(d.type)) continue;
        for (std::size_t i = 0; i < k_arm_item_count; ++i) {
            auto const item = static_cast<ArmItem>(i);
            if (item == ArmItem::k_flag || item == armItemForWeapon(d.type)) continue;
            WorldState world = makeVariedWorld();
            world.agents[0].spawn.arm_weapon = d.type;
            world.agents[0].live.arm.item = item;
            EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)),
                         std::runtime_error)
                << d.name << " item " << i;
        }
    }
}

// A projectile whose weapon fires no body (k_none, melee, the protector) is not a projectile.
TEST(SerializationTest, ProjectileWhoseWeaponFiresNoBodyIsRejected) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.projectile != weapon::ProjectileType::k_none) continue;
        WorldState world = makeVariedWorld();
        ASSERT_FALSE(world.projectiles.empty());
        world.projectiles[0].spawn.weapon = d.type;
        EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error)
            << weapon::name(d.type);
    }
}

// An explosion names a weapon with a weapon::Explosion row, or it is rejected.
TEST(SerializationTest, ExplosionWhoseSourceWeaponHasNoExplosionRowIsRejected) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (hasExtension<weapon::Explosion>(d.type)) continue;
        WorldState world = makeVariedWorld();
        ASSERT_FALSE(world.explosions.empty());
        world.explosions[0].source_weapon = d.type;
        EXPECT_THROW((void)deserializeWorldState(serializeWorldState(world)), std::runtime_error)
            << weapon::name(d.type);
    }
}

// --- The k_loadouts section and the controls codec ---

TEST(SerializationTest, FullDoesNotIncludeTheLoadoutsSection) {
    EXPECT_FALSE(hasSection(SnapshotSections::k_full, SnapshotSections::k_loadouts));
    EXPECT_TRUE(hasSection(k_with_loadouts, SnapshotSections::k_loadouts));
}

TEST(SerializationTest, ASnapshotReEncodesToTheSameBytesWithAndWithoutLoadouts) {
    WorldState const original = makeVariedWorld();
    for (SnapshotSections const sections : {SnapshotSections::k_full, k_with_loadouts}) {
        std::vector<std::byte> const bytes = serializeWorldState(original, sections);
        SnapshotSections decoded_sections{};
        WorldState const restored = deserializeWorldState(bytes, &decoded_sections);
        EXPECT_EQ(decoded_sections, sections);
        EXPECT_EQ(serializeWorldState(restored, sections), bytes);
    }
}

TEST(SerializationTest, WithoutTheLoadoutsSectionEveryAgentDecodesADefaultLoadout) {
    WorldState const original = makeVariedWorld();
    ASSERT_NE(original.agents[0].spawn.loadout.weapons, AgentLoadout{}.weapons)
        << "test setup: the first agent carries a non-default loadout";
    WorldState const restored =
        deserializeWorldState(serializeWorldState(original, SnapshotSections::k_full));
    ASSERT_EQ(restored.agents.size(), original.agents.size());
    for (PlayerState const& a : restored.agents) {
        EXPECT_EQ(a.spawn.loadout.weapons, AgentLoadout{}.weapons) << "agent " << a.spawn.agent_id;
    }
    WorldState const with = deserializeWorldState(serializeWorldState(original, k_with_loadouts));
    EXPECT_EQ(with.agents[0].spawn.loadout.weapons, original.agents[0].spawn.loadout.weapons);
}

std::vector<PlayerControls> variedControls() {
    std::vector<PlayerControls> out;
    for (int i = 0; i < 5; ++i) {
        PlayerControls c;
        c.tick = tickFromNanos(static_cast<std::int64_t>(i + 3) * 10'000'000);
        c.move_left = i % 2 == 0;
        c.move_right = i % 3 == 0;
        c.move_forward = i % 2 == 1;
        c.move_back = i == 4;
        c.jet_held = i != 2;
        c.thrust_z = static_cast<std::int8_t>(i % 3 - 1);
        c.ski_held = i >= 3;
        c.attach_held = i == 1;
        c.view_yaw = static_cast<std::uint16_t>(0xFFFF - i * 1000);
        c.view_pitch = static_cast<std::int16_t>(i % 2 == 0 ? k_pitch_quarter_turn_units
                                                            : -k_pitch_quarter_turn_units);
        out.push_back(c);
    }
    return out;
}

void expectSameControls(PlayerControls const& a, PlayerControls const& b) {
    EXPECT_EQ(a.tick, b.tick);
    EXPECT_EQ(a.move_left, b.move_left);
    EXPECT_EQ(a.move_right, b.move_right);
    EXPECT_EQ(a.move_forward, b.move_forward);
    EXPECT_EQ(a.move_back, b.move_back);
    EXPECT_EQ(a.jet_held, b.jet_held);
    EXPECT_EQ(a.thrust_z, b.thrust_z);
    EXPECT_EQ(a.ski_held, b.ski_held);
    EXPECT_EQ(a.attach_held, b.attach_held);
    EXPECT_EQ(a.view_yaw, b.view_yaw);
    EXPECT_EQ(a.view_pitch, b.view_pitch);
}

TEST(SerializationTest, AControlsBatchRoundTripsOldestFirst) {
    std::vector<PlayerControls> const in = variedControls();
    std::vector<PlayerControls> const out = deserializePlayerControls(serializePlayerControls(in));
    ASSERT_EQ(out.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) expectSameControls(out[i], in[i]);
    EXPECT_TRUE(deserializePlayerControls(serializePlayerControls({})).empty());
}

TEST(SerializationTest, AControlsBatchRejectsTruncationAndABadMagic) {
    std::vector<std::byte> const bytes = serializePlayerControls(variedControls());
    for (std::size_t n = 0; n < bytes.size(); ++n) {
        std::vector<std::byte> const cut(bytes.begin(),
                                         bytes.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)deserializePlayerControls(cut), std::runtime_error) << n << " bytes";
    }
    std::vector<std::byte> bad_magic = bytes;
    bad_magic[0] = static_cast<std::byte>(static_cast<std::uint8_t>(bad_magic[0]) ^ 0xFF);
    EXPECT_THROW((void)deserializePlayerControls(bad_magic), std::runtime_error);
}

TEST(SerializationTest, AControlsBatchRejectsAThrustZOutsideMinusOneToOne) {
    std::vector<PlayerControls> bad = variedControls();
    bad[2].thrust_z = 2;
    EXPECT_THROW((void)deserializePlayerControls(serializePlayerControls(bad)), std::runtime_error);
    bad[2].thrust_z = -2;
    EXPECT_THROW((void)deserializePlayerControls(serializePlayerControls(bad)), std::runtime_error);
}

TEST(SerializationTest, AControlsBatchRejectsAViewPitchPastAQuarterTurn) {
    std::vector<PlayerControls> bad = variedControls();
    bad[1].view_pitch = static_cast<std::int16_t>(k_pitch_quarter_turn_units + 1);
    EXPECT_THROW((void)deserializePlayerControls(serializePlayerControls(bad)), std::runtime_error);
    bad[1].view_pitch = static_cast<std::int16_t>(-k_pitch_quarter_turn_units - 1);
    EXPECT_THROW((void)deserializePlayerControls(serializePlayerControls(bad)), std::runtime_error);
}

// ---------------------------------------------------------------------------
// The aim point on the wire: a presence byte (0 none, 1 present, anything else rejected) then the
// point.
// ---------------------------------------------------------------------------

TEST(SerializationTest, FormatVersionIsAtLeast49AtTheVersionOffset) {
    EXPECT_GE(k_snapshot_format_version, 49);
    std::vector<std::byte> const bytes = serializeWorldState(makeVariedWorld());
    ASSERT_GT(bytes.size(), 4u);
    EXPECT_EQ(static_cast<std::uint8_t>(bytes[4]), k_snapshot_format_version);
}

// The index of the first byte where two encodings differ: with only the aim point's presence
// changed between them, the presence byte itself (0 vs 1).
std::size_t firstDifference(std::vector<std::byte> const& a, std::vector<std::byte> const& b) {
    std::size_t i = 0;
    while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
    return i;
}

Vec3Point<ExactLength> const k_aim_point{-123'456 * mm, 7890 * mm, 42 * mm};

TEST(SerializationTest, AControlsBatchRoundTripsPresentAndAbsentAimPoints) {
    std::vector<PlayerControls> in = variedControls();
    in[1].aim_target = k_aim_point;
    in[3].aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    std::vector<PlayerControls> const out = deserializePlayerControls(serializePlayerControls(in));
    ASSERT_EQ(out.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        expectSameControls(out[i], in[i]);
        ASSERT_EQ(out[i].aim_target.has_value(), in[i].aim_target.has_value()) << i;
        if (in[i].aim_target.has_value()) {
            EXPECT_EQ(out[i].aim_target->x, in[i].aim_target->x) << i;
            EXPECT_EQ(out[i].aim_target->y, in[i].aim_target->y) << i;
            EXPECT_EQ(out[i].aim_target->z, in[i].aim_target->z) << i;
        }
    }
}

TEST(SerializationTest, AControlsBatchRejectsAnAimPresenceByteOtherThanZeroOrOne) {
    std::vector<PlayerControls> absent = variedControls();
    std::vector<PlayerControls> present = absent;
    present[2].aim_target = k_aim_point;
    std::vector<std::byte> bytes = serializePlayerControls(absent);
    std::size_t const at = firstDifference(bytes, serializePlayerControls(present));
    ASSERT_LT(at, bytes.size());
    ASSERT_EQ(static_cast<std::uint8_t>(bytes[at]), 0);
    bytes[at] = std::byte{2};
    EXPECT_THROW((void)deserializePlayerControls(bytes), std::runtime_error);
}

TEST(SerializationTest, ASnapshotAgentsLookRoundTripsPresentAndAbsentAimPoints) {
    WorldState world = makeVariedWorld();
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.look.aim_target = k_aim_point;
    for (std::size_t i = 1; i < world.agents.size(); ++i)
        world.agents[i].live.look.aim_target.reset();
    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_EQ(restored.agents.size(), world.agents.size());
    ASSERT_TRUE(restored.agents[0].live.look.aim_target.has_value());
    EXPECT_EQ(restored.agents[0].live.look.aim_target->x, k_aim_point.x);
    EXPECT_EQ(restored.agents[0].live.look.aim_target->y, k_aim_point.y);
    EXPECT_EQ(restored.agents[0].live.look.aim_target->z, k_aim_point.z);
    for (std::size_t i = 1; i < world.agents.size(); ++i) {
        EXPECT_FALSE(restored.agents[i].live.look.aim_target.has_value()) << i;
    }
}

TEST(SerializationTest, ASnapshotRejectsALookAimPresenceByteOtherThanZeroOrOne) {
    WorldState absent = makeVariedWorld();
    ASSERT_FALSE(absent.agents.empty());
    for (PlayerState& a : absent.agents) a.live.look.aim_target.reset();
    WorldState present = absent;
    present.agents[0].live.look.aim_target = k_aim_point;
    std::vector<std::byte> bytes = serializeWorldState(absent);
    std::size_t const at = firstDifference(bytes, serializeWorldState(present));
    ASSERT_LT(at, bytes.size());
    ASSERT_EQ(static_cast<std::uint8_t>(bytes[at]), 0);
    bytes[at] = std::byte{2};
    EXPECT_THROW((void)deserializeWorldState(bytes), std::runtime_error);
}

TEST(SerializationTest, PlayerAndWorldInputsRoundTripAnAbsentAimPointAndRejectPresenceTwo) {
    PlayerInputState absent;
    absent.controls.view_yaw = 1234;
    PlayerInputState present = absent;
    present.controls.aim_target = k_aim_point;

    EXPECT_FALSE(deserializePlayerInput(serializePlayerInput(absent)).controls.aim_target);
    std::vector<std::byte> player = serializePlayerInput(absent);
    std::size_t const p_at = firstDifference(player, serializePlayerInput(present));
    ASSERT_LT(p_at, player.size());
    player[p_at] = std::byte{2};
    EXPECT_THROW((void)deserializePlayerInput(player), std::runtime_error);

    WorldInput absent_world;
    absent_world.agent_inputs.push_back(absent);
    WorldInput present_world;
    present_world.agent_inputs.push_back(present);
    WorldInput const decoded = deserializeWorldInput(serializeWorldInput(absent_world));
    ASSERT_EQ(decoded.agent_inputs.size(), 1u);
    EXPECT_FALSE(decoded.agent_inputs[0].controls.aim_target.has_value());
    std::vector<std::byte> world = serializeWorldInput(absent_world);
    std::size_t const w_at = firstDifference(world, serializeWorldInput(present_world));
    ASSERT_LT(w_at, world.size());
    world[w_at] = std::byte{2};
    EXPECT_THROW((void)deserializeWorldInput(world), std::runtime_error);
}

// --- rubber patches ---

RubberPatch rubberPatch(std::int64_t x_mm, weapon::WeaponType w, std::int64_t spawn_ns) {
    RubberPatch p;
    p.center = Vec3Point<ExactLength>{exactLengthFromMm(x_mm), exactLengthFromMm(-2'345),
                                      exactLengthFromMm(678)};
    p.source_weapon = w;
    p.spawn_tick = tickFromNanos(spawn_ns);
    return p;
}

std::vector<RubberPatch> rubberPatches(std::size_t n) {
    std::vector<RubberPatch> const all{
        rubberPatch(1'000, weapon::WeaponType::k_grenade_impact_rubber, 1'230'000'000),
        rubberPatch(-7'654, weapon::WeaponType::k_mine_rubber, 2'000'000'000),
        rubberPatch(42, weapon::WeaponType::k_ground_mine_rubber, 2'010'000'000)};
    return {all.begin(), all.begin() + static_cast<std::ptrdiff_t>(n)};
}

void expectSamePatches(std::vector<RubberPatch> const& got, std::vector<RubberPatch> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        EXPECT_EQ(got[i].center.x, want[i].center.x) << i;
        EXPECT_EQ(got[i].center.y, want[i].center.y) << i;
        EXPECT_EQ(got[i].center.z, want[i].center.z) << i;
        EXPECT_EQ(got[i].source_weapon, want[i].source_weapon) << i;
        EXPECT_EQ(got[i].spawn_tick, want[i].spawn_tick) << i;
    }
}

TEST(SerializationTest, RubberPatchesRoundTripThroughLeanAndFullSnapshots) {
    for (std::size_t const n : {std::size_t{0}, std::size_t{1}, std::size_t{3}}) {
        for (SnapshotSections const sections :
             {SnapshotSections::k_agents_only,
              SnapshotSections::k_agents_only | SnapshotSections::k_deployables,
              SnapshotSections::k_full}) {
            WorldState world = makeVariedWorld();
            world.rubber_patches = rubberPatches(n);
            WorldState const restored = deserializeWorldState(serializeWorldState(world, sections));
            expectSamePatches(restored.rubber_patches, world.rubber_patches);
        }
    }
}

TEST(SerializationTest, RubberPatchesRoundTripThroughAByteDelta) {
    for (std::size_t const base_n : {std::size_t{0}, std::size_t{1}, std::size_t{3}}) {
        for (std::size_t const target_n : {std::size_t{0}, std::size_t{1}, std::size_t{3}}) {
            WorldState base = makeVariedWorld();
            base.rubber_patches = rubberPatches(base_n);
            WorldState target = base;
            target.rubber_patches = rubberPatches(target_n);
            std::vector<std::byte> const base_bytes = serializeWorldState(base);
            std::vector<std::byte> const delta =
                encodeByteDelta(base_bytes, serializeWorldState(target));
            WorldState const restored = deserializeWorldState(decodeByteDelta(base_bytes, delta));
            expectSamePatches(restored.rubber_patches, target.rubber_patches);
        }
    }
}

// The patch's weapon byte is found by diffing two snapshots that differ only in it; a weapon
// whose payload is not rubber (or that has no blast) is rejected there, another rubber row is not.
TEST(SerializationTest, RubberPatchWeaponThatIsNotRubberThrows) {
    WorldState first = makeVariedWorld();
    first.rubber_patches = {rubberPatch(1'000, weapon::WeaponType::k_grenade_impact_rubber, 5)};
    WorldState second = first;
    second.rubber_patches.front().source_weapon = weapon::WeaponType::k_grenade_bouncy_rubber;
    std::vector<std::byte> const bytes = serializeWorldState(first);
    std::vector<std::byte> const probe = serializeWorldState(second);
    ASSERT_EQ(bytes.size(), probe.size());
    std::size_t at = bytes.size();
    int differing = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i] != probe[i]) {
            at = i;
            ++differing;
        }
    }
    ASSERT_EQ(differing, 1) << "test setup: the patch weapon is one wire byte";
    for (weapon::WeaponType const bad :
         {weapon::WeaponType::k_grenade_impact_explosive, weapon::WeaponType::k_mine_shock,
          weapon::WeaponType::k_none}) {
        std::vector<std::byte> forged = bytes;
        forged[at] = static_cast<std::byte>(toUnderlying(bad));
        EXPECT_THROW((void)deserializeWorldState(forged), std::runtime_error) << weapon::name(bad);
    }
    std::vector<std::byte> other = bytes;
    other[at] = static_cast<std::byte>(toUnderlying(weapon::WeaponType::k_ground_mine_rubber));
    WorldState const restored = deserializeWorldState(other);
    ASSERT_EQ(restored.rubber_patches.size(), 1U);
    EXPECT_EQ(restored.rubber_patches.front().source_weapon,
              weapon::WeaponType::k_ground_mine_rubber);
}

TEST(SerializationTest, RubberMineDeployableRoundTrips) {
    for (bool const hovers : {true, false}) {
        WorldState world = makeVariedWorld();
        DeployableState mine = makeDeployableAlpha();
        mine.spawn.kind = DeployableKind::k_mine;
        mine.spawn.payload = weapon::PayloadType::k_rubber;
        mine.spawn.mine_hovers = hovers;
        world.deployables = {mine};
        WorldState const restored = deserializeWorldState(serializeWorldState(world));
        ASSERT_EQ(restored.deployables.size(), 1U);
        EXPECT_EQ(restored.deployables[0].spawn.kind, DeployableKind::k_mine);
        EXPECT_EQ(restored.deployables[0].spawn.payload, weapon::PayloadType::k_rubber);
        EXPECT_EQ(restored.deployables[0].spawn.mine_hovers, hovers);
    }
}

// AgentLook::laser_mark rides every snapshot, set and empty, lean and full.
TEST(SerializationTest, LaserMarkRoundTripsWithAndWithoutAValueInLeanAndFullSnapshots) {
    for (SnapshotSections const sections :
         {SnapshotSections::k_agents_only, SnapshotSections::k_full, k_with_loadouts}) {
        WorldState original = makeVariedWorld();
        ASSERT_GE(original.agents.size(), 2u);
        original.agents.front().live.look.laser_mark = original.agents.back().spawn.agent_id;
        original.agents.back().live.look.laser_mark.reset();
        WorldState const restored = deserializeWorldState(serializeWorldState(original, sections));
        ASSERT_EQ(restored.agents.size(), original.agents.size());
        EXPECT_EQ(restored.agents.front().live.look.laser_mark,
                  original.agents.front().live.look.laser_mark);
        EXPECT_FALSE(restored.agents.back().live.look.laser_mark.has_value());
    }
}

TEST(SerializationTest, LaserMarkIdsAtTheU64ExtremesRoundTrip) {
    for (std::uint64_t const id : {std::uint64_t{0}, ~std::uint64_t{0}}) {
        WorldState original = makeVariedWorld();
        original.agents.front().live.look.laser_mark = id;
        EXPECT_EQ(deserializeWorldState(serializeWorldState(original))
                      .agents.front()
                      .live.look.laser_mark,
                  std::optional<std::uint64_t>{id});
    }
}

// The presence byte is the first byte where an empty and a set mark encode differently.
TEST(SerializationTest, LaserMarkPresenceByteOtherThanZeroOrOneIsRejected) {
    WorldState empty = makeVariedWorld();
    for (PlayerState& a : empty.agents) a.live.look.laser_mark.reset();
    WorldState set = empty;
    set.agents.front().live.look.laser_mark = 0;
    std::vector<std::byte> const bytes = serializeWorldState(empty);
    std::vector<std::byte> const probe = serializeWorldState(set);
    ASSERT_GT(probe.size(), bytes.size());
    std::size_t presence = 0;
    while (presence < bytes.size() && bytes[presence] == probe[presence]) ++presence;
    ASSERT_LT(presence, bytes.size());
    ASSERT_EQ(bytes[presence], std::byte{0});
    ASSERT_EQ(probe[presence], std::byte{1});
    for (std::uint8_t const bad_value : {std::uint8_t{2}, std::uint8_t{255}}) {
        std::vector<std::byte> bad = bytes;
        bad[presence] = std::byte{bad_value};
        EXPECT_THROW((void)deserializeWorldState(bad), std::runtime_error) << int{bad_value};
    }
}

// --- AgentMelee::deployed in the snapshot, PlayerControls::melee_held on the input wires ---

TEST(SerializationTest, AWorldWithNoAgentsRoundTripsWithoutAgents) {
    WorldState original = makeVariedWorld();
    original.agents.clear();
    WorldState const restored =
        deserializeWorldState(serializeWorldState(original, k_with_loadouts));
    EXPECT_TRUE(restored.agents.empty());
}

TEST(SerializationTest, ASingleDeployedAgentStaysDeployed) {
    WorldState original = makeVariedWorld();
    original.agents.resize(1);
    original.agents[0].live.melee.deployed = true;
    WorldState const restored =
        deserializeWorldState(serializeWorldState(original, k_with_loadouts));
    ASSERT_EQ(restored.agents.size(), 1U);
    EXPECT_TRUE(restored.agents[0].live.melee.deployed);
}

TEST(SerializationTest, MixedDeployedFlagsSurviveASnapshotPerAgent) {
    WorldState original = makeVariedWorld();
    original.agents.push_back(makeAgentAlpha());
    original.agents.back().spawn.agent_id = 21;
    original.agents[0].live.melee.deployed = true;
    original.agents[1].live.melee.deployed = false;
    original.agents[2].live.melee.deployed = true;
    WorldState const restored =
        deserializeWorldState(serializeWorldState(original, k_with_loadouts));
    ASSERT_EQ(restored.agents.size(), original.agents.size());
    for (std::size_t i = 0; i < original.agents.size(); ++i) {
        EXPECT_EQ(restored.agents[i].live.melee.deployed, original.agents[i].live.melee.deployed)
            << i;
    }
    EXPECT_EQ(signature(restored), signature(original));
}

TEST(SerializationTest, DeployedAndMeleeHeldDefaultToFalse) {
    EXPECT_FALSE(AgentMelee{}.deployed);
    EXPECT_FALSE(PlayerControls{}.melee_held);
}

TEST(SerializationTest, MeleeHeldAndFireHeldRoundTripIndependentlyInPlayerInput) {
    for (bool const fire : {false, true}) {
        for (bool const melee : {false, true}) {
            PlayerInputState in;
            in.controls.fire_held = fire;
            in.controls.melee_held = melee;
            PlayerInputState const out = deserializePlayerInput(serializePlayerInput(in));
            EXPECT_EQ(out.controls.fire_held, fire) << fire << melee;
            EXPECT_EQ(out.controls.melee_held, melee) << fire << melee;
        }
    }
}

TEST(SerializationTest, MeleeHeldAndFireHeldRoundTripIndependentlyInWorldInput) {
    WorldInput original;
    for (bool const fire : {false, true}) {
        for (bool const melee : {false, true}) {
            PlayerInputState in;
            in.controls.fire_held = fire;
            in.controls.melee_held = melee;
            original.agent_inputs.push_back(in);
        }
    }
    WorldInput const restored = deserializeWorldInput(serializeWorldInput(original));
    ASSERT_EQ(restored.agent_inputs.size(), original.agent_inputs.size());
    for (std::size_t i = 0; i < original.agent_inputs.size(); ++i) {
        EXPECT_EQ(restored.agent_inputs[i].controls.fire_held,
                  original.agent_inputs[i].controls.fire_held)
            << i;
        EXPECT_EQ(restored.agent_inputs[i].controls.melee_held,
                  original.agent_inputs[i].controls.melee_held)
            << i;
    }
}

TEST(SerializationTest, MeleeHeldAndFireHeldRoundTripIndependentlyInPlayerControls) {
    std::vector<PlayerControls> original;
    for (bool const fire : {false, true}) {
        for (bool const melee : {false, true}) {
            PlayerControls c;
            c.fire_held = fire;
            c.melee_held = melee;
            original.push_back(c);
        }
    }
    std::vector<PlayerControls> const restored =
        deserializePlayerControls(serializePlayerControls(original));
    ASSERT_EQ(restored.size(), original.size());
    for (std::size_t i = 0; i < original.size(); ++i) {
        EXPECT_EQ(restored[i].fire_held, original[i].fire_held) << i;
        EXPECT_EQ(restored[i].melee_held, original[i].melee_held) << i;
    }
}

// ---------------------------------------------------------------------------
// Contract checks located through the records, not through fixed offsets.
// ---------------------------------------------------------------------------

/// The serialized `world` (one deployable, full sections) with the bytes of half-extent axis
/// `axis` of its deployable record set to `fill`; the axis's bytes are those that differ between
/// +500 mm and -500 mm on that axis.
std::vector<std::byte> withHalfExtentBytes(WorldState world, int axis, std::byte fill) {
    auto component = [axis](DeployableState& d) -> ExactLength& {
        return axis == 0 ? d.spawn.half_extents.x
                         : (axis == 1 ? d.spawn.half_extents.y : d.spawn.half_extents.z);
    };
    auto records_with = [&](ExactLength v) {
        component(world.deployables.at(0)) = v;
        return snapshotRecords(world, SnapshotSections::k_full);
    };
    SnapshotRecords const plus = records_with(500 * mm);
    SnapshotRecords const minus = records_with(-500 * mm);
    auto const d = static_cast<std::size_t>(RecordSection::k_deployables);
    std::vector<std::byte> const& a = plus.sections[d].at(0).bytes;
    std::vector<std::byte> const& b = minus.sections[d].at(0).bytes;
    EXPECT_EQ(a.size(), b.size());
    SnapshotRecords patched = plus;
    std::size_t changed = 0;
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
        if (a[i] != b[i]) {
            patched.sections[d][0].bytes[i] = fill;
            ++changed;
        }
    }
    EXPECT_GT(changed, 0u) << "axis " << axis;
    // Unpatched, the record decodes.
    EXPECT_EQ(deserializeWorldState(joinSnapshotRecords(plus)).deployables.size(), 1u);
    return joinSnapshotRecords(patched);
}

// A half-extent component patched on the wire to 0 (all zero bytes) or to -1 (all 0xFF bytes,
// two's complement little-endian) throws, on every axis.
TEST(SerializationTest, AWireHalfExtentPatchedToZeroOrMinusOneThrows) {
    WorldState world = makeVariedWorld();
    world.deployables = {makeDeployableAlpha()};
    for (int axis = 0; axis < 3; ++axis) {
        EXPECT_THROW((void)deserializeWorldState(withHalfExtentBytes(world, axis, std::byte{0x00})),
                     std::runtime_error)
            << "axis " << axis << " = 0";
        EXPECT_THROW((void)deserializeWorldState(withHalfExtentBytes(world, axis, std::byte{0xFF})),
                     std::runtime_error)
            << "axis " << axis << " = -1";
    }
}

/// The message deserializeWorldState throws for `bytes`, or empty when it does not throw.
std::string rejectMessage(std::vector<std::byte> const& bytes) {
    try {
        (void)deserializeWorldState(bytes);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return {};
}

TEST(SerializationTest, ANegativeCountdownRejectNamesItsField) {
    struct Case {
        char const* field;
        void (*corrupt)(WorldState&);
    };
    Case const cases[] = {
        {"jump_cooldown_remaining",
         [](WorldState& w) { w.agents.at(0).live.body.jump_cooldown_remaining = -1 * ns; }},
        {"flag_return_ns", [](WorldState& w) { w.rules.flag_return_ns = -1 * ns; }},
        {"spawn_hold_remaining_ns",
         [](WorldState& w) { w.agents.at(0).live.vitals.spawn_hold_remaining_ns = -1 * ns; }},
        {"overcharge_remaining_ns",
         [](WorldState& w) { w.agents.at(0).live.vitals.overcharge_remaining_ns = -1 * ns; }},
        {"return_remaining_ns",
         [](WorldState& w) {
             FlagState flag = makeFlagGamma();
             flag.live.return_remaining_ns = -1 * ns;
             w.flags = {flag};
         }},
    };
    for (Case const& c : cases) {
        WorldState world = makeVariedWorld();
        c.corrupt(world);
        std::string const message = rejectMessage(serializeWorldState(world));
        ASSERT_FALSE(message.empty()) << c.field << " did not throw";
        EXPECT_NE(message.find(c.field), std::string::npos) << c.field << ": " << message;
    }
}

}  // namespace
}  // namespace unbound
