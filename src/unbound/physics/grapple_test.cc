/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/grapple.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// grappleCast's own \detail: a sphere of
// weapon::describe(weapon::ProjectileType::k_grapple_hook).radius swept from origin along dir for
// range_mm against solids (map structures + deployables), every agent but self and the free flags;
// the nearest hit wins. Terrain and region walls come from the map: ground nearer than every hit
// stops the hook, and with neither the cast ends at the full range.
//
// Solids are met exactly at any range. Agents and flags are met by a sampled sweep in segments of
// about 1 m, so their distance may be late by up to half the combined radius of hook and body,
// whatever range_mm is.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

Vec3Point<ExactLength> const k_k_origin{0 * mm, 0 * mm, 1000 * mm};
Vec3<double> const k_k_dir_plus_x{1.0, 0.0, 0.0};
MilliMeterF64 const k_k_short_range = 12000.0 * mm;

// A flat floor at z = 0, well below every horizontal cast in this file (k_k_origin sits at z =
// 1000mm) -- the ground-outcome check (clearanceAlong) never fires for a
// level ray at this height, so this map is a drop-in "no terrain in the way" fixture for every
// existing horizontal-cast test below.
GameMap const k_k_flat_map = flatFloor();

// A box straddling y = 0 and z = center_z_mm +/- half_z_mm, at center_x_mm along the cast line.
StructurePrimitive makeBox(double center_x_mm, double half_x_mm, double half_y_mm, double half_z_mm,
                           double center_z_mm = 1000.0) {
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = center_x_mm;
    box.center_y_mm = 0.0;
    box.center_z_mm = center_z_mm;
    box.half_x_mm = half_x_mm;
    box.half_y_mm = half_y_mm;
    box.half_z_mm = half_z_mm;
    return box;
}

// An agent whose capsule (built from its own suit) is vertically CENTERED at
// `capsule_center_z_mm` -- so a caller can aim a level ray at any fixed z and be sure it actually
// crosses the capsule, without hand-tuning per-suit radius/height numbers into the fixture.
PlayerState makeAgentWithCapsuleCenterAt(std::uint64_t id, double x_mm, double capsule_center_z_mm,
                                         suit::SuitType suit = suit::SuitType::k_light) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    double const feet_z_mm =
        capsule_center_z_mm - suit::describe(suit).height.numerical_value_in(mm) * 0.5;
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                                  exactLengthFromMm(std::llround(feet_z_mm))};
    p.live.body.prev_position = p.live.body.position;
    return p;
}

// (a) A structure ahead of the cast: the anchor lands near its near face, well short of its far
// face -- not the range end, not tunneled through.
TEST(GrappleCastTest, HitsAStructureAheadNearItsNearFace) {
    std::vector<StructurePrimitive> const solids = {makeBox(10500.0, 500.0, 1000.0, 1000.0)};
    std::vector<PlayerState> const agents;

    GrappleHit const hit =
        grappleCast(k_k_origin, k_k_dir_plus_x, k_k_short_range, k_k_flat_map, solids, agents,
                    /*self=*/0, std::span<FlagState const>{});
    Vec3Point<ExactLength> const& anchor = hit.anchor;

    EXPECT_NEAR(toMillimeters(anchor.x), 10000.0, 400.0);
    EXPECT_LT(toMillimeters(anchor.x), 11000.0) << "must stop at/before the box, not tunnel in";
    EXPECT_NEAR(toMillimeters(anchor.y), 0.0, 5.0);
}

// (b) An agent ahead, a structure well behind it -- the nearer agent wins; the anchor is the
// agent's own capsule CENTRE (the cord pulls at the centre of mass, not the
// surface point), so the expected x is exact rather than a sweep-resolution-bounded estimate.
TEST(GrappleCastTest, HitsTheNearerAgentAheadOfAFartherStructure) {
    std::vector<StructurePrimitive> const solids = {makeBox(20500.0, 500.0, 1000.0, 1000.0)};
    std::vector<PlayerState> const agents = {
        makeAgentWithCapsuleCenterAt(/*id=*/7, 5000.0, 1000.0)};

    GrappleHit const hit =
        grappleCast(k_k_origin, k_k_dir_plus_x, k_k_short_range, k_k_flat_map, solids, agents,
                    /*self=*/0, std::span<FlagState const>{});
    Vec3Point<ExactLength> const& anchor = hit.anchor;

    EXPECT_EQ(hit.kind, GrappleTargetKind::k_agent);
    EXPECT_EQ(hit.target_id, 7u);
    EXPECT_NEAR(toMillimeters(anchor.x), 5000.0, 1.0);
    EXPECT_NEAR(toMillimeters(anchor.z), 1000.0, 1.0);
    EXPECT_LT(toMillimeters(anchor.x), 20000.0) << "the nearer agent must win over the farther box";
}

