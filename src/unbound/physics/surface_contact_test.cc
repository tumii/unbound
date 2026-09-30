#include "src/unbound/physics/surface_contact.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"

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
    state.suit_type = suit::SuitType::k_light;
    state.body.position =
        Vec3Point<ExactLength>{static_cast<std::int64_t>(std::llround(x_mm)) * mm, 0 * mm, 0 * mm};
    state.body.prev_position = state.body.position;
    state.body.velocity = Vec3<ExactSpeed>{
        static_cast<std::int64_t>(std::llround(vx_mm_s)) * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    state.vitals.energy = 0;  // no jets/energy, keep it a pure ground-walker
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

TEST(StepStructureTest, WalkingIntoABoxStopsAtItsFace) {
    GameMap map = flatMap();
    // Box resting on the ground ahead: near (-x) face at x=4000.
    map.structures.push_back(box(5000, 0, 1000, 1000, 1000, 1000));

    PlayerState agent = lightAgentAt(0.0, 0.0);
    agent.vitals.energy = 1000;
    PlayerInputState input;
    input.controls.move_right = true;  // clamped default slice is +x
    for (int t = 0; t < 300; ++t) {
        agent = step(agent, input, k_step_now, map).state;
    }
    // Never penetrated the near face (a 300mm capsule stops ~300mm short).
    EXPECT_LT(asMm(agent.body.position.x), 4000.0);
    EXPECT_GT(asMm(agent.body.position.x), 3000.0);  // did move up against it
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
    agent.vitals.energy = 1000;
    PlayerInputState input;
    input.controls.move_right = true;
    for (int t = 0; t < 300; ++t) {
        agent = step(agent, input, k_step_now, map, MovementConstraint{}, solids).state;
    }
    EXPECT_LT(asMm(agent.body.position.x), 4000.0);
    EXPECT_GT(asMm(agent.body.position.x), 3000.0);
}

// \detail: "The five-argument form forwards to this one with
// `map.structures`, so a solids-empty session is byte-identical to before
// deployables existed." -- stepping the SAME map/box through both forms must
// give identical trajectories tick for tick.
TEST(StepSolidsOverloadTest, FiveArgFormMatchesSixArgFormForwardingMapStructures) {
    GameMap map = flatMap();
    map.structures.push_back(box(5000, 0, 1000, 1000, 1000, 1000));

    PlayerState five_arg = lightAgentAt(0.0, 0.0);
    five_arg.vitals.energy = 1000;
    PlayerState six_arg = five_arg;
    PlayerInputState input;
    input.controls.move_right = true;
    for (int t = 0; t < 200; ++t) {
        five_arg = step(five_arg, input, k_step_now, map).state;
        six_arg = step(six_arg, input, k_step_now, map, MovementConstraint{}, map.structures).state;
        ASSERT_EQ(asMm(five_arg.body.position.x), asMm(six_arg.body.position.x)) << "tick " << t;
        ASSERT_EQ(asMm(five_arg.body.position.z), asMm(six_arg.body.position.z)) << "tick " << t;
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
    EXPECT_LT(asMm(agent.body.position.x), 4800.0);  // stopped on the near side, not through
}

namespace {

// Drops a light agent onto the top of `box_top_z`-topped box and lets it settle
// to a resting contact (the state where the swept query reports hit_t == 0).
PlayerState agentRestingOnBoxTop(GameMap const& map, double box_top_z) {
    PlayerState agent = lightAgentAt(0.0, 0.0);
    agent.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    agent.body.position.z =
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
    ASSERT_NEAR(asMm(agent.body.position.z), 1000.0, 50.0);  // actually resting on the top

    double const z_at_rest = asMm(agent.body.position.z);
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.thrust_z = 1;  // "up": jets vertically
    for (int t = 0; t < 25; ++t) {
        agent = step(agent, input, k_step_now, map).state;
    }
    EXPECT_GT(asMm(agent.body.position.z), z_at_rest + 150.0);  // rose off the top
    EXPECT_GT(static_cast<double>(agent.body.velocity.z.numerical_value_in(mm / s)),
              0.0);  // still +z
}

TEST(StepStructureRestingTest, LateralVelocityCarriesAnAgentOffABoxTop) {
    GameMap map = flatMap();
    map.structures.push_back(box(0, 0, 500, 1000, 1000, 500));  // top at z=1000, +x edge at 1000
    PlayerState agent = agentRestingOnBoxTop(map, 1000.0);
    ASSERT_NEAR(asMm(agent.body.position.z), 1000.0, 50.0);

    // An explosion-like lateral kick along the slice: the resting box-top
    // contact must not freeze it -- it slides across and off the +x edge. The
    // box top is now walkable support (Phase 2), so real ground friction opposes
    // the slide; the kick clears the 1m roof anyway.
    agent.body.velocity.x = std::int64_t{20000} * (mm / s);
    PlayerInputState input;
    for (int t = 0; t < 60; ++t) {
        agent = step(agent, input, k_step_now, map).state;
    }
    EXPECT_GT(asMm(agent.body.position.x), 1000.0);  // left the box footprint entirely
}

TEST(StepStructureRestingTest, AgentJetsUpAWallItIsRestingAgainst) {
    GameMap map = flatMap();
    map.structures.push_back(box(5000, 0, 1000, 1000, 1000, 1000));  // -x face at x=4000

    // Walk into the wall until it rests against the face (grounded, overlapping
    // at tick start), then jet up while still pressing into it.
    PlayerState agent = lightAgentAt(0.0, 0.0);
    agent.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    PlayerInputState walk;
    walk.controls.move_right = true;
    for (int t = 0; t < 200; ++t) {
        agent = step(agent, walk, k_step_now, map).state;
    }
    ASSERT_LT(asMm(agent.body.position.x), 4000.0);  // stopped at the face
    ASSERT_GT(asMm(agent.body.position.x), 3000.0);
    double const z_at_rest = asMm(agent.body.position.z);

    PlayerInputState jet;
    jet.controls.move_right = true;  // keep pressing into the wall
    jet.controls.jet_held = true;
    jet.controls.thrust_z = 1;  // + up
    for (int t = 0; t < 45; ++t) {
        agent = step(agent, jet, k_step_now, map).state;
    }
    EXPECT_GT(asMm(agent.body.position.z), z_at_rest + 150.0);  // slid up the wall face
    EXPECT_LT(asMm(agent.body.position.x), 4000.0);             // never tunnelled through it
    EXPECT_GT(static_cast<double>(agent.body.velocity.z.numerical_value_in(mm / s)), 0.0);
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

// --- judgeFreshGrab: the fresh-grab heading-in + head-on speed cap rule,
// pinned directly. The normal points from the -x face toward the body, so
// only velocity.x feeds -dot(velocity, normal); y/z are along the face and
// must never matter. Order matters: heading-in is judged before the cap, so
// a body moving AWAY faster than the cap still reads k_not_heading_in, never
// k_too_fast. ---

TEST(JudgeFreshGrabTest, HeadingInWithinTheCapGrabs) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    EXPECT_EQ(judgeFreshGrab(vel(1000, 0, 0), n), FreshGrabVerdict::k_grab);
    EXPECT_EQ(judgeFreshGrab(vel(12000, 5000, 0), n), FreshGrabVerdict::k_grab);  // exactly the cap
    EXPECT_EQ(judgeFreshGrab(vel(5, 20000, 0), n),
              FreshGrabVerdict::k_grab);  // exactly the rest threshold, brushing fast
}

TEST(JudgeFreshGrabTest, ParallelAwayOrAtRestNeverLatches) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    EXPECT_EQ(judgeFreshGrab(vel(0, 20000, 0), n), FreshGrabVerdict::k_not_heading_in);  // parallel
    EXPECT_EQ(judgeFreshGrab(vel(-3000, 0, 0), n), FreshGrabVerdict::k_not_heading_in);  // away
    EXPECT_EQ(judgeFreshGrab(vel(4, 0, 0), n),
              FreshGrabVerdict::k_not_heading_in);  // below the rest threshold
    EXPECT_EQ(judgeFreshGrab(vel(0, 0, 0), n), FreshGrabVerdict::k_not_heading_in);
}

// Order: heading-in is judged before the head-on cap, so a body leaving the
// face fast is still k_not_heading_in, never k_too_fast.
TEST(JudgeFreshGrabTest, MovingAwayFastIsStillNotHeadingInNotTooFast) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    EXPECT_EQ(judgeFreshGrab(vel(-20000, 0, 0), n), FreshGrabVerdict::k_not_heading_in);
}

TEST(JudgeFreshGrabTest, HeadingInAboveTheCapIsTooFast) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    EXPECT_EQ(judgeFreshGrab(vel(12001, 0, 0), n), FreshGrabVerdict::k_too_fast);
    EXPECT_EQ(judgeFreshGrab(vel(30000, 30000, 0), n), FreshGrabVerdict::k_too_fast);
}

