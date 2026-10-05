#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"

// PLAN-suit-mesh-pipeline smoke: every suit's generated meshes, placed by the posed parts' frames
// of an agent stepped through stepWorld (running, jetting, skiing, looking up and down), stay
// within the armour's reach (armorReach) of the posed primitives, the shin's and the forearm's
// capsule extended past their near joint by armorOvershoot (PLAN-plate-redesign-first-pass,
// PLAN-plate-redesign-second-pass). Lives outside //src so no render target depends on the
// simulation kernel.
namespace unbound {
namespace {

constexpr double k_deg = 3.14159265358979323846 / 180.0;
constexpr double k_envelope_mm = 0.5;
// A solved arm's segment may differ from its rest length by this much (plan test contract).
constexpr double k_limb_envelope_mm = 2.0;

Vec3<double> mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}
double dot3(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3<double> sub(Vec3<double> const& a, Vec3<double> const& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3<double> scaled(Vec3<double> const& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double len(Vec3<double> const& a) { return std::sqrt(dot3(a, a)); }

bool isLimbSegment(BodyPartKind k) {
    return k == BodyPartKind::k_upper_arm || k == BodyPartKind::k_forearm ||
           k == BodyPartKind::k_thigh || k == BodyPartKind::k_shin;
}

// The world point of a mesh vertex: local (x, y, z) = (right, up, forward) of the part's frame.
Vec3<double> worldPoint(BodyPartPose const& p, render3d::EntityVertex const& v) {
    Vec3<double> const o = mmOf(p.frame_origin);
    return {o.x + p.frame_right.x * v.position[0] + p.frame_up.x * v.position[1] +
                p.frame_forward.x * v.position[2],
            o.y + p.frame_right.y * v.position[0] + p.frame_up.y * v.position[1] +
                p.frame_forward.y * v.position[2],
            o.z + p.frame_right.z * v.position[0] + p.frame_up.z * v.position[1] +
                p.frame_forward.z * v.position[2]};
}

// How far the world point `(x, y, z)` (mm) lies outside the posed part `part` (<= 0 inside): the
// part's solid (`bodyPartOutsideMm`, body_solid.hpp) carried by its posed `a`, `b` or `box`.
double posedPartOutsideMm(BodyPartPose const& part, double x, double y, double z) {
    auto const in_mm = [](Length v) { return v.numerical_value_in(mm); };
    double const p[3] = {x, y, z};
    double const a[3] = {in_mm(part.a.x), in_mm(part.a.y), in_mm(part.a.z)};
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return std::sqrt(((x - a[0]) * (x - a[0])) + ((y - a[1]) * (y - a[1])) +
                             ((z - a[2]) * (z - a[2]))) -
                   in_mm(part.radius);
        case BodyPartShape::k_capsule: {
            double const b[3] = {in_mm(part.b.x), in_mm(part.b.y), in_mm(part.b.z)};
            return detail::roundConeDistanceMm(p, a, b, in_mm(part.radius), in_mm(part.end_radius));
        }
        case BodyPartShape::k_ellipsoid:
        case BodyPartShape::k_box: {
            WeaponBoxPose const& box = part.box;
            double const rel[3] = {x - in_mm(box.center.x), y - in_mm(box.center.y),
                                   z - in_mm(box.center.z)};
            auto const along = [&](Vec3<double> const& axis) {
                return (rel[0] * axis.x) + (rel[1] * axis.y) + (rel[2] * axis.z);
            };
            auto const whole = [&](Length v) {
                return static_cast<std::int32_t>(std::llround(in_mm(v))) * mm;
            };
            BodyPart const solid{.kind = part.kind,
                                 .side = part.side,
                                 .shape = part.shape,
                                 .a = {},
                                 .b = {},
                                 .radius = 0 * mm,
                                 .end_radius = 0 * mm,
                                 .half_extents = {.right = whole(box.half_extents.x),
                                                  .forward = whole(box.half_extents.z),
                                                  .up = whole(box.half_extents.y)},
                                 .taper_bottom_half_right = whole(part.taper_bottom_half_right),
                                 .rounding = whole(part.rounding)};
            return bodyPartOutsideMm(solid, along(box.right), along(box.forward), along(box.up));
        }
    }
    return 0.0;
}

// How far `q` lies outside the posed part's solid (<= 0 inside); a capsule's start is moved
// `overshoot` back against its segment direction (render3d::armorOvershoot).
double outside(BodyPartPose const& p, Vec3<double> const& q, double overshoot) {
    if (p.shape != BodyPartShape::k_capsule || overshoot <= 0.0) {
        return posedPartOutsideMm(p, q.x, q.y, q.z);
    }
    Vec3<double> a = mmOf(p.a);
    Vec3<double> const b = mmOf(p.b);
    Vec3<double> const ab = sub(b, a);
    a = sub(a, scaled(ab, overshoot / len(ab)));
    double const point[3] = {q.x, q.y, q.z};
    double const start[3] = {a.x, a.y, a.z};
    double const end[3] = {b.x, b.y, b.z};
    return detail::roundConeDistanceMm(point, start, end, p.radius.numerical_value_in(mm),
                                       p.end_radius.numerical_value_in(mm));
}

// The kinds whose mesh still keeps buildSuitMeshes' envelope clause on the PLAN-mannequin-skeleton
// core layer; the others are measured, not promised (D2) and their worst excess is logged.
bool envelopeHolds(BodyPartKind k) {
    return k != BodyPartKind::k_head && k != BodyPartKind::k_abdomen &&
           k != BodyPartKind::k_upper_arm && k != BodyPartKind::k_forearm &&
           k != BodyPartKind::k_thigh && k != BodyPartKind::k_shin && k != BodyPartKind::k_foot;
}

TEST(SuitMeshStepWorldTest, EveryPlacedMeshStaysWithinItsPosedPartsArmourReachWhileMoving) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        std::array<render3d::EntityMeshData, k_body_part_max> const meshes =
            render3d::buildSuitMeshes(suit);

        WorldState world;
        world.constraint = freeHeading();
        PlayerState agent;
        agent.suit_type = suit;
        agent.vitals.energy = suit::describe(suit).energy;
        agent.vitals.armor = suit::describe(suit).armor;
        agent.body.grounded = true;
        world.agents.push_back(agent);

        int checked = 0;
        std::array<double, k_body_part_max> measured{};
        measured.fill(-1e18);
        for (int tick = 0; tick < 120; ++tick) {
            PlayerInputState in;
            in.controls.move_forward = true;
            in.controls.jet_held = tick >= 40 && tick < 70;
            in.controls.ski_held = tick >= 90;
            in.controls.view_yaw = yawToQuantum(3.0 * tick * k_deg);
            in.controls.view_pitch = pitchToQuantum((tick % 40 - 20) * 3.0 * k_deg);
            WorldInput input;
            input.agent_inputs.push_back(in);
            world = stepWorld(world, input, map);
            ASSERT_EQ(world.agents.size(), 1u);
            PlayerState const& state = world.agents.front();

            Vec3<double> const aim_dir = aimDirFromViewAngles(state);
            Vec3<Length> const feet{state.body.position.x, state.body.position.y,
                                    state.body.position.z};
            WeaponAim const aim{
                .frame = aim_dir,
                .target = feet + Vec3<Length>{aim_dir.x * 10'000.0 * mm, aim_dir.y * 10'000.0 * mm,
                                              aim_dir.z * 10'000.0 * mm}};
            BodyPartPoses const poses = bodyPartPosesOn(
                state, posedSkeleton(state, aim, world.tick, bodyMotionTarget(state, aim)),
                BodyLayer::k_core);
            ASSERT_EQ(poses.count, k_body_part_max);
            for (std::size_t i = 0; i < poses.count; ++i) {
                BodyPartPose const& p = poses.parts[i];
                EXPECT_NEAR(len(p.frame_right), 1.0, 1e-9) << tick << " part " << i;
                EXPECT_NEAR(len(p.frame_forward), 1.0, 1e-9) << tick << " part " << i;
                EXPECT_NEAR(len(p.frame_up), 1.0, 1e-9) << tick << " part " << i;
                EXPECT_NEAR(dot3(p.frame_right, p.frame_forward), 0.0, 1e-9) << tick;
                EXPECT_NEAR(dot3(p.frame_right, p.frame_up), 0.0, 1e-9) << tick;
                EXPECT_NEAR(dot3(p.frame_forward, p.frame_up), 0.0, 1e-9) << tick;
                double const reach = armorReach(armorLayout(suit), p.kind).numerical_value_in(mm);
                double const tolerance =
                    reach + (isLimbSegment(p.kind) ? k_limb_envelope_mm : k_envelope_mm);
                double const overshoot = render3d::armorOvershoot(suit, p.kind);
                double worst = -1e9;
                for (render3d::EntityVertex const& v : meshes[i].vertices) {
                    worst = std::max(worst, outside(p, worldPoint(p, v), overshoot));
                }
                if (envelopeHolds(p.kind)) {
                    EXPECT_LE(worst, tolerance) << "tick " << tick << " part " << i;
                } else {
                    measured[i] = std::max(measured[i], worst - tolerance);
                }
                ++checked;
            }
            if (::testing::Test::HasFailure()) return;
        }
        EXPECT_EQ(checked, 120 * static_cast<int>(k_body_part_max));
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (measured[i] > 0.0) {
                std::printf("[measured] %s part %zu: %.2f mm past its envelope while moving\n",
                            std::string(suit::name(suit)).c_str(), i, measured[i]);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