// (c) The caster's own capsule sits right at the origin -- self is excluded, so with nothing else
// in the path the cast reaches the full range end rather than reporting an immediate self-hit.
// Uses the real production range: a pure miss is exact regardless of range.
TEST(GrappleCastTest, TheCastersOwnCapsuleAtTheOriginIsNeverHit) {
    std::vector<StructurePrimitive> const solids;
    std::vector<PlayerState> const agents = {makeAgentWithCapsuleCenterAt(/*id=*/42, 0.0, 1000.0)};

    GrappleHit const hit = grappleCast(k_k_origin, k_k_dir_plus_x, weapon::k_grapple_spec.range,
                                       k_k_flat_map, solids, agents,
                                       /*self=*/42, std::span<FlagState const>{});
    Vec3Point<ExactLength> const& anchor = hit.anchor;

    double const expected_x_mm = weapon::k_grapple_spec.range.numerical_value_in(mm);
    EXPECT_NEAR(toMillimeters(anchor.x), expected_x_mm, 1.0);
    EXPECT_NEAR(toMillimeters(anchor.y), 0.0, 1.0);
    EXPECT_NEAR(toMillimeters(anchor.z), 1000.0, 1.0);
}

// (d) Nothing at all in the path -- the full range end, exactly (no substep approximation is
// involved on a miss).
TEST(GrappleCastTest, NothingInThePathReturnsTheFullRangeEnd) {
    std::vector<StructurePrimitive> const solids;
    std::vector<PlayerState> const agents;

    GrappleHit const hit = grappleCast(k_k_origin, k_k_dir_plus_x, weapon::k_grapple_spec.range,
                                       k_k_flat_map, solids, agents,
                                       /*self=*/0, std::span<FlagState const>{});
    Vec3Point<ExactLength> const& anchor = hit.anchor;

    double const expected_x_mm = weapon::k_grapple_spec.range.numerical_value_in(mm);
    EXPECT_NEAR(toMillimeters(anchor.x), expected_x_mm, 1.0);
    EXPECT_NEAR(toMillimeters(anchor.y), 0.0, 1.0);
    EXPECT_NEAR(toMillimeters(anchor.z), 1000.0, 1.0);
}

// (e) Terrain counts as "ground" -- aiming straight down at open terrain
// (nothing in solids/agents) stops at the ground (a k_ground outcome, kind stays k_none) instead
// of reaching the range end.
TEST(GrappleCastTest, AimingDownAtOpenGroundStopsAtTheGroundAsAGroundHit) {
    std::vector<StructurePrimitive> const solids;
    std::vector<PlayerState> const agents;
    Vec3<double> const dir_down{0.0, 0.0, -1.0};

    GrappleHit const hit = grappleCast(k_k_origin, dir_down, weapon::k_grapple_spec.range,
                                       k_k_flat_map, solids, agents,
                                       /*self=*/0, std::span<FlagState const>{});

    EXPECT_EQ(hit.outcome, GrappleCastOutcome::k_ground);
    EXPECT_EQ(hit.kind, GrappleTargetKind::k_none);
    EXPECT_NEAR(toMillimeters(hit.anchor.z), 0.0,
                weapon::k_grapple_spec.ground_step.numerical_value_in(mm))
        << "must stop at the floor (z=0), within one march step";
    EXPECT_NEAR(toMillimeters(hit.anchor.x), 0.0, 1.0);
    EXPECT_NEAR(toMillimeters(hit.anchor.y), 0.0, 1.0);
}

// (f) grappleCast's `solids` span carries no structure/deployable tag at all -- whatever
// worldSolids converts a deployable's box into is hit exactly like a map structure. A nearer
// element wins over a farther one regardless of which conceptual "kind" either stands in for or
// where in the span it sits.
TEST(GrappleCastTest, ANearerSolidWinsOverAFartherOneRegardlessOfSpanOrder) {
    std::vector<StructurePrimitive> const solids = {
        makeBox(20500.0, 500.0, 1000.0, 1000.0),
        makeBox(8500.0, 500.0, 1000.0, 1000.0),
    };
    std::vector<PlayerState> const agents;

    GrappleHit const hit =
        grappleCast(k_k_origin, k_k_dir_plus_x, k_k_short_range, k_k_flat_map, solids, agents,
                    /*self=*/0, std::span<FlagState const>{});
    Vec3Point<ExactLength> const& anchor = hit.anchor;

    EXPECT_NEAR(toMillimeters(anchor.x), 8000.0, 400.0);
    EXPECT_LT(toMillimeters(anchor.x), 20000.0) << "the nearer solid must win over the farther one";
}