TEST(ClassifyStructureSupportTest, RoofSupportsOnlyInTrueContact) {
    std::vector<StructurePrimitive> const s = {box(0, 0, 0, 1000, 1000, 1000)};  // top at z=1000
    // Sphere resting on the top (1mm penetration): walkable support, normal +z.
    Vec3<Length> const on_top = pos(0, 0, 1299);
    StructureSupport const rest =
        classifyStructureSupport(s, on_top, on_top, 300.0 * mm, false, false, vel(0, 0, 0));
    EXPECT_TRUE(rest.supported);
    EXPECT_NEAR(rest.normal.z, 1.0, 1e-6);
    EXPECT_NEAR(rest.height_mm, 1000.0, 1e-6);

    // The same sphere hovering 50mm above the roof is NOT grounded -- walk
    // support demands terrain-tight contact, so gravity never cancels midair.
    Vec3<Length> const above = pos(0, 0, 1350);
    EXPECT_FALSE(classifyStructureSupport(s, above, above, 300.0 * mm, false, false, vel(0, 0, 0))
                     .supported);
}

TEST(ClassifyStructureSupportTest, VerticalWallIsSkiOnlySupport) {
    // -x face at x=1900.
    std::vector<StructurePrimitive> const s = {box(2000, 0, 1000, 100, 1000, 2000)};
    Vec3<Length> const c = pos(1650, 0, 1000);  // pressed into the face
    // Walking: a vertical face is never support (angle cap).
    EXPECT_FALSE(
        classifyStructureSupport(s, c, c, 300.0 * mm, false, false, vel(0, 0, 0)).supported);
    // Skiing: the angle cap drops and the wall becomes ridable support, given a
    // fresh grab heading into the face (+x, toward the wall).
    StructureSupport const ski =
        classifyStructureSupport(s, c, c, 300.0 * mm, true, false, vel(1000, 0, 0));
    EXPECT_TRUE(ski.supported);
    EXPECT_NEAR(ski.normal.x, -1.0, 1e-6);
    EXPECT_NEAR(ski.normal.z, 0.0, 1e-6);
}

// Proximity + ski key + a non-overhanging face heading in is the whole fresh
// attach condition; refusing a grab or dropping a ride is step()'s job (impact
// resolution / adhesion budget).
TEST(ClassifyStructureSupportTest, FreshSkiAttachNeedsProximityKeyAndHeadingIn) {
    std::vector<StructurePrimitive> const s = {box(2000, 0, 1000, 100, 1000, 2000)};
    Vec3<Length> const c = pos(1650, 0, 1000);
    EXPECT_TRUE(
        classifyStructureSupport(s, c, c, 300.0 * mm, true, false, vel(1000, 0, 0)).supported);
    // Still nothing without the ski key: a plumb wall is never walk support.
    EXPECT_FALSE(
        classifyStructureSupport(s, c, c, 300.0 * mm, false, false, vel(1000, 0, 0)).supported);
}

TEST(ClassifyStructureSupportTest, SkiDistanceHysteresis) {
    std::vector<StructurePrimitive> const s = {
        box(2000, 0, 1000, 100, 1000, 2000)};  // -x face 1900
    // 150mm off the face: beyond k_support_attach_mm (100) but within detach (200).
    Vec3<Length> const near = pos(1450, 0, 1000);
    EXPECT_FALSE(classifyStructureSupport(s, near, near, 300.0 * mm, true, false, vel(1000, 0, 0))
                     .supported);  // fresh attach: too far
    EXPECT_TRUE(classifyStructureSupport(s, near, near, 300.0 * mm, true, true, vel(0, 0, 0))
                    .supported);  // already attached: holds
    // Past the detach band entirely: no contact at all, so it drops.
    Vec3<Length> const gone = pos(1350, 0, 1000);
    EXPECT_FALSE(
        classifyStructureSupport(s, gone, gone, 300.0 * mm, true, true, vel(0, 0, 0)).supported);
}

// --- The fresh-grab rule gates only the ski band's FRESH attach; a continued
// ride and walking support both ignore velocity entirely. ---

TEST(ClassifyStructureSupportTest, FreshAttachParallelVelocityNotSupported) {
    std::vector<StructurePrimitive> const s = {
        box(2000, 0, 1000, 100, 1000, 2000)};   // -x face 1900
    Vec3<Length> const c = pos(1650, 0, 1000);  // in band, pressed into the face
    EXPECT_FALSE(
        classifyStructureSupport(s, c, c, 300.0 * mm, true, false, vel(0, 12000, 0)).supported);
}

TEST(ClassifyStructureSupportTest, FreshAttachTooFastNotSupported) {
    std::vector<StructurePrimitive> const s = {
        box(2000, 0, 1000, 100, 1000, 2000)};  // -x face 1900
    Vec3<Length> const c = pos(1650, 0, 1000);
    EXPECT_FALSE(
        classifyStructureSupport(s, c, c, 300.0 * mm, true, false, vel(13000, 0, 0)).supported);
}

