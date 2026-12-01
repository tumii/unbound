/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/ski_dish.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/shell/ego_context.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Smoke test, through stepWorld and the pure animation and render
// functions the app draws with: a light falls onto a floor with ski held (it prepares, crouching,
// before it skis, and the lens top sits at its feet), then skis off the lock smoke test's ramp
// and attach-key locks onto the wall (the steadying jets, the leaned board and the first-person
// tilt).
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_id = 7;

// app/ski_lock_smoke_test.cc's ramp and wall: the ramp descends along -x to a lip; the wall runs
// along x on the +y side of the path, its -y face 250 mm beyond the capsule.
constexpr double k_lip_x_mm = 4000.0;
constexpr double k_lip_z_mm = 3000.0;
constexpr double k_ramp_len_mm = 8000.0;
constexpr double k_ramp_drop_mm = 2000.0;
constexpr double k_wall_gap_mm = 250.0;

double lightRadiusMm() {
    return suitCapsule(suit::SuitType::k_light).radiusMm().numerical_value_in(mm);
}

GameMap flatOnly() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

GameMap rampIntoWall() {
    GameMap map = flatOnly();
    StructurePrimitive ramp;
    ramp.kind = StructureKind::k_wedge;
    ramp.center_x_mm = k_lip_x_mm + k_ramp_len_mm / 2.0;
    ramp.center_y_mm = -1000.0;
    ramp.center_z_mm = k_lip_z_mm + k_ramp_drop_mm / 2.0;
    ramp.half_x_mm = k_ramp_len_mm / 2.0;
    ramp.half_y_mm = 1000.0;
    ramp.half_z_mm = k_ramp_drop_mm / 2.0;
    map.structures.push_back(ramp);

    StructurePrimitive wall;
    double const face_y = lightRadiusMm() + k_wall_gap_mm;
    wall.kind = StructureKind::k_box;
    wall.center_y_mm = face_y + 1000.0;
    wall.center_z_mm = 6000.0;
    wall.half_x_mm = 30'000.0;
    wall.half_y_mm = 1000.0;
    wall.half_z_mm = 6000.0;
    map.structures.push_back(wall);
    return map;
}

PlayerState lightAt(double x_mm, double z_mm) {
    PlayerState body;
    body.spawn.agent_id = k_id;
    body.spawn.suit_type = suit::SuitType::k_light;
    body.live.vitals.armor = suit::describe(body.spawn.suit_type).armor;
    body.live.vitals.energy = suit::describe(body.spawn.suit_type).energy;
    body.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), exactLengthFromMm(0),
                               exactLengthFromMm(std::llround(z_mm))};
    body.live.body.prev_position = body.live.body.position;
    return body;
}

PlayerState const* findAgent(WorldState const& w) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == k_id) return &a;
    }
    return nullptr;
}

ActionLevels with(std::initializer_list<InputAction> actions) {
    ActionLevels levels{};
    for (InputAction a : actions) levels[static_cast<std::size_t>(a)] = true;
    return levels;
}

Vec3d feetMm(PlayerState const& s) {
    return Vec3d{static_cast<double>(s.live.body.position.x.numerical_value_in(mm)),
                 static_cast<double>(s.live.body.position.y.numerical_value_in(mm)),
                 static_cast<double>(s.live.body.position.z.numerical_value_in(mm))};
}

Vec3d mmOf(Vec3<Length> const& p) {
    return Vec3d{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                 p.z.numerical_value_in(mm)};
}