// --- flag targets (grappleCast's \detail, extended for a k_dropped/
// k_flying flag's pole capsule; a k_home/k_carried flag is never hit). ---

// A dropped flag's pole (an upright capsule from its position to +k_flag_pole_height_mm, radius
// weapon::k_grapple_spec.flag_hit_radius) straight ahead is
// hit: kind k_flag, target_id its index, anchor EXACTLY the pole midpoint (not the sweep's contact
// point -- same "centre, not surface" rule as an agent hit).
TEST(GrappleCastTest, ADroppedFlagStraightAheadIsHitAtItsPoleMidpoint) {
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = Vec3Point<ExactLength>{8000 * mm, 0 * mm, 0 * mm};
    std::vector<FlagState> const flags = {flag};
    std::vector<StructurePrimitive> const solids;
    std::vector<PlayerState> const agents;

    GrappleHit const hit = grappleCast(k_k_origin, k_k_dir_plus_x, weapon::k_grapple_spec.range,
                                       k_k_flat_map, solids, agents,
                                       /*self=*/0, std::span<FlagState const>{flags});

    EXPECT_EQ(hit.kind, GrappleTargetKind::k_flag);
    EXPECT_EQ(hit.target_id, 0u);
    EXPECT_NEAR(toMillimeters(hit.anchor.x), 8000.0, 1.0);
    EXPECT_NEAR(toMillimeters(hit.anchor.y), 0.0, 1.0);
    EXPECT_NEAR(toMillimeters(hit.anchor.z), k_flag_pole_height_mm.numerical_value_in(mm) / 2.0,
                1.0);
}

// Decision 2: a k_home flag "stays nailed to its stand" and a k_carried one is reached only by
// hooking its carrier -- grappleCast itself never hits either phase, so the same pole geometry
// that was a hit above is a clean miss (the full range end) in both phases.
TEST(GrappleCastTest, AHomeOrCarriedFlagIsNeverHit) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_carried}) {
        FlagState flag;
        flag.live.phase = phase;
        flag.live.position = Vec3Point<ExactLength>{8000 * mm, 0 * mm, 0 * mm};
        std::vector<FlagState> const flags = {flag};
        std::vector<StructurePrimitive> const solids;
        std::vector<PlayerState> const agents;

        GrappleHit const hit =
            grappleCast(k_k_origin, k_k_dir_plus_x, weapon::k_grapple_spec.range, k_k_flat_map,
                        solids, agents, /*self=*/0, std::span<FlagState const>{flags});

        EXPECT_EQ(hit.kind, GrappleTargetKind::k_none) << "phase " << static_cast<int>(phase);
        double const expected_x_mm = weapon::k_grapple_spec.range.numerical_value_in(mm);
        EXPECT_NEAR(toMillimeters(hit.anchor.x), expected_x_mm, 1.0)
            << "phase " << static_cast<int>(phase);
    }
}

// Ties: solids beat flags -- a box standing between the origin and a farther dropped flag wins.
TEST(GrappleCastTest, AFlagBehindABoxYieldsTheBoxInstead) {
    std::vector<StructurePrimitive> const solids = {makeBox(8500.0, 500.0, 1000.0, 1000.0)};
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = Vec3Point<ExactLength>{15000 * mm, 0 * mm, 0 * mm};
    std::vector<FlagState> const flags = {flag};
    std::vector<PlayerState> const agents;

    GrappleHit const hit = grappleCast(k_k_origin, k_k_dir_plus_x, weapon::k_grapple_spec.range,
                                       k_k_flat_map, solids, agents,
                                       /*self=*/0, std::span<FlagState const>{flags});

    EXPECT_EQ(hit.kind, GrappleTargetKind::k_world);
    EXPECT_LT(toMillimeters(hit.anchor.x), 15000)
        << "the nearer box must win over the farther flag";
}

// The nearest hit wins regardless of category: a flag closer than an agent beats the agent.
TEST(GrappleCastTest, AFlagCloserThanAnAgentYieldsTheFlag) {
    std::vector<PlayerState> const agents = {makeAgentWithCapsuleCenterAt(7, 15000.0, 1000.0)};
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = Vec3Point<ExactLength>{8000 * mm, 0 * mm, 0 * mm};
    std::vector<FlagState> const flags = {flag};
    std::vector<StructurePrimitive> const solids;

    GrappleHit const hit = grappleCast(k_k_origin, k_k_dir_plus_x, weapon::k_grapple_spec.range,
                                       k_k_flat_map, solids, agents,
                                       /*self=*/0, std::span<FlagState const>{flags});

    EXPECT_EQ(hit.kind, GrappleTargetKind::k_flag);
    EXPECT_EQ(hit.target_id, 0u);
}