TEST(ClassifyStructureSupportTest, ContinuedRideSupportsRegardlessOfVelocity) {
    std::vector<StructurePrimitive> const s = {
        box(2000, 0, 1000, 100, 1000, 2000)};  // -x face 1900
    Vec3<Length> const c = pos(1650, 0, 1000);
    EXPECT_TRUE(classifyStructureSupport(s, c, c, 300.0 * mm, true, true, vel(0, 12000, 0))
                    .supported);  // parallel
    EXPECT_TRUE(classifyStructureSupport(s, c, c, 300.0 * mm, true, true, vel(-3000, 0, 0))
                    .supported);  // away
    EXPECT_TRUE(classifyStructureSupport(s, c, c, 300.0 * mm, true, true, vel(13000, 0, 0))
                    .supported);  // too fast (a fresh-grab notion, moot once attached)
}

TEST(ClassifyStructureSupportTest, WalkingSupportIgnoresVelocity) {
    std::vector<StructurePrimitive> const s = {box(0, 0, 0, 1000, 1000, 1000)};  // top at z=1000
    Vec3<Length> const on_top = pos(0, 0, 1299);
    EXPECT_TRUE(classifyStructureSupport(s, on_top, on_top, 300.0 * mm, false, false,
                                         vel(20000, 20000, 20000))
                    .supported);  // the rule is ski-only
}

TEST(ClassifyStructureSupportTest, ArcInnerRideFaceSupports) {
    std::vector<StructurePrimitive> const s = {concaveQuarterPipe(2000.0)};
    // On the concave (inner) ride face at the pipe bottom, skiing, heading down
    // into the trough (-z). Both shells of a thick pipe are now supportable (see
    // the OuterShell tests); this pins the inner ride face specifically.
    Vec3<Length> const inner = pos(0, 0, 250);
    EXPECT_TRUE(classifyStructureSupport(s, inner, inner, 300.0 * mm, true, false, vel(0, 0, -1000))
                    .supported);
    EXPECT_NEAR(classifyStructureSupport(s, inner, inner, 300.0 * mm, true, false, vel(0, 0, -1000))
                    .normal.z,
                1.0, 1e-6);
}

TEST(StepStructureSupportTest, StandsAndWalksOnARoof) {
    GameMap map = flatMap();
    map.structures.push_back(box(0, 0, 500, 20000, 20000, 500));  // wide roof, top at z=1000
    PlayerState agent = agentRestingOnBoxTop(map, 1000.0);
    ASSERT_NEAR(asMm(agent.body.position.z), 1000.0, 50.0);
    ASSERT_TRUE(agent.body.grounded);
    ASSERT_TRUE(agent.body.structure_supported);  // classified as standing on the roof

    // Stand still: the roof support cancels gravity, so it neither sinks nor
    // drifts (terrain-tight, no midair float).
    double const z_stand = asMm(agent.body.position.z);
    double const x_start = asMm(agent.body.position.x);
    PlayerInputState idle;
    for (int t = 0; t < 60; ++t) {
        agent = step(agent, idle, k_step_now, map).state;
    }
    EXPECT_NEAR(asMm(agent.body.position.z), z_stand, 30.0);
    EXPECT_TRUE(agent.body.grounded);

    // Walk +x: the roof drives walking just like terrain and stays underfoot.
    PlayerInputState walk;
    walk.controls.move_right = true;
    for (int t = 0; t < 80; ++t) {
        agent = step(agent, walk, k_step_now, map).state;
    }
    EXPECT_GT(asMm(agent.body.position.x), x_start + 500.0);  // walked across the roof
    EXPECT_NEAR(asMm(agent.body.position.z), 1000.0, 60.0);   // still on top, not fallen
    EXPECT_TRUE(agent.body.structure_supported);
}

// The wallRider helper and k_yaw_plus_y live further down (near the other
// wall-ride step() tests); forward-declare the pieces this earlier test needs.
namespace {
constexpr std::uint16_t k_yaw_plus_y_early = 16384;  // quarter turn: heading +y
PlayerState wallRiderAt(double vy_mm_s) {
    PlayerState a = lightAgentAt(1650.0, 0.0);  // pressed on the -x face at x=1900
    a.body.position.z = 2000 * mm;
    a.body.velocity =
        Vec3<ExactSpeed>{0 * (mm / s), static_cast<std::int64_t>(vy_mm_s) * (mm / s), 0 * (mm / s)};
    a.body.structure_supported = true;
    a.body.attach_normal = Vec3<double>{-1.0, 0.0, 0.0};
    return a;
}
}  // namespace

TEST(StepStructureSupportTest, UpAngledWallRideDeceleratesFasterThanStraight) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face at x=1900, long+tall

    // Left key => the carve turns the ride 45 deg UP the face, so gravity works
    // against the climb; with no direction key the ride keeps its horizontal
    // heading and gravity simply adds fall speed. The up line must therefore end
    // the run slower.
    auto speed_after = [&](bool left_key) {
        PlayerState a = wallRiderAt(7000.0);
        PlayerInputState in;
        in.controls.ski_held = true;
        in.controls.attach_held = true;
        in.controls.move_left = left_key;
        in.controls.view_yaw = k_yaw_plus_y_early;
        for (int t = 0; t < 30; ++t) {
            a = step(a, in, k_step_now, map, freeHeading()).state;
            // Re-pin at zero every tick: passive regen would otherwise fund the
            // grip brake (gated on energy > 0) a tick in, defeating this
            // fixture's "no jets/energy, keep it a pure ground-walker" intent.
            a.vitals.energy = 0;
        }
        EXPECT_TRUE(a.body.structure_supported);  // held the wall the whole run
        return magnitude(Vec3<Speed>{a.body.velocity}).numerical_value_in(mm / s);
    };
    EXPECT_LT(speed_after(true), speed_after(false));
}

// --- Attachment angle gating: a fresh grip is capped at vertical; a continued
// ride has no angle cap at all, because whether it can be held is dynamics
// (step()'s adhesion budget), not geometry. ---

TEST(ClassifyStructureSupportTest, FreshAttachGripsVerticalButNotOverhang) {
    // A plumb wall (-x face at x=1900): a fresh grip at exactly 90 deg succeeds,
    // heading into the face (+x).
    std::vector<StructurePrimitive> const wall = {box(2000, 0, 1000, 100, 1000, 2000)};
    Vec3<Length> const at_wall = pos(1650, 0, 1000);
    EXPECT_TRUE(
        classifyStructureSupport(wall, at_wall, at_wall, 300.0 * mm, true, false, vel(1000, 0, 0))
            .supported);

    // A box underside (outward normal -z, an overhang past 90 deg): a fresh grab
    // refuses it even at ski speed sliding along the face -- the overhang gate
    // fails before velocity is even consulted.
    std::vector<StructurePrimitive> const roof = {
        box(0, 0, 4000, 1000, 1000, 1000)};  // bottom z=3000
    Vec3<Length> const under = pos(0, 0, 2800);
    EXPECT_FALSE(classifyStructureSupport(roof, under, under, 300.0 * mm, true, false, vel(0, 0, 0))
                     .supported);
}