void expectNear(Vec3d const& a, Vec3d const& b, double tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

WeaponAim aimAlong(MouseLookAngles const& view) {
    Vec3<double> const frame = aimDirFromYawPitch(view.yaw_radians, view.pitch_radians);
    return WeaponAim{.frame = frame, .target = frame * (10'000.0 * mm)};
}

TEST(SkiBoardSmokeTest, PrepareLandSkiThenLockWithALeanedBoardAndSteadyingJets) {
    MouseLookAngles const view{std::numbers::pi, 0.0};  // look along -x
    WeaponAim const aim = aimAlong(view);

    // 1-2. A fall onto the floor with ski held: it prepares (crouching) before it skis, then the
    // lens top is at its feet.
    {
        GameMap const map = flatOnly();
        WorldState world;
        world.agents = {lightAt(0.0, 3.0 * Length{k_ski_prepare_range}.numerical_value_in(mm))};
        world.rules.constraint = freeHeading();
        bool prepared_first = false;
        bool skied = false;
        WorldPresentation folded;
        for (int t = 0; t < 300 && !skied; ++t) {
            PlayerInputState in;
            in.controls.ski_held = true;
            in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t + 1) * k_physics_tick_ns);
            WorldInput input;
            input.agent_inputs.push_back(in);
            WorldState const before = world;
            WorldStepEvents events;
            world = stepWorld(world, input, map, nullptr, &events);
            folded = foldWorldPresentation(folded, before, world, events);
            PlayerState const* me = findAgent(world);
            ASSERT_NE(me, nullptr);
            AgentPresentation const presentation = presentationOf(folded, me->spawn.agent_id);
            if (presentation.ski_preparing) {
                prepared_first = true;
                EXPECT_QUANTITY_EQ(bodyMotionTarget(*me, aim, presentation).drop,
                                   crouchDrop(suit::SuitType::k_light));
            }
            if (me->live.body.skiing) {
                skied = true;
                std::optional<render::SkiDishPose> const lens =
                    render::skiDishPose(*me, map, presentation);
                ASSERT_TRUE(lens.has_value());
                expectNear(lens->bottom_mm + lens->up * lens->height_mm, feetMm(*me), 1e-9);
            }
        }
        EXPECT_TRUE(prepared_first) << "never prepared before landing";
        ASSERT_TRUE(skied) << "never landed on skis";
    }

    // 3. Off the ramp onto the wall with the attach key; hold until a steadying tick.
    GameMap const map = rampIntoWall();
    WorldState world;
    world.agents = {
        lightAt(k_lip_x_mm + 0.8 * k_ramp_len_mm, k_lip_z_mm + 0.8 * k_ramp_drop_mm + 50.0)};
    world.rules.constraint = freeHeading();
    KeyMapper mapper;
    KeymapSettings settings;
    settings.attach_mode = AttachMode::k_hold;
    settings.attach_with_ski = false;
    bool pressed = false;
    std::optional<PlayerState> assisted;
    AgentPresentation assisted_presentation;
    WorldPresentation folded;
    for (int t = 0; t < 1000 && !assisted; ++t) {
        PlayerState const* me = findAgent(world);
        ASSERT_NE(me, nullptr);
        std::optional<Vec3<double>> const face = skiLockFaceNear(*me, map, map.structures);
        SessionView sv;
        sv.local.has_body = true;
        sv.local.state = *me;
        std::optional<Vec3d> face_d;
        if (face) face_d = Vec3d{face->x, face->y, face->z};
        EgoContext const ego = app::egoContextFrom(sv, face_d);
        if (!me->live.body.ski_locked && face.has_value() && face->y < -0.9 && !pressed) {
            pressed = true;
        }
        ActionLevels const levels = pressed ? with({InputAction::k_ski, InputAction::k_attach})
                                            : with({InputAction::k_ski});
        PlayerInputState const in = mapper.map(
            levels, ego, settings,
            tickFromNanos(static_cast<std::int64_t>(t + 1) * k_physics_tick_ns), Vec3d{}, view);
        WorldInput input;
        input.agent_inputs.push_back(in);
        WorldState const before = world;
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        folded = foldWorldPresentation(folded, before, world, events);
        PlayerState const* next = findAgent(world);
        ASSERT_NE(next, nullptr);
        AgentPresentation const presentation = presentationOf(folded, next->spawn.agent_id);
        if (next->live.body.ski_locked && presentation.ski_lock_assisting) {
            assisted = *next;
            assisted_presentation = presentation;
        }
    }
    ASSERT_TRUE(pressed) << "never came within reach of the wall";
    ASSERT_TRUE(assisted.has_value()) << "never locked with the steadying jets on";
    PlayerState const& s = *assisted;
    ASSERT_LT(s.live.body.ski_normal.y, -0.99);  // the wall's face, outward -y

    BodyMotion const target = bodyMotionTarget(s, aim, assisted_presentation);
    BoneFrame const sole = bodySoleFrame(s, aim.frame, target);
    // The heading may still be turning onto the line here, so the board's lean is measured against
    // the face: turning within the face keeps it at the level board's.
    std::optional<Vec3<double>> const level = skiLockLeanUp(s, k_ski_lock_foot_lean);
    ASSERT_TRUE(level.has_value());
    Vec3<double> const n = s.live.body.ski_normal;
    EXPECT_NEAR(dot(sole.up, n), dot(*level, n), 1e-3);
    EXPECT_LT(sole.up.y, 0.0) << "the board's sole faces the face";
    Vec3d const sole_mm = mmOf(sole.origin);
    Vec3d const feet = feetMm(s);
    EXPECT_LT(std::hypot(sole_mm.x - feet.x, sole_mm.y - feet.y), lightRadiusMm());

    std::optional<render::SkiDishPose> const lens =
        render::skiDishPose(s, map, assisted_presentation);
    ASSERT_TRUE(lens.has_value());
    Vec3d const up{sole.up.x, sole.up.y, sole.up.z};
    render::SkiDishPose const leaned =
        render::leanedSkiDish(*lens, render::SkiDiscLean{sole_mm, up});
    expectNear(leaned.up, up, 1e-12);
    expectNear(leaned.bottom_mm + leaned.up * leaned.height_mm, sole_mm, 1e-9);

    render::ThrusterDemand const demand = render::thrusterDemand(s, assisted_presentation, sole.up);
    EXPECT_TRUE(demand.lit);
    expectNear(Vec3d{demand.exhaust.x, demand.exhaust.y, demand.exhaust.z},
               Vec3d{up.x, up.y, -up.z}, 1e-12);
    EXPECT_LT(demand.exhaust.z, 0.0) << "the exhaust points down";
    EXPECT_LT(demand.exhaust.y, 0.0) << "the exhaust points away from the face";

    EXPECT_NE(target.board_roll, 0.0);
    EXPECT_NEAR(render::firstPersonTiltRad(target.board_roll, 33), target.board_roll * 33 / 100.0,
                1e-12);
    EXPECT_NEAR(render::firstPersonTiltRad(target.board_roll, 100), target.board_roll, 1e-12);
}

}  // namespace
}  // namespace unbound