// --- GrappleCastOutcome (grappleCast's own \detail: d_solid <= d_ground ->
// k_attached, else a clearanceAlong hit before range -> k_ground, else k_miss). ---

// (a) A shallow (30 deg) downward aim over flat, solid-free terrain: the march finds the ground
// well before the range end -- k_ground, not k_miss, and not tunneling through to some other z.
TEST(GrappleCastOutcomeTest, ShallowDownwardAimOverFlatGroundStopsAtTheGroundOutcome) {
    std::vector<StructurePrimitive> const solids;
    std::vector<PlayerState> const agents;
    // cos(30deg), 0, -sin(30deg) -- already unit length.
    Vec3<double> const dir_down_30deg{0.8660254037844387, 0.0, -0.5};

    GrappleHit const hit = grappleCast(k_k_origin, dir_down_30deg, weapon::k_grapple_spec.range,
                                       k_k_flat_map, solids, agents,
                                       /*self=*/0, std::span<FlagState const>{});

    EXPECT_EQ(hit.outcome, GrappleCastOutcome::k_ground);
    EXPECT_EQ(hit.kind, GrappleTargetKind::k_none);
    EXPECT_NEAR(toMillimeters(hit.anchor.z), 0.0,
                weapon::k_grapple_spec.ground_step.numerical_value_in(mm))
        << "must stop at the floor (z=0), within one march step";
}

// (b) Aiming into open sky with nothing above: a clean k_miss, anchor at the range end.
TEST(GrappleCastOutcomeTest, AimingStraightUpWithNothingAboveIsAMiss) {
    std::vector<StructurePrimitive> const solids;
    std::vector<PlayerState> const agents;
    Vec3<double> const dir_up{0.0, 0.0, 1.0};

    GrappleHit const hit =
        grappleCast(k_k_origin, dir_up, weapon::k_grapple_spec.range, k_k_flat_map, solids, agents,
                    /*self=*/0, std::span<FlagState const>{});

    EXPECT_EQ(hit.outcome, GrappleCastOutcome::k_miss);
    EXPECT_EQ(hit.kind, GrappleTargetKind::k_none);
    double const expected_z_mm = static_cast<double>(toMillimeters(k_k_origin.z)) +
                                 weapon::k_grapple_spec.range.numerical_value_in(mm);
    EXPECT_NEAR(toMillimeters(hit.anchor.z), expected_z_mm, 1.0);
}

// (c) A box ahead on flat, otherwise-clear ground: k_attached at k_world (d_solid <= d_ground
// since there is no ground hit at all along this level ray).
TEST(GrappleCastOutcomeTest, BoxAheadOnFlatGroundYieldsAttachedAtWorldKind) {
    std::vector<StructurePrimitive> const solids = {makeBox(10500.0, 500.0, 1000.0, 1000.0)};
    std::vector<PlayerState> const agents;

    GrappleHit const hit =
        grappleCast(k_k_origin, k_k_dir_plus_x, k_k_short_range, k_k_flat_map, solids, agents,
                    /*self=*/0, std::span<FlagState const>{});

    EXPECT_EQ(hit.outcome, GrappleCastOutcome::k_attached);
    EXPECT_EQ(hit.kind, GrappleTargetKind::k_world);
}

// A map whose floor is flat out to x=4000mm, then ramps up to 1200mm (above the cast's own
// z=1000mm) by x=5000mm and stays elevated beyond that -- a horizontal cast at z=1000mm along +x
// is stopped by the ground itself well before it would ever reach a box placed farther out.
GameMap risingGroundMap() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    double const extent_m = static_cast<double>(k_n - 1) * k_cell / 1000.0;
    map.width_m = extent_m;
    map.depth_m = extent_m;
    map.cell_size_m = k_cell / 1000.0;
    double const half_w_mm = static_cast<double>(k_n - 1) * k_cell / 2.0;
    MapLayer layer;
    layer.grid_width = k_n;
    layer.grid_height = k_n;
    layer.heights_m.resize(static_cast<std::size_t>(k_n) * k_n);
    layer.normals_xyz_m.assign(static_cast<std::size_t>(k_n) * k_n * 3, 0.0f);
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            double const x_mm = static_cast<double>(ix) * k_cell - half_w_mm;
            // Flat (well below the 1000mm cast height) for the near columns, a tall wall (well
            // above it) from x=4000mm on -- the mesh's own interpolation between the x=2000mm and
            // x=4000mm columns is what actually resolves the crossing, so the test below only
            // pins that it lands somewhere in that one-cell span, not an exact millimetre.
            double const height_mm = (x_mm >= 3000.0) ? 3000.0 : 0.0;
            std::size_t const i = static_cast<std::size_t>(iy) * k_n + ix;
            layer.heights_m[i] = static_cast<float>(height_mm / 1000.0);
            layer.normals_xyz_m[i * 3 + 2] = 1.0f;
        }
    }
    map.layers.push_back(layer);
    buildRegionIndex(&map);
    return map;
}