TEST(ClassifyStructureSupportTest, ContinuedRideHasNoAngleCap) {
    std::vector<StructurePrimitive> const roof = {
        box(0, 0, 4000, 1000, 1000, 1000)};  // bottom z=3000
    Vec3<Length> const under = pos(0, 0, 2800);
    // The same ceiling underside a fresh grab refuses is offered to an already-
    // attached body -- geometry no longer decides; requiredAttachPull does, and
    // a flat ceiling demands a full g of pull (see the adhesion tests below).
    // was_attached ignores velocity entirely.
    EXPECT_TRUE(classifyStructureSupport(roof, under, under, 300.0 * mm, true, true, vel(0, 0, 0))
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

    StructureSupport const ride =
        classifyStructureSupport(s, c, c, 300.0 * mm, true, true, vel(0, 0, 0));
    EXPECT_TRUE(ride.supported);
    EXPECT_LT(ride.normal.z, 0.0);  // genuinely past vertical

    // The same past-vertical pose with a FRESH grab refuses (overhang cap, before
    // velocity is even consulted).
    EXPECT_FALSE(
        classifyStructureSupport(s, c, c, 300.0 * mm, true, false, vel(0, 0, 0)).supported);

    // And the dynamics agree: at ski speed round that radius the concave face
    // curves INTO the body, so the surface pushes it around the turn and the
    // adhesion budget is nowhere near spent.
    Vec3<Speed> const along = vel(std::cos(th) * 10000.0, 0, std::sin(th) * 10000.0);
    Vec3<double> const prev_n{-std::sin(th - 0.09), 0.0, std::cos(th - 0.09)};  // ~5 deg back
    EXPECT_LT(requiredAttachPull(along, prev_n, ride.normal), k_attach_adhesion_max);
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
    StructureSupport const rest =
        classifyStructureSupport(s, on_top, on_top, 300.0 * mm, false, false, vel(0, 0, 0));
    EXPECT_TRUE(rest.supported);
    EXPECT_NEAR(rest.normal.z, 1.0, 1e-6);
    EXPECT_NEAR(rest.height_mm, 3300.0, 1e-6);
}

TEST(ClassifyStructureSupportTest, OuterShellFlankIsSkiSupport) {
    // The vertical +x flank of the same outer shell: walking refuses it (angle
    // cap) but skiing attaches -- the outside of a full pipe is ridable, given a
    // fresh grab heading into the face (-x, toward the shell's axis).
    std::vector<StructurePrimitive> const s = {concaveFullPipe(3000.0, 300.0)};
    Vec3<Length> const c = pos(3400, 0, 0);  // pressed on the 3300 outer +x face
    EXPECT_FALSE(
        classifyStructureSupport(s, c, c, 300.0 * mm, false, false, vel(0, 0, 0)).supported);
    StructureSupport const ski =
        classifyStructureSupport(s, c, c, 300.0 * mm, true, false, vel(-1000, 0, 0));
    EXPECT_TRUE(ski.supported);
    EXPECT_NEAR(ski.normal.x, 1.0, 1e-6);
}

// --- Frustum and sphere support (PLAN-drop-map) ---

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
    StructureSupport const rest =
        classifyStructureSupport(s, on_top, on_top, 300.0 * mm, false, false, vel(0, 0, 0));
    EXPECT_TRUE(rest.supported);
    EXPECT_NEAR(rest.normal.z, 1.0, 1e-6);
    EXPECT_NEAR(rest.height_mm, 2000.0, 1e-6);
}

TEST(ClassifyStructureSupportTest, SpherePoleSupportsWalkingWithUpNormal) {
    StructurePrimitive sp;
    sp.kind = StructureKind::k_sphere;
    sp.center_z_mm = 3000.0;
    sp.radius_mm = 3000.0;
    std::vector<StructurePrimitive> const s = {sp};
    Vec3<Length> const at_pole = pos(0, 0, 6299);
    StructureSupport const rest =
        classifyStructureSupport(s, at_pole, at_pole, 300.0 * mm, false, false, vel(0, 0, 0));
    EXPECT_TRUE(rest.supported);
    EXPECT_GT(rest.normal.z, 0.999);
}

TEST(ClassifyStructureSupportTest, SteepConeSideIsSkiOnlySupport) {
    // r(z) = 1000 - z / 4: far steeper than any walkable slope.
    std::vector<StructurePrimitive> const s = {standingFrustum(1000.0, 0.0, 2000.0)};
    double const k = 1.0 / std::sqrt(1.0 + 1.0 / 16.0);
    double const nx = k;
    double const nz = k / 4.0;
    ASSERT_FALSE(isWalkableFace(Vec3<double>{nx, 0.0, nz}));
    // 1 mm pressed into the side at mid-height.
    Vec3<Length> const c = pos(500.0 + 299.0 * nx, 0, 2000.0 + 299.0 * nz);
    EXPECT_FALSE(
        classifyStructureSupport(s, c, c, 300.0 * mm, false, false, vel(0, 0, 0)).supported);
    StructureSupport const ski = classifyStructureSupport(s, c, c, 300.0 * mm, true, false,
                                                          vel(-1000.0 * nx, 0, -1000.0 * nz));
    EXPECT_TRUE(ski.supported);
    EXPECT_NEAR(ski.normal.x, nx, 1e-6);
    EXPECT_NEAR(ski.normal.z, nz, 1e-6);
}

// --- Wall-ride feel through step(): a held horizontal line costs no downward
// speed, an unheld slide falls, and any grind bleeds toward the detach speed. ---

namespace {

constexpr std::uint16_t k_yaw_plus_y = 16384;  // quarter turn: heading +y

PlayerState wallRider(double vy_mm_s) {
    PlayerState a = lightAgentAt(1650.0, 0.0);  // pressed on the -x face at x=1900
    a.body.position.z = 2000 * mm;
    a.body.velocity =
        Vec3<ExactSpeed>{0 * (mm / s), static_cast<std::int64_t>(vy_mm_s) * (mm / s), 0 * (mm / s)};
    a.body.structure_supported = true;
    a.body.attach_normal = Vec3<double>{-1.0, 0.0, 0.0};
    return a;
}

}  // namespace

// The attachment constrains the NORMAL direction only: with no steering key the
// ride is an omnidirectional slide under the full along-face gravity, not a
// magnetized rail that holds altitude for free.
TEST(StepStructureSupportTest, NoDirectionWallRideFallsUnderFullTangentialGravity) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900, long+tall
    double const z0 = 2000.0;

    PlayerState a = wallRider(12000.0);
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y;  // heading forward along +y
    int const ticks = 40;
    for (int t = 0; t < ticks; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        // Re-pin at zero every tick: passive regen would otherwise fund the grip
        // brake (gated on energy > 0) a tick in, contradicting this test's name.
        a.vitals.energy = 0;
    }
    ASSERT_TRUE(a.body.structure_supported);  // still riding the wall, just falling on it
    // A plumb face puts all of gravity in the tangent plane, so the fall is free
    // fall: 0.5*g*t^2 over 0.4 s. Ski friction and drag only shave a little off.
    double const t_s = ticks * k_physics_tick.numerical_value_in(s);
    double const free_fall = 0.5 * k_gravity.numerical_value_in(mm / (s * s)) * t_s * t_s;
    EXPECT_NEAR(z0 - asMm(a.body.position.z), free_fall, 0.15 * free_fall);
    EXPECT_LT(a.body.velocity.z.numerical_value_in(mm / s), -0.85 * 9810.0 * t_s);
}

