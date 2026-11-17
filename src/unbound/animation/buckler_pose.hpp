#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"

// The raised buckler as drawn: how far its setup has run, the emitter lens on the left fist's
// knuckles, the projector's half-orb over the left fist (the 2D view's), the dome in front of the
// body (the half the block covers) and their cut in the 2D slice view. Presentation only; pure
// functions of the state.
namespace unbound {

/// \brief The projector shell's reach beyond the palm's rear face in halves of the palm's length
///   (`palm_half.forward`): 3.
inline constexpr int k_buckler_projector_radius_palm_halves = 3;

/// \brief The emitter lens's full radius over the palm's half-length (`palm_half.forward`): 0.5.
inline constexpr double k_buckler_emitter_palm_share = 0.5;

/// \brief The dome's radius over half the suit capsule's height: 1.1.
inline constexpr double k_buckler_dome_margin_scale = 1.1;

/// \brief A half-orb: the points `x` with `|x - center| <= radius` and `dot(x - center, pole) >=
///   0`. `open` is the setup share it was built at (`bucklerOpenShare`).
/// \detail Its flat face is the disc through `center` perpendicular to `pole`; it bulges along
///   `pole`. Built only by `bucklerProjectorShell` and `bucklerDomeShell`, which never build one
///   at share 0.
struct BucklerShell {
    Vec3<Length> center;
    Vec3<double> pole;  ///< unit
    Length radius;
    double open = 0.0;  ///< in (0, 1]
};

/// \brief The raised buckler's emitter: a ball on the left fist's knuckles. `open` is the setup
///   share it was built at.
struct BucklerEmitter {
    Vec3<Length> center;
    Length radius;
    double open = 0.0;  ///< in (0, 1]
};

/// \brief How much of the buckler's setup has run at `now`: 0 unless `bucklerUp(state)` and
///   `state.live.melee.deployed_at` is set; else `clamp((now - *deployed_at) / k_buckler_setup, 0,
///   1)` (game/buckler.hpp), computed as a double from the integer nanoseconds.
/// \detail Non-decreasing in `now`. 0 at and before `deployed_at`; 1/2 at `deployed_at +
///   k_buckler_setup / 2`; strictly below 1 before `deployed_at + k_buckler_setup` and exactly 1
///   from it on. So `bucklerOpenShare(state, now) == 1.0` exactly when `bucklerBlocking(state,
///   now)`. 0 for every other melee weapon (the speed lance included), whatever `deployed` says.
///   Pure.
[[nodiscard]] inline double bucklerOpenShare(PlayerState const& state, TickPoint now) {
    std::optional<TickPoint> const& deployed_at = state.live.melee.deployed_at;
    if (!bucklerUp(state) || !deployed_at.has_value()) return 0.0;
    double const elapsed = static_cast<double>((now - *deployed_at).numerical_value_in(ns));
    double const setup = static_cast<double>(k_buckler_setup.numerical_value_in(ns));
    return std::clamp(elapsed / setup, 0.0, 1.0);
}

/// \brief The projector shell's full radius for `suit`: with `H = suitHand(suit)`
///   (modelling/suit/suit_geometry.hpp), `k_buckler_projector_radius_palm_halves *
///   H.palm_half.forward + (H.wrist_to_palm - H.palm_half.forward)`: a half-ball of three half palm
///   lengths beyond the palm's rear face, reached from the wrist joint behind it. Grows with the
///   suit (light < medium < heavy). Pure.
/// \pre `suit` valid.
[[nodiscard]] inline Length bucklerProjectorRadius(suit::SuitType suit) {
    auto const& hand = suitHand(suit);
    return (static_cast<double>(k_buckler_projector_radius_palm_halves) *
            MilliMeterF64{hand.palm_half.forward}) +
           MilliMeterF64{hand.wrist_to_palm - hand.palm_half.forward};
}

/// \brief The dome's radius for `suit`: `suitCapsule(suit).heightMm() / 2 *
///   k_buckler_dome_margin_scale`. Larger than half the capsule's height, so every point of the
///   capsule lies within it of the capsule's centre (`bucklerCentreMm`). Pure.
/// \pre `suit` valid.
[[nodiscard]] inline Length bucklerDomeRadius(suit::SuitType suit) {
    return suitCapsule(suit).heightMm() / 2.0 * k_buckler_dome_margin_scale;
}

/// \brief The projector's half-orb over the left fist of `left_arm` (the caller's `humanArmPoses(
///   state, aim, now, motion, presentation).left`, animation/human_arm_pose.hpp): `nullopt` when
///   `s = bucklerOpenShare(state, now)` is 0 (not up, `deployed_at` unset, or at and before the
///   deploy commit); else `center = left_arm.wrist` (the flat face through the wrist joint, behind
///   the whole hand), `pole = left_arm.hand_forward`, `radius = bucklerProjectorRadius(suit) * s`,
///   `open = s`, with `suit = state.spawn.suit_type`.
/// \pre `left_arm`'s hand axes unit and orthogonal; `state.spawn.suit_type` valid.
/// \detail Grows from nothing to full over the setup and is full exactly while the buckler blocks
///   (`bucklerBlocking`). At `s == 1`, with `left_arm` the buckler arm (`humanArmPoses` while
///   `bucklerUp`), every corner of every box of `humanHandPoses(...).left`
///   (animation/hand_pose.hpp, the closed fist) and of `weaponBoxPoses(...)[k_melee]`
///   (animation/weapon_motion.hpp, the grip) lies in the shell's closed half-ball, for every suit.
///   Reads only `left_arm`'s wrist and hand forward, so translating `left_arm` translates `center`
///   by the same vector and rotating it rotates `center` and `pole` with the hand. Pure.
[[nodiscard]] inline std::optional<BucklerShell> bucklerProjectorShell(PlayerState const& state,
                                                                       HumanArmPose const& left_arm,
                                                                       TickPoint now) {
    double const s = bucklerOpenShare(state, now);
    if (s <= 0.0) return std::nullopt;
    suit::SuitType const suit = state.spawn.suit_type;
    return BucklerShell{.center = left_arm.wrist,
                        .pole = left_arm.hand_forward,
                        .radius = bucklerProjectorRadius(suit) * s,
                        .open = s};
}

/// \brief The emitter on the left fist of `left_arm` (the caller's `humanArmPoses(state, aim, now,
///   motion, presentation).left`): `nullopt` when `s = bucklerOpenShare(state, now)` is 0; else,
///   with `H = suitHand(state.spawn.suit_type)`, `center = left_arm.wrist + left_arm.hand_forward *
///   (H.wrist_to_palm + H.palm_half.forward)`, `radius = H.palm_half.forward *
///   k_buckler_emitter_palm_share * s`, `open = s`.
/// \pre `left_arm.hand_forward` unit; `state.spawn.suit_type` valid.
/// \detail The centre does not depend on `s`; the radius is linear in `s` (half the full radius at
///   `s == 1/2`). At `s == 1` the radius is below a quarter of `bucklerProjectorRadius(suit)`, and
///   the centre lies in the closed half-ball of `bucklerProjectorShell(state, left_arm, now)`, for
///   every suit. Full radius grows with the suit (light < medium < heavy). Reads only `left_arm`'s
///   wrist and hand forward, so translating `left_arm` translates `center` by the same vector.
///   Pure.
[[nodiscard]] inline std::optional<BucklerEmitter> bucklerEmitter(PlayerState const& state,
                                                                  HumanArmPose const& left_arm,
                                                                  TickPoint now) {
    double const s = bucklerOpenShare(state, now);
    if (s <= 0.0) return std::nullopt;
    auto const& hand = suitHand(state.spawn.suit_type);
    Length const reach = MilliMeterF64{hand.wrist_to_palm + hand.palm_half.forward};
    Length const full_radius = k_buckler_emitter_palm_share * MilliMeterF64{hand.palm_half.forward};
    Vec3<double> const& forward = left_arm.hand_forward;
    return BucklerEmitter{.center = Vec3<Length>{left_arm.wrist.x + (forward.x * reach),
                                                 left_arm.wrist.y + (forward.y * reach),
                                                 left_arm.wrist.z + (forward.z * reach)},
                          .radius = full_radius * s,
                          .open = s};
}

/// \brief The dome in front of `state`'s body at full setup, whether or not the buckler is up:
///   `center = bucklerCentreMm(state)` (as lengths in mm), `pole = aimDirFromViewAngles(state)`,
///   `radius = bucklerDomeRadius(state.spawn.suit_type)`, `open = 1`.
/// \pre `state.spawn.suit_type` valid.
/// \detail Equals `bucklerDomeShell(state, now)` wherever that is set and its `open` is 1; the
///   break flash draws it after the buckler fell. Reads the committed look (a caller drawing the
///   ego on the frame's look passes `stateWithLook(...)`). Pure.
[[nodiscard]] inline BucklerShell bucklerFullDomeShell(PlayerState const& state) {
    Vec3<double> const c = bucklerCentreMm(state);
    return BucklerShell{.center = Vec3<Length>{MilliMeterF64{c.x * mm}, MilliMeterF64{c.y * mm},
                                               MilliMeterF64{c.z * mm}},
                        .pole = aimDirFromViewAngles(state),
                        .radius = bucklerDomeRadius(state.spawn.suit_type),
                        .open = 1.0};
}

/// \brief The dome in front of `state`'s body: `nullopt` when `s = bucklerOpenShare(state, now)`
///   is 0; else `center = bucklerCentreMm(state)` (kinematics/buckler.hpp, as lengths in mm),
///   `pole = aimDirFromViewAngles(state)`, `radius = bucklerDomeRadius(state.spawn.suit_type)`,
///   `open = s`.
/// \pre `state.spawn.suit_type` valid.
/// \detail The dome's half is the block's: for every `t` with `|t| >= 1 mm`, `dot(pole, t) > 0`
///   exactly when `bucklerCovers(state, t)`. Its radius does not change over the setup (the
///   drawing fades it in by `open`). Reads the committed look; a caller drawing the ego on the
///   frame's look passes `stateWithLook(...)` (animation/speed_lance_pose.hpp). Pure.
[[nodiscard]] inline std::optional<BucklerShell> bucklerDomeShell(PlayerState const& state,
                                                                  TickPoint now) {
    double const s = bucklerOpenShare(state, now);
    if (s <= 0.0) return std::nullopt;
    BucklerShell shell = bucklerFullDomeShell(state);
    shell.open = s;
    return shell;
}

/// \brief The angles of the half disc in which a half-orb with pole `pole`, centred on the slice
///   plane, cuts the 2D slice view, in the view's (s, z) plane (0 along +s, the slice direction;
///   pi/2 along +z; the renderer's `appendArcFan` convention): with `h = pole.x *
///   slice.direction.x + pole.y * slice.direction.y` and `phi = atan2(pole.z, h)`, `{phi - pi/2,
///   phi + pi/2}`. `nullopt` when `hypot(h, pole.z) < 1e-6` (the pole across the slice: the cut is
///   the whole disc's diameter, nothing to fill).
/// \pre `pole` unit; `slice.direction` unit with `z == 0`. Otherwise undefined.
/// \detail `second - first == pi`; `first` lies in [-3pi/2, pi/2] and `second` in [-pi/2, 3pi/2];
///   the mid angle points along `(h, pole.z)`. Reads only `slice.direction`, never `origin`. Pure.
[[nodiscard]] inline std::optional<std::pair<double, double>> bucklerSliceArc(
    Vec3<double> const& pole, Slice const& slice) {
    double const h = (pole.x * slice.direction.x) + (pole.y * slice.direction.y);
    if (std::hypot(h, pole.z) < 1e-6) return std::nullopt;
    double const phi = std::atan2(pole.z, h);
    return std::pair{phi - (std::numbers::pi / 2.0), phi + (std::numbers::pi / 2.0)};
}

}  // namespace unbound