// (d) Terrain rising into the cast's own path before a farther box ever comes into play: the
// ground wins (k_ground), not the box. The exact crossing point depends on the heightmap mesh's
// own interpolation between the x=2000mm (flat) and x=4000mm (wall) columns, so this only pins
// that the hit lands somewhere in that span -- well short of the box at 10000-11000mm -- not an
// exact coordinate.
TEST(GrappleCastOutcomeTest, RisingTerrainBlocksBeforeAFartherBoxYieldingGround) {
    GameMap const map = risingGroundMap();
    std::vector<StructurePrimitive> const solids = {makeBox(10500.0, 500.0, 1000.0, 1000.0)};
    std::vector<PlayerState> const agents;

    GrappleHit const hit =
        grappleCast(k_k_origin, k_k_dir_plus_x, weapon::k_grapple_spec.range, map, solids, agents,
                    /*self=*/0, std::span<FlagState const>{});

    EXPECT_EQ(hit.outcome, GrappleCastOutcome::k_ground);
    EXPECT_EQ(hit.kind, GrappleTargetKind::k_none);
    EXPECT_GT(toMillimeters(hit.anchor.x), 1500.0);
    EXPECT_LT(toMillimeters(hit.anchor.x), 8000.0)
        << "must stop at the rising ground, well short of the box";
}

// --- the solids are swept once and exactly; the nearest of solid, agent and ground wins ---

double hookRadiusMm() {
    return weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
}

// A 20 mm plate square to the unit horizontal `dir`, its near face `face_mm` along `dir` from
// k_k_origin.
StructurePrimitive plateAcross(Vec3<double> const& dir, double face_mm) {
    StructurePrimitive plate = makeBox(0.0, 10.0, 1000.0, 500.0);
    plate.center_x_mm = dir.x * (face_mm + plate.half_x_mm);
    plate.center_y_mm = dir.y * (face_mm + plate.half_x_mm);
    plate.yaw_rad = std::atan2(dir.y, dir.x);
    return plate;
}

GrappleHit castAt(Vec3<double> const& dir, MilliMeterF64 range, GameMap const& map,
                  std::vector<StructurePrimitive> const& solids,
                  std::vector<PlayerState> const& agents) {
    return grappleCast(k_k_origin, dir, range, map, solids, agents, /*self=*/0,
                       std::span<FlagState const>{});
}

double alongMm(GrappleHit const& hit, Vec3<double> const& dir) {
    return dir.x * static_cast<double>(toMillimeters(hit.anchor.x)) +
           dir.y * static_cast<double>(toMillimeters(hit.anchor.y));
}

TEST(GrappleCastExactTest, AThinPlateAnywhereAlongTheRangeStopsTheHookARadiusFromItsFace) {
    MilliMeterF64 const range = weapon::k_grapple_spec.range;
    double const range_mm = range.numerical_value_in(mm);
    double const near_mm = hookRadiusMm() + 5.0;
    double const far_mm = range_mm + hookRadiusMm() - 5.0;
    for (Vec3<double> const& dir : {Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.6, 0.8, 0.0}}) {
        std::vector<double> faces;
        for (double const start : {near_mm, range_mm / 2.0, far_mm - 1500.0}) {
            for (double shift = 0.0; shift < 1500.0; shift += 37.3) faces.push_back(start + shift);
        }
        faces.push_back(far_mm);
        for (double const face_mm : faces) {
            SCOPED_TRACE(::testing::Message() << "face " << face_mm << " dir.y " << dir.y);
            GrappleHit const hit =
                castAt(dir, range, k_k_flat_map, {plateAcross(dir, face_mm)}, {});
            ASSERT_EQ(hit.outcome, GrappleCastOutcome::k_attached);
            EXPECT_EQ(hit.kind, GrappleTargetKind::k_world);
            EXPECT_EQ(hit.target_id, 0u);
            EXPECT_NEAR(alongMm(hit, dir), face_mm - hookRadiusMm(), 1.0);
        }
    }
}

TEST(GrappleCastExactTest, APlateJustOutOfReachOfTheRangeEndIsAMiss) {
    MilliMeterF64 const range = weapon::k_grapple_spec.range;
    double const face_mm = range.numerical_value_in(mm) + hookRadiusMm() + 5.0;
    GrappleHit const hit =
        castAt(k_k_dir_plus_x, range, k_k_flat_map, {plateAcross(k_k_dir_plus_x, face_mm)}, {});
    EXPECT_EQ(hit.outcome, GrappleCastOutcome::k_miss);
}

