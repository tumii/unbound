#include "src/fpsz/physics/surface_contact.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {
namespace {

Vec3<Length> pos(double x, double y, double z) { return {x * mm, y * mm, z * mm}; }
double asMm(Length l) { return l.numerical_value_in(mm); }

// Flat ground at z=0 (up-normal everywhere) over a wide extent.
GameMap flatMap() {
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
    return map;
}

StructurePrimitive box(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

PlayerState lightAgentAt(double x_mm, double vx_mm_s) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.position =
        Vec3Point<ExactLength>{static_cast<std::int64_t>(std::llround(x_mm)) * mm, 0 * mm, 0 * mm};
    state.prev_position = state.position;
    state.velocity = Vec3<ExactSpeed>{static_cast<std::int64_t>(std::llround(vx_mm_s)) * (mm / s),
                                      0 * (mm / s), 0 * (mm / s)};
    state.energy = 0;  // no jets/energy, keep it a pure ground-walker
    return state;
}

}  // namespace

TEST(QueryStructureContactsTest, ReturnsAContactForANearStructure) {
    std::vector<StructurePrimitive> const structures = {box(0, 0, 0, 1000, 1000, 1000)};
    Vec3<Length> const c = pos(1200, 0, 0);  // 300mm sphere, 200mm off the +x face
    std::vector<SurfaceContact> const contacts =
        queryStructureContacts(structures, c, c, 300.0 * mm);
    ASSERT_EQ(contacts.size(), 1u);
    EXPECT_NEAR(contacts[0].normal.x, 1.0, 1e-9);
    EXPECT_NEAR(asMm(contacts[0].penetration), 100.0, 1e-6);
}

TEST(QueryStructureContactsTest, BroadPhasePrunesFarStructures) {
    // A far box (100m away) must not produce a contact; the near one must.
    std::vector<StructurePrimitive> const structures = {box(100000, 0, 0, 1000, 1000, 1000),
                                                        box(0, 0, 0, 1000, 1000, 1000)};
    Vec3<Length> const c = pos(1200, 0, 0);
    std::vector<SurfaceContact> const contacts =
        queryStructureContacts(structures, c, c, 300.0 * mm);
    EXPECT_EQ(contacts.size(), 1u);
}

TEST(QueryStructureContactsTest, ContactsFollowMapOrder) {
    // A body straddling two overlapping boxes yields contacts in structure order.
    std::vector<StructurePrimitive> const structures = {box(-1100, 0, 0, 1000, 1000, 1000),
                                                        box(1100, 0, 0, 1000, 1000, 1000)};
    Vec3<Length> const c = pos(0, 0, 0);  // between the boxes, overlapping both
    std::vector<SurfaceContact> const contacts =
        queryStructureContacts(structures, c, c, 300.0 * mm);
    ASSERT_EQ(contacts.size(), 2u);
    // Structure order: the -x box first (pushes the body +x), then the +x box.
    EXPECT_NEAR(contacts[0].normal.x, 1.0, 1e-9);
    EXPECT_NEAR(contacts[1].normal.x, -1.0, 1e-9);
}

TEST(SweptStructureContactsTest, CatchesAWallTheEndPositionOvershot) {
    // A sphere sweeping from x=0 to x=4000 past a thin wall at x=2000: an
    // end-position-only test at x=4000 would miss it; the sweep must not.
    std::vector<StructurePrimitive> const structures = {box(2000, 0, 0, 100, 1000, 1000)};
    double hit_t = -1.0;
    std::vector<SurfaceContact> const contacts =
        sweptStructureContacts(structures, pos(0, 0, 0), pos(0, 0, 0), pos(4000, 0, 0),
                               pos(4000, 0, 0), 100.0 * mm, &hit_t);
    ASSERT_FALSE(contacts.empty());
    EXPECT_GT(hit_t, 0.0);
    EXPECT_LT(hit_t, 1.0);
}

TEST(StepStructureTest, WalkingIntoABoxStopsAtItsFace) {
    GameMap map = flatMap();
    // Box resting on the ground ahead: near (-x) face at x=4000.
    map.structures.push_back(box(5000, 0, 1000, 1000, 1000, 1000));

    PlayerState agent = lightAgentAt(0.0, 0.0);
    agent.energy = 1000;
    PlayerInputState input;
    input.move_right = true;  // clamped default slice is +x
    for (int t = 0; t < 300; ++t) {
        input.timestamp = agent.timestamp;
        agent = step(agent, input, map, LightSuit{});
    }
    // Never penetrated the near face (a 300mm capsule stops ~300mm short).
    EXPECT_LT(asMm(agent.position.x), 4000.0);
    EXPECT_GT(asMm(agent.position.x), 3000.0);  // did move up against it
}