// Riding straight UP a plumb face decelerates at the tangential-gravity rate,
// and the return trip gives the speed back: energy across the excursion is
// conserved but for ski friction and air drag. This is the test that proves the
// magnetized rail is gone -- under the old glide the climb never slowed at all.
TEST(StepStructureSupportTest, UpTheFaceDeceleratesAtGravityAndComesBackDown) {
    GameMap map = flatMap();
    // A tall wall: -x face at x=1900, spanning z in [0, 40000].
    map.structures.push_back(box(2500, 0, 20000, 600, 50000, 20000));

    double const v0 = 12000.0;
    PlayerState a = wallRider(0.0);
    a.body.velocity.z = static_cast<std::int64_t>(v0) * (mm / s);  // straight up the face
    double const z0 = asMm(a.body.position.z);

    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y;

    // One tick of climb: the whole of gravity is tangential here, so the loss is
    // g*dt plus a little friction/drag -- never zero, as the glide made it.
    PlayerState const after_one = step(a, in, k_step_now, map, freeHeading()).state;
    ASSERT_TRUE(after_one.body.structure_supported);
    double const g_dt =
        k_gravity.numerical_value_in(mm / (s * s)) * k_physics_tick.numerical_value_in(s);
    double const dv = v0 - after_one.body.velocity.z.numerical_value_in(mm / s);
    EXPECT_NEAR(dv, g_dt, 0.2 * g_dt);

    // Climb to the apex, then fall back to the launch height.
    bool rising = true;
    double speed_back = 0.0;
    for (int t = 0; t < 600; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        // Re-pin at zero every tick: passive regen would otherwise fund the grip
        // brake (gated on energy > 0) a tick in, damping the excursion this test
        // measures.
        a.vitals.energy = 0;
        ASSERT_TRUE(a.body.structure_supported) << "left the face at tick " << t;
        double const vz = a.body.velocity.z.numerical_value_in(mm / s);
        if (rising && vz <= 0.0) rising = false;
        if (!rising && asMm(a.body.position.z) <= z0) {
            speed_back = magnitude(Vec3<Speed>{a.body.velocity}).numerical_value_in(mm / s);
            break;
        }
    }
    ASSERT_GT(speed_back, 0.0) << "never came back down";
    EXPECT_LT(speed_back, v0);         // dissipative: friction + drag were paid
    EXPECT_GT(speed_back, 0.85 * v0);  // but the ride is not a brake
}

TEST(StepStructureSupportTest, RightKeyAnglesDownTheFaceAndAccelerates) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));
    double const z0 = 2000.0;

    // Attached, ski + right key: the ride line angles 45 deg DOWN the face, so
    // the along-line gravity accelerates it -- it descends and gains speed.
    PlayerState a = wallRider(9000.0);
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_right = true;
    in.controls.view_yaw = k_yaw_plus_y;

    double const speed0 = magnitude(Vec3<Speed>{a.body.velocity}).numerical_value_in(mm / s);
    for (int t = 0; t < 20; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
    }
    ASSERT_TRUE(a.body.structure_supported);
    EXPECT_LT(asMm(a.body.position.z), z0 - 150.0);  // descended the down-angled line
    double const speed1 = magnitude(Vec3<Speed>{a.body.velocity}).numerical_value_in(mm / s);
    EXPECT_GT(speed1, speed0);  // gravity accelerated it along the line
}

// A grab has no minimum TANGENTIAL speed requirement: given any heading-in
// component (the fresh-grab rule's own gate), the ski key plus a grabbable face
// in the band attaches from a crawl along the face exactly as it does at ski
// speed.
TEST(StepStructureSupportTest, FreshGrabNeedsNoMinSpeedThroughStep) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y;

    for (double vy : {3000.0, 12000.0}) {
        PlayerState a = lightAgentAt(1650.0, 0.0);
        a.body.position.z = 2000 * mm;
        // A small heading-in component (+x, toward the face) satisfies the
        // fresh-grab rule; vy is the tangential speed under test.
        a.body.velocity = Vec3<ExactSpeed>{400 * (mm / s), static_cast<std::int64_t>(vy) * (mm / s),
                                           0 * (mm / s)};
        a = step(a, in, k_step_now, map, freeHeading()).state;
        EXPECT_TRUE(a.body.structure_supported) << "no grab at vy=" << vy;
    }
}

// Releasing the ski key detaches the same tick -- no lingering attached state --
// and the body drops into gravity.
TEST(StepStructureSupportTest, ReleasingSkiDetachesSameTickAndFalls) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));
    PlayerState a = wallRider(12000.0);

    PlayerInputState hold;
    hold.controls.ski_held = true;
    hold.controls.attach_held = true;
    hold.controls.view_yaw = k_yaw_plus_y;
    for (int t = 0; t < 5; ++t) {
        a = step(a, hold, k_step_now, map, freeHeading()).state;
    }
    ASSERT_TRUE(a.body.structure_supported);  // riding the wall
    double const z_before = asMm(a.body.position.z);

    // Release ski (key up): the attach latch clears on this very tick.
    PlayerInputState release;
    release.controls.view_yaw = k_yaw_plus_y;  // ski_held stays false
    a = step(a, release, k_step_now, map, freeHeading()).state;
    EXPECT_FALSE(a.body.structure_supported);  // detached immediately, not next-next tick

    for (int t = 0; t < 15; ++t) {
        a = step(a, release, k_step_now, map, freeHeading()).state;
    }
    EXPECT_LT(asMm(a.body.position.z), z_before);  // fell once released
}