TEST(GrappleCastExactTest, APlateAtAnAgentsBackLosesToItAndAPlateInFrontOfItWins) {
    double const agent_radius =
        suit::describe(suit::SuitType::k_light).radius.numerical_value_in(mm);
    for (double shift = 0.0; shift < 1000.0; shift += 130.0) {
        SCOPED_TRACE(shift);
        double const agent_x = 5000.0 + shift;
        std::vector<PlayerState> const agents = {makeAgentWithCapsuleCenterAt(7, agent_x, 1000.0)};
        double const agent_front = agent_x - agent_radius;

        GrappleHit const agent_first =
            castAt(k_k_dir_plus_x, k_k_short_range, k_k_flat_map,
                   {plateAcross(k_k_dir_plus_x, agent_x + agent_radius)}, agents);
        EXPECT_EQ(agent_first.kind, GrappleTargetKind::k_agent);
        EXPECT_EQ(agent_first.target_id, 7u);

        GrappleHit const plate_first =
            castAt(k_k_dir_plus_x, k_k_short_range, k_k_flat_map,
                   {plateAcross(k_k_dir_plus_x, agent_front - 100.0)}, agents);
        EXPECT_EQ(plate_first.kind, GrappleTargetKind::k_world);
        EXPECT_NEAR(alongMm(plate_first, k_k_dir_plus_x), agent_front - 100.0 - hookRadiusMm(),
                    1.0);
    }
}

// The documented lateness of an agent's distance: a plate farther than half the combined radius of
// hook and body behind the agent's front never takes the hit.
TEST(GrappleCastExactTest, APlateBeyondHalfTheCombinedRadiusBehindAnAgentsFrontLosesToTheAgent) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        double const agent_radius = suit::describe(suit).radius.numerical_value_in(mm);
        double const lateness = (agent_radius + hookRadiusMm()) / 2.0;
        for (double shift = 0.0; shift < 1000.0; shift += 27.0) {
            SCOPED_TRACE(::testing::Message()
                         << "suit " << static_cast<int>(suit) << " shift " << shift);
            double const agent_x = 5000.0 + shift;
            GrappleHit const hit =
                castAt(k_k_dir_plus_x, k_k_short_range, k_k_flat_map,
                       {plateAcross(k_k_dir_plus_x, agent_x - agent_radius + lateness + 1.0)},
                       {makeAgentWithCapsuleCenterAt(7, agent_x, 1000.0, suit)});
            EXPECT_EQ(hit.kind, GrappleTargetKind::k_agent);
            EXPECT_EQ(hit.target_id, 7u);
        }
    }
}

// The flag's distance may be late by half the combined radius of hook and pole, so a plate farther
// than that behind the pole's front never takes the hit; one in front of the pole always does.
TEST(GrappleCastExactTest, APlateInFrontOfADroppedFlagsPoleWinsAndOneBehindItLoses) {
    double const pole_radius = weapon::k_grapple_spec.flag_hit_radius.numerical_value_in(mm);
    double const lateness = (pole_radius + hookRadiusMm()) / 2.0;
    for (int shift = 0; shift < 1000; shift += 27) {
        SCOPED_TRACE(shift);
        FlagState flag;
        flag.live.phase = FlagPhase::k_dropped;
        flag.live.position =
            Vec3Point<ExactLength>{exactLengthFromMm(5000 + shift), 0 * mm, 0 * mm};
        std::vector<FlagState> const flags = {flag};
        double const pole_front = 5000.0 + shift - pole_radius;
        auto const cast_with_plate_at = [&](double face_mm) {
            std::vector<StructurePrimitive> const solids = {plateAcross(k_k_dir_plus_x, face_mm)};
            return grappleCast(k_k_origin, k_k_dir_plus_x, k_k_short_range, k_k_flat_map, solids,
                               std::vector<PlayerState>{}, /*self=*/0,
                               std::span<FlagState const>{flags});
        };

        GrappleHit const plate_first = cast_with_plate_at(pole_front - 100.0);
        EXPECT_EQ(plate_first.kind, GrappleTargetKind::k_world);
        EXPECT_NEAR(alongMm(plate_first, k_k_dir_plus_x), pole_front - 100.0 - hookRadiusMm(), 1.0);

        for (double const behind_front : {lateness + 1.0, 2.0 * pole_radius}) {
            GrappleHit const flag_first = cast_with_plate_at(pole_front + behind_front);
            EXPECT_EQ(flag_first.kind, GrappleTargetKind::k_flag) << behind_front;
            EXPECT_EQ(flag_first.target_id, 0u);
            EXPECT_NEAR(alongMm(flag_first, k_k_dir_plus_x), 5000.0 + shift, 1.0);
        }
    }
}

