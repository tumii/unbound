/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The rest thruster trunks as measurement data: one trunk per non-heel pod, composed from the
// public trunk pieces, and their samples as sphere obstacles.

#include "src/unbound/render/thruster_trunk.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/render/thruster_root.hpp"
#include "src/unbound/render/thruster_stalk.hpp"
#include "src/unbound/render/tube_path.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound::render {
namespace {

using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_tol = 1e-9;

double whole(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
V mmOf(FrameOffsetMm const& p) { return {whole(p.right), whole(p.forward), whole(p.up)}; }

bool isHeel(ThrusterRole role) {
    return role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner;
}

void expectSameV(V const& want, V const& got) {
    EXPECT_EQ(want.x, got.x);
    EXPECT_EQ(want.y, got.y);
    EXPECT_EQ(want.z, got.z);
}

void expectNearV(V const& want, V const& got) {
    EXPECT_NEAR(want.x, got.x, k_tol);
    EXPECT_NEAR(want.y, got.y, k_tol);
    EXPECT_NEAR(want.z, got.z, k_tol);
}

// The composition the header's \detail states, from the public pieces.
std::vector<TubeSample> composedTrunk(ThrusterGeometry const& pod, ThrusterRoot const& root) {
    std::vector<CubicSpan> const spans{
        thrusterStalk(mmOf(root.point), root.tangent, mmOf(pod.center), k_thruster_idle_axis,
                      k_pod_outlet_depth_share * whole(pod.radius), k_thruster_stalk_radius_mm,
                      thrusterArrivalReachMm(root, k_thruster_idle_axis))
            .curve};
    return sampleTube(spans, k_thruster_stalk_samples, k_thruster_stalk_radius_mm,
                      k_thruster_stalk_radius_mm);
}

TEST(RestThrusterTrunksTest, OneEntryPerNonHeelPodInPodOrder) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<RestTrunk> const trunks = restThrusterTrunks(suit);
        std::vector<std::size_t> want;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (!isHeel(pods[i].role)) want.push_back(i);
        }
        std::vector<std::size_t> got;
        for (RestTrunk const& t : trunks) got.push_back(t.pod);
        EXPECT_EQ(got, want);
        for (RestTrunk const& t : trunks) {
            ASSERT_LT(t.pod, pods.size());
            EXPECT_FALSE(isHeel(pods[t.pod].role)) << "pod " << t.pod;
        }
    }
}

TEST(RestThrusterTrunksTest, SamplesAreTheRestTrunkComposition) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::span<ThrusterRoot const> const roots = thrusterRoots(suit);
        ASSERT_EQ(roots.size(), pods.size());
        for (RestTrunk const& t : restThrusterTrunks(suit)) {
            SCOPED_TRACE(::testing::Message()
                         << "suit " << static_cast<int>(suit) << " pod " << t.pod);
            ASSERT_LT(t.pod, pods.size());
            std::vector<TubeSample> const want = composedTrunk(pods[t.pod], roots[t.pod]);
            ASSERT_EQ(t.samples.size(), want.size());
            for (std::size_t k = 0; k < want.size(); ++k) {
                expectNearV(want[k].center_mm, t.samples[k].center_mm);
                expectNearV(want[k].tangent, t.samples[k].tangent);
                EXPECT_NEAR(want[k].radius_mm, t.samples[k].radius_mm, k_tol);
                EXPECT_NEAR(want[k].arc_mm, t.samples[k].arc_mm, k_tol);
            }
        }
    }
}

TEST(RestThrusterTrunksTest, IsDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<RestTrunk> const a = restThrusterTrunks(suit);
        std::vector<RestTrunk> const b = restThrusterTrunks(suit);
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            EXPECT_EQ(a[i].pod, b[i].pod);
            ASSERT_EQ(a[i].samples.size(), b[i].samples.size());
            for (std::size_t k = 0; k < a[i].samples.size(); ++k) {
                expectSameV(a[i].samples[k].center_mm, b[i].samples[k].center_mm);
            }
        }
    }
}

TEST(TrunkObstaclesTest, OneSpherePerSampleInOrderWithItsCentreAndRadius) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        std::vector<RestTrunk> const trunks = restThrusterTrunks(suit);
        std::vector<TubeObstacleSphere> const spheres = trunkObstacles(trunks);
        std::size_t n = 0;
        for (RestTrunk const& t : trunks) n += t.samples.size();
        ASSERT_EQ(spheres.size(), n);
        std::size_t k = 0;
        for (RestTrunk const& t : trunks) {
            for (TubeSample const& s : t.samples) {
                expectSameV(s.center_mm, spheres[k].center_mm);
                EXPECT_EQ(spheres[k].radius_mm, s.radius_mm);
                ++k;
            }
        }
    }
}

TEST(TrunkObstaclesTest, NoTrunksGiveNoSpheres) {
    EXPECT_TRUE(trunkObstacles(std::span<RestTrunk const>{}).empty());
}