TEST(StepStructureTest, SkiSpeedDoesNotTunnelAThinWall) {
    GameMap map = flatMap();
    // A 0.4m-thick wall (x in [4800, 5200]); the agent starts just short of it
    // moving at 200 m/s -- a single tick would carry its center clean past a
    // naive end-of-tick overlap test.
    map.structures.push_back(box(5000, 0, 1000, 200, 1000, 1000));

    PlayerState agent = lightAgentAt(4000.0, 200000.0);
    agent = step(agent, PlayerInputState{}, map, LightSuit{});
    EXPECT_LT(asMm(agent.position.x), 4800.0);  // stopped on the near side, not through
}

namespace {

// Drops a light agent onto the top of `box_top_z`-topped box and lets it settle
// to a resting contact (the state where the swept query reports hit_t == 0).
PlayerState agentRestingOnBoxTop(GameMap const& map, double box_top_z) {
    PlayerState agent = lightAgentAt(0.0, 0.0);
    agent.energy = LightSuit::energyMax();
    agent.position.z =
        static_cast<std::int64_t>(std::llround(box_top_z + 100.0)) * mm;  // a hair above the top
    PlayerInputState input;
    for (int t = 0; t < 120; ++t) {
        input.timestamp = agent.timestamp;
        agent = step(agent, input, map, LightSuit{});
    }
    return agent;
}

}  // namespace

TEST(StepStructureRestingTest, JetsFreeAnAgentRestingOnABoxTop) {
    GameMap map = flatMap();
    map.structures.push_back(box(0, 0, 500, 1000, 1000, 500));  // top at z=1000
    PlayerState agent = agentRestingOnBoxTop(map, 1000.0);
    ASSERT_NEAR(asMm(agent.position.z), 1000.0, 50.0);  // actually resting on the top

    double const z_at_rest = asMm(agent.position.z);
    PlayerInputState input;
    input.jet_modifier_held = true;
    input.jump_key_held = true;  // "up": jets vertically
    for (int t = 0; t < 25; ++t) {
        input.timestamp = agent.timestamp;
        agent = step(agent, input, map, LightSuit{});
    }
    EXPECT_GT(asMm(agent.position.z), z_at_rest + 150.0);  // rose off the top
    EXPECT_GT(static_cast<double>(agent.velocity.z.numerical_value_in(mm / s)), 0.0);  // still +z
}

TEST(StepStructureRestingTest, LateralVelocityCarriesAnAgentOffABoxTop) {
    GameMap map = flatMap();
    map.structures.push_back(box(0, 0, 500, 1000, 1000, 500));  // top at z=1000, +x edge at 1000
    PlayerState agent = agentRestingOnBoxTop(map, 1000.0);
    ASSERT_NEAR(asMm(agent.position.z), 1000.0, 50.0);

    // An explosion-like lateral kick along the slice: the resting box-top
    // contact must not freeze it -- it slides across and off the +x edge. The
    // box top is now walkable support (Phase 2), so real ground friction opposes
    // the slide; the kick clears the 1m roof anyway.
    agent.velocity.x = std::int64_t{20000} * (mm / s);
    PlayerInputState input;
    for (int t = 0; t < 60; ++t) {
        input.timestamp = agent.timestamp;
        agent = step(agent, input, map, LightSuit{});
    }
    EXPECT_GT(asMm(agent.position.x), 1000.0);  // left the box footprint entirely
}

TEST(StepStructureRestingTest, AgentJetsUpAWallItIsRestingAgainst) {
    GameMap map = flatMap();
    map.structures.push_back(box(5000, 0, 1000, 1000, 1000, 1000));  // -x face at x=4000

    // Walk into the wall until it rests against the face (grounded, overlapping
    // at tick start), then jet up while still pressing into it.
    PlayerState agent = lightAgentAt(0.0, 0.0);
    agent.energy = LightSuit::energyMax();
    PlayerInputState walk;
    walk.move_right = true;
    for (int t = 0; t < 200; ++t) {
        walk.timestamp = agent.timestamp;
        agent = step(agent, walk, map, LightSuit{});
    }
    ASSERT_LT(asMm(agent.position.x), 4000.0);  // stopped at the face
    ASSERT_GT(asMm(agent.position.x), 3000.0);
    double const z_at_rest = asMm(agent.position.z);

    PlayerInputState jet;
    jet.move_right = true;         // keep pressing into the wall
    jet.jet_modifier_held = true;  // + up
    jet.jump_key_held = true;
    for (int t = 0; t < 45; ++t) {
        jet.timestamp = agent.timestamp;
        agent = step(agent, jet, map, LightSuit{});
    }
    EXPECT_GT(asMm(agent.position.z), z_at_rest + 150.0);  // slid up the wall face
    EXPECT_LT(asMm(agent.position.x), 4000.0);             // never tunnelled through it
    EXPECT_GT(static_cast<double>(agent.velocity.z.numerical_value_in(mm / s)), 0.0);
}

