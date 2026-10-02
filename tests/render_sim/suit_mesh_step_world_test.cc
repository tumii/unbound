#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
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

// How far `q` lies outside the posed part's primitive (<= 0 inside); a capsule's start is moved
// `overshoot` back against its segment direction (render3d::armorOvershoot).
double outside(BodyPartPose const& p, Vec3<double> const& q, double overshoot) {
    Vec3<double> a = mmOf(p.a);
    if (p.shape == BodyPartShape::k_capsule && overshoot > 0.0) {
        Vec3<double> const ab = sub(mmOf(p.b), a);
        a = sub(a, scaled(ab, overshoot / len(ab)));
    }
    double const r = p.radius.numerical_value_in(mm);
    switch (p.shape) {
        case BodyPartShape::k_sphere:
            return len(sub(q, a)) - r;
        case BodyPartShape::k_capsule:
        case BodyPartShape::k_cylinder: {
            Vec3<double> const ab = sub(mmOf(p.b), a);
            double const l = len(ab);
            if (l <= 0.0) return len(sub(q, a)) - r;
            double const t = dot3(sub(q, a), ab) / l;
            double const tc = std::clamp(t, 0.0, l);
            double const radial = len(sub(sub(q, a), scaled(ab, tc / l)));
            if (p.shape == BodyPartShape::k_capsule) return radial - r;
            double const off_axis = len(sub(sub(q, a), scaled(ab, t / l)));
            return std::max({off_axis - r, -t, t - l});
        }
        case BodyPartShape::k_box: {
            Vec3<double> const d = sub(q, mmOf(p.box.center));
            Vec3<double> const h = mmOf(p.box.half_extents);  // x right, y up, z forward
            double const along_up = dot3(d, p.box.up);
            double half_right = h.x;
            double const bottom = p.taper_bottom_half_right.numerical_value_in(mm);
            if (bottom > 0.0) {
                double const share = std::clamp((along_up + h.y) / (2.0 * h.y), 0.0, 1.0);
                half_right = bottom + (h.x - bottom) * share;
            }
            return std::max({std::abs(dot3(d, p.box.right)) - half_right, std::abs(along_up) - h.y,
                             std::abs(dot3(d, p.box.forward)) - h.z});
        }
    }
    return 0.0;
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
            BodyPartPoses const poses =
                posedBodyPartPoses(state, aim, world.tick, bodyMotionTarget(state, aim));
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
                EXPECT_LE(worst, tolerance) << "tick " << tick << " part " << i;
                ++checked;
            }
            if (::testing::Test::HasFailure()) return;
        }
        EXPECT_EQ(checked, 120 * static_cast<int>(k_body_part_max));
    }
}

}  // namespace
}  // namespace unbound
