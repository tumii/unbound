#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/large_arm_pose.hpp"
#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"

// Measured, never asserted: what the mesh-mode pack shell (animation/pack_shell.hpp) costs and
// how close the resting and moving arms, the hanging and readying arm guns and the free tubes come
// to it, per suit. Every line is a `[measured]` log; the only assertion is that it ran.
namespace unbound {
namespace {

using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};

/// \brief Samples per arm segment, ends included.
constexpr int k_segment_samples = 21;

/// \brief Samples per edge of each face of a gun box.
constexpr int k_face_samples = 5;

double mmOf(Length v) { return v.numerical_value_in(mm); }

V mmOf(Vec3<Length> const& v) { return {mmOf(v.x), mmOf(v.y), mmOf(v.z)}; }

std::string nameOf(suit::SuitType suit) { return std::string(suit::name(suit)); }

char const* roleName(ThrusterRole role) {
    switch (role) {
        case ThrusterRole::k_main_lower:
            return "main_lower";
        case ThrusterRole::k_main_upper:
            return "main_upper";
        case ThrusterRole::k_main_lower_outer:
            return "main_lower_outer";
        case ThrusterRole::k_main_rear:
            return "main_rear";
        case ThrusterRole::k_shoulder:
            return "shoulder";
        case ThrusterRole::k_waist:
            return "waist";
        case ThrusterRole::k_foot_rear:
            return "foot_rear";
        case ThrusterRole::k_foot_outer:
            return "foot_outer";
    }
    return "?";
}

/// \brief Model-frame point `p` at view pitch 0 in the rest body frame, carried back through the
///   chest bone of `armLayoutTorso(suit, 0)`.
V restBodyPoint(suit::SuitType suit, BoneFrame const& chest, V const& p) {
    FrameOffsetMm const joint = suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
    V const rel = p - mmOf(chest.origin);
    return V{static_cast<double>(joint.right.numerical_value_in(mm)),
             static_cast<double>(joint.forward.numerical_value_in(mm)),
             static_cast<double>(joint.up.numerical_value_in(mm))} +
           V{dot(rel, chest.right), dot(rel, chest.forward), dot(rel, chest.up)};
}

/// \brief The smallest value of the pack body and of the brackets over some samples, each less a
///   radius.
struct Clearance {
    double body = std::numeric_limits<double>::infinity();
    double brackets = std::numeric_limits<double>::infinity();

    /// \brief Takes the sample `p` (rest body frame) with `radius`.
    void add(suit::SuitType suit, V const& p, double radius) {
        body = std::min(body, packBodyOutsideMm(suit, p.x, p.y, p.z) - radius);
        brackets = std::min(brackets, packBracketsOutsideMm(suit, p.x, p.y, p.z) - radius);
    }

    /// \brief Takes `other`'s minima.
    void add(Clearance const& other) {
        body = std::min(body, other.body);
        brackets = std::min(brackets, other.brackets);
    }
};

/// \brief The chain `joints` (model frame) against the shell, less `radius`: over every sample
///   (`all`) and over the samples more than two radii from the root `joints[0]` (`past_root`; the
///   root ball sits in its socket).
struct ChainClearance {
    Clearance all;
    Clearance past_root;
};

/// \brief `ChainClearance` of the first `segments` segments of `joints`.
template <std::size_t N>
ChainClearance chainClearance(suit::SuitType suit, BoneFrame const& chest,
                              std::array<Vec3<Length>, N> const& joints, std::size_t segments,
                              double radius) {
    ChainClearance clearance;
    V const root = mmOf(joints[0]);
    for (std::size_t s = 0; s < segments && s + 1 < N; ++s) {
        V const a = mmOf(joints[s]);
        V const b = mmOf(joints[s + 1]);
        for (int k = 0; k < k_segment_samples; ++k) {
            double const t = static_cast<double>(k) / (k_segment_samples - 1);
            V const q = a + ((b - a) * t);
            V const p = restBodyPoint(suit, chest, q);
            clearance.all.add(suit, p, radius);
            if (magnitude(q - root) > 2.0 * radius) clearance.past_root.add(suit, p, radius);
        }
    }
    return clearance;
}

/// \brief `chain` as text.
std::string text(ChainClearance const& chain) {
    std::array<char, 160> buffer{};
    std::snprintf(buffer.data(), buffer.size(),
                  "body %.2f / brackets %.2f (past the root: body %.2f / brackets %.2f)",
                  chain.all.body, chain.all.brackets, chain.past_root.body,
                  chain.past_root.brackets);
    return buffer.data();
}

/// \brief `clearance` as text.
std::string text(Clearance const& clearance) {
    std::array<char, 80> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "body %.2f / brackets %.2f", clearance.body,
                  clearance.brackets);
    return buffer.data();
}

