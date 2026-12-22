/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/surface_contact.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/structure_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/structure_sphere.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

// The tick a direct step() call below produces; these calls do not depend on the world clock.
constexpr TickPoint k_step_now = tickFromNanos(k_physics_tick_ns);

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
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.body.position =
        Vec3Point<ExactLength>{static_cast<std::int64_t>(std::llround(x_mm)) * mm, 0 * mm, 0 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.velocity = Vec3<ExactSpeed>{
        static_cast<std::int64_t>(std::llround(vx_mm_s)) * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    state.live.vitals.energy = 0;  // no jets/energy, keep it a pure ground-walker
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

TEST(QueryStructureContactsTest, ReachesTheOverhangOfANegativeInsetTaperedBox) {
    // The +x side leans out 2000 mm over its height: at z = 900 it stands at x = 2900, far beyond
    // the box's half extents. A sphere 100 mm out from it there must still touch it.
    StructurePrimitive overhang = box(0, 0, 0, 1000, 1000, 1000);
    overhang.top_inset_pos_x_mm = -2000.0;
    std::vector<StructurePrimitive> const structures = {overhang};
    Vec3<Length> const c = pos(3000, 0, 900);
    std::vector<SurfaceContact> const contacts =
        queryStructureContacts(structures, c, c, 300.0 * mm);
    ASSERT_EQ(contacts.size(), 1u);
    EXPECT_GT(contacts[0].normal.x, 0.0);
    EXPECT_GT(asMm(contacts[0].penetration), 0.0);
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

// SurfaceContact::solid_index is the element's index in the `solids` span the
// query was given -- distinct from structure order (map order), which
// ContactsFollowMapOrder above already pins.
TEST(QueryStructureContactsTest, SolidIndexNamesTheTouchedElementWhenOnlyOneOverlaps) {
    // Two boxes in the span; the body only overlaps the SECOND one.
    std::vector<StructurePrimitive> const solids = {box(-100000, 0, 0, 1000, 1000, 1000),
                                                    box(0, 0, 0, 1000, 1000, 1000)};
    Vec3<Length> const c = pos(1200, 0, 0);  // clear of solids[0], overlapping solids[1]
    std::vector<SurfaceContact> const contacts = queryStructureContacts(solids, c, c, 300.0 * mm);
    ASSERT_EQ(contacts.size(), 1u);
    EXPECT_EQ(contacts[0].solid_index, 1u);
}

TEST(QueryStructureContactsTest, SolidIndexIsAscendingWhenBothOverlap) {
    std::vector<StructurePrimitive> const solids = {box(-1100, 0, 0, 1000, 1000, 1000),
                                                    box(1100, 0, 0, 1000, 1000, 1000)};
    Vec3<Length> const c = pos(0, 0, 0);  // between the boxes, overlapping both
    std::vector<SurfaceContact> const contacts = queryStructureContacts(solids, c, c, 300.0 * mm);
    ASSERT_EQ(contacts.size(), 2u);
    EXPECT_EQ(contacts[0].solid_index, 0u);
    EXPECT_EQ(contacts[1].solid_index, 1u);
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

TEST(SweptStructureContactsTest, ASkippedSolidIsNeverTestedNorReturned) {
    std::vector<StructurePrimitive> const structures = {box(2000, 0, 0, 100, 1000, 1000)};
    std::vector<std::size_t> const skipped = {0};
    double hit_t = -1.0;
    std::vector<SurfaceContact> const contacts =
        sweptStructureContacts(structures, pos(0, 0, 0), pos(0, 0, 0), pos(4000, 0, 0),
                               pos(4000, 0, 0), 100.0 * mm, &hit_t, skipped);
    EXPECT_TRUE(contacts.empty());
    EXPECT_EQ(-1.0, hit_t);
}

TEST(SweptStructureContactsTest, SkippingOneSolidStillFindsTheOther) {
    std::vector<StructurePrimitive> const structures = {box(1000, 0, 0, 100, 1000, 1000),
                                                        box(3000, 0, 0, 100, 1000, 1000)};
    std::vector<std::size_t> const skipped = {0};
    double hit_t = -1.0;
    std::vector<SurfaceContact> const contacts =
        sweptStructureContacts(structures, pos(0, 0, 0), pos(0, 0, 0), pos(4000, 0, 0),
                               pos(4000, 0, 0), 100.0 * mm, &hit_t, skipped);
    ASSERT_FALSE(contacts.empty());
    for (SurfaceContact const& c : contacts) EXPECT_EQ(1u, c.solid_index);
    EXPECT_GT(hit_t, 0.5);
    EXPECT_LT(hit_t, 1.0);
}

TEST(StepStructureTest, WalkingIntoABoxStopsAtItsFace) {
    GameMap map = flatMap();
    // Box resting on the ground ahead: near (-x) face at x=4000.
    map.structures.push_back(box(5000, 0, 1000, 1000, 1000, 1000));

    PlayerState agent = lightAgentAt(0.0, 0.0);
    agent.live.vitals.energy = 1000;
    PlayerInputState input;
    input.controls.move_right = true;  // clamped default slice is +x
    for (int t = 0; t < 300; ++t) {
        agent = step(agent, input, k_step_now, map).state;
    }
    // Never penetrated the near face (a 300mm capsule stops ~300mm short).
    EXPECT_LT(asMm(agent.live.body.position.x), 4000.0);
    EXPECT_GT(asMm(agent.live.body.position.x), 3000.0);  // did move up against it
}

// The trailing-`solids` overload of step() resolves push-out/support against
// `solids` instead of `map.structures` -- a solid that exists only in
// `solids` (never added to the map) must still block exactly like a map
// structure would.
TEST(StepSolidsOverloadTest, BlocksOnASolidThatIsNotInMapStructures) {
    GameMap const map = flatMap();  // deliberately no map.structures entries
    std::vector<StructurePrimitive> const solids = {
        box(5000, 0, 1000, 1000, 1000, 1000)};  // near (-x) face at x=4000

    PlayerState agent = lightAgentAt(0.0, 0.0);
    agent.live.vitals.energy = 1000;
    PlayerInputState input;
    input.controls.move_right = true;
    for (int t = 0; t < 300; ++t) {
        agent = step(agent, input, k_step_now, map, MovementConstraint{}, solids).state;
    }
    EXPECT_LT(asMm(agent.live.body.position.x), 4000.0);
    EXPECT_GT(asMm(agent.live.body.position.x), 3000.0);
}

// \detail: "The five-argument form forwards to this one with
// `map.structures`, so a solids-empty session is byte-identical to before
// deployables existed." -- stepping the SAME map/box through both forms must
// give identical trajectories tick for tick.
TEST(StepSolidsOverloadTest, FiveArgFormMatchesSixArgFormForwardingMapStructures) {
    GameMap map = flatMap();
    map.structures.push_back(box(5000, 0, 1000, 1000, 1000, 1000));

    PlayerState five_arg = lightAgentAt(0.0, 0.0);
    five_arg.live.vitals.energy = 1000;
    PlayerState six_arg = five_arg;
    PlayerInputState input;
    input.controls.move_right = true;
    for (int t = 0; t < 200; ++t) {
        five_arg = step(five_arg, input, k_step_now, map).state;
        six_arg = step(six_arg, input, k_step_now, map, MovementConstraint{}, map.structures).state;
        ASSERT_EQ(asMm(five_arg.live.body.position.x), asMm(six_arg.live.body.position.x))
            << "tick " << t;
        ASSERT_EQ(asMm(five_arg.live.body.position.z), asMm(six_arg.live.body.position.z))
            << "tick " << t;
    }
}

TEST(StepStructureTest, SkiSpeedDoesNotTunnelAThinWall) {
    GameMap map = flatMap();
    // A 0.4m-thick wall (x in [4800, 5200]); the agent starts just short of it
    // moving at 200 m/s -- a single tick would carry its center clean past a
    // naive end-of-tick overlap test.
    map.structures.push_back(box(5000, 0, 1000, 200, 1000, 1000));

    PlayerState agent = lightAgentAt(4000.0, 200000.0);
    agent = step(agent, PlayerInputState{}, k_step_now, map).state;
    EXPECT_LT(asMm(agent.live.body.position.x), 4800.0);  // stopped on the near side, not through
}

namespace {

// Drops a light agent onto the top of `box_top_z`-topped box and lets it settle
// to a resting contact (the state where the swept query reports hit_t == 0).
PlayerState agentRestingOnBoxTop(GameMap const& map, double box_top_z) {
    PlayerState agent = lightAgentAt(0.0, 0.0);
    agent.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    agent.live.body.position.z =
        static_cast<std::int64_t>(std::llround(box_top_z + 100.0)) * mm;  // a hair above the top
    PlayerInputState input;
    for (int t = 0; t < 120; ++t) {
        agent = step(agent, input, k_step_now, map).state;
    }
    return agent;
}

}  // namespace

TEST(StepStructureRestingTest, JetsFreeAnAgentRestingOnABoxTop) {
    GameMap map = flatMap();
    map.structures.push_back(box(0, 0, 500, 1000, 1000, 500));  // top at z=1000
    PlayerState agent = agentRestingOnBoxTop(map, 1000.0);
    ASSERT_NEAR(asMm(agent.live.body.position.z), 1000.0, 50.0);  // actually resting on the top

    double const z_at_rest = asMm(agent.live.body.position.z);
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.thrust_z = 1;  // "up": jets vertically
    for (int t = 0; t < 25; ++t) {
        agent = step(agent, input, k_step_now, map).state;
    }
    EXPECT_GT(asMm(agent.live.body.position.z), z_at_rest + 150.0);  // rose off the top
    EXPECT_GT(static_cast<double>(agent.live.body.velocity.z.numerical_value_in(mm / s)),
              0.0);  // still +z
}

TEST(StepStructureRestingTest, LateralVelocityCarriesAnAgentOffABoxTop) {
    GameMap map = flatMap();
    map.structures.push_back(box(0, 0, 500, 1000, 1000, 500));  // top at z=1000, +x edge at 1000
    PlayerState agent = agentRestingOnBoxTop(map, 1000.0);
    ASSERT_NEAR(asMm(agent.live.body.position.z), 1000.0, 50.0);

    // An explosion-like lateral kick along the slice: the resting box-top
    // contact must not freeze it -- it slides across and off the +x edge. The
    // box top is now walkable support (Phase 2), so real ground friction opposes
    // the slide; the kick clears the 1m roof anyway.
    agent.live.body.velocity.x = std::int64_t{20000} * (mm / s);
    PlayerInputState input;
    for (int t = 0; t < 60; ++t) {
        agent = step(agent, input, k_step_now, map).state;
    }
    EXPECT_GT(asMm(agent.live.body.position.x), 1000.0);  // left the box footprint entirely
}

TEST(StepStructureRestingTest, AgentJetsUpAWallItIsRestingAgainst) {
    GameMap map = flatMap();
    map.structures.push_back(box(5000, 0, 1000, 1000, 1000, 1000));  // -x face at x=4000

    // Walk into the wall until it rests against the face (grounded, overlapping
    // at tick start), then jet up while still pressing into it.
    PlayerState agent = lightAgentAt(0.0, 0.0);
    agent.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    PlayerInputState walk;
    walk.controls.move_right = true;
    for (int t = 0; t < 200; ++t) {
        agent = step(agent, walk, k_step_now, map).state;
    }
    ASSERT_LT(asMm(agent.live.body.position.x), 4000.0);  // stopped at the face
    ASSERT_GT(asMm(agent.live.body.position.x), 3000.0);
    double const z_at_rest = asMm(agent.live.body.position.z);

    PlayerInputState jet;
    jet.controls.move_right = true;  // keep pressing into the wall
    jet.controls.jet_held = true;
    jet.controls.thrust_z = 1;  // + up
    for (int t = 0; t < 45; ++t) {
        agent = step(agent, jet, k_step_now, map).state;
    }
    EXPECT_GT(asMm(agent.live.body.position.z), z_at_rest + 150.0);  // slid up the wall face
    EXPECT_LT(asMm(agent.live.body.position.x), 4000.0);             // never tunnelled through it
    EXPECT_GT(static_cast<double>(agent.live.body.velocity.z.numerical_value_in(mm / s)), 0.0);
}

// --- Walking-support classification + its feed into step() ---

TEST(ClassifyStructureSupportTest, RoofSupportsOnlyInTrueContact) {
    std::vector<StructurePrimitive> const s = {box(0, 0, 0, 1000, 1000, 1000)};  // top at z=1000
    // Sphere resting on the top (1mm penetration): walkable support, normal +z.
    Vec3<Length> const on_top = pos(0, 0, 1299);
    StructureSupport const rest = classifyStructureSupport(s, on_top, on_top, 300.0 * mm);
    EXPECT_TRUE(rest.supported);
    EXPECT_NEAR(rest.normal.z, 1.0, 1e-6);
    EXPECT_NEAR(rest.height_mm, 1000.0, 1e-6);

    // The same sphere hovering 50mm above the roof is NOT grounded -- walk
    // support demands terrain-tight contact, so gravity never cancels midair.
    Vec3<Length> const above = pos(0, 0, 1350);
    EXPECT_FALSE(classifyStructureSupport(s, above, above, 300.0 * mm).supported);
}

// --- The fresh-grab rule gates only the ski band's FRESH attach; a continued
// ride and walking support both ignore velocity entirely. ---

TEST(StepStructureSupportTest, StandsAndWalksOnARoof) {
    GameMap map = flatMap();
    map.structures.push_back(box(0, 0, 500, 20000, 20000, 500));  // wide roof, top at z=1000
    PlayerState agent = agentRestingOnBoxTop(map, 1000.0);
    ASSERT_NEAR(asMm(agent.live.body.position.z), 1000.0, 50.0);
    ASSERT_TRUE(agent.live.body.grounded);

    // Stand still: the roof support cancels gravity, so it neither sinks nor
    // drifts (terrain-tight, no midair float).
    double const z_stand = asMm(agent.live.body.position.z);
    double const x_start = asMm(agent.live.body.position.x);
    PlayerInputState idle;
    for (int t = 0; t < 60; ++t) {
        agent = step(agent, idle, k_step_now, map).state;
    }
    EXPECT_NEAR(asMm(agent.live.body.position.z), z_stand, 30.0);
    EXPECT_TRUE(agent.live.body.grounded);

    // Walk +x: the roof drives walking just like terrain and stays underfoot.
    PlayerInputState walk;
    walk.controls.move_right = true;
    bool supported = false;
    for (int t = 0; t < 80; ++t) {
        AgentStep const stepped = step(agent, walk, k_step_now, map);
        agent = stepped.state;
        supported = stepped.presentation.structure_supported;
    }
    EXPECT_GT(asMm(agent.live.body.position.x), x_start + 500.0);  // walked across the roof
    EXPECT_NEAR(asMm(agent.live.body.position.z), 1000.0, 60.0);   // still on top, not fallen
    EXPECT_TRUE(supported);
}

namespace {

// A concave closed pipe centred at the origin: ride surface (inner shell) at
// `radius`, outer shell `thickness` further out. Both shells are solid support.
StructurePrimitive concaveFullPipe(double radius, double thickness) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = radius;
    s.sweep_rad = 2.0 * std::numbers::pi;
    s.length_mm = 4000.0;
    s.thickness_mm = thickness;
    s.arc_concave = true;
    return s;
}

}  // namespace

TEST(ClassifyStructureSupportTest, OuterShellTopSupportsWalking) {
    // Standing on the TOP of a concave pipe's outer shell (at radius+thickness)
    // is walk-support: with the ride-side gate gone, the outer shell is ground.
    std::vector<StructurePrimitive> const s = {concaveFullPipe(3000.0, 300.0)};
    Vec3<Length> const on_top = pos(0, 0, 3599);  // resting on the 3300 outer top
    StructureSupport const rest = classifyStructureSupport(s, on_top, on_top, 300.0 * mm);
    EXPECT_TRUE(rest.supported);
    EXPECT_NEAR(rest.normal.z, 1.0, 1e-6);
    EXPECT_NEAR(rest.height_mm, 3300.0, 1e-6);
}

// --- Frustum and sphere support ---

StructurePrimitive standingFrustum(double bottom, double top, double half_h) {
    StructurePrimitive f;
    f.kind = StructureKind::k_frustum;
    f.center_z_mm = half_h;  // base on z = 0
    f.half_z_mm = half_h;
    f.radius_mm = bottom;
    f.top_radius_mm = top;
    return f;
}

TEST(ClassifyStructureSupportTest, FrustumTopSupportsWalkingWithUpNormal) {
    std::vector<StructurePrimitive> const s = {standingFrustum(2000.0, 1000.0, 1000.0)};
    Vec3<Length> const on_top = pos(300, -200, 2299);  // 1 mm into the top disc
    StructureSupport const rest = classifyStructureSupport(s, on_top, on_top, 300.0 * mm);
    EXPECT_TRUE(rest.supported);
    EXPECT_NEAR(rest.normal.z, 1.0, 1e-6);
    EXPECT_NEAR(rest.height_mm, 2000.0, 1e-6);
}

// --- The broad-phase reject must not drop a support the inflated contact would find ---

namespace {

StructurePrimitive poleSphere() {
    StructurePrimitive sp;
    sp.kind = StructureKind::k_sphere;
    sp.center_z_mm = 3000.0;
    sp.radius_mm = 3000.0;  // pole at z = 6000
    return sp;
}

// The centre of a 300 mm sphere-capsule whose feet sit `gap_mm` above the pole.
Vec3<Length> abovePole(double gap_mm) { return pos(0, 0, 6000.0 + gap_mm + 300.0); }

}  // namespace

TEST(ClassifyStructureSupportTest, SpherePoleSupportsJustInsideTheGroundEpsilon) {
    std::vector<StructurePrimitive> const s = {poleSphere()};
    Vec3<Length> const c = abovePole(k_ground_epsilon_mm - 1.0);
    StructureSupport const rest = classifyStructureSupport(s, c, c, 300.0 * mm);
    EXPECT_TRUE(rest.supported);
    EXPECT_NEAR(rest.normal.x, 0.0, 1e-6);
    EXPECT_NEAR(rest.normal.y, 0.0, 1e-6);
    EXPECT_NEAR(rest.normal.z, 1.0, 1e-6);
}

TEST(ClassifyStructureSupportTest, SpherePoleDoesNotSupportJustBeyondTheGroundEpsilon) {
    std::vector<StructurePrimitive> const s = {poleSphere()};
    Vec3<Length> const c = abovePole(k_ground_epsilon_mm + 1.0);
    EXPECT_FALSE(classifyStructureSupport(s, c, c, 300.0 * mm).supported);
}

TEST(ClassifyStructureSupportTest, FarSolidListedFirstDoesNotHideTheSupportingBox) {
    StructurePrimitive const roof = box(0, 0, 0, 1000, 1000, 1000);  // top at z=1000
    StructurePrimitive const far = box(50000, 50000, 0, 1000, 1000, 1000);
    Vec3<Length> const on_top = pos(0, 0, 1299);
    std::vector<StructurePrimitive> const alone = {roof};
    std::vector<StructurePrimitive> const both = {far, roof};
    StructureSupport const ref = classifyStructureSupport(alone, on_top, on_top, 300.0 * mm);
    StructureSupport const got = classifyStructureSupport(both, on_top, on_top, 300.0 * mm);
    ASSERT_TRUE(ref.supported);
    EXPECT_TRUE(got.supported);
    EXPECT_DOUBLE_EQ(got.height_mm, ref.height_mm);
    EXPECT_DOUBLE_EQ(got.normal.z, ref.normal.z);
}

TEST(ClassifyStructureSupportTest, TwoIdenticalBoxesReportTheSingleBoxResult) {
    StructurePrimitive const roof = box(0, 0, 0, 1000, 1000, 1000);
    Vec3<Length> const on_top = pos(100, -50, 1299);
    std::vector<StructurePrimitive> const one = {roof};
    std::vector<StructurePrimitive> const two = {roof, roof};
    StructureSupport const ref = classifyStructureSupport(one, on_top, on_top, 300.0 * mm);
    StructureSupport const got = classifyStructureSupport(two, on_top, on_top, 300.0 * mm);
    ASSERT_TRUE(ref.supported);
    EXPECT_EQ(got.supported, ref.supported);
    EXPECT_DOUBLE_EQ(got.height_mm, ref.height_mm);
    EXPECT_DOUBLE_EQ(got.normal.x, ref.normal.x);
    EXPECT_DOUBLE_EQ(got.normal.y, ref.normal.y);
    EXPECT_DOUBLE_EQ(got.normal.z, ref.normal.z);
}

TEST(ClassifyStructureSupportTest, EmptySpanIsNotSupported) {
    std::span<StructurePrimitive const> const none{};
    Vec3<Length> const c = pos(0, 0, 300);
    StructureSupport const r = classifyStructureSupport(none, c, c, 300.0 * mm);
    EXPECT_FALSE(r.supported);
    EXPECT_DOUBLE_EQ(r.normal.z, 1.0);
}

namespace {

constexpr std::uint16_t k_yaw_plus_y = 16384;  // quarter turn: heading +y

}  // namespace

TEST(JettingWallRideTest, NoAttachmentUsesWorldSpaceVectoringUnchanged) {
    GameMap const map = flatMap();  // no structures => never attached
    PlayerState a = lightAgentAt(0.0, 0.0);
    a.live.body.position.z = 5000 * mm;  // airborne
    a.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;

    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.thrust_z = -1;  // world -z here, not "into a face"
    in.controls.move_forward = true;
    in.controls.view_yaw = k_yaw_plus_y;  // heading +y
    AgentStep const out_step = step(a, in, k_step_now, map, freeHeading());
    PlayerState const out = out_step.state;

    ASSERT_TRUE(out.live.body.jetting);
    ASSERT_FALSE(out_step.presentation.structure_supported);
    // Unchanged world-space formula: normalize((walk.x, walk.y, dir_z)) * thrust
    // = normalize((0, 1, -1)) * thrust.
    double const thrust = thrustAccel(suit::SuitType::k_light).numerical_value_in(mm / (s * s));
    double const c = thrust / std::sqrt(2.0);
    EXPECT_NEAR(out_step.debug.thrust_accel.x, 0.0, 1e-6);
    EXPECT_NEAR(out_step.debug.thrust_accel.y, c, 1.0);
    EXPECT_NEAR(out_step.debug.thrust_accel.z, -c, 1.0);
    // Off-surface, gravity is NOT cancelled: net z carries free fall + thrust.
    EXPECT_LT(out_step.debug.net_accel.z, -1000.0);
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
    // clears the fresh-attach angle gate (normal.z >= -k_ski_overhang_slack);
    // a ceiling underside (normal -z) would fail it.
    std::vector<StructurePrimitive> const structures = {box(0, 0, 0, 1000, 1000, 1000)};
    NearestSurface const near = nearestStructureSurface(structures, pos(0, 0, 1400), 40000.0 * mm);
    ASSERT_TRUE(near.found);
    EXPECT_NEAR(near.normal.z, 1.0, 1e-9);
    EXPECT_GE(near.normal.z, -k_ski_overhang_slack);
    EXPECT_NEAR(asMm(near.distance), 400.0, 1e-6);
}

// --- The structure grid: equal results with and without it on a loaded map ---

namespace {

// katabatic_t2 as loadMap builds it (with its structure grid), the index of its highest plain box
// (the base roof) and three deployable-like extras on that roof: a box, a sphere and a frustum.
struct GriddedMap {
    GameMap map;
    std::size_t roof = 0;
    std::vector<StructurePrimitive> extras;
    // map.structures followed by extras, as one plain vector (no grid).
    std::vector<StructurePrimitive> plain;
};

GriddedMap const& griddedMap() {
    static GriddedMap const k_loaded = [] {
        GriddedMap g;
        g.map = loadMap("maps/katabatic_t2.map.ubd");
        std::optional<std::size_t> const roof = testing::highestPlainBox(g.map);
        EXPECT_TRUE(roof.has_value());
        g.roof = roof.value_or(0);
        StructurePrimitive const& r = g.map.structures[g.roof];
        double const top = r.center_z_mm + r.half_z_mm;
        StructurePrimitive const crate =
            box(r.center_x_mm, r.center_y_mm, top + 500.0, 500, 500, 500);
        StructurePrimitive ball;
        ball.kind = StructureKind::k_sphere;
        ball.center_x_mm = r.center_x_mm + r.half_x_mm / 2.0;
        ball.center_y_mm = r.center_y_mm;
        ball.center_z_mm = top + 400.0;
        ball.radius_mm = 400.0;
        StructurePrimitive cone;
        cone.kind = StructureKind::k_frustum;
        cone.center_x_mm = r.center_x_mm - r.half_x_mm / 2.0;
        cone.center_y_mm = r.center_y_mm;
        cone.center_z_mm = top + 600.0;
        cone.half_z_mm = 600.0;
        cone.radius_mm = 500.0;
        cone.top_radius_mm = 200.0;
        g.extras = {crate, ball, cone};
        g.plain = g.map.structures;
        g.plain.insert(g.plain.end(), g.extras.begin(), g.extras.end());
        return g;
    }();
    return k_loaded;
}

void expectSameContacts(std::vector<SurfaceContact> const& grid,
                        std::vector<SurfaceContact> const& plain) {
    ASSERT_EQ(grid.size(), plain.size());
    for (std::size_t k = 0; k < grid.size(); ++k) {
        EXPECT_EQ(grid[k].solid_index, plain[k].solid_index);
        EXPECT_EQ(grid[k].normal.x, plain[k].normal.x);
        EXPECT_EQ(grid[k].normal.y, plain[k].normal.y);
        EXPECT_EQ(grid[k].normal.z, plain[k].normal.z);
        EXPECT_QUANTITY_EQ(grid[k].penetration, plain[k].penetration);
        EXPECT_QUANTITY_EQ(grid[k].point.x, plain[k].point.x);
        EXPECT_QUANTITY_EQ(grid[k].point.y, plain[k].point.y);
        EXPECT_QUANTITY_EQ(grid[k].point.z, plain[k].point.z);
    }
}

void expectSameSupport(StructureSupport const& grid, StructureSupport const& plain) {
    EXPECT_EQ(grid.supported, plain.supported);
    EXPECT_EQ(grid.normal.x, plain.normal.x);
    EXPECT_EQ(grid.normal.y, plain.normal.y);
    EXPECT_EQ(grid.normal.z, plain.normal.z);
    EXPECT_EQ(grid.height_mm, plain.height_mm);
}

// Every query of the contract at one body (bottom, top, radius) against both sets; returns
// whether the body touches anything.
bool expectQueriesEqual(SolidSet grid, SolidSet plain, Vec3<Length> const& bottom,
                        Vec3<Length> const& top, Length radius) {
    std::vector<SurfaceContact> const contacts = queryStructureContacts(grid, bottom, top, radius);
    expectSameContacts(contacts, queryStructureContacts(plain, bottom, top, radius));
    expectSameSupport(classifyStructureSupport(grid, bottom, top, radius),
                      classifyStructureSupport(plain, bottom, top, radius));
    Vec3<Length> const sweep = pos(3000, -1500, -800);
    double grid_t = -1.0;
    double plain_t = -1.0;
    expectSameContacts(sweptStructureContacts(grid, bottom - sweep, top - sweep, bottom + sweep,
                                              top + sweep, radius, &grid_t),
                       sweptStructureContacts(plain, bottom - sweep, top - sweep, bottom + sweep,
                                              top + sweep, radius, &plain_t));
    EXPECT_EQ(grid_t, plain_t);
    return !contacts.empty();
}

// Upright capsules and degenerate spheres at offsets around `s`'s bounding sphere; returns how many
// of them touch something.
int expectEqualAround(GriddedMap const& g, StructurePrimitive const& s, Length radius) {
    SolidSet const grid{g.map, g.extras};
    BoundingSphere const sphere = boundingSphere(s);
    double const r = asMm(sphere.radius);
    int touching = 0;
    for (Vec3<Length> const& offset :
         {pos(0, 0, 0), pos(r, 0, 0), pos(-r, 0, 0), pos(0, r, 0), pos(0, -r, 0), pos(0, 0, r),
          pos(0.7 * r, -0.7 * r, 0.5 * r), pos(r + 300.0, 0, 0)}) {
        Vec3<Length> const bottom = sphere.center + offset;
        Vec3<Length> const top = bottom + pos(0, 0, 1800);
        SCOPED_TRACE(::testing::Message() << "at " << asMm(bottom.x) << ", " << asMm(bottom.y)
                                          << ", " << asMm(bottom.z));
        if (expectQueriesEqual(grid, g.plain, bottom, top, radius)) ++touching;
        expectQueriesEqual(grid, g.plain, bottom, bottom, radius);
    }
    return touching;
}

// The sweep as its contract defines it: queryStructureContacts at t = 0, 1/n, ..., 1 (n from
// chooseSweepSubstepCount), the first non-empty one wins.
std::vector<SurfaceContact> referenceSweep(SolidSet solids, Vec3<Length> const& bottom_start,
                                           Vec3<Length> const& top_start,
                                           Vec3<Length> const& bottom_end,
                                           Vec3<Length> const& top_end, Length radius,
                                           double* hit_t) {
    int const n = chooseSweepSubstepCount(magnitude(bottom_end - bottom_start), radius);
    for (int i = 0; i <= n; ++i) {
        double const t = n > 0 ? static_cast<double>(i) / n : 0.0;
        std::vector<SurfaceContact> contacts =
            queryStructureContacts(solids, bottom_start + (bottom_end - bottom_start) * t,
                                   top_start + (top_end - top_start) * t, radius);
        if (!contacts.empty()) {
            *hit_t = t;
            return contacts;
        }
    }
    return {};
}

}  // namespace

TEST(SweptStructureContactsTest, MatchesTheSampledQueryReferenceOnVariedSweeps) {
    GriddedMap const& g = griddedMap();
    SolidSet const grid{g.map, g.extras};
    std::uint64_t state = 0x9e3779b97f4a7c15ULL;
    auto uniform = [&state](double lo, double hi) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        return lo + (hi - lo) * static_cast<double>(state >> 11) / 9007199254740992.0;
    };
    int hits = 0;
    int misses = 0;
    for (std::size_t i = 0; i < g.plain.size(); i += 5) {
        BoundingSphere const s = boundingSphere(g.plain[i]);
        double const r = asMm(s.radius);
        // A start near the solid, a displacement from a few cm to past the sample cap, and a
        // vertical capsule axis of varied length that translates with the sweep.
        Vec3<Length> const bottom_start =
            s.center + pos(uniform(-2.0, 2.0) * r, uniform(-2.0, 2.0) * r, uniform(-1.0, 1.5) * r);
        double const reach_mm = uniform(0.0, 1.0) < 0.3 ? uniform(10, 500) : uniform(500, 12000);
        Vec3<Length> const bottom_end =
            bottom_start +
            pos(uniform(-1, 1) * reach_mm, uniform(-1, 1) * reach_mm, uniform(-1, 1) * reach_mm);
        Vec3<Length> const axis = pos(0, 0, uniform(0, 1800));
        Vec3<Length> const top_start = bottom_start + axis;
        Vec3<Length> const top_end = bottom_end + axis;
        Length const radius = uniform(20, 900) * mm;
        for (SolidSet const& solids : {grid, SolidSet{g.plain}}) {
            SCOPED_TRACE(::testing::Message()
                         << "solid " << i << " gridded " << (solids.grid() != nullptr));
            double fast_t = -1.0;
            double reference_t = -1.0;
            std::vector<SurfaceContact> const fast = sweptStructureContacts(
                solids, bottom_start, top_start, bottom_end, top_end, radius, &fast_t);
            expectSameContacts(fast, referenceSweep(solids, bottom_start, top_start, bottom_end,
                                                    top_end, radius, &reference_t));
            EXPECT_EQ(fast_t, reference_t);
            ++(fast.empty() ? misses : hits);
        }
    }
    // Not vacuous: both outcomes occur often.
    EXPECT_GT(hits, 50);
    EXPECT_GT(misses, 50);
}

TEST(StructureGridEqualityTest, ALoadedMapCarriesItsGridIntoItsSolidSet) {
    GriddedMap const& g = griddedMap();
    ASSERT_GT(g.map.structures.size(), 100u);
    SolidSet const grid{g.map, g.extras};
    EXPECT_EQ(grid.grid(), &g.map.structure_grid);
    EXPECT_EQ(grid.size(), g.plain.size());
}

TEST(StructureGridEqualityTest, ContactsSupportAndSweepsMatchTheGridlessSetAroundTheMap) {
    GriddedMap const& g = griddedMap();
    int touching = 0;
    for (double const radius_mm : {400.0, 900.0}) {
        for (std::size_t i = 0; i < g.map.structures.size(); i += 8) {
            SCOPED_TRACE(::testing::Message() << "structure " << i << " radius " << radius_mm);
            touching += expectEqualAround(g, g.map.structures[i], radius_mm * mm);
        }
    }
    // Not vacuous: many of the bodies touch something.
    EXPECT_GT(touching, 100);
}

TEST(StructureGridEqualityTest, ContactsSupportAndSweepsMatchTheGridlessSetAroundTheExtras) {
    GriddedMap const& g = griddedMap();
    int touching = 0;
    for (double const radius_mm : {400.0, 900.0}) {
        for (StructurePrimitive const& e : g.extras) {
            touching += expectEqualAround(g, e, radius_mm * mm);
        }
    }
    EXPECT_GT(touching, 0);
}

TEST(StructureGridEqualityTest, AnExtraOnTheRoofIsReportedUnderItsExtraIndex) {
    GriddedMap const& g = griddedMap();
    SolidSet const grid{g.map, g.extras};
    BoundingSphere const crate = boundingSphere(g.extras[0]);
    std::vector<SurfaceContact> const contacts =
        queryStructureContacts(grid, crate.center, crate.center, 300.0 * mm);
    bool crate_hit = false;
    for (SurfaceContact const& c : contacts) {
        crate_hit = crate_hit || c.solid_index == g.map.structures.size();
    }
    EXPECT_TRUE(crate_hit);
}

TEST(StructureGridEqualityTest, ABodySphereTouchingABoundingSphereAndOneMillimetreFartherMatch) {
    GriddedMap const& g = griddedMap();
    SolidSet const grid{g.map, g.extras};
    double const diag = 1.0 / std::sqrt(3.0);
    for (std::size_t i = 0; i < g.map.structures.size(); i += 37) {
        BoundingSphere const s = boundingSphere(g.map.structures[i]);
        for (double const radius_mm : {400.0, 900.0}) {
            for (double const extra_mm : {0.0, 1.0}) {
                // A degenerate (sphere) body whose sphere touches the solid's, then 1 mm off.
                double const d = asMm(s.radius) + radius_mm + extra_mm;
                for (Vec3<Length> const& dir :
                     {pos(d, 0, 0), pos(0, -d, 0), pos(d * diag, d * diag, d * diag)}) {
                    Vec3<Length> const p = s.center + dir;
                    SCOPED_TRACE(::testing::Message() << "structure " << i << " radius "
                                                      << radius_mm << " extra " << extra_mm);
                    expectQueriesEqual(grid, g.plain, p, p, radius_mm * mm);
                }
            }
        }
    }
}

// --- Baked maps: contacts with the map's grid and with a default grid, bit for bit ---

namespace {

template <typename T>
std::array<std::byte, sizeof(T)> bitsOf(T const& value) {
    return std::bit_cast<std::array<std::byte, sizeof(T)>>(value);
}

bool sameContactBits(std::vector<SurfaceContact> const& a, std::vector<SurfaceContact> const& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](SurfaceContact const& p, SurfaceContact const& q) {
                          return p.solid_index == q.solid_index &&
                                 bitsOf(p.normal) == bitsOf(q.normal) &&
                                 bitsOf(p.penetration) == bitsOf(q.penetration) &&
                                 bitsOf(p.point) == bitsOf(q.point);
                      });
}

class BakedMapContactsTest : public ::testing::TestWithParam<std::string> {};

}  // namespace

