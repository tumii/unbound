/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/large_arm_pose.hpp"
#include "src/unbound/animation/pack_wings.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"

// Coder-written assertions on the mesh-mode pack shell that need the render tuning or the arm poses
// (animation/pack_shell.hpp, animation/pack_wings.hpp): every allowed chest jet clears the pack
// body at the 3D backend's flame length; the pack-aware table fires the same orbs as the body table
// over the coverage poses; the shoulder wings clear the resting and hanging arms; no tube base lies
// in a cowl.
namespace unbound {
namespace {

using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};

/// \brief The 3D backend's flame length.
MilliMeterF64 const k_flame = render::k_thruster_flame_length_mm * mm;

double mmOf(Length v) { return v.numerical_value_in(mm); }

V mmOf(Vec3<Length> const& v) { return {mmOf(v.x), mmOf(v.y), mmOf(v.z)}; }

std::string nameOf(suit::SuitType suit) { return std::string(suit::name(suit)); }

TEST(PackShellContractTest, EveryAllowedChestJetClearsThePackAtTheBackendsFlameLength) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        int checked = 0;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (thrusterBone(pods[i]) != Bone::k_chest) continue;
            std::uint32_t const forbidden = thrusterForbiddenMask(suit, pods[i].role);
            for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
                if ((forbidden & (std::uint32_t{1} << k)) != 0) continue;
                ++checked;
                EXPECT_TRUE(
                    exhaustClearsPack(suit, i, thrusterJetDirection(k, pods[i].side), k_flame))
                    << nameOf(suit) << " pod " << i << " jet " << k;
            }
        }
        EXPECT_GT(checked, 0) << nameOf(suit);
    }
}

TEST(PackShellContractTest, ThePackAwareTableFiresTheSameOrbsAsTheBodyTableOverTheCoveragePoses) {
    std::vector<ThrusterCheckPose> const poses = thrusterCheckPoses();
    ASSERT_GE(poses.size(), 7u);
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const pack = buildThrusterClearance(suit, k_flame);
        ThrusterClearance body;
        body.pods = suitThrusters(suit).size();
        for (std::size_t i = 0; i < body.pods; ++i) {
            for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
                if (exhaustClearsBody(suit, i, thrusterClearanceCellRepresentative(c), k_flame)) {
                    body.clear[i].set(c);
                }
            }
        }
        int differing = 0;
        for (std::size_t p = 0; p < 7; ++p) {
            ThrusterCheckScene const scene = thrusterCheckScene(suit, poses[p]);
            for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
                ThrusterCheckFiring const with_pack =
                    thrusterCheckFiring(suit, pack, scene, e, k_flame);
                ThrusterCheckFiring const without =
                    thrusterCheckFiring(suit, body, scene, e, k_flame);
                ASSERT_EQ(with_pack.count, without.count);
                for (std::size_t i = 0; i < with_pack.count; ++i) {
                    bool const same =
                        with_pack.fires[i].firing == without.fires[i].firing &&
                        magnitude(with_pack.fires[i].axis - without.fires[i].axis) < 1e-12;
                    differing += same ? 0 : 1;
                    EXPECT_TRUE(same) << nameOf(suit) << " pose " << poses[p].name << " exhaust "
                                      << e << " orb " << i;
                }
            }
        }
        std::printf(
            "[measured] %s: %d orb decisions differ from the body table over the coverage "
            "poses\n",
            nameOf(suit).c_str(), differing);
    }
}

/// \brief Model-frame point `p` at view pitch 0 in the rest body frame, through `chest`.
V restBodyPoint(suit::SuitType suit, BoneFrame const& chest, V const& p) {
    FrameOffsetMm const joint = suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
    V const rel = p - mmOf(chest.origin);
    return V{static_cast<double>(joint.right.numerical_value_in(mm)),
             static_cast<double>(joint.forward.numerical_value_in(mm)),
             static_cast<double>(joint.up.numerical_value_in(mm))} +
           V{dot(rel, chest.right), dot(rel, chest.forward), dot(rel, chest.up)};
}