/// \brief The shell against a grid on every face of `box` (model frame).
Clearance boxClearance(suit::SuitType suit, BoneFrame const& chest, WeaponBoxPose const& box) {
    V const center = mmOf(box.center);
    V const half = mmOf(box.half_extents);
    std::array<V, 3> const axes{box.right * half.x, box.up * half.y, box.forward * half.z};
    Clearance best;
    for (std::size_t face = 0; face < 3; ++face) {
        V const& normal = axes[face];
        V const& first = axes[(face + 1) % 3];
        V const& second = axes[(face + 2) % 3];
        for (double const sign : {-1.0, 1.0}) {
            for (int i = 0; i < k_face_samples; ++i) {
                for (int j = 0; j < k_face_samples; ++j) {
                    double const u = -1.0 + (2.0 * i / (k_face_samples - 1));
                    double const v = -1.0 + (2.0 * j / (k_face_samples - 1));
                    V const p = restBodyPoint(
                        suit, chest, center + (normal * sign) + (first * u) + (second * v));
                    best.add(suit, p, 0.0);
                }
            }
        }
    }
    return best;
}

TEST(PackShellMeasureTest, BitsThePackRemovesPerSuitAndRole) {
    MilliMeterF64 const flame = render::k_thruster_flame_length_mm * mm;
    for (suit::SuitType const suit : k_suits) {
        ThrusterClearance const with_pack = buildThrusterClearance(suit, flame);
        ThrusterClearance const without =
            buildThrusterClearance(suitBody(suit), suitThrusters(suit), flame);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::array<std::size_t, 8> removed{};
        std::array<std::size_t, 8> kept{};
        std::array<bool, 8> present{};
        for (std::size_t i = 0; i < pods.size(); ++i) {
            auto const role = static_cast<std::size_t>(pods[i].role);
            present[role] = true;
            removed[role] += (without.clear[i] & ~with_pack.clear[i]).count();
            kept[role] += with_pack.clear[i].count();
        }
        for (std::size_t role = 0; role < present.size(); ++role) {
            if (!present[role]) continue;
            std::printf("[measured] %s %s: the pack removes %zu clear cells, %zu stay clear\n",
                        nameOf(suit).c_str(), roleName(static_cast<ThrusterRole>(role)),
                        removed[role], kept[role]);
        }
    }
    SUCCEED();
}