TEST_P(BakedMapContactsTest, TheGridChangesNoBitOfAnyContact) {
    GameMap const map = loadMap("maps/" + GetParam() + ".map.ubd");
    ASSERT_GT(map.structures.size(), 50u);
    ASSERT_TRUE(structureGridCovers(map.structure_grid, map.structures.size()));
    GameMap reference = map;
    reference.structure_grid = StructureGrid{};
    SolidSet const gridded{map};
    SolidSet const plain{reference};
    ASSERT_NE(gridded.grid(), nullptr);
    ASSERT_EQ(plain.grid(), nullptr);

    std::mt19937 rng(20u);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::uniform_int_distribution<std::size_t> pick(0, map.structures.size() - 1);
    int touching = 0;
    int clear = 0;
    int mismatches = 0;
    for (int i = 0; i < 3000; ++i) {
        // In or up to 1.5 m around a structure's bounds: an upright capsule, every third a sphere.
        StructureBounds const b = structureBounds(map.structures[pick(rng)]);
        double const margin = 1500.0;
        auto const within = [&](double lo, double hi) {
            return lo - margin + (hi - lo + 2.0 * margin) * unit(rng);
        };
        double const x = within(b.min_mm.x, b.max_mm.x);
        double const y = within(b.min_mm.y, b.max_mm.y);
        double const z = within(b.min_mm.z, b.max_mm.z);
        double const height = i % 3 == 0 ? 0.0 : 1800.0 * unit(rng);
        Vec3<Length> const bottom = pos(x, y, z);
        Vec3<Length> const top = pos(x, y, z + height);
        Length const radius = (100.0 + 800.0 * unit(rng)) * mm;
        std::vector<SurfaceContact> const got =
            queryStructureContacts(gridded, bottom, top, radius);
        std::vector<SurfaceContact> const want = queryStructureContacts(plain, bottom, top, radius);
        ++(want.empty() ? clear : touching);
        if (!sameContactBits(got, want) && ++mismatches <= 5) {
            ADD_FAILURE() << "query " << i << " at (" << x << ", " << y << ", " << z << "), height "
                          << height << ": " << got.size() << " contacts with the grid, "
                          << want.size() << " without";
        }
    }
    EXPECT_EQ(mismatches, 0);
    // Not vacuous: both outcomes occur often.
    EXPECT_GT(touching, 100);
    EXPECT_GT(clear, 100);
}

INSTANTIATE_TEST_SUITE_P(Maps, BakedMapContactsTest,
                         ::testing::Values("arx_novena_ta", "ubd_skatepark", "ubd_tutorial"),
                         [](auto const& param_info) { return param_info.param; });

}  // namespace unbound