// A ride across a genuinely curving face: the per-tick re-projection onto the
// rotating tangent plane must be a carve, not an impact, so the only speed the
// pipe costs is ski friction and drag -- the mechanical energy of the excursion
// comes back.
TEST(StepStructureSupportTest, RidingUpAConcavePipeConservesEnergy) {
    GameMap map = flatMap();
    // A quarter pipe curving up along +x, its trough lifted clear of the ground.
    StructurePrimitive pipe = concaveQuarterPipe(8000.0);
    pipe.center_z_mm = 8000.0 + 2000.0;
    map.structures.push_back(pipe);

    double const v0 = 12000.0;
    PlayerState a = lightAgentAt(0.0, v0);  // in the trough, running +x up the curve
    a.body.position.z = 2000 * mm;
    a.body.structure_supported = true;
    a.body.attach_normal = Vec3<double>{0.0, 0.0, 1.0};

    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    double const e0 = 0.5 * v0 * v0;  // z0 == the trough, so no potential term

    // Full energy audit: mechanical energy plus everything ski friction and air
    // drag have taken must stay equal to what it started with. Any per-tick tax
    // the carve levied -- or any energy it invented -- shows up as a residual.
    double const dt = k_physics_tick.numerical_value_in(s);
    double const friction = k_ski_friction_coeff.numerical_value_in(mp_units::one / s);
    double const drag =
        suit::describe(suit::SuitType::k_light).air_drag.numerical_value_in(mp_units::one / mm);
    double dissipated = 0.0;
    double worst_residual = 0.0;
    double x_max = 0.0;
    for (int t = 0; t < 250; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        // Re-pin at zero every tick: passive regen would otherwise fund the grip
        // brake (gated on energy > 0) a tick in, taxing this energy audit outside
        // the friction/drag terms it accounts for.
        a.vitals.energy = 0;
        ASSERT_TRUE(a.body.structure_supported) << "left the pipe at tick " << t;
        double const speed = magnitude(Vec3<Speed>{a.body.velocity}).numerical_value_in(mm / s);
        dissipated += (friction * speed + drag * speed * speed) * speed * dt;
        double const e = 0.5 * speed * speed + g * (asMm(a.body.position.z) - 2000.0);
        worst_residual = std::max(worst_residual, std::abs(e + dissipated - e0));
        x_max = std::max(x_max, asMm(a.body.position.x));
    }
    EXPECT_GT(x_max, 4000.0);              // really did climb a curving part of the pipe
    EXPECT_LT(worst_residual, 0.02 * e0);  // neither taxed nor free-energy
}

// The compression case: a pressed swing (centripetal load beyond the grip's
// preload) hands the ride entirely to the skis, so the same curving climb, now
// funded, must cost no more than the free-swing pin above -- S6 of
// PLAN-attach-contact (pressed swing is free). The audit stops the moment the
// compression eases up to the preload, since from there the grip may engage
// and the free-swing premise no longer applies.
TEST(StepStructureSupportTest, PressedSwingCostsNothingExtraWhenGripFunded) {
    GameMap map = flatMap();
    StructurePrimitive pipe = concaveQuarterPipe(8000.0);
    pipe.center_z_mm = 8000.0 + 2000.0;
    map.structures.push_back(pipe);

    double const v0 = 12000.0;
    PlayerState a = lightAgentAt(0.0, v0);  // in the trough, running +x up the curve
    a.body.position.z = 2000 * mm;
    a.vitals.energy =
        suit::describe(suit::SuitType::k_light).energy;  // funded, unlike the free-swing pin above
    a.body.structure_supported = true;
    a.body.attach_normal = Vec3<double>{0.0, 0.0, 1.0};

    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    double const e0 = 0.5 * v0 * v0;

    double const dt = k_physics_tick.numerical_value_in(s);
    double const friction = k_ski_friction_coeff.numerical_value_in(mp_units::one / s);
    double const drag =
        suit::describe(suit::SuitType::k_light).air_drag.numerical_value_in(mp_units::one / mm);
    double dissipated = 0.0;
    double worst_residual = 0.0;
    int compressed_ticks = 0;
    for (int t = 0; t < 250; ++t) {
        Vec3<double> const n_prev = a.body.attach_normal;
        a = step(a, in, k_step_now, map, freeHeading()).state;
        ASSERT_TRUE(a.body.structure_supported) << "left the pipe at tick " << t;
        Vec3<Speed> const v_now{a.body.velocity};
        if (requiredAttachPull(v_now, n_prev, a.body.attach_normal) > -k_attach_grip_preload) break;
        ++compressed_ticks;

        double const speed = magnitude(v_now).numerical_value_in(mm / s);
        dissipated += (friction * speed + drag * speed * speed) * speed * dt;
        double const e = 0.5 * speed * speed + g * (asMm(a.body.position.z) - 2000.0);
        worst_residual = std::max(worst_residual, std::abs(e + dissipated - e0));
    }
    ASSERT_GT(compressed_ticks, 20) << "the compression regime lasted too few ticks to audit";
    EXPECT_LT(worst_residual, 0.02 * e0);
}

// The spring is what keeps a rider ON a face it is merely near: with a gap open
// inside the detach band, nothing else in the model pulls it back.
TEST(StepStructureSupportTest, GapTrackingSpringClosesAnOpenGap) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face at x=1900

    PlayerState a = wallRider(9000.0);
    a.body.position.x = 1540 * mm;  // ~60mm off the face: in band, but not touching
    double const x0 = asMm(a.body.position.x);

    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y;
    for (int t = 0; t < 12; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        ASSERT_TRUE(a.body.structure_supported) << "drifted out of the band at tick " << t;
    }
    EXPECT_GT(asMm(a.body.position.x), x0 + 50.0);  // pulled in against the face
    EXPECT_LT(asMm(a.body.position.x), 1900.0);     // and never through it
}

// The same budget on the other sign of curvature, through step(): a face that
// curves AWAY has to be pulled around, so a crest is ridable slowly and launches
// you off it at speed. Nothing here knows it is an arc -- only the normal that
// rotated under the body over the tick.
namespace {

// A convex shell whose crest sits at z=6000, rideable over the top: the arc
// sweeps from below the axis (angle 0) round past the top (angle pi).
GameMap convexCrestMap() {
    GameMap map = flatMap();
    StructurePrimitive crest;
    crest.kind = StructureKind::k_arc;
    crest.center_z_mm = 3000.0;
    crest.radius_mm = 3000.0;
    crest.sweep_rad = 3.0 * std::numbers::pi / 2.0;
    crest.length_mm = 40000.0;
    crest.arc_concave = false;
    map.structures.push_back(crest);
    return map;
}

PlayerState crestRiderAfter(double vx_mm_s, int ticks, bool* held) {
    GameMap const map = convexCrestMap();
    PlayerState a = lightAgentAt(0.0, vx_mm_s);
    a.body.position.z = 6000 * mm;  // standing on the crest
    a.body.structure_supported = true;
    a.body.attach_normal = Vec3<double>{0.0, 0.0, 1.0};
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    *held = true;
    for (int t = 0; t < ticks; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        // Re-pin at zero every tick: passive regen would otherwise fund the grip
        // brake (gated on energy > 0) a tick in, contradicting lightAgentAt's
        // "no jets/energy, keep it a pure ground-walker" fixture intent.
        a.vitals.energy = 0;
        if (!a.body.structure_supported) {
            *held = false;
            break;
        }
    }
    return a;
}

}  // namespace

TEST(StepStructureSupportTest, ConvexCrestHoldsSlowlyAndLaunchesAtSpeed) {
    bool held = false;
    crestRiderAfter(4000.0, 20, &held);
    EXPECT_TRUE(held);
    crestRiderAfter(14000.0, 20, &held);
    EXPECT_FALSE(held);
}