TEST(GrappleCastExactTest, TerrainBeforeAnAgentAndAPlateWinsAndBehindEitherOfThemLoses) {
    GameMap const map = risingGroundMap();
    MilliMeterF64 const range = weapon::k_grapple_spec.range;
    PlayerState const beyond = makeAgentWithCapsuleCenterAt(7, 6000.0, 1000.0);
    StructurePrimitive const plate_beyond = plateAcross(k_k_dir_plus_x, 7000.0);
    StructurePrimitive const plate_before = plateAcross(k_k_dir_plus_x, 1000.0);

    GrappleHit const ground = castAt(k_k_dir_plus_x, range, map, {plate_beyond}, {beyond});
    EXPECT_EQ(ground.outcome, GrappleCastOutcome::k_ground);
    EXPECT_EQ(ground.kind, GrappleTargetKind::k_none);

    GrappleHit const plate =
        castAt(k_k_dir_plus_x, range, map, {plate_beyond, plate_before}, {beyond});
    EXPECT_EQ(plate.kind, GrappleTargetKind::k_world);
    EXPECT_EQ(plate.target_id, 1u);

    PlayerState const before = makeAgentWithCapsuleCenterAt(8, 1000.0, 1000.0);
    GrappleHit const agent = castAt(k_k_dir_plus_x, range, map, {plate_beyond}, {beyond, before});
    EXPECT_EQ(agent.kind, GrappleTargetKind::k_agent);
    EXPECT_EQ(agent.target_id, 8u);
}

// A box whose near face is closer to the origin than the hook's radius, cast at, along and away
// from; a second plate and an agent farther along the cast must not take the hit.
TEST(GrappleCastExactTest, AHookStartingInTouchWithASolidAttachesWhereItStarts) {
    StructurePrimitive const touched = makeBox(500.0 + hookRadiusMm() - 2.0, 500.0, 500.0, 500.0);
    std::vector<PlayerState> const agents = {makeAgentWithCapsuleCenterAt(7, -4000.0, 1000.0)};
    for (Vec3<double> const& dir :
         {Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0}, Vec3<double>{-1.0, 0.0, 0.0}}) {
        SCOPED_TRACE(::testing::Message() << "dir " << dir.x << ' ' << dir.y);
        GrappleHit const hit = castAt(dir, weapon::k_grapple_spec.range, k_k_flat_map,
                                      {plateAcross(dir, 3000.0), touched}, agents);
        EXPECT_EQ(hit.outcome, GrappleCastOutcome::k_attached);
        EXPECT_EQ(hit.kind, GrappleTargetKind::k_world);
        EXPECT_EQ(hit.target_id, 1u);
        EXPECT_QUANTITY_EQ(k_k_origin.x, hit.anchor.x);
        EXPECT_QUANTITY_EQ(k_k_origin.y, hit.anchor.y);
        EXPECT_QUANTITY_EQ(k_k_origin.z, hit.anchor.z);
    }
}

// --- hookLaunchVelocity ---

TEST(HookLaunchVelocityTest, IsTheShooterVelocityPlusTheAimTimesTheRowLaunchSpeed) {
    LaunchBasis basis;
    basis.origin = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1000 * mm};
    basis.aim_target = Vec3Point<ExactLength>{3000 * mm, 4000 * mm, 1000 * mm};
    basis.shooter_velocity = Vec3<ExactSpeed>{1000 * mm / s, -2000 * mm / s, 500 * mm / s};
    Speed const launch = weapon::describe(weapon::WeaponType::k_grapple).launch_speed;

    Vec3<ExactSpeed> const v = hookLaunchVelocity(basis);

    Speed const one = 1.0 * mm / s;
    EXPECT_QUANTITY_NEAR(Speed{basis.shooter_velocity.x} + launch * 0.6, Speed{v.x}, one);
    EXPECT_QUANTITY_NEAR(Speed{basis.shooter_velocity.y} + launch * 0.8, Speed{v.y}, one);
    EXPECT_QUANTITY_NEAR(Speed{basis.shooter_velocity.z}, Speed{v.z}, one);
}

// --- stepHookFlight ---