/// \brief The smallest `packWingsOutsideMm - radius` over the first `segments` segments of
///   `joints` (model frame at pitch 0), sampled every millimetre, past two radii from `joints[0]`.
template <std::size_t N>
double wingClearance(suit::SuitType suit, BoneFrame const& chest,
                     std::array<Vec3<Length>, N> const& joints, std::size_t segments,
                     double radius) {
    double best = 1e18;
    V const root = mmOf(joints[0]);
    for (std::size_t s = 0; s < segments && s + 1 < N; ++s) {
        V const a = mmOf(joints[s]);
        V const b = mmOf(joints[s + 1]);
        auto const steps = static_cast<int>(std::ceil(magnitude(b - a)));
        for (int k = 0; k <= steps; ++k) {
            V const q = a + ((b - a) * (static_cast<double>(k) / steps));
            if (magnitude(q - root) <= 2.0 * radius) continue;
            V const p = restBodyPoint(suit, chest, q);
            best = std::min(best, packWingsOutsideMm(suit, p.x, p.y, p.z) - radius);
        }
    }
    return best;
}

TEST(PackShellContractTest, TheWingsClearTheRestingAndHangingArms) {
    for (suit::SuitType const suit : k_suits) {
        BoneFrame const chest =
            armLayoutTorso(suit, 0.0).bones[static_cast<std::size_t>(Bone::k_chest)];
        PlayerState const state = armLayoutState(suit, 0.0);
        WeaponAim const aim = armLayoutAim(suit, 0.0);
        BodyMotion const motion = armLayoutMotion(0.0);
        TickPoint const now = tickFromNanos(1'000'000'000);
        ArmPose const arm = armPose(state, aim, now, {}, motion);
        double const utility =
            wingClearance(suit, chest, arm.joint, arm.segment_count, mmOf(arm.segment_radius));
        std::printf("[measured] %s resting utility arm: %.2f mm clear of the wings\n",
                    nameOf(suit).c_str(), utility);
        EXPECT_GT(utility, 0.0) << nameOf(suit);
        std::optional<LargeArmPose> const large = largeArmPose(state, aim, now, motion);
        if (large.has_value()) {
            double const value =
                wingClearance(suit, chest, large->joint, 2, mmOf(large->segment_radius));
            std::printf("[measured] %s resting large arm: %.2f mm clear of the wings\n",
                        nameOf(suit).c_str(), value);
            EXPECT_GT(value, 0.0) << nameOf(suit);
        }
        ArmLayout const layout = suitArmLayout(suit);
        SuitGeometry const& geometry = suitGeometry(suit);
        for (double const side : {1.0, -1.0}) {
            double const radius =
                static_cast<double>((side > 0.0 ? geometry.arm.segment_radius
                                                : geometry.carriers.large_arm.segment_radius)
                                        .numerical_value_in(mm));
            double worst = 1e18;
            for (weapon::WeaponType const w : armGunSet(suit, side)) {
                ArmLayoutHang const hang = armLayoutHang(layout, suit, w, side);
                double const value = wingClearance(suit, chest, hang.joint, 2, radius);
                worst = std::min(worst, value);
                EXPECT_GT(value, 0.0)
                    << nameOf(suit) << " side " << side << " gun " << static_cast<int>(w);
            }
            if (worst < 1e17) {
                std::printf("[measured] %s side %+.0f hanging arms: %.2f mm clear of the wings\n",
                            nameOf(suit).c_str(), side, worst);
            }
        }
    }
}

TEST(PackShellContractTest, NoTubeBaseLiesInACowl) {
    for (suit::SuitType const suit : k_suits) {
        double const floor =
            static_cast<double>(suitGeometry(suit).stow_floor_up.numerical_value_in(mm));
        for (StowSlot const slot : {StowSlot::k_small, StowSlot::k_medium}) {
            for (TubeSide const side : {TubeSide::k_right, TubeSide::k_left}) {
                std::optional<TubeArmGeometry> const tube = tubeArm(suit, slot, side);
                if (!tube.has_value()) continue;
                double const up = static_cast<double>(tube->base.up.numerical_value_in(mm));
                std::printf(
                    "[measured] %s %s tube %s: base %.1f mm above the cowls' top (the stow "
                    "floor)\n",
                    nameOf(suit).c_str(), slot == StowSlot::k_small ? "small" : "medium",
                    side == TubeSide::k_right ? "right" : "left", up - floor);
                EXPECT_GT(up, floor) << nameOf(suit);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
