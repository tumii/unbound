/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through the entry points the app uses: for each suit, a grounded,
// still agent on a flat floor holding a pistol on its side-arm carrier looks 89 degrees down. The
// first-person eye is the sim eye, the drawn head carries it, the view ray clears the drawn body
// (but the helmet and the holding right arm, promise H) and the pistol, the pistol clears the
// posed body (but the arm parts that hold it), and one stepWorld tick with the trigger pulled
// spawns the round at the side-arm firing point, outside every drawn part but the holding arm.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_shooter = 7;
constexpr InventorySlot k_slot = InventorySlot::k_weapon_1;
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr double k_yaw = 37.0 * std::numbers::pi / 180.0;
constexpr double k_pitch = -89.0 * std::numbers::pi / 180.0;

bool armPart(BodyPartKind k) {
    return k == BodyPartKind::k_shoulder_joint || k == BodyPartKind::k_upper_arm ||
           k == BodyPartKind::k_elbow_joint || k == BodyPartKind::k_forearm ||
           k == BodyPartKind::k_hand;
}

bool holdingRightArm(BodyPartPose const& part) {
    return armPart(part.kind) && part.side == BodySide::k_right;
}

PlayerState pistolHolder(suit::SuitType suit) {
    PlayerState state;
    state.spawn.agent_id = k_shooter;
    state.spawn.suit_type = suit;
    state.live.vitals.energy = suit::describe(suit).energy;
    state.live.vitals.armor = suit::describe(suit).armor;
    state.live.body.grounded = true;
    state.live.arm.items_ready = armCapacity(suit, state.live.arm.item);
    auto const slot = static_cast<std::size_t>(k_slot);
    state.spawn.loadout.weapons[slot] = WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot] = magazineRounds(WeaponType::k_pistol);
    state.live.slots.current = static_cast<std::uint8_t>(slot);
    state.live.look.view_yaw = yawToQuantum(k_yaw);
    state.live.look.view_pitch = pitchToQuantum(k_pitch);
    return state;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

// The deepest a point lies inside any part of `body` that `skip` does not exclude (0 when clear).
template <typename Skip>
double deepestInside(PlayerState const& state, BodyPartPoses const& body, Vec3<Length> const& p,
                     Skip skip) {
    double worst = 0.0;
    for (std::size_t i = 0; i < body.count; ++i) {
        if (skip(body.parts[i])) continue;
        worst =
            std::min(worst, posedBodyPartOutsideMm(state, BodyLayer::k_drawn, body.parts[i], p));
    }
    return worst;
}

bool strictlyInsideBox(WeaponBoxPose const& box, Vec3<Length> const& p) {
    Vec3<Length> const d = p - box.center;
    return abs(dot(d, box.right)) < box.half_extents.x &&
           abs(dot(d, box.up)) < box.half_extents.y &&
           abs(dot(d, box.forward)) < box.half_extents.z;
}

// Points on a grid of at most 10 mm over one weapon part's solid (box, cylinder or frustum; the
// round solids sampled within their radius at each station along the axis).
template <typename Visit>
void sampleWeaponPart(WeaponPartPose const& part, Visit visit) {
    WeaponBoxPose const& b = part.pose;
    double const hx = b.half_extents.x.numerical_value_in(mm);
    double const hy = b.half_extents.y.numerical_value_in(mm);
    double const hz = b.half_extents.z.numerical_value_in(mm);
    double const reach = part.shape == WeaponPartShape::k_box ? 0.0 : std::max(hx, hy);
    double const ex = part.shape == WeaponPartShape::k_box ? hx : reach;
    double const ey = part.shape == WeaponPartShape::k_box ? hy : reach;
    int const nx = std::max(1, static_cast<int>(std::ceil(2.0 * ex / 10.0)));
    int const ny = std::max(1, static_cast<int>(std::ceil(2.0 * ey / 10.0)));
    int const nz = std::max(1, static_cast<int>(std::ceil(2.0 * hz / 10.0)));
    for (int k = 0; k <= nz; ++k) {
        double const z = -hz + 2.0 * hz * k / nz;
        double radius = 0.0;
        if (part.shape == WeaponPartShape::k_cylinder) radius = hx;
        // A frustum's half extents are (front radius, rear radius, half length), the front at
        // +forward: the radius runs from the rear one at -hz to the front one at +hz.
        if (part.shape == WeaponPartShape::k_frustum) {
            radius = hy + (hx - hy) * (z + hz) / (2.0 * hz);
        }
        for (int i = 0; i <= nx; ++i) {
            double const x = -ex + 2.0 * ex * i / nx;
            for (int j = 0; j <= ny; ++j) {
                double const y = -ey + 2.0 * ey * j / ny;
                if (part.shape != WeaponPartShape::k_box && std::hypot(x, y) > radius) continue;
                visit(b.center + b.right * (x * mm) + b.up * (y * mm) + b.forward * (z * mm));
            }
        }
    }
}