TEST(PackShellMeasureTest, ArmsGunsAndTubesAgainstTheShell) {
    for (suit::SuitType const suit : k_suits) {
        BoneFrame const chest =
            armLayoutTorso(suit, 0.0).bones[static_cast<std::size_t>(Bone::k_chest)];
        PlayerState const state = armLayoutState(suit, 0.0);
        WeaponAim const aim = armLayoutAim(suit, 0.0);
        BodyMotion const motion = armLayoutMotion(0.0);
        TickPoint const now = tickFromNanos(1'000'000'000);
        ArmPose const arm = armPose(state, aim, now, {}, motion);
        std::printf("[measured] %s resting utility arm, mm clear: %s\n", nameOf(suit).c_str(),
                    text(chainClearance(suit, chest, arm.joint, arm.segment_count,
                                        mmOf(arm.segment_radius)))
                        .c_str());
        std::optional<LargeArmPose> const large = largeArmPose(state, aim, now, motion);
        if (large.has_value()) {
            std::printf(
                "[measured] %s resting large arm, mm clear: %s\n", nameOf(suit).c_str(),
                text(chainClearance(suit, chest, large->joint, 2, mmOf(large->segment_radius)))
                    .c_str());
        }
        ArmLayout const layout = suitArmLayout(suit);
        double const radius =
            static_cast<double>(suitGeometry(suit).arm.segment_radius.numerical_value_in(mm));
        for (double const side : {1.0, -1.0}) {
            for (weapon::WeaponType const w : armGunSet(suit, side)) {
                ArmLayoutHang const hang = armLayoutHang(layout, suit, w, side);
                Clearance ready_gun;
                ChainClearance ready_arm;
                for (int k = 0; k <= 10; ++k) {
                    ArmReadyPose const ready =
                        armLayoutReady(layout, suit, w, side, 0.0, static_cast<double>(k) / 10.0);
                    ready_gun.add(boxClearance(suit, chest, ready.gun));
                    ChainClearance const chain =
                        chainClearance(suit, chest, ready.joint, 2, radius);
                    ready_arm.all.add(chain.all);
                    ready_arm.past_root.add(chain.past_root);
                }
                std::printf(
                    "[measured] %s side %+.0f gun %d, mm clear: hanging gun %s; hanging arm %s; "
                    "ready path gun %s; ready path arm %s\n",
                    nameOf(suit).c_str(), side, static_cast<int>(w),
                    text(boxClearance(suit, chest, hang.gun)).c_str(),
                    text(chainClearance(suit, chest, hang.joint, 2, radius)).c_str(),
                    text(ready_gun).c_str(), text(ready_arm).c_str());
            }
        }
        for (StowSlot const slot : {StowSlot::k_small, StowSlot::k_medium}) {
            for (TubeSide const side : {TubeSide::k_right, TubeSide::k_left}) {
                std::optional<TubeArmGeometry> const tube = tubeArm(suit, slot, side);
                if (!tube.has_value()) continue;
                double const r = static_cast<double>(tube->rest_end.right.numerical_value_in(mm));
                double const f = static_cast<double>(tube->rest_end.forward.numerical_value_in(mm));
                double const u = static_cast<double>(tube->rest_end.up.numerical_value_in(mm));
                std::printf(
                    "[measured] %s %s tube %s: rest end %.2f mm clear of the shell (less its "
                    "radius)\n",
                    nameOf(suit).c_str(), slot == StowSlot::k_small ? "small" : "medium",
                    side == TubeSide::k_right ? "right" : "left",
                    packShellOutsideMm(suit, r, f, u) -
                        static_cast<double>(tube->radius.numerical_value_in(mm)));
            }
        }
    }
    SUCCEED();
}

TEST(PackShellMeasureTest, BuildTimes) {
    MilliMeterF64 const flame = render::k_thruster_flame_length_mm * mm;
    for (suit::SuitType const suit : k_suits) {
        auto const start = std::chrono::steady_clock::now();
        std::array<render3d::SuitPartMeshes, k_body_part_max> const meshes =
            render3d::buildSuitMeshes(suit);
        auto const meshed = std::chrono::steady_clock::now();
        ThrusterClearance const table = buildThrusterClearance(suit, flame);
        auto const cleared = std::chrono::steady_clock::now();
        std::size_t pack_vertices = 0;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (suitCoreBody(suit)[i].kind == BodyPartKind::k_backpack) {
                pack_vertices = meshes[i].base.vertices.size();
            }
        }
        std::printf(
            "[measured] %s: buildSuitMeshes %.1f ms (k_backpack base %zu vertices), "
            "buildThrusterClearance %.1f ms (%zu pods)\n",
            nameOf(suit).c_str(), std::chrono::duration<double, std::milli>(meshed - start).count(),
            pack_vertices, std::chrono::duration<double, std::milli>(cleared - meshed).count(),
            table.pods);
    }
    SUCCEED();
}

}  // namespace
}  // namespace unbound