Vec3Point<ExactLength> mmPoint(std::int64_t x, std::int64_t y, std::int64_t z) {
    return {exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

TEST(StepHookFlightTest, OpenAirLosesGravityTimesATickOfVerticalSpeedAndMovesToTheEnd) {
    std::vector<PlayerState> const agents;
    Vec3Point<ExactLength> const start = mmPoint(0, 0, 10000);
    Vec3<ExactSpeed> const v0{20000 * mm / s, 0 * mm / s, 5000 * mm / s};

    HookFlightTick const t =
        stepHookFlight(start, v0, k_k_flat_map, {}, agents, 0, std::span<FlagState const>{});

    EXPECT_FALSE(t.hit.has_value());
    EXPECT_QUANTITY_EQ(v0.x, t.velocity.x);
    EXPECT_QUANTITY_EQ(v0.y, t.velocity.y);
    EXPECT_QUANTITY_NEAR(Speed{v0.z} - k_gravity * k_physics_tick, Speed{t.velocity.z},
                         0.5 * mm / s);
    Vec3<Length> const step{Speed{t.velocity.x} * k_physics_tick,
                            Speed{t.velocity.y} * k_physics_tick,
                            Speed{t.velocity.z} * k_physics_tick};
    EXPECT_QUANTITY_NEAR(Length{start.x} + step.x, Length{t.position.x}, 0.5 * mm);
    EXPECT_QUANTITY_NEAR(Length{start.y} + step.y, Length{t.position.y}, 0.5 * mm);
    EXPECT_QUANTITY_NEAR(Length{start.z} + step.z, Length{t.position.z}, 0.5 * mm);
}

TEST(StepHookFlightTest, HittingABoxAttachesAtTheHitAnchor) {
    std::vector<StructurePrimitive> const solids = {makeBox(1000.0, 400.0, 1000.0, 1000.0)};
    std::vector<PlayerState> const agents;
    HookFlightTick const t = stepHookFlight(
        mmPoint(0, 0, 1000), Vec3<ExactSpeed>{100000 * mm / s, 0 * mm / s, 0 * mm / s},
        k_k_flat_map, solids, agents, 0, std::span<FlagState const>{});
    ASSERT_TRUE(t.hit.has_value());
    EXPECT_EQ(t.hit->outcome, GrappleCastOutcome::k_attached);
    EXPECT_EQ(t.hit->kind, GrappleTargetKind::k_world);
    EXPECT_EQ(t.hit->target_id, 0U);
    EXPECT_QUANTITY_EQ(t.hit->anchor.x, t.position.x);
    EXPECT_QUANTITY_EQ(t.hit->anchor.y, t.position.y);
    EXPECT_QUANTITY_EQ(t.hit->anchor.z, t.position.z);
    EXPECT_LT(toMillimeters(t.position.x), 1000.0) << "stops before the box's far side";
}

TEST(StepHookFlightTest, DivingIntoTheTerrainIsAGroundStop) {
    std::vector<PlayerState> const agents;
    HookFlightTick const t = stepHookFlight(
        mmPoint(0, 0, 300), Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -100000 * mm / s},
        k_k_flat_map, {}, agents, 0, std::span<FlagState const>{});
    ASSERT_TRUE(t.hit.has_value());
    EXPECT_EQ(t.hit->outcome, GrappleCastOutcome::k_ground);
    EXPECT_QUANTITY_EQ(t.hit->anchor.z, t.position.z);
}

TEST(StepHookFlightTest, AnotherAgentInTheSegmentIsHookedButTheOwnerIsIgnored) {
    std::vector<PlayerState> const agents = {makeAgentWithCapsuleCenterAt(7, 600.0, 1000.0)};
    Vec3<ExactSpeed> const v{100000 * mm / s, 0 * mm / s, 0 * mm / s};

    HookFlightTick const other = stepHookFlight(mmPoint(0, 0, 1000), v, k_k_flat_map, {}, agents,
                                                /*self=*/1, std::span<FlagState const>{});
    ASSERT_TRUE(other.hit.has_value());
    EXPECT_EQ(other.hit->kind, GrappleTargetKind::k_agent);
    EXPECT_EQ(other.hit->target_id, 7U);

    HookFlightTick const own = stepHookFlight(mmPoint(0, 0, 1000), v, k_k_flat_map, {}, agents,
                                              /*self=*/7, std::span<FlagState const>{});
    EXPECT_FALSE(own.hit.has_value());
}

TEST(StepHookFlightTest, ASubMillimetreSegmentIsNotSweptEvenInsideABox) {
    std::vector<StructurePrimitive> const solids = {makeBox(0.0, 1000.0, 1000.0, 1000.0)};
    std::vector<PlayerState> const agents;
    // 98 mm/s up cancels a tick of gravity to within the rounding; 30 mm/s moves 0.3 mm.
    HookFlightTick const t =
        stepHookFlight(mmPoint(0, 0, 1000), Vec3<ExactSpeed>{30 * mm / s, 0 * mm / s, 98 * mm / s},
                       k_k_flat_map, solids, agents, 0, std::span<FlagState const>{});
    EXPECT_FALSE(t.hit.has_value());
    EXPECT_NEAR(toMillimeters(t.position.x), 0.0, 1.0);
}

}  // namespace
}  // namespace unbound