// --- Phase 2: skiable-support classification + its feed into step() ---

namespace {

Vec3<Speed> vel(double vx, double vy, double vz) {
    return {vx * (mm / s), vy * (mm / s), vz * (mm / s)};
}

// A concave quarter-pipe whose bottom sits at the world origin and curves up
// along +x to a vertical wall at x=radius: axis centred at (0,0,radius), so
// angle 0 (directly below the axis) is (0,0,0). The concave inner face is the
// ride surface.
StructurePrimitive concaveQuarterPipe(double radius) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_z_mm = radius;
    s.radius_mm = radius;
    s.sweep_rad = std::numbers::pi / 2.0;
    s.length_mm = 4000.0;
    s.arc_concave = true;
    return s;
}

}  // namespace

TEST(ClassifyStructureSupportTest, RoofSupportsOnlyInTrueContact) {
    std::vector<StructurePrimitive> const s = {box(0, 0, 0, 1000, 1000, 1000)};  // top at z=1000
    // Sphere resting on the top (1mm penetration): walkable support, normal +z.
    Vec3<Length> const on_top = pos(0, 0, 1299);
    StructureSupport const rest =
        classifyStructureSupport(s, on_top, on_top, 300.0 * mm, vel(0, 0, 0), false, false);
    EXPECT_TRUE(rest.supported);
    EXPECT_NEAR(rest.normal.z, 1.0, 1e-6);
    EXPECT_NEAR(rest.height_mm, 1000.0, 1e-6);

    // The same sphere hovering 50mm above the roof is NOT grounded -- walk
    // support demands terrain-tight contact, so gravity never cancels midair.
    Vec3<Length> const above = pos(0, 0, 1350);
    EXPECT_FALSE(classifyStructureSupport(s, above, above, 300.0 * mm, vel(0, 0, 0), false, false)
                     .supported);
}

TEST(ClassifyStructureSupportTest, VerticalWallIsSkiOnlySupport) {
    // -x face at x=1900.
    std::vector<StructurePrimitive> const s = {box(2000, 0, 1000, 100, 1000, 2000)};
    Vec3<Length> const c = pos(1650, 0, 1000);  // pressed into the face
    // Walking: a vertical face is never support (angle cap).
    EXPECT_FALSE(
        classifyStructureSupport(s, c, c, 300.0 * mm, vel(0, 0, 0), false, false).supported);
    // Skiing fast up the face (tangential vz >= k_ski_min_speed): the angle cap
    // drops and the wall becomes ridable support.
    StructureSupport const ski =
        classifyStructureSupport(s, c, c, 300.0 * mm, vel(0, 0, 10000), true, false);
    EXPECT_TRUE(ski.supported);
    EXPECT_NEAR(ski.normal.x, -1.0, 1e-6);
    EXPECT_NEAR(ski.normal.z, 0.0, 1e-6);
}

TEST(ClassifyStructureSupportTest, SkiSpeedHysteresis) {
    std::vector<StructurePrimitive> const s = {box(2000, 0, 1000, 100, 1000, 2000)};
    Vec3<Length> const c = pos(1650, 0, 1000);
    // 6 m/s (above detach, below min): a fresh body cannot attach...
    EXPECT_FALSE(
        classifyStructureSupport(s, c, c, 300.0 * mm, vel(0, 0, 6000), true, false).supported);
    // ...but one already attached stays (>= k_ski_detach_speed).
    EXPECT_TRUE(
        classifyStructureSupport(s, c, c, 300.0 * mm, vel(0, 0, 6000), true, true).supported);
    // 4 m/s (below detach): even an attached body falls off.
    EXPECT_FALSE(
        classifyStructureSupport(s, c, c, 300.0 * mm, vel(0, 0, 4000), true, true).supported);
}

TEST(ClassifyStructureSupportTest, SkiDistanceHysteresis) {
    std::vector<StructurePrimitive> const s = {box(2000, 0, 1000, 100, 1000, 2000)};
    // ~40mm off the face: beyond k_support_attach_mm but within k_support_detach_mm.
    Vec3<Length> const near = pos(1560, 0, 1000);
    EXPECT_FALSE(classifyStructureSupport(s, near, near, 300.0 * mm, vel(0, 0, 10000), true, false)
                     .supported);  // fresh attach: too far
    EXPECT_TRUE(classifyStructureSupport(s, near, near, 300.0 * mm, vel(0, 0, 10000), true, true)
                    .supported);  // already attached: holds
    // Past the detach band entirely: no contact at all, so it drops.
    Vec3<Length> const gone = pos(1450, 0, 1000);
    EXPECT_FALSE(classifyStructureSupport(s, gone, gone, 300.0 * mm, vel(0, 0, 10000), true, true)
                     .supported);
}