// A face curving away is the case no contact fires for, so the per-tick rotation
// onto the tangent plane is the ONLY thing that keeps a rider's velocity on the
// surface -- without it the ride would keep pointing along the crest's old
// tangent and sail off it.
TEST(StepStructureSupportTest, RideVelocityStaysTangentToACurvingAwayFace) {
    bool held = false;
    PlayerState const a = crestRiderAfter(4000.0, 20, &held);
    ASSERT_TRUE(held);
    Vec3<Speed> const v{a.body.velocity};
    double const speed = magnitude(v).numerical_value_in(mm / s);
    ASSERT_GT(speed, 1000.0);
    // ~15 deg of face rotation was travelled; without the per-tick carve the
    // velocity lags the surface by several times this much (and with neither the
    // carve nor the tracking spring it is leaving at ~20% of its speed).
    EXPECT_LT(std::abs(dot(v, a.body.attach_normal).numerical_value_in(mm / s)), 0.02 * speed);
}

// A ride continues while the attachment can supply the normal pull the face
// demands. A flat overhang demands exactly 1 g; the (hand-tuned) budget sits
// above that, so a held ride HANGS from the ceiling rather than peeling --
// gravity alone never ends a ride, only curvature at speed does (see
// ConvexCrestHoldsSlowlyAndLaunchesAtSpeed) or the energy-fed edge hold.
TEST(StepStructureSupportTest, FlatOverhangRideHeldWithinAdhesionBudget) {
    ASSERT_GE(k_attach_adhesion_max.numerical_value_in(mm / (s * s)),
              k_gravity.numerical_value_in(mm / (s * s)))
        << "budget below 1 g: this pin and the hang-from-ceiling intent no longer apply";
    GameMap map = flatMap();
    map.structures.push_back(box(0, 0, 8000, 20000, 20000, 1000));  // underside at z=7000

    PlayerState a = lightAgentAt(0.0, 10000.0);  // 10 m/s along the ceiling
    a.body.position.z = 5190 * mm;               // capsule top ~10mm under the face
    a.body.structure_supported = true;
    a.body.attach_normal = Vec3<double>{0.0, 0.0, -1.0};

    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    for (int t = 0; t < 10; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        // Re-pin at zero every tick: passive regen would otherwise fund the grip
        // brake (gated on energy > 0) a tick in, bleeding the carried speed this
        // test measures.
        a.vitals.energy = 0;
        ASSERT_TRUE(a.body.structure_supported) << "ceiling ride dropped at tick " << t;
    }
    // Held: no fall developed, and the ride speed is carried (minus ski bleed).
    EXPECT_GT(a.body.velocity.z.numerical_value_in(mm / s), -200.0);
    EXPECT_GT(a.body.velocity.x.numerical_value_in(mm / s), 9000.0);
}

// --- Grab at the contact event. The decision lives in the structure sweep, so a
// body crossing the whole attach band inside one tick still grabs; the same
// contact refuses a dive whose rebound is too big to hold within a tick. ---

namespace {

// Steps a light agent from `x_mm` toward the wall at (vx, vy) with ski held,
// stopping the moment it attaches. Starts far enough out that the real contact
// falls mid-tick -- the case a start-of-tick band test cannot see. Returns the last step's
// state and output.
AgentStep skiIntoWall(GameMap const& map, double x_mm, double vx, double vy, int max_ticks) {
    AgentStep last{lightAgentAt(x_mm, 0.0), AgentStepOutput{}};
    last.state.body.position.z = 2000 * mm;
    last.state.body.velocity =
        Vec3<ExactSpeed>{static_cast<std::int64_t>(vx) * (mm / s),
                         static_cast<std::int64_t>(vy) * (mm / s), 0 * (mm / s)};
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y;  // forward = +y along the wall
    for (int t = 0; t < max_ticks; ++t) {
        last = step(last.state, in, k_step_now, map, freeHeading());
        if (last.state.body.structure_supported) break;
    }
    return last;
}

}  // namespace

TEST(StepStructureSupportTest, SkiingIntoAWallGrabsOnTheContactTick) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900
    // 12 m/s into the face, 12 m/s along it: 120mm of travel per tick, four times
    // the 30mm attach band, so no tick boundary need land inside it.
    AgentStep const result = skiIntoWall(map, 0.0, 12000.0, 12000.0, 40);
    PlayerState const& a = result.state;
    EXPECT_TRUE(a.body.structure_supported);
    EXPECT_FALSE(result.output.attach_refused);
    EXPECT_LT(asMm(a.body.position.x), 1900.0);  // stopped on the near side of the face
    // The grab resolved like a landing, not a wall bounce: it is still travelling
    // along the face, not flung back off it.
    EXPECT_GT(a.body.velocity.y.numerical_value_in(mm / s), 0.0);
    EXPECT_GT(a.body.velocity.x.numerical_value_in(mm / s), -1000.0);
}

// PLAN-client-actions: the refusal reaches stepWorld's events as the agent's id, exactly when
// its step() refuses the grab.
TEST(StepStructureSupportTest, StepWorldReportsARefusedGrabByAgentId) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900
    auto run = [&](double x_mm, double vx, double vy) {
        PlayerState a = lightAgentAt(x_mm, 0.0);
        a.agent_id = 5;
        a.body.position.z = 2000 * mm;
        a.body.velocity = Vec3<ExactSpeed>{static_cast<std::int64_t>(vx) * (mm / s),
                                           static_cast<std::int64_t>(vy) * (mm / s), 0 * (mm / s)};
        WorldState w;
        w.constraint = freeHeading();
        w.agents = {a};
        PlayerInputState in;
        in.controls.ski_held = true;
        in.controls.attach_held = true;
        in.controls.view_yaw = k_yaw_plus_y;
        WorldInput wi;
        wi.agent_inputs = {AgentInput(in)};
        WorldStepEvents events;
        (void)stepWorld(w, wi, map, nullptr, &events);
        return events.attach_refused;
    };
    EXPECT_EQ(run(1500.0, 13000.0, 100.0), std::vector<std::uint64_t>{5});
    EXPECT_TRUE(run(1500.0, 3000.0, 100.0).empty());
}

TEST(StepStructureSupportTest, HeadOnDiveGrabsUnderCapAndRefusesAbove) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900

    // Almost straight into the face at 11 m/s, under k_attach_grab_max_normal_speed
    // (12 m/s): the grab takes.
    AgentStep const under_cap = skiIntoWall(map, 0.0, 11000.0, 100.0, 40);
    EXPECT_TRUE(under_cap.state.body.structure_supported);
    EXPECT_FALSE(under_cap.output.attach_refused);

    // Almost straight into the face at 13 m/s, over the cap: the fresh-grab rule
    // refuses it and the ordinary wall push-out stands instead. The 300mm-radius
    // capsule touches the face at x=1600; starting 100mm short of that (x=1500)
    // puts the whole dive, and the refusal, within one tick.
    AgentStep const over_cap = skiIntoWall(map, 1500.0, 13000.0, 100.0, 1);
    EXPECT_FALSE(over_cap.state.body.structure_supported);
    EXPECT_TRUE(over_cap.output.attach_refused);
    EXPECT_LT(over_cap.state.body.velocity.x.numerical_value_in(mm / s), 0.0);  // bounced off (-x)
}

