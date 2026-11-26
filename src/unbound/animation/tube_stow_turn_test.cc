// animation/tube_switch.hpp: the tube legs next to the stow keep the stow's frame while the gun
// slides off (incoming) or onto (outgoing) its stow, turn without a jump, and still meet their
// keys.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr int k_samples = 2000;
constexpr double k_axes_eps = 1e-9;
constexpr double k_max_turn_rad = 0.2;

struct Case {
    std::string name;
    PlayerState state;
    InventorySlot slot;
    TubeSwitchKeys keys;
};

// Every suit, stow slot and gun the slot's tubes carry.
std::vector<Case> cases() {
    std::vector<Case> out;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (StowSlot const stow : {StowSlot::k_small, StowSlot::k_medium}) {
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, stow)) {
                std::optional<TubeLayoutState> const l = tubeLayoutState(suit, stow, gun);
                std::optional<TubeSwitchKeys> const k = tubeSwitchKeys(suit, stow, gun);
                if (!l.has_value() || !k.has_value()) continue;
                out.push_back({std::string(suit::name(suit)) + " slot " +
                                   std::to_string(static_cast<int>(stow)) + " gun " +
                                   std::to_string(static_cast<int>(gun)),
                               l->state, l->slot, *k});
            }
        }
    }
    return out;
}