TEST(ClassifyStructureSupportTest, ArcConcaveSelectsRideFace) {
    std::vector<StructurePrimitive> const s = {concaveQuarterPipe(2000.0)};
    // On the concave (inner) ride face at the pipe bottom, skiing fast along +x.
    Vec3<Length> const inner = pos(0, 0, 250);
    EXPECT_TRUE(classifyStructureSupport(s, inner, inner, 300.0 * mm, vel(10000, 0, 0), true, false)
                    .supported);
    // Behind the shell (the convex back face) is push-out only, never support.
    Vec3<Length> const back = pos(0, 0, -250);
    EXPECT_FALSE(classifyStructureSupport(s, back, back, 300.0 * mm, vel(10000, 0, 0), true, false)
                     .supported);
}

TEST(StepStructureSupportTest, StandsAndWalksOnARoof) {
    GameMap map = flatMap();
    map.structures.push_back(box(0, 0, 500, 20000, 20000, 500));  // wide roof, top at z=1000
    PlayerState agent = agentRestingOnBoxTop(map, 1000.0);
    ASSERT_NEAR(asMm(agent.position.z), 1000.0, 50.0);
    ASSERT_TRUE(agent.grounded);
    ASSERT_TRUE(agent.structure_supported);  // classified as standing on the roof

    // Stand still: the roof support cancels gravity, so it neither sinks nor
    // drifts (terrain-tight, no midair float).
    double const z_stand = asMm(agent.position.z);
    double const x_start = asMm(agent.position.x);
    PlayerInputState idle;
    for (int t = 0; t < 60; ++t) {
        idle.timestamp = agent.timestamp;
        agent = step(agent, idle, map, LightSuit{});
    }
    EXPECT_NEAR(asMm(agent.position.z), z_stand, 30.0);
    EXPECT_TRUE(agent.grounded);

    // Walk +x: the roof drives walking just like terrain and stays underfoot.
    PlayerInputState walk;
    walk.move_right = true;
    for (int t = 0; t < 80; ++t) {
        walk.timestamp = agent.timestamp;
        agent = step(agent, walk, map, LightSuit{});
    }
    EXPECT_GT(asMm(agent.position.x), x_start + 500.0);  // walked across the roof
    EXPECT_NEAR(asMm(agent.position.z), 1000.0, 60.0);   // still on top, not fallen
    EXPECT_TRUE(agent.structure_supported);
}

// The wallRider helper and k_yaw_plus_y live further down (near the other
// wall-ride step() tests); forward-declare the pieces this earlier test needs.
namespace {
constexpr std::uint16_t k_yaw_plus_y_early = 16384;  // quarter turn: heading +y
PlayerState wallRiderAt(double vy_mm_s) {
    PlayerState a = lightAgentAt(1650.0, 0.0);  // pressed on the -x face at x=1900
    a.position.z = 2000 * mm;
    a.velocity =
        Vec3<ExactSpeed>{0 * (mm / s), static_cast<std::int64_t>(vy_mm_s) * (mm / s), 0 * (mm / s)};
    a.structure_supported = true;
    a.attach_normal = Vec3<double>{-1.0, 0.0, 0.0};
    return a;
}
}  // namespace

TEST(StepStructureSupportTest, UpAngledWallRideDeceleratesFasterThanStraight) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face at x=1900, long+tall

    // Left key => the ride line angles 45 deg UP the face, so along-line gravity
    // actively decelerates the ride; with no direction key the along-face gravity
    // is fully cancelled and only drag bleeds it. The up line must therefore hit
    // the detach speed (and peel off) in fewer ticks than the straight glide.
    auto ticks_to_detach = [&](bool left_key) {
        PlayerState a = wallRiderAt(7000.0);
        PlayerInputState in;
        in.ski_key_held = true;
        in.move_left = left_key;
        in.view_yaw = k_yaw_plus_y_early;
        int t = 0;
        for (; t < 4000; ++t) {
            in.timestamp = a.timestamp;
            a = step(a, in, map, LightSuit{}, freeHeading());
            if (!a.structure_supported) break;
        }
        return t;
    };
    int const up_line = ticks_to_detach(true);
    int const straight = ticks_to_detach(false);
    EXPECT_LT(up_line, straight);  // gravity along the up line bleeds speed faster
    EXPECT_LT(up_line, 4000);      // and it genuinely detaches within the window
}

