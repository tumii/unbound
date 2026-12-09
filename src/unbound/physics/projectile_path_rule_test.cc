/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// stepProjectile's path rule on the real maps: a round's map contact lies within its radius plus
// k_impact_off_path_mm of the segment it flew this tick, outside solid. The rabbit_hole tunnel
// cases are rounds entering the tunnel's side where the floor and ceiling layers close; the
// skatepark case is a disc started inside the entrance wall.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr TickPoint k_first_step = tickFromNanos(k_physics_tick_ns);
constexpr double k_tick_s = static_cast<double>(k_physics_tick_ns) * 1e-9;
constexpr std::size_t k_surface_layer = 2;

// The probe's tunnel start: in the main W-E tunnel, just above the floor.
constexpr double k_tunnel_x_mm = 26000.0;
constexpr double k_tunnel_y_mm = 0.0;
constexpr double k_tunnel_z_mm = -3344.0;

GameMap const& rabbitHole() {
    static GameMap const k_map = loadMap("maps/ubd_rabbit_hole.map.ubd");
    return k_map;
}

GameMap const& skatepark() {
    static GameMap const k_map = loadMap("maps/ubd_skatepark.map.ubd");
    return k_map;
}

struct P3 {
    double x, y, z;
};

P3 operator+(P3 a, P3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3 operator-(P3 a, P3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P3 operator*(P3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dot(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double norm(P3 a) { return std::sqrt(dot(a, a)); }

P3 posOf(Vec3Point<ExactLength> const& p) {
    return {static_cast<double>(toMillimeters(p.x)), static_cast<double>(toMillimeters(p.y)),
            static_cast<double>(toMillimeters(p.z))};
}
P3 velOf(ProjectileState const& p) {
    return {static_cast<double>(p.live.velocity.x.numerical_value_in(mm / s)),
            static_cast<double>(p.live.velocity.y.numerical_value_in(mm / s)),
            static_cast<double>(p.live.velocity.z.numerical_value_in(mm / s))};
}

// Unit direction for a heading (degrees from +x toward +y) and a pitch (degrees above level).
P3 direction(double heading_deg, double pitch_deg) {
    double const h = heading_deg * std::numbers::pi / 180.0;
    double const p = pitch_deg * std::numbers::pi / 180.0;
    return {std::cos(p) * std::cos(h), std::cos(p) * std::sin(h), std::sin(p)};
}

ProjectileState roundAt(WeaponType w, P3 at, P3 dir, double speed_mm_s) {
    ProjectileState p;
    p.spawn.id = 1;
    p.spawn.owner = 99;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = tickFromNanos(0);
    p.live.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(at.x)),
                                             exactLengthFromMm(std::llround(at.y)),
                                             exactLengthFromMm(std::llround(at.z))};
    p.live.prev_position = p.live.position;
    P3 const v = dir * speed_mm_s;
    p.live.velocity = Vec3<ExactSpeed>{std::llround(v.x) * (mm / s), std::llround(v.y) * (mm / s),
                                       std::llround(v.z) * (mm / s)};
    return p;
}

double radiusMm(ProjectileState const& p) {
    return weapon::describe(projectileBody(p)).radius.numerical_value_in(mm);
}

// The tick's swept segment, start -> start + velocity * tick. Gravity and drag move the true
// unconstrained end by about a millimetre at most over one tick, far inside every bound used here.
struct Segment {
    P3 a, b;
};
Segment sweptSegment(ProjectileState const& prev) {
    P3 const a = posOf(prev.live.position);
    return {a, a + velOf(prev) * k_tick_s};
}

MilliMeterF64 distanceToSegment(P3 p, Segment s) {
    P3 const d = s.b - s.a;
    double const len2 = dot(d, d);
    double t = len2 > 0.0 ? dot(p - s.a, d) / len2 : 0.0;
    t = std::fmax(0.0, std::fmin(1.0, t));
    return norm(p - (s.a + d * t)) * mm;
}

MilliMeterF64 pathBound(ProjectileState const& p) {
    return (radiusMm(p) + k_impact_off_path_mm) * mm;
}

bool buried(GameMap const& map, P3 c, double tolerance_mm) {
    return insideSolid(map, c.x * mm, c.y * mm, c.z * mm, tolerance_mm * mm);
}

// Checks the path rule's two promises for one stepped tick: on the path, outside solid.
void expectOnPathOutsideSolid(GameMap const& map, ProjectileState const& prev,
                              ProjectileState const& next) {
    P3 const c = posOf(next.live.position);
    EXPECT_LE(distanceToSegment(c, sweptSegment(prev)), pathBound(prev))
        << "end (" << c.x << ", " << c.y << ", " << c.z << ")";
    EXPECT_FALSE(buried(map, c, k_ground_epsilon_mm))
        << "end (" << c.x << ", " << c.y << ", " << c.z << ")";
}

ProjectileState tunnelRound(WeaponType w, double heading_deg, double pitch_deg, double speed_mm_s) {
    return roundAt(w, {k_tunnel_x_mm, k_tunnel_y_mm, k_tunnel_z_mm},
                   direction(heading_deg, pitch_deg), speed_mm_s);
}

// --- jump case ---------------------------------------------------------------------------------

TEST(ProjectilePathRuleTest, ChaingunIntoTheTunnelSideEndsOnItsPathOutsideSolid) {
    ProjectileState const prev = tunnelRound(WeaponType::k_chaingun_s, 60.0, 45.0,
                                             launchSpeedMmPerSecond(WeaponType::k_chaingun_s));
    ProjectileState const next = stepProjectile(prev, rabbitHole(), k_first_step);
    expectOnPathOutsideSolid(rabbitHole(), prev, next);
    // An impact round ends on its first contact; this tick reaches the tunnel's side.
    EXPECT_TRUE(next.live.should_despawn);
    P3 const c = posOf(next.live.position);
    EXPECT_LT(c.z * mm, layerSurfaceAt(rabbitHole(), k_surface_layer, c.x * mm, c.y * mm).height_mm)
        << "the impact is in the tunnel, not on the hill surface above it";
}

TEST(ProjectilePathRuleTest, ShallowerChaingunIntoTheTunnelSideEndsOnItsPathOutsideSolid) {
    ProjectileState const prev = tunnelRound(WeaponType::k_chaingun_s, 30.0, 20.0,
                                             launchSpeedMmPerSecond(WeaponType::k_chaingun_s));
    ProjectileState const next = stepProjectile(prev, rabbitHole(), k_first_step);
    expectOnPathOutsideSolid(rabbitHole(), prev, next);
}

// The re-taken contact is the last point of S before solid with no tolerance, stepped back only
// while its whole-mm rounding is inside solid by k_ground_epsilon_mm: it sits just short of the
// face along S, not a step or more before it.
TEST(ProjectilePathRuleTest, ReTakenContactLiesJustShortOfTheFaceAlongThePath) {
    ProjectileState const prev = tunnelRound(WeaponType::k_chaingun_s, 60.0, 45.0,
                                             launchSpeedMmPerSecond(WeaponType::k_chaingun_s));
    ProjectileState const next = stepProjectile(prev, rabbitHole(), k_first_step);
    ASSERT_TRUE(next.live.should_despawn);
    Segment const s = sweptSegment(prev);
    P3 const dir = (s.b - s.a) * (1.0 / norm(s.b - s.a));
    P3 const c = posOf(next.live.position);
    EXPECT_LE(distanceToSegment(c, s), 3.0 * mm) << "on S, up to whole-mm rounding";
    EXPECT_FALSE(buried(rabbitHole(), c, k_ground_epsilon_mm));
    // Bisected to 1 mm, rounded to whole mm, plus the gravity slack of sweptSegment.
    EXPECT_TRUE(buried(rabbitHole(), c + dir * 4.0, 0.0))
        << "a few mm further along S is already solid";
}

// Unlike an ordinary contact (surface on the face), a re-taken contact puts the centre on the face:
// the round's leading surface point along S lies inside the rock.
TEST(ProjectilePathRuleTest, ReTakenContactPutsTheCentreOnTheFaceNotTheSurface) {
    ProjectileState const prev = tunnelRound(WeaponType::k_chaingun_s, 60.0, 45.0,
                                             launchSpeedMmPerSecond(WeaponType::k_chaingun_s));
    ProjectileState const next = stepProjectile(prev, rabbitHole(), k_first_step);
    ASSERT_TRUE(next.live.should_despawn);
    Segment const s = sweptSegment(prev);
    P3 const dir = (s.b - s.a) * (1.0 / norm(s.b - s.a));
    P3 const c = posOf(next.live.position);
    EXPECT_FALSE(buried(rabbitHole(), c, k_ground_epsilon_mm));
    EXPECT_TRUE(buried(rabbitHole(), c + dir * radiusMm(prev), k_ground_epsilon_mm))
        << "the surface point ahead along S reaches into the rock";
}

// --- start in rock -----------------------------------------------------------------------------

TEST(ProjectilePathRuleTest, DiscStartedInsideTheSkateparkEntranceWallIsHeldAtItsStart) {
    P3 const start{137300.0, 200000.0, 63800.0};
    ASSERT_TRUE(buried(skatepark(), start, k_ground_epsilon_mm)) << "the start is in rock";
    ProjectileState const prev = roundAt(WeaponType::k_disc_launcher_m, start, {1.0, 0.0, 0.0},
                                         launchSpeedMmPerSecond(WeaponType::k_disc_launcher_m));
    ProjectileState const next = stepProjectile(prev, skatepark(), k_first_step);
    EXPECT_QUANTITY_EQ(next.live.position.x, prev.live.position.x);
    EXPECT_QUANTITY_EQ(next.live.position.y, prev.live.position.y);
    EXPECT_QUANTITY_EQ(next.live.position.z, prev.live.position.z);
    EXPECT_TRUE(next.live.should_despawn);
}

// --- bouncy in a jump case ---------------------------------------------------------------------

TEST(ProjectilePathRuleTest, BouncyGrenadeInAJumpCaseBouncesBackAlongItsPath) {
    // The chaingun's speed carries it into the side within the one tick. Pitch 40, not the
    // chaingun's 45: with the grenade's larger radius the 45-degree start resolves onto the near
    // face within its radius (no path rule), while 40 degrees still meets the closed band.
    ProjectileState const prev = tunnelRound(WeaponType::k_grenade_bouncy_explosive, 60.0, 40.0,
                                             launchSpeedMmPerSecond(WeaponType::k_chaingun_s));
    ProjectileState const next = stepProjectile(prev, rabbitHole(), k_first_step);
    EXPECT_FALSE(next.live.should_despawn);
    EXPECT_EQ(next.live.motion, ProjectileMotion::k_free);
    Segment const s = sweptSegment(prev);
    P3 const back = (s.a - s.b) * (1.0 / norm(s.b - s.a));
    EXPECT_GT(dot(velOf(next), back), 0.0) << "it bounced back along -normalize(S)";
    EXPECT_LE(distanceToSegment(posOf(next.live.position), s), 3.0 * mm)
        << "its centre is on the segment, up to whole-mm rounding";
    EXPECT_FALSE(buried(rabbitHole(), posOf(next.live.position), k_ground_epsilon_mm));
}

// --- unaffected --------------------------------------------------------------------------------

// A round grazing flat open ground: the ordinary ground crossing already lies on its path, so it
// ends where the ground-face contract puts it, its surface on the floor at the crossing.
TEST(ProjectilePathRuleTest, ShallowHitOnFlatGroundKeepsTheOrdinaryCrossing) {
    GameMap const map = wideFlatFloor();
    ProjectileState const prev =
        roundAt(WeaponType::k_chaingun_s, {0.0, 0.0, 200.0}, direction(0.0, -3.0),
                launchSpeedMmPerSecond(WeaponType::k_chaingun_s));
    ProjectileState const next = stepProjectile(prev, map, k_first_step);
    EXPECT_TRUE(next.live.should_despawn);
    EXPECT_QUANTITY_NEAR(static_cast<double>(toMillimeters(next.live.position.z)) * mm,
                         radiusMm(prev) * mm, 1.0 * mm);
    EXPECT_LE(distanceToSegment(posOf(next.live.position), sweptSegment(prev)), 3.0 * mm);
    EXPECT_GT(next.live.position.x, prev.live.position.x) << "it travelled to the crossing";
}

// --- sweep -------------------------------------------------------------------------------------

TEST(ProjectilePathRuleTest, NoChaingunTickFromTheTunnelEndsOffItsPath) {
    WeaponType const w = WeaponType::k_chaingun_s;
    double const speed = launchSpeedMmPerSecond(w);
    for (double heading = -90.0; heading <= 90.0; heading += 30.0) {
        for (double pitch = -55.0; pitch <= 55.0; pitch += 10.0) {
            SCOPED_TRACE(::testing::Message() << "heading " << heading << " pitch " << pitch);
            ProjectileState p = tunnelRound(w, heading, pitch, speed);
            for (int t = 1; t <= 150 && !p.live.should_despawn && !p.live.left_map_at; ++t) {
                ProjectileState const next =
                    stepProjectile(p, rabbitHole(),
                                   tickFromNanos(static_cast<std::int64_t>(t) * k_physics_tick_ns));
                if (!next.live.left_map_at) {
                    P3 const c = posOf(next.live.position);
                    ASSERT_LE(distanceToSegment(c, sweptSegment(p)), pathBound(p))
                        << "tick " << t << " end (" << c.x << ", " << c.y << ", " << c.z << ")";
                }
                p = next;
            }
        }
    }
}

// --- smoke: through stepWorld ------------------------------------------------------------------

constexpr std::size_t k_tunnel_ceiling_layer = 1;
constexpr std::uint64_t k_shooter = 5;

// A chaingun shooter standing in the rabbit_hole main tunnel fires up into the tunnel's side; the
// round's despawn lies near the muzzle-to-wall line and below the tunnel roof.
TEST(ProjectilePathRuleSmokeTest, TunnelShotUpIntoTheSideDespawnsOnTheWallItFlewInto) {
    GameMap const& map = rabbitHole();
    suit::SuitType const suit = suit::SuitType::k_medium;
    PlayerState shooter;
    shooter.spawn.agent_id = k_shooter;
    shooter.spawn.suit_type = suit;
    shooter.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    std::size_t slot = k_inventory_slot_count;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (shooter.spawn.loadout.weapons[i] == WeaponType::k_chaingun_s) slot = i;
        shooter.live.slots.magazine_rounds[i] = magazineRounds(shooter.spawn.loadout.weapons[i]);
    }
    ASSERT_LT(slot, k_inventory_slot_count) << "the medium loadout carries the chaingun S";
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    shooter.live.vitals.energy = suit::describe(suit).energy;
    shooter.live.vitals.armor = suit::describe(suit).armor;
    MilliMeterF64 const floor =
        layerSurfaceAt(map, 0, k_tunnel_x_mm * mm, k_tunnel_y_mm * mm).height_mm;
    shooter.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(k_tunnel_x_mm)),
                               exactLengthFromMm(std::llround(k_tunnel_y_mm)),
                               exactLengthFromMm(std::llround(floor.numerical_value_in(mm)))};
    shooter.live.body.prev_position = shooter.live.body.position;
    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents.push_back(shooter);

    Vec3<Length> const eye = eyePoint(shooter);
    P3 const dir = direction(60.0, 45.0);
    P3 const target = P3{eye.x.numerical_value_in(mm), eye.y.numerical_value_in(mm),
                         eye.z.numerical_value_in(mm)} +
                      dir * 20'000.0;
    PlayerInputState in;
    in.controls.aim_target = Vec3Point<ExactLength>{
        std::llround(target.x) * mm, std::llround(target.y) * mm, std::llround(target.z) * mm};
    auto step_once = [&](WorldStepEvents* events) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        world = stepWorld(world, wi, map, nullptr, events);
        in.intents.fire_pressed = false;
    };
    for (int t = 0; t < 60; ++t) step_once(nullptr);  // settle on the tunnel floor

    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    std::optional<std::uint64_t> round;
    P3 muzzle{};
    for (int t = 0; t < 600; ++t) {
        WorldStepEvents events;
        step_once(&events);
        if (!round && !events.fires.empty()) {
            round = events.fires.front().projectile_id;
            muzzle = posOf(events.fires.front().position);
            in.controls.fire_held = false;
        }
        if (!round) continue;
        for (DespawnEvent const& d : events.despawns) {
            if (d.projectile_id != *round) continue;
            P3 const at = posOf(d.position);
            // The round flies from the muzzle through the aim point.
            P3 const toward = target - muzzle;
            Segment const line{muzzle, muzzle + toward * (30'000.0 / norm(toward))};
            EXPECT_LE(distanceToSegment(at, line), 2000.0 * mm)
                << "despawn (" << at.x << ", " << at.y << ", " << at.z << ")";
            // The re-taken contact is the centre's own entry into solid, rounded to whole mm and
            // stepped back only while buried by k_ground_epsilon_mm: it may sit that close above
            // the roof's face, never higher.
            EXPECT_LT(at.z * mm,
                      layerSurfaceAt(map, k_tunnel_ceiling_layer, at.x * mm, at.y * mm).height_mm +
                          k_ground_epsilon_mm * mm)
                << "below the tunnel roof; despawn (" << at.x << ", " << at.y << ", " << at.z
                << ")";
            EXPECT_FALSE(buried(map, at, k_ground_epsilon_mm));
            return;
        }
    }
    ADD_FAILURE() << (round ? "the round never despawned" : "no shot fired");
}

}  // namespace
}  // namespace unbound