TEST(LookPitchSmokeTest, APistolHolderLookingSteeplyDownSeesPastItsBodyAndFiresClear) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = pistolHolder(suit);
        ASSERT_EQ(holdClassForSlot(suit, k_slot, state.spawn.loadout.weapons),
                  HoldClass::k_side_arm);
        WeaponAim const aim = weaponAimOf(state);
        BodyMotion const motion = bodyMotionTarget(state, aim);
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        Vec3<Length> const eye = eyePoint(state);

        // (i) The first-person eye is the sim eye.
        render3d::Vec3 const offset =
            render::firstPersonEyeOffsetMm(suit, yawFromQuantum(state.live.look.view_yaw),
                                           pitchFromQuantum(state.live.look.view_pitch));
        EXPECT_NEAR(feet.x.numerical_value_in(mm) + offset.x, eye.x.numerical_value_in(mm), 1e-6);
        EXPECT_NEAR(feet.y.numerical_value_in(mm) + offset.y, eye.y.numerical_value_in(mm), 1e-6);
        EXPECT_NEAR(feet.z.numerical_value_in(mm) + offset.z, eye.z.numerical_value_in(mm), 1e-6);

        // (ii) The posed head carries the rest eye there.
        SkeletonPose const skeleton = torsoSkeletonPose(state, aim.frame, motion);
        Vec3<Length> const drawn_eye = restPointOn(
            suit, skeleton, Bone::k_head, eyeRestPoint(suitGeometry(suit).body_proportions));
        EXPECT_QUANTITY_NEAR(eye.x, drawn_eye.x, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(eye.y, drawn_eye.y, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(eye.z, drawn_eye.z, 1e-6 * mm);

        // (iii) The view ray clears the drawn body and the held pistol.
        BodyPartPoses const body = posedBodyPartPoses(state, aim, k_now, motion);
        WeaponBoxPose const pistol = firingWeaponPose(state, aim, k_slot);
        Vec3<double> const view = aimDirFromViewAngles(state);
        for (double t = 5.0; t <= 3000.0; t += 5.0) {
            Vec3<Length> const p = eye + view * (t * mm);
            double const depth = deepestInside(state, body, p, [](BodyPartPose const& part) {
                return part.kind == BodyPartKind::k_head || holdingRightArm(part);
            });
            EXPECT_GE(depth, 0.0) << "ray at " << t << " mm";
            EXPECT_FALSE(strictlyInsideBox(pistol, p)) << "ray at " << t << " mm";
        }

        // (iv) The pistol's parts clear the posed body but the arm parts that hold it (its trigger
        // box excepted: it sits in the fist).
        WeaponPartPoses const parts = weaponPartPoses(pistol, WeaponType::k_pistol, 0.0, 0.0, 0.0,
                                                      weapon::WeaponCategoryType::k_side_arm);
        std::size_t const drawn_parts =
            parts.count -
            (weaponTriggerBox(WeaponType::k_pistol, weapon::WeaponCategoryType::k_side_arm)
                     .has_value()
                 ? 1
                 : 0);
        double worst_gun = 0.0;
        for (std::size_t i = 0; i < drawn_parts; ++i) {
            sampleWeaponPart(parts.parts[i], [&](Vec3<Length> const& p) {
                worst_gun =
                    std::min(worst_gun, deepestInside(state, body, p, [](BodyPartPose const& part) {
                                 return part.kind == BodyPartKind::k_upper_arm ||
                                        part.kind == BodyPartKind::k_elbow_joint ||
                                        part.kind == BodyPartKind::k_forearm ||
                                        part.kind == BodyPartKind::k_hand;
                             }));
            });
        }
        EXPECT_GE(worst_gun, 0.0);

        // (v) One tick with the trigger pulled spawns the round at the side-arm firing point,
        // outside every drawn part but the holding arm.
        WorldState world;
        world.rules.constraint = freeHeading();
        world.agents.push_back(state);
        PlayerInputState in;
        in.controls.view_yaw = state.live.look.view_yaw;
        in.controls.view_pitch = state.live.look.view_pitch;
        Vec3<Length> const target = eye + view * (10'000.0 * mm);
        in.controls.aim_target =
            Vec3Point<ExactLength>{std::llround(target.x.numerical_value_in(mm)) * mm,
                                   std::llround(target.y.numerical_value_in(mm)) * mm,
                                   std::llround(target.z.numerical_value_in(mm)) * mm};
        in.controls.fire_held = true;
        in.intents.fire_pressed = true;
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        WorldState const next = stepWorld(world, wi, map, nullptr, &events);
        PlayerState const* author = findAgent(next, k_shooter);
        ASSERT_NE(author, nullptr);
        ASSERT_EQ(author->live.look.view_pitch, state.live.look.view_pitch);
        ASSERT_FALSE(events.fires.empty());
        WeaponAim const fired_aim = weaponAimOf(*author);
        Vec3<Length> const expected =
            heldGunMuzzleAnchor(*author, fired_aim.frame,
                                author->spawn.loadout.weapons[author->live.slots.current],
                                HoldClass::k_side_arm)
                .muzzle_anchor;
        Vec3<Length> const spawn{events.fires.front().position.x, events.fires.front().position.y,
                                 events.fires.front().position.z};
        EXPECT_QUANTITY_NEAR(expected.x, spawn.x, 1.0 * mm);
        EXPECT_QUANTITY_NEAR(expected.y, spawn.y, 1.0 * mm);
        EXPECT_QUANTITY_NEAR(expected.z, spawn.z, 1.0 * mm);
        BodyPartPoses const author_body =
            posedBodyPartPoses(*author, fired_aim, k_now, bodyMotionTarget(*author, fired_aim));
        EXPECT_GE(deepestInside(*author, author_body, spawn, holdingRightArm), 0.0);
    }
}

// At every whole view pitch from 89 up to 89 down, on every suit, the first-person eye is the sim
// eye and the head posed by bodyMotionTarget carries the rest eye onto it.
TEST(LookPitchSmokeTest, AtEveryWholePitchTheDrawnHeadCarriesTheFirstPersonEye) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (int d = 89; d >= -89; --d) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << d);
            PlayerState state = pistolHolder(suit);
            state.live.look.view_pitch = pitchToQuantum(d * std::numbers::pi / 180.0);
            // The aim along the view itself: the drawn head carries the sim eye for the view's
            // pitch (a target off the view ray tilts the aim frame's elevation away from it).
            Vec3<double> const view = aimDirFromViewAngles(state);
            WeaponAim const aim{.frame = view, .target = eyePoint(state) + view * (10'000.0 * mm)};
            BodyMotion const motion = bodyMotionTarget(state, aim);
            Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                    state.live.body.position.z};
            Vec3<Length> const eye = eyePoint(state);
            render3d::Vec3 const offset =
                render::firstPersonEyeOffsetMm(suit, yawFromQuantum(state.live.look.view_yaw),
                                               pitchFromQuantum(state.live.look.view_pitch));
            EXPECT_NEAR(feet.x.numerical_value_in(mm) + offset.x, eye.x.numerical_value_in(mm),
                        1e-6);
            EXPECT_NEAR(feet.y.numerical_value_in(mm) + offset.y, eye.y.numerical_value_in(mm),
                        1e-6);
            EXPECT_NEAR(feet.z.numerical_value_in(mm) + offset.z, eye.z.numerical_value_in(mm),
                        1e-6);
            SkeletonPose const skeleton = torsoSkeletonPose(state, aim.frame, motion);
            Vec3<Length> const drawn_eye = restPointOn(
                suit, skeleton, Bone::k_head, eyeRestPoint(suitGeometry(suit).body_proportions));
            EXPECT_QUANTITY_NEAR(eye.x, drawn_eye.x, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(eye.y, drawn_eye.y, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(eye.z, drawn_eye.z, 1e-6 * mm);
        }
    }
}

}  // namespace
}  // namespace unbound