// --- Attachment angle gating: fresh grip capped at vertical, continued ride may
// extend past only on a smoothly-curving face with centripetal justification. ---

TEST(ClassifyStructureSupportTest, FreshAttachGripsVerticalButNotOverhang) {
    // A plumb wall (-x face at x=1900): a fresh grip at exactly 90 deg succeeds.
    std::vector<StructurePrimitive> const wall = {box(2000, 0, 1000, 100, 1000, 2000)};
    Vec3<Length> const at_wall = pos(1650, 0, 1000);
    EXPECT_TRUE(
        classifyStructureSupport(wall, at_wall, at_wall, 300.0 * mm, vel(0, 0, 10000), true, false)
            .supported);

    // A box underside (outward normal -z, an overhang past 90 deg): a fresh grab
    // refuses it even at ski speed sliding along the face.
    std::vector<StructurePrimitive> const roof = {
        box(0, 0, 4000, 1000, 1000, 1000)};  // bottom z=3000
    Vec3<Length> const under = pos(0, 0, 2800);
    EXPECT_FALSE(
        classifyStructureSupport(roof, under, under, 300.0 * mm, vel(10000, 0, 0), true, false)
            .supported);
}

TEST(ClassifyStructureSupportTest, ContinuedOverhangNeedsACurveNotACorner) {
    std::vector<StructurePrimitive> const roof = {
        box(0, 0, 4000, 1000, 1000, 1000)};  // bottom z=3000
    Vec3<Length> const under = pos(0, 0, 2800);
    // Flat overhang: already attached, prev normal matches the ceiling exactly,
    // high speed -- but a flat face has no curvature, so no centripetal hold: it
    // drops to push-out rather than sticking to the ceiling.
    EXPECT_FALSE(classifyStructureSupport(roof, under, under, 300.0 * mm, vel(10000, 0, 0), true,
                                          true, Vec3<double>{0.0, 0.0, -1.0})
                     .supported);
    // Sharp wall->ceiling snap: prev normal was a vertical wall, now a ceiling --
    // a 90 deg jump fails the continuity gate regardless of speed.
    EXPECT_FALSE(classifyStructureSupport(roof, under, under, 300.0 * mm, vel(10000, 0, 0), true,
                                          true, Vec3<double>{-1.0, 0.0, 0.0})
                     .supported);
}

TEST(ClassifyStructureSupportTest, ContinuedRideExtendsPastVerticalOnASmoothPipe) {
    // Concave half-pipe, radius 3000, so the inner face rises past vertical.
    StructurePrimitive pipe = concaveQuarterPipe(3000.0);
    pipe.sweep_rad = std::numbers::pi;
    std::vector<StructurePrimitive> const s = {pipe};

    // A contact ~100 deg up the sweep: surface at (r sin, 0, r - r cos), the ride
    // normal points inward toward the axis (past vertical, normal.z < 0). Sit the
    // capsule just inside that surface, moving along the curve at ski speed.
    double const th = std::numbers::pi * 100.0 / 180.0;
    double const sx = 3000.0 * std::sin(th);
    double const sz = 3000.0 - 3000.0 * std::cos(th);
    double const nx = -std::sin(th);
    double const nz = std::cos(th);  // < 0
    Vec3<Length> const c = pos(sx + nx * 200.0, 0, sz + nz * 200.0);
    Vec3<Speed> const along = vel(std::cos(th) * 10000.0, 0, std::sin(th) * 10000.0);
    Vec3<double> const prev_n{-std::sin(th - 0.09), 0.0, std::cos(th - 0.09)};  // ~5 deg back

    StructureSupport const ride =
        classifyStructureSupport(s, c, c, 300.0 * mm, along, true, true, prev_n);
    EXPECT_TRUE(ride.supported);
    EXPECT_LT(ride.normal.z, 0.0);  // genuinely past vertical

    // The same past-vertical pose with a FRESH grab refuses (overhang cap).
    EXPECT_FALSE(classifyStructureSupport(s, c, c, 300.0 * mm, along, true, false).supported);
}

// --- Wall-ride feel through step(): a held horizontal line costs no downward
// speed, an unheld slide falls, and any grind bleeds toward the detach speed. ---

namespace {

constexpr std::uint16_t k_yaw_plus_y = 16384;  // quarter turn: heading +y

PlayerState wallRider(double vy_mm_s) {
    PlayerState a = lightAgentAt(1650.0, 0.0);  // pressed on the -x face at x=1900
    a.position.z = 2000 * mm;
    a.velocity =
        Vec3<ExactSpeed>{0 * (mm / s), static_cast<std::int64_t>(vy_mm_s) * (mm / s), 0 * (mm / s)};
    a.structure_supported = true;
    a.attach_normal = Vec3<double>{-1.0, 0.0, 0.0};
    return a;
}

}  // namespace