// The tube clearance against the trunks: the extra fields are measured on every suit, slot and
// gun; with no sphere they are +inf and every other field is what the trunks leave untouched.
TEST(TrunkObstaclesTest, TubeClearanceMeasuresTheTrunksAndLeavesTheOtherFields) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<TubeObstacleSphere> const spheres = trunkObstacles(restThrusterTrunks(suit));
        for (StowSlot const slot : {StowSlot::k_small, StowSlot::k_medium}) {
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                std::optional<TubeLayoutState> const layout = tubeLayoutState(suit, slot, gun);
                if (!layout) continue;
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(suit) << " slot "
                             << static_cast<int>(slot) << " gun " << static_cast<int>(gun));
                TubeClearance const none = measureTubeClearance(*layout);
                TubeClearance const with = measureTubeClearance(*layout, spheres);
                double const inf = std::numeric_limits<double>::infinity();
                for (std::size_t i = 0; i < 2; ++i) {
                    EXPECT_EQ(none.extra_mm[i], inf);
                    EXPECT_TRUE(std::isfinite(with.extra_mm[i])) << "path " << i;
                    EXPECT_GE(with.extra_mm[i], 0.0) << "switching tubes against the trunks " << i;
                    EXPECT_EQ(none.body_mm[i], with.body_mm[i]);
                    EXPECT_EQ(none.main_mm[i], with.main_mm[i]);
                    EXPECT_EQ(none.gun_mm[i], with.gun_mm[i]);
                    EXPECT_EQ(none.own_gun_mm[i], with.own_gun_mm[i]);
                }
                EXPECT_EQ(none.stow_extra_mm, inf);
                EXPECT_EQ(none.rest_extra_mm, inf);
                EXPECT_TRUE(std::isfinite(with.stow_extra_mm));
                EXPECT_TRUE(std::isfinite(with.rest_extra_mm));
                EXPECT_GE(with.stow_extra_mm, 0.0) << "stowed tubes against the trunks";
                EXPECT_GE(with.rest_extra_mm, 0.0) << "drawn slot's stubs against the trunks";
                EXPECT_EQ(none.own_stow_mm, with.own_stow_mm);
                EXPECT_EQ(none.stow_body_mm, with.stow_body_mm);
                EXPECT_EQ(none.rest_main_mm, with.rest_main_mm);
                std::printf(
                    "[measured] suit %d slot %d gun %d tubes to trunks in %.1f out %.1f "
                    "stow %.1f rest %.1f\n",
                    static_cast<int>(suit), static_cast<int>(slot), static_cast<int>(gun),
                    with.extra_mm[0], with.extra_mm[1], with.stow_extra_mm, with.rest_extra_mm);
            }
        }
    }
}

// Smoke: each suit puts a small-slot `chaingun_s` away to melee at pitch 0. Its right tube is free
// over the whole tube leg, its end moving at most 20 mm per 1 ms sample, attached on its stow grip
// after the switch, and the layout's switching tubes clear the trunks and the main orbs.
TEST(BacksideHandoverSmokeTest, ASmallChaingunPutAwayReachesItsGripClearOfTheTrunks) {
    constexpr TickPoint k_at = tickFromNanos(1'000'000'000);
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        std::optional<TubeLayoutState> const layout =
            tubeLayoutState(suit, StowSlot::k_small, weapon::WeaponType::k_chaingun_s);
        ASSERT_TRUE(layout.has_value());
        PlayerState state = layout->state;
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
        state.live.slots.switched_at = k_at;
        AgentPresentation presentation;
        presentation.previous_slot = static_cast<std::uint8_t>(layout->slot);
        V const view = aimDirFromYawPitch(std::numbers::pi / 2.0, 0.0);  // the layout faces +y
        WeaponAim const aim = weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
        auto const right = [&](TickPoint now) {
            for (TubeCurve const& c : tubeCurves(state, aim, now, {}, presentation)) {
                if (c.slot == StowSlot::k_small && c.side == TubeSide::k_right) return c;
            }
            ADD_FAILURE() << "no right tube";
            return TubeCurve{};
        };
        std::int64_t const d_ns = toNanos(suit::describe(suit).slot_switch_duration);
        std::optional<V> last;
        int on_leg = 0;
        for (std::int64_t t = 0; t < d_ns; t += 1'000'000) {
            TickPoint const now = k_at + t * ns;
            if (tubeOutgoingProgress(state, now) < k_hand_back_end) continue;
            TubeCurve const c = right(now);
            EXPECT_FALSE(c.attached) << t;
            if (last) EXPECT_LE(magnitude(c.shape.bend_mm[3] - *last), 20.0) << t;
            last = c.shape.bend_mm[3];
            ++on_leg;
        }
        EXPECT_GT(on_leg, 0);
        TubeCurve const done = right(k_at + d_ns * ns);
        EXPECT_TRUE(done.attached);
        MilliMeterI32 const r = tubeArm(suit, StowSlot::k_small, TubeSide::k_right)->radius;
        Vec3<Length> const grip = tubeGraspPoint(
            tubeStowPose(state, aim, layout->slot), weapon::WeaponType::k_chaingun_s,
            TubeSide::k_right, r,
            tubeGraspRight(suit, StowSlot::k_small, weapon::WeaponType::k_chaingun_s, r));
        V const g{grip.x.numerical_value_in(mm), grip.y.numerical_value_in(mm),
                  grip.z.numerical_value_in(mm)};
        EXPECT_LE(magnitude(done.shape.bend_mm[3] - g), 1.0);
        TubeClearance const c =
            measureTubeClearance(*layout, trunkObstacles(restThrusterTrunks(suit)));
        EXPECT_GE(c.extra_mm[1], 0.0);
        EXPECT_GE(c.main_mm[1], 0.0);
    }
}

TEST(RestThrusterTrunksSmokeTest, EveryShippedSuitHasTrunks) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<RestTrunk> const trunks = restThrusterTrunks(suit);
        EXPECT_FALSE(trunks.empty()) << static_cast<int>(suit);
        for (RestTrunk const& t : trunks) EXPECT_FALSE(t.samples.empty());
        EXPECT_FALSE(trunkObstacles(trunks).empty());
    }
}

}  // namespace
}  // namespace unbound::render
