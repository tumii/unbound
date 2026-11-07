#include "tools/arm_layout/carry_probe.hpp"

#include <cmath>
#include <cstddef>
#include <numbers>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::tools {
namespace {

using P = Vec3<double>;
using Category = weapon::WeaponCategoryType;

/// \brief The grid's drops, backs and tilts.
constexpr double k_drops_mm[] = {150.0, 200.0, 250.0, 300.0, 350.0};
constexpr double k_backs_mm[] = {0.0, 50.0, 100.0, 150.0, 200.0};
constexpr double k_tilts_deg[] = {20.0, 30.0, 40.0, 50.0, 60.0};

/// \brief `v` in untyped mm.
P mmOf(Vec3<Length> const& v) {
    return P{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief The untyped mm point `p` as a length vector.
Vec3<Length> lengthOf(P const& p) { return Vec3<Length>{p.x * mm, p.y * mm, p.z * mm}; }

/// \brief The chest bone of `torso`.
BoneFrame const& chestOf(SkeletonPose const& torso) {
    return torso.bones[toUnderlying(Bone::k_chest)];
}

/// \brief Whether `a` and `b` are equal in every component.
template <typename Q>
bool sameVec(Vec3<Q> const& a, Vec3<Q> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

/// \brief Whether the two bone frames are equal in every component.
bool sameFrame(BoneFrame const& a, BoneFrame const& b) {
    return sameVec(a.origin, b.origin) && sameVec(a.right, b.right) &&
           sameVec(a.forward, b.forward) && sameVec(a.up, b.up);
}

/// \brief `v` (a direction) carried from the frame `from` onto the frame `to`.
P carriedDirection(BoneFrame const& from, BoneFrame const& to, P const& v) {
    return to.right * dot(v, from.right) + to.forward * dot(v, from.forward) +
           to.up * dot(v, from.up);
}

/// \brief `box` carried rigidly from the frame `from` onto the frame `to`; `box` itself when the
///   frames are equal.
WeaponBoxPose carriedBox(BoneFrame const& from, BoneFrame const& to, WeaponBoxPose const& box) {
    if (sameFrame(from, to)) return box;
    P const local = mmOf(box.center) - mmOf(from.origin);
    P const center = mmOf(to.origin) + carriedDirection(from, to, local);
    return WeaponBoxPose{lengthOf(center), carriedDirection(from, to, box.forward),
                         carriedDirection(from, to, box.right), carriedDirection(from, to, box.up),
                         box.half_extents};
}

/// \brief `v` turned about +x by `angle_rad` (right-handed).
P turnedAboutX(P const& v, double c, double s) {
    return P{v.x, (v.y * c) - (v.z * s), (v.y * s) + (v.z * c)};
}

/// \brief The level held box of `w` on `carrier` for `suit` (`firingWeaponPose` at pitch 0).
WeaponBoxPose levelHeldBox(suit::SuitType suit, weapon::WeaponType w, Category carrier) {
    auto const [weapons, slot] = placedOn(suit, w, carrier);
    PlayerState state = armLayoutState(suit, 0.0);
    state.spawn.loadout.weapons = weapons;
    state.live.slots.current = static_cast<std::uint8_t>(slot);
    return firingWeaponPose(state, armLayoutAim(suit, 0.0), slot);
}

/// \brief The rest carry of `candidate` for the level held box `held` of `w` (plan construction:
///   the turn about +x through the right grip, then the move back and down).
WeaponBoxPose restCarry(suit::SuitType suit, weapon::WeaponType w, WeaponBoxPose const& held,
                        CarryCandidate const& candidate) {
    WeaponBoxPose box = held;
    if (candidate.tilt_deg != 0.0) {
        double const a = -candidate.tilt_deg * std::numbers::pi / 180.0;
        double const c = std::cos(a);
        double const s = std::sin(a);
        P const grip = mmOf(gripPalmPoint(held, w, suit, BodySide::k_right));
        box.center = lengthOf(grip + turnedAboutX(mmOf(held.center) - grip, c, s));
        box.forward = turnedAboutX(held.forward, c, s);
        box.right = turnedAboutX(held.right, c, s);
        box.up = turnedAboutX(held.up, c, s);
    }
    if (candidate.back_mm != 0.0 || candidate.drop_mm != 0.0) {
        box.center = lengthOf(mmOf(box.center) + P{0.0, -candidate.back_mm, -candidate.drop_mm});
    }
    return box;
}

}  // namespace

std::vector<CarryCandidate> carryGrid() {
    std::vector<CarryCandidate> grid;
    for (double const drop : k_drops_mm) {
        for (double const back : k_backs_mm) {
            for (double const tilt : k_tilts_deg) {
                grid.push_back({.drop_mm = drop, .back_mm = back, .tilt_deg = tilt});
            }
        }
    }
    return grid;
}

WeaponBoxPose carryBox(suit::SuitType suit, weapon::WeaponType w, Category carrier,
                       CarryCandidate const& candidate, double pitch_deg) {
    WeaponBoxPose const rest = restCarry(suit, w, levelHeldBox(suit, w, carrier), candidate);
    SkeletonPose const rest_torso = armLayoutTorso(suit, 0.0);
    SkeletonPose const torso = armLayoutTorso(suit, pitch_deg);
    return carriedBox(chestOf(rest_torso), chestOf(torso), rest);
}

}  // namespace unbound::tools