TEST(StepStructureSupportTest, NoDirectionWallRideHoldsAltitudeGravityCancelled) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900, long+tall
    double const z0 = 2000.0;

    // Attached, ski held, NO left/right key: the ride line is the view-forward
    // tangent and the whole along-face gravity is cancelled, so it glides
    // straight ahead along the wall at a steady altitude (the new press-to-attach
    // ride -- not the old omni free-slide that fell under gravity).
    PlayerState a = wallRider(12000.0);
    PlayerInputState in;
    in.ski_key_held = true;
    in.view_yaw = k_yaw_plus_y;  // heading forward along +y
    for (int t = 0; t < 40; ++t) {
        in.timestamp = a.timestamp;
        a = step(a, in, map, LightSuit{}, freeHeading());
    }
    ASSERT_TRUE(a.structure_supported);
    EXPECT_NEAR(asMm(a.position.z), z0, 120.0);  // held its line, no free fall
}

TEST(StepStructureSupportTest, RightKeyAnglesDownTheFaceAndAccelerates) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));
    double const z0 = 2000.0;

    // Attached, ski + right key: the ride line angles 45 deg DOWN the face, so
    // the along-line gravity accelerates it -- it descends and gains speed.
    PlayerState a = wallRider(9000.0);
    PlayerInputState in;
    in.ski_key_held = true;
    in.move_right = true;
    in.view_yaw = k_yaw_plus_y;

    double const speed0 = magnitude(Vec3<Speed>{a.velocity}).numerical_value_in(mm / s);
    for (int t = 0; t < 20; ++t) {
        in.timestamp = a.timestamp;
        a = step(a, in, map, LightSuit{}, freeHeading());
    }
    ASSERT_TRUE(a.structure_supported);
    EXPECT_LT(asMm(a.position.z), z0 - 150.0);  // descended the down-angled line
    double const speed1 = magnitude(Vec3<Speed>{a.velocity}).numerical_value_in(mm / s);
    EXPECT_GT(speed1, speed0);  // gravity accelerated it along the line
}

// No artificial wall-specific drag: decay comes only from the suit's normal
// (quadratic) air drag, same as any other ski surface -- a wall-run at speed
// can legitimately last a while, it just never gains speed while gripping.
// Starting close to the detach threshold keeps the natural decay's real-time
// cost small enough for a fast, deterministic unit test.
TEST(StepStructureSupportTest, WallGrindBleedsSpeedAndDetaches) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));

    double const start_vy = 5300.0;  // just above the 5 m/s detach speed
    PlayerState a = wallRider(start_vy);
    PlayerInputState fwd;
    fwd.ski_key_held = true;
    fwd.move_forward = true;
    fwd.view_yaw = k_yaw_plus_y;

    double prev_vy = start_vy;
    bool detached = false;
    for (int t = 0; t < 1200; ++t) {
        fwd.timestamp = a.timestamp;
        a = step(a, fwd, map, LightSuit{}, freeHeading());
        double const vy = a.velocity.y.numerical_value_in(mm / s);
        if (a.structure_supported) {
            EXPECT_LE(vy, prev_vy + 1.0);  // never gains speed while gripping
        } else {
            detached = true;
            break;
        }
        prev_vy = vy;
    }
    EXPECT_TRUE(detached);  // bled below detach speed and peeled off
}

// A fresh grab (not yet attached) needs the ski key AND tangential speed past
// k_ski_min_speed AND the angle gate -- you cannot grab a wall from a crawl.
TEST(StepStructureSupportTest, FreshGrabNeedsMinSpeedThroughStep) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900
    PlayerInputState in;
    in.ski_key_held = true;
    in.view_yaw = k_yaw_plus_y;

    // Too slow along the wall (well below k_ski_min_speed): no grab.
    PlayerState slow = lightAgentAt(1650.0, 0.0);
    slow.position.z = 2000 * mm;
    slow.velocity = Vec3<ExactSpeed>{0 * (mm / s), 3000 * (mm / s), 0 * (mm / s)};
    in.timestamp = slow.timestamp;
    slow = step(slow, in, map, LightSuit{}, freeHeading());
    EXPECT_FALSE(slow.structure_supported);

    // Fast enough (>= k_ski_min_speed) and the face is within 90 deg of vertical:
    // the wall grips this same tick.
    PlayerState fast = lightAgentAt(1650.0, 0.0);
    fast.position.z = 2000 * mm;
    fast.velocity = Vec3<ExactSpeed>{0 * (mm / s), 12000 * (mm / s), 0 * (mm / s)};
    in.timestamp = fast.timestamp;
    fast = step(fast, in, map, LightSuit{}, freeHeading());
    EXPECT_TRUE(fast.structure_supported);
}