WeaponAim forwardAim(PlayerState const& state) {
    Vec3<double> const view{0.0, 1.0, 0.0};
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

Vec3<Length> rearOf(WeaponBoxPose const& b) { return b.center - b.forward * b.half_extents.z; }
Vec3<Length> muzzleOf(WeaponBoxPose const& b) { return b.center + b.forward * b.half_extents.z; }

Length dist(Vec3<Length> const& a, Vec3<Length> const& b) {
    Vec3<Length> const d = a - b;
    return sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
}

// Largest component difference of the three axes.
double axesDiff(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    double m = 0.0;
    for (auto const& [u, v] :
         {std::pair{a.forward, b.forward}, std::pair{a.up, b.up}, std::pair{a.right, b.right}}) {
        m = std::max({m, std::abs(u.x - v.x), std::abs(u.y - v.y), std::abs(u.z - v.z)});
    }
    return m;
}

double angle(Vec3<double> const& u, Vec3<double> const& v) {
    return std::acos(std::clamp(u.x * v.x + u.y * v.y + u.z * v.z, -1.0, 1.0));
}

double inShare(int j) { return k_tube_in_end * j / k_samples; }
double outShare(int j) { return k_hand_back_end + (1.0 - k_hand_back_end) * j / k_samples; }

std::vector<WeaponBoxPose> incomingLeg(Case const& c, WeaponAim const& aim) {
    std::vector<WeaponBoxPose> out;
    for (int j = 0; j <= k_samples; ++j) {
        out.push_back(tubeIncomingPoseOn(c.state, aim, c.slot, c.keys, inShare(j)).box);
    }
    return out;
}

std::vector<WeaponBoxPose> outgoingLeg(Case const& c, WeaponAim const& aim) {
    std::vector<WeaponBoxPose> out;
    for (int j = 0; j <= k_samples; ++j) {
        out.push_back(tubeOutgoingPoseOn(c.state, aim, c.slot, c.keys, outShare(j)).box);
    }
    return out;
}

TEST(TubeStowTurnTest, IncomingGunSlidesHalfWayToTheSwingBeforeItTurns) {
    for (Case const& c : cases()) {
        WeaponAim const aim = forwardAim(c.state);
        WeaponBoxPose const stow = tubeKeyPose(c.state, aim, c.slot, c.keys.stow);
        WeaponBoxPose const swing = tubeKeyPose(c.state, aim, c.slot, c.keys.swing);
        std::vector<WeaponBoxPose> const leg = incomingLeg(c, aim);
        int first = -1;
        for (int j = 0; j <= k_samples && first < 0; ++j) {
            if (axesDiff(leg[j], stow) > k_axes_eps) first = j;
        }
        ASSERT_GT(first, 0) << c.name;
        Length const slid = dist(rearOf(leg[first - 1]), rearOf(stow));
        EXPECT_GE(slid, 0.5 * dist(rearOf(swing), rearOf(stow))) << c.name;
    }
}

TEST(TubeStowTurnTest, OutgoingGunHasTurnedBeforeItSlidesTheLastHalfOntoTheStow) {
    for (Case const& c : cases()) {
        WeaponAim const aim = forwardAim(c.state);
        WeaponBoxPose const stow = tubeKeyPose(c.state, aim, c.slot, c.keys.stow);
        WeaponBoxPose const back = tubeKeyPose(c.state, aim, c.slot, c.keys.swing_back);
        std::vector<WeaponBoxPose> const leg = outgoingLeg(c, aim);
        int last = -1;
        for (int j = k_samples; j >= 0 && last < 0; --j) {
            if (axesDiff(leg[j], stow) > k_axes_eps) last = j;
        }
        ASSERT_GE(last, 0) << c.name;
        ASSERT_LT(last, k_samples) << c.name;
        Length const left = dist(muzzleOf(leg[last + 1]), muzzleOf(stow));
        EXPECT_GE(left, 0.5 * dist(muzzleOf(back), muzzleOf(stow))) << c.name;
    }
}

TEST(TubeStowTurnTest, AxesTurnContinuouslyOnBothTubeLegs) {
    for (Case const& c : cases()) {
        WeaponAim const aim = forwardAim(c.state);
        for (auto const& leg : {incomingLeg(c, aim), outgoingLeg(c, aim)}) {
            double worst = 0.0;
            for (std::size_t j = 1; j < leg.size(); ++j) {
                worst = std::max({worst, angle(leg[j - 1].forward, leg[j].forward),
                                  angle(leg[j - 1].up, leg[j].up)});
            }
            EXPECT_LE(worst, k_max_turn_rad) << c.name;
        }
    }
}

TEST(TubeStowTurnTest, IncomingLegStartsOnTheStowAndHasTheSwingFrameAtTheSwingAnchor) {
    for (Case const& c : cases()) {
        WeaponAim const aim = forwardAim(c.state);
        WeaponBoxPose const stow = tubeKeyPose(c.state, aim, c.slot, c.keys.stow);
        WeaponBoxPose const swing = tubeKeyPose(c.state, aim, c.slot, c.keys.swing);
        WeaponBoxPose const start = tubeIncomingPoseOn(c.state, aim, c.slot, c.keys, 0.0).box;
        EXPECT_LE(axesDiff(start, stow), 1e-6) << c.name;
        EXPECT_QUANTITY_NEAR(dist(start.center, stow.center), 0.0 * mm, 0.01 * mm) << c.name;

        // The share whose rear-face centre is nearest the swing anchor: the nearest grid sample,
        // refined by ternary search between its neighbours.
        auto const gap = [&](double p) {
            return dist(rearOf(tubeIncomingPoseOn(c.state, aim, c.slot, c.keys, p).box),
                        rearOf(swing));
        };
        int best = 0;
        for (int j = 1; j <= k_samples; ++j) {
            if (gap(inShare(j)) < gap(inShare(best))) best = j;
        }
        double lo = inShare(std::max(best - 1, 0));
        double hi = inShare(std::min(best + 1, k_samples));
        for (int i = 0; i < 100; ++i) {
            double const a = lo + (hi - lo) / 3.0;
            double const b = hi - (hi - lo) / 3.0;
            if (gap(a) < gap(b)) {
                hi = b;
            } else {
                lo = a;
            }
        }
        double const p = 0.5 * (lo + hi);
        WeaponBoxPose const at = tubeIncomingPoseOn(c.state, aim, c.slot, c.keys, p).box;
        EXPECT_LE(axesDiff(at, swing), 1e-6) << c.name << " p " << p;
    }
}

}  // namespace
}  // namespace unbound