// A body merely proximate but heading past or away from the face never
// latches -- no angle threshold, only the sign of the into-face component;
// the smallest steer toward it grabs at once. S7/S8 of PLAN-attach-contact.
TEST(StepStructureSupportTest, ParallelBrushPastNeverLatches) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900
    PlayerState a = lightAgentAt(1540.0, 0.0);  // 60mm off the face, inside the attach band
    a.body.position.z = 2000 * mm;
    a.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 12000 * (mm / s), 0 * (mm / s)};  // parallel
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y;
    for (int t = 0; t < 40; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        EXPECT_FALSE(a.body.structure_supported) << "latched at tick " << t;
    }
    EXPECT_NEAR(asMm(a.body.position.x), 1540.0, 5.0);  // nothing pulled it toward the face
}

TEST(StepStructureSupportTest, SmallestSteerTowardTheFaceLatchesWithinFiveTicks) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900
    PlayerState a = lightAgentAt(1540.0, 0.0);
    a.body.position.z = 2000 * mm;
    // A small heading-in component (+x, toward the face), otherwise the same
    // brushing pass as above.
    a.body.velocity = Vec3<ExactSpeed>{300 * (mm / s), 12000 * (mm / s), 0 * (mm / s)};
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y;
    bool latched = false;
    for (int t = 0; t < 5 && !latched; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        latched = a.body.structure_supported;
    }
    EXPECT_TRUE(latched);
}

// --- Jetting while attached. Ski + jet (jump NOT held) engages the jet-gated
// active hold: gravity is cancelled and the ride is actively leveled onto its
// line (the level-toward-line dynamics are pinned in JetHoldTest,
// physics_world_test.cc). Holding jump instead routes to the surface-frame
// thrust maneuver, where thrust is re-expressed in the face's frame. Gated
// strictly on attachment -- open-air jetting is the unchanged world-space
// vectoring. ---

namespace {

// A wall-rider carrying enough +y speed to hold the ski attach, plus jet energy.
PlayerState jettingWallRider(double vy_mm_s) {
    PlayerState a = wallRider(vy_mm_s);
    a.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    return a;
}

}  // namespace

// Ski + jet (no jump) no longer thrusts into the face -- it engages the hold,
// whose thrust simply cancels gravity (world +z). The face-frame into-face split
// is superseded by the active hold; the surface-frame maneuver now needs jump.
TEST(JettingWallRideTest, SkiJetEngagesHoldWithGravityCancelThrust) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));  // -x face x=1900
    PlayerState a = jettingWallRider(12000.0);                       // 12 m/s along +y

    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.ski_held = true;  // ski + jet, no jump => the hold
    in.controls.attach_held = true;
    in.controls.move_forward = true;  // horizontal ride line
    in.controls.view_yaw = k_yaw_plus_y;
    AgentStep const out_step = step(a, in, k_step_now, map, freeHeading());
    PlayerState const out = out_step.state;

    ASSERT_TRUE(out.body.jetting);
    // The hold's thrust is a pure gravity-cancel: no into-face or along-face share.
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    EXPECT_NEAR(out_step.debug.thrust_accel.x, 0.0, 1e-6);
    EXPECT_NEAR(out_step.debug.thrust_accel.y, 0.0, 1e-6);
    EXPECT_NEAR(out_step.debug.thrust_accel.z, g, 1e-6);
}

TEST(JettingWallRideTest, GravityFullyCancelledWhileThrusting) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));
    PlayerState a = jettingWallRider(12000.0);

    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;
    in.controls.view_yaw = k_yaw_plus_y;
    AgentStep const out_step = step(a, in, k_step_now, map, freeHeading());
    PlayerState const out = out_step.state;

    // Full gravity still shows in the debug gravity field (jetting never rests),
    // but the NET accel carries none of it: thrust replaces it. Velocity is
    // horizontal (+y), so air drag has ~no z -- net z is ~0, not free fall.
    EXPECT_NEAR(out_step.debug.gravity_accel.z, -k_gravity.numerical_value_in(mm / (s * s)), 1e-6);
    EXPECT_NEAR(out_step.debug.net_accel.z, 0.0, 1.0);
}

// Ski + jet holds the ride stuck to the face without running it away: gravity
// is cancelled so it holds height, and with no along-face thrust the ride speed
// only bleeds slightly to friction/drag rather than accelerating.
TEST(JettingWallRideTest, ForwardSkiJetHoldsStuckAtSteadySpeed) {
    GameMap map = flatMap();
    map.structures.push_back(box(2500, 0, 5000, 600, 50000, 5000));
    PlayerState a = jettingWallRider(8000.0);
    double const vy0 = a.body.velocity.y.numerical_value_in(mm / s);
    double const z0 = asMm(a.body.position.z);

    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;
    in.controls.view_yaw = k_yaw_plus_y;
    for (int t = 0; t < 30; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        ASSERT_TRUE(a.body.structure_supported) << "detached at tick " << t;
    }
    EXPECT_LT(asMm(a.body.position.x), 1900.0);       // never pushed through the face
    EXPECT_GT(asMm(a.body.position.x), 1000.0);       // nor flung away from it
    EXPECT_NEAR(asMm(a.body.position.z), z0, 100.0);  // held its height (gravity cancelled)
    double const vy = a.body.velocity.y.numerical_value_in(mm / s);
    EXPECT_LT(vy, vy0);        // no along-face thrust: only bleeds
    EXPECT_GT(vy, 0.9 * vy0);  // ...but only slightly
}

TEST(JettingWallRideTest, NoAttachmentUsesWorldSpaceVectoringUnchanged) {
    GameMap const map = flatMap();  // no structures => never attached
    PlayerState a = lightAgentAt(0.0, 0.0);
    a.body.position.z = 5000 * mm;  // airborne
    a.vitals.energy = suit::describe(suit::SuitType::k_light).energy;

    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.thrust_z = -1;  // world -z here, not "into a face"
    in.controls.move_forward = true;
    in.controls.view_yaw = k_yaw_plus_y;  // heading +y
    AgentStep const out_step = step(a, in, k_step_now, map, freeHeading());
    PlayerState const out = out_step.state;

    ASSERT_TRUE(out.body.jetting);
    ASSERT_FALSE(out.body.structure_supported);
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
    // clears the fresh-attach angle gate (normal.z >= -k_attach_overhang_slack);
    // a ceiling underside (normal -z) would fail it.
    std::vector<StructurePrimitive> const structures = {box(0, 0, 0, 1000, 1000, 1000)};
    NearestSurface const near = nearestStructureSurface(structures, pos(0, 0, 1400), 40000.0 * mm);
    ASSERT_TRUE(near.found);
    EXPECT_NEAR(near.normal.z, 1.0, 1e-9);
    EXPECT_GE(near.normal.z, -k_attach_overhang_slack);
    EXPECT_NEAR(asMm(near.distance), 400.0, 1e-6);
}

}  // namespace unbound