// Releasing the ski key detaches the same tick -- no lingering attached state --
// and the body drops into gravity.
TEST(StepStructureSupportTest, ReleasingSkiDetachesSameTickAndFalls) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));
    PlayerState a = wallRider(12000.0);

    PlayerInputState hold;
    hold.ski_key_held = true;
    hold.view_yaw = k_yaw_plus_y;
    for (int t = 0; t < 5; ++t) {
        hold.timestamp = a.timestamp;
        a = step(a, hold, map, LightSuit{}, freeHeading());
    }
    ASSERT_TRUE(a.structure_supported);  // riding the wall
    double const z_before = asMm(a.position.z);

    // Release ski (key up): the attach latch clears on this very tick.
    PlayerInputState release;
    release.view_yaw = k_yaw_plus_y;  // ski_key_held stays false
    release.timestamp = a.timestamp;
    a = step(a, release, map, LightSuit{}, freeHeading());
    EXPECT_FALSE(a.structure_supported);  // detached immediately, not next-next tick

    for (int t = 0; t < 15; ++t) {
        release.timestamp = a.timestamp;
        a = step(a, release, map, LightSuit{}, freeHeading());
    }
    EXPECT_LT(asMm(a.position.z), z_before);  // fell once released
}

// --- Jetting while attached: thrust and "down" are re-expressed in the face's
// frame. Forward is the held direction projected onto the tangent plane, the ski
// key becomes "into the face" and jump "off the face"; gravity is fully
// cancelled while this thrust governs motion. Gated strictly on attachment --
// open-air jetting is the unchanged world-space vectoring. ---

namespace {

// A wall-rider carrying enough +y speed to hold the ski attach, plus jet energy.
PlayerState jettingWallRider(double vy_mm_s) {
    PlayerState a = wallRider(vy_mm_s);
    a.energy = LightSuit::energyMax();
    return a;
}

}  // namespace

TEST(JettingWallRideTest, ThrustSplitsForwardAndIntoFace) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900
    PlayerState a = jettingWallRider(12000.0);                       // 12 m/s along +y

    PlayerInputState in;
    in.jet_modifier_held = true;
    in.ski_key_held = true;  // dir_z = -1 => thrust into the face (-normal0)
    in.move_forward = true;  // forward, projected onto the face's tangent plane
    in.view_yaw = k_yaw_plus_y;
    PlayerState const out = step(a, in, map, LightSuit{}, freeHeading());

    ASSERT_TRUE(out.jetting);
    // Flat wall, normal0 == (-1,0,0): -normal0 == +x (into the face), the
    // +y-heading tangent-forward == +y. Unit tangent + unit into-face normalize
    // to a 1/sqrt(2) share each of full thrust.
    double const thrust = LightSuit::thrustAccel().numerical_value_in(mm / (s * s));
    double const half = thrust / std::sqrt(2.0);
    EXPECT_NEAR(out.debug.thrust_accel.x, half, 1.0);  // into the face
    EXPECT_NEAR(out.debug.thrust_accel.y, half, 1.0);  // forward along the face
    EXPECT_NEAR(out.debug.thrust_accel.z, 0.0, 1e-6);
}

TEST(JettingWallRideTest, GravityFullyCancelledWhileThrusting) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));
    PlayerState a = jettingWallRider(12000.0);

    PlayerInputState in;
    in.jet_modifier_held = true;
    in.ski_key_held = true;
    in.move_forward = true;
    in.view_yaw = k_yaw_plus_y;
    PlayerState const out = step(a, in, map, LightSuit{}, freeHeading());

    // Full gravity still shows in the debug gravity field (jetting never rests),
    // but the NET accel carries none of it: thrust replaces it. Velocity is
    // horizontal (+y), so air drag has ~no z -- net z is ~0, not free fall.
    EXPECT_NEAR(out.debug.gravity_accel.z, -k_gravity.numerical_value_in(mm / (s * s)), 1e-6);
    EXPECT_NEAR(out.debug.net_accel.z, 0.0, 1.0);
}

TEST(JettingWallRideTest, ForwardSkiJetStaysStuckAndAccelerates) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));
    PlayerState a = jettingWallRider(8000.0);
    double const vy0 = a.velocity.y.numerical_value_in(mm / s);

    PlayerInputState in;
    in.jet_modifier_held = true;
    in.ski_key_held = true;
    in.move_forward = true;
    in.view_yaw = k_yaw_plus_y;
    for (int t = 0; t < 30; ++t) {
        in.timestamp = a.timestamp;
        a = step(a, in, map, LightSuit{}, freeHeading());
        ASSERT_TRUE(a.structure_supported) << "detached at tick " << t;
    }
    EXPECT_LT(asMm(a.position.x), 1900.0);                    // never pushed through the face
    EXPECT_GT(asMm(a.position.x), 1000.0);                    // nor flung away from it
    EXPECT_GT(a.velocity.y.numerical_value_in(mm / s), vy0);  // accelerated along the wall
}

TEST(JettingWallRideTest, NoAttachmentUsesWorldSpaceVectoringUnchanged) {
    GameMap const map = flatMap();  // no structures => never attached
    PlayerState a = lightAgentAt(0.0, 0.0);
    a.position.z = 5000 * mm;  // airborne
    a.energy = LightSuit::energyMax();

    PlayerInputState in;
    in.jet_modifier_held = true;
    in.ski_key_held = true;  // dir_z = -1 is world -z here, not "into a face"
    in.move_forward = true;
    in.view_yaw = k_yaw_plus_y;  // heading +y
    PlayerState const out = step(a, in, map, LightSuit{}, freeHeading());

    ASSERT_TRUE(out.jetting);
    ASSERT_FALSE(out.structure_supported);
    // Unchanged world-space formula: normalize((walk.x, walk.y, dir_z)) * thrust
    // = normalize((0, 1, -1)) * thrust.
    double const thrust = LightSuit::thrustAccel().numerical_value_in(mm / (s * s));
    double const c = thrust / std::sqrt(2.0);
    EXPECT_NEAR(out.debug.thrust_accel.x, 0.0, 1e-6);
    EXPECT_NEAR(out.debug.thrust_accel.y, c, 1.0);
    EXPECT_NEAR(out.debug.thrust_accel.z, -c, 1.0);
    // Off-surface, gravity is NOT cancelled: net z carries free fall + thrust.
    EXPECT_LT(out.debug.net_accel.z, -1000.0);
}

TEST(NearestStructureSurfaceTest, FindsSideFaceNormalAndDistance) {
    // A single box; a point 500mm off its +x face (face at x=1000).
    std::vector<StructurePrimitive> const structures = {box(0, 0, 0, 1000, 1000, 1000)};
    NearestSurface const near = nearestStructureSurface(structures, pos(1500, 0, 0), 40000.0 * mm);
    ASSERT_TRUE(near.found);
    EXPECT_NEAR(near.normal.x, 1.0, 1e-9);  // outward, toward the query point
    EXPECT_NEAR(asMm(near.distance), 500.0, 1e-6);
    EXPECT_NEAR(asMm(near.point.x), 1000.0, 1e-6);  // on the face
}

TEST(NearestStructureSurfaceTest, PicksTheNearestOfSeveral) {
    std::vector<StructurePrimitive> const structures = {box(0, 0, 0, 1000, 1000, 1000),
                                                        box(6000, 0, 0, 1000, 1000, 1000)};
    // At x=3000: 2000mm from the first box's +x face (x=1000), 2000mm from the
    // second box's -x face (x=5000) -- a tie broken by map order (first wins),
    // its outward normal pointing +x toward the query point.
    NearestSurface const near = nearestStructureSurface(structures, pos(3000, 0, 0), 40000.0 * mm);
    ASSERT_TRUE(near.found);
    EXPECT_NEAR(near.normal.x, 1.0, 1e-9);
    EXPECT_NEAR(asMm(near.distance), 2000.0, 1e-6);
}

TEST(NearestStructureSurfaceTest, OutOfRangeReportsNotFound) {
    std::vector<StructurePrimitive> const structures = {box(0, 0, 0, 1000, 1000, 1000)};
    // Face at x=1000; a 5m query point with only a 2m range never reaches it.
    NearestSurface const near = nearestStructureSurface(structures, pos(6000, 0, 0), 2000.0 * mm);
    EXPECT_FALSE(near.found);
}

TEST(NearestStructureSurfaceTest, RoofTopNormalPassesTheFreshAttachAngleGate) {
    // A point above a box's top face (z=1000): the outward normal is +z, so it
    // clears the fresh-attach angle gate (normal.z >= -k_attach_overhang_slack);
    // a ceiling underside (normal -z) would fail it.
    std::vector<StructurePrimitive> const structures = {box(0, 0, 0, 1000, 1000, 1000)};
    NearestSurface const near = nearestStructureSurface(structures, pos(0, 0, 1400), 40000.0 * mm);
    ASSERT_TRUE(near.found);
    EXPECT_NEAR(near.normal.z, 1.0, 1e-9);
    EXPECT_GE(near.normal.z, -k_attach_overhang_slack);
    EXPECT_NEAR(asMm(near.distance), 400.0, 1e-6);
}

}  // namespace fpsz
