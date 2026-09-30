#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/handover_pose.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The suit's own two human arms, posed to hold what the current carrier holds: the right hand on
// a held weapon's grip, the left hand steadying it, the left arm stretched along the aim (the
// wrist laser) or carrying the sword through a melee swing; the static ready pose otherwise.
// Presentation only; no simulation code reads it. Pure, a function of state (plus a
// caller-supplied aim and time) alone.
namespace unbound {

/// \brief What a human arm does: `k_ready` the static ready pose of `suitBody`; `k_grip` a hand
///   on the held weapon's grip (the right hand; the left hand while it catches a medium-carried
///   gun and hands it to the right); `k_steady` left hand under the held weapon's left edge;
///   `k_laser` left arm stretched along the aim (the wrist laser); `k_melee` left hand on the
///   sword; `k_reload` left hand working a reload (the pistol's magazine, the shotgun's breech).
enum class HandHold : std::uint8_t { k_ready, k_grip, k_steady, k_laser, k_melee, k_reload };

/// \brief One posed human arm in world space: shoulder joint centre, elbow, wrist (the hand
///   sphere's centre), and what it holds.
struct HumanArmPose {
    Vec3<Length> shoulder;
    Vec3<Length> elbow;
    Vec3<Length> wrist;
    HandHold hold = HandHold::k_ready;
};

/// \brief Both human arms.
struct HumanArmPoses {
    HumanArmPose left;
    HumanArmPose right;
};

/// \brief The switch progress at which the right hand passes an outgoing pair-carried gun to the
///   left hand (`humanArmPoses`). Engineering (fix round 3, 2026-09-29, measured with a throwaway
///   probe): the right hand reaches the outgoing gun's `fistGripPoint` for every progress up to
///   0.08 and the left hand from 0.08 on, on every suit at pitches -45..+45 (on the heavy the left
///   hand cannot reach a gun still in the firing pose).
inline constexpr double k_outgoing_hand_pass = 1.0 / 12.0;

/// \brief Fraction of the arm's reach inside which the left hand may steady a weapon.
inline constexpr double k_steady_reach_fraction = 19.0 / 20.0;

/// \brief Fraction of the arm's reach the laser arm stretches to.
inline constexpr double k_laser_reach_fraction = 49.0 / 50.0;

/// \brief How far (mm, along the segment) beyond either end of the steadying edge a reachable
///   point still counts as that end (`leftSteadyPoint`), absorbing floating-point rounding.
inline constexpr double k_steady_end_tolerance_mm = 1e-6;

namespace detail {

/// \brief The body-frame centre (`a`) of the `kind` part on `side` of `suit`'s static body.
/// \pre `side` is `k_left` or `k_right`; `kind` a per-side kind (`k_shoulder_joint` ..).
[[nodiscard]] inline FrameOffsetMm sideBodyPoint(suit::SuitType suit, BodySide side,
                                                 BodyPartKind kind) {
    std::size_t const first =
        k_body_center_part_count + (side == BodySide::k_right ? k_body_side_part_count : 0);
    std::size_t const index = first + static_cast<std::size_t>(kind) -
                              static_cast<std::size_t>(BodyPartKind::k_shoulder_joint);
    return suitBody(suit)[index].a;
}

/// \brief The radius of `suit`'s hand sphere (the `suitBody` `k_hand` part, `arm_radius * 6/5`).
[[nodiscard]] inline Length handRadius(suit::SuitType suit) {
    std::size_t const index = k_body_center_part_count +
                              static_cast<std::size_t>(BodyPartKind::k_hand) -
                              static_cast<std::size_t>(BodyPartKind::k_shoulder_joint);
    return MilliMeterF64{suitBody(suit)[index].radius};
}

/// \brief `box` moved along its own `-up` by `drop`, every other field unchanged.
[[nodiscard]] inline WeaponBoxPose loweredBox(WeaponBoxPose box, Length drop) {
    box.center = box.center - box.up * drop;
    return box;
}

/// \brief The ready pose of the arm on `side` of `state` at `heading`: the `suitBody`
///   `k_shoulder_joint`, `k_elbow_joint` and `k_hand` centres placed by `bodyPoint`, hold
///   `k_ready`.
[[nodiscard]] inline HumanArmPose readyArmPose(PlayerState const& state,
                                               HeadingBasis const& heading, BodySide side) {
    return HumanArmPose{
        .shoulder = bodyPoint(state, heading,
                              sideBodyPoint(state.suit_type, side, BodyPartKind::k_shoulder_joint)),
        .elbow = bodyPoint(state, heading,
                           sideBodyPoint(state.suit_type, side, BodyPartKind::k_elbow_joint)),
        .wrist =
            bodyPoint(state, heading, sideBodyPoint(state.suit_type, side, BodyPartKind::k_hand)),
        .hold = HandHold::k_ready};
}

/// \brief The arm from `ready.shoulder` with `state`'s arm segment lengths whose wrist reaches
///   for `target`, elbow bent toward `hint`, holding `hold`.
[[nodiscard]] inline HumanArmPose solvedArmPose(PlayerState const& state, HumanArmPose const& ready,
                                                Vec3<Length> const& target,
                                                Vec3<double> const& hint, HandHold hold) {
    BodyProportions const& p = suitGeometry(state.suit_type).body_proportions;
    TwoBonePosture const posture =
        solveTwoBone(ready.shoulder, target, MilliMeterF64{p.upper_arm_length},
                     MilliMeterF64{p.forearm_length}, hint);
    return HumanArmPose{
        .shoulder = posture.root, .elbow = posture.joint, .wrist = posture.effector, .hold = hold};
}

/// \brief `target` pulled toward `shoulder` onto the sphere of radius `reach` when it lies farther
///   than `reach`: `shoulder + unit(target - shoulder) * min(|target - shoulder|, reach)`;
///   `target` itself when within reach.
/// \pre `reach > 0`.
[[nodiscard]] inline Vec3<Length> clampedToReach(Vec3<Length> const& shoulder,
                                                 Vec3<Length> const& target, Length reach) {
    Vec3<Length> const offset = target - shoulder;
    Length const distance = magnitude(offset);
    if (distance <= reach) return target;
    return shoulder + offset * (reach.numerical_value_in(mm) / distance.numerical_value_in(mm));
}

/// \brief The elbow bend hint that makes a two-bone solve to `ready.wrist` reproduce the ready
///   elbow's side: `ready.elbow` minus the midpoint of `ready.shoulder` and `ready.wrist`, as a
///   unit vector; `fallback` when that is shorter than 1e-9 mm.
[[nodiscard]] inline Vec3<double> readyElbowHint(HumanArmPose const& ready,
                                                 Vec3<double> const& fallback) {
    Vec3<Length> const bend = ready.elbow - (ready.shoulder + ready.wrist) * 0.5;
    if (magnitude(bend) < 1e-9 * mm) return fallback;
    return normalized(bend);
}

}  // namespace detail

/// \brief The centre of `type`'s trigger box on `box` (a pose of `type`'s envelope, e.g.
///   `firingWeaponPose`, a `swingKeyframe` or a blend of them): `box.center + box.right * o.x +
///   box.up * o.y + box.forward * o.z` with `o = weaponFrameVec(weaponTriggerBox(type)->offset)`.
///   Reads only `box`'s centre and axes, never its `half_extents`. Equals the centre of the trigger
///   part `weaponPartPoses(box, type, spin, fold, b)` appends, for every `spin`, `fold` and `b`;
///   moves with `box` under translation and rotation. Not the wrist: the right wrist sits
///   `fistGripPoint` below it (fix round 1), so the fist does not rise into the gun.
/// \pre `weaponTriggerBox(type)` engaged; `box`'s axes unit and orthogonal.
[[nodiscard]] inline Vec3<Length> triggerGripPoint(WeaponBoxPose const& box,
                                                   weapon::WeaponType type) {
    Vec3<Length> const o = weaponFrameVec(weaponTriggerBox(type)->offset);
    return box.center + box.right * o.x + box.up * o.y + box.forward * o.z;
}

/// \brief The right wrist on `type`'s trigger for a fist of `hand_radius`: `triggerGripPoint(box,
///   type) - box.up * (hand_radius - k_weapon_trigger_half_extents.up)`, the point `hand_radius`
///   below the grip box's bottom face straight under the trigger box's centre. So a hand sphere
///   of `hand_radius` (`h`) centred there touches the grip box's bottom face from below at one
///   point (its top meets the gun, it never rises into it). With `(x, y, z) =
///   k_weapon_trigger_half_extents` (right 15, forward 25, up 40 mm) and `c = sqrt(x^2 + y^2)`
///   (29.2 mm, the trigger's vertical edges' distance from the sphere's vertical axis), the sphere
///   contains the trigger box's whole bottom face, all four lower corners included, exactly when
///   `h >= (x^2 + y^2 + (2z)^2) / (4z)` (= 7250 / 160 = 45.3125 mm; every suit's hand radius, 60
///   mm and up, exceeds it). It does not contain the whole box: along each vertical edge the
///   points within `h - sqrt(h^2 - c^2)` of the top face lie outside the sphere (about 7.6, 4.8 and
///   3.4 mm for the light, medium and heavy hand); they sit against the gun's bottom face. Reads
///   only `box`'s centre and axes; moves with `box` under translation and rotation.
/// \pre `weaponTriggerBox(type)` engaged; `box`'s axes unit and orthogonal; `hand_radius > 0`.
[[nodiscard]] inline Vec3<Length> fistGripPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                                Length hand_radius) {
    return triggerGripPoint(box, type) -
           box.up * (hand_radius - MilliMeterF64{k_weapon_trigger_half_extents.up});
}

/// \brief How far the pistol's magazine slides out of the grip, along the pistol's `-up`: twice
///   the magazine's `k_pistol_magazine_half_extents.up` plus 20 mm, so the out magazine is wholly
///   below the grip. Engineering (PLAN-reload-and-flag-reach).
inline constexpr MilliMeterF64 k_pistol_magazine_out_mm =
    (2.0 * MilliMeterF64{k_pistol_magazine_half_extents.up}) + (20.0 * mm);

/// \brief How far the left hand drops (world `-z`) with the old magazine and brings the new one up
///   from. Engineering (PLAN-reload-and-flag-reach).
inline constexpr MilliMeterF64 k_pistol_magazine_drop_mm = 150.0 * mm;

/// \brief The reload progress by which the left hand has reached its reload target (both
///   reloads), and the length of each fifth of the pistol's magazine schedule.
inline constexpr double k_reload_hand_in = 0.2;

/// \brief The reload progress from which the left hand returns to its normal hold (both reloads).
inline constexpr double k_reload_hand_out = 0.8;

/// \brief The magazine reload progress from which the magazine is seated again (not drawn
///   separately): `k_reload_hand_out`.
inline constexpr double k_pistol_magazine_seated_from = k_reload_hand_out;

/// \brief The shotgun break progress by which the barrels are fully open.
inline constexpr double k_shotgun_break_open_at = 0.25;

/// \brief The shotgun break progress from which the barrels close again.
inline constexpr double k_shotgun_break_close_from = 0.75;

namespace detail {

/// \brief The shotgun break's open share at progress `p` (PLAN-reload-and-flag-reach), with `a =
///   k_shotgun_break_open_at` (0.25) and `c = k_shotgun_break_close_from` (0.75): `p / a` on
///   `[0, a)`, `1` on `[a, c)`, `(1 - p) / (1 - c)` on `[c, 1]`; `p` is clamped to `[0, 1]`
///   first. In `[0, 1]`.
[[nodiscard]] inline double shotgunBreakShare(double p) {
    double const q = std::clamp(p, 0.0, 1.0);
    if (q < k_shotgun_break_open_at) return q / k_shotgun_break_open_at;
    if (q < k_shotgun_break_close_from) return 1.0;
    return (1.0 - q) / (1.0 - k_shotgun_break_close_from);
}

/// \brief `k_shotgun_break_deg` in radians.
[[nodiscard]] inline double shotgunBreakMaxRad() {
    return mp_units::value_cast<double>(k_shotgun_break_deg)
        .numerical_value_in(mp_units::si::radian);
}

/// \brief The centre of the loose pistol magazine on the held pistol `box` at magazine reload
///   progress `p`, or `nullopt` from `k_pistol_magazine_seated_from` (0.8) on (seated, part of the
///   gun). With `S = triggerGripPoint(box, k_pistol)` (seated), `O = S - box.up *
///   k_pistol_magazine_out_mm` (out) and `D = O - (0, 0, k_pistol_magazine_drop_mm)` (dropped,
///   world `-z`), linear within each fifth: `[0, 0.2)` S to O; `[0.2, 0.4)` O to D (the old
///   magazine, gone at 0.4); `[0.4, 0.6)` D to O (the new one); `[0.6, 0.8)` O to S. `p` below 0
///   counts as 0.
/// \pre `box` a pose of the pistol's envelope with unit orthogonal axes.
[[nodiscard]] inline std::optional<Vec3<Length>> pistolMagazineCenter(WeaponBoxPose const& box,
                                                                      double p) {
    double const q = std::max(p, 0.0);
    if (q >= k_pistol_magazine_seated_from) return std::nullopt;
    Vec3<Length> const seated = triggerGripPoint(box, weapon::WeaponType::k_pistol);
    Vec3<Length> const out = seated - box.up * k_pistol_magazine_out_mm;
    Vec3<Length> const dropped = out - Vec3<Length>{0.0 * mm, 0.0 * mm, k_pistol_magazine_drop_mm};
    auto const lerp = [](Vec3<Length> const& a, Vec3<Length> const& b, double t) {
        return a + (b - a) * t;
    };
    double const fifth = k_reload_hand_in;
    if (q < fifth) return lerp(seated, out, q / fifth);
    if (q < 2.0 * fifth) return lerp(out, dropped, (q - fifth) / fifth);
    if (q < 3.0 * fifth) return lerp(dropped, out, (q - (2.0 * fifth)) / fifth);
    return lerp(out, seated, (q - (3.0 * fifth)) / fifth);
}

/// \brief The shotgun's breech on the held shotgun `box` broken by `break_rad`: the mean of the
///   centres of the rear faces (`centre - forward * half_extents.forward`) of the `breaks` parts
///   of `weaponPartPoses(box, k_shotgun, 0, 0, break_rad)`, computed here from the modelling data
///   (the envelope half extents `(x, y, z) = box.half_extents`, hinge `(0, -y, -z)`) as `box.center
///   + box.up * (-y + y cos b) + box.forward * (-z + y sin b)` with `b = break_rad` (the barrels
///   fill the envelope's height and length, centred on its `up`/`forward` axes).
/// \pre `box` a pose of the shotgun's envelope (`half_extents` the envelope's) with unit
///   orthogonal axes.
[[nodiscard]] inline Vec3<Length> shotgunBreechPoint(WeaponBoxPose const& box, double break_rad) {
    Length const y = box.half_extents.y;
    Length const z = box.half_extents.z;
    return box.center + box.up * (y * std::cos(break_rad) - y) +
           box.forward * (y * std::sin(break_rad) - z);
}

}  // namespace detail

/// \brief Where the left hand steadies `box` (`humanArmPoses` passes the held box lowered by one
///   hand radius, so the returned point is the wrist centre under the edge): the most forward point
///   of the bottom-left edge segment from `A = box.center - forward*(2/3 z) - right*x - up*y` to `F
///   = box.center + forward*(2/3 z) - right*x - up*y` (x, y, z = `box.half_extents`) whose distance
///   to `left_shoulder` is at most `max_reach`; `nullopt` if no point of the segment is that close.
/// \pre `box`'s axes unit and orthogonal; `max_reach > 0`.
/// \detail `F` itself when `|F - left_shoulder| <= max_reach`; otherwise the point of the
///   segment's reachable interval nearest `F` (exactly at distance `max_reach`, within 1e-6 mm);
///   `nullopt` when the interval is empty. The interval's ends are taken with a tolerance of 1e-6
///   mm along the segment: a reachable point up to that far beyond `A` (or `F`) counts as `A` (or
///   `F`), so `A` at exactly `max_reach` gives `A` despite rounding. A box of zero length (`A ==
///   F`) gives `F` when it is within reach, else `nullopt`.
[[nodiscard]] inline std::optional<Vec3<Length>> leftSteadyPoint(WeaponBoxPose const& box,
                                                                 Vec3<Length> const& left_shoulder,
                                                                 Length max_reach) {
    Vec3<Length> const edge_center =
        box.center - box.right * box.half_extents.x - box.up * box.half_extents.y;
    Vec3<Length> const along = box.forward * (box.half_extents.z * (2.0 / 3.0));
    Vec3<Length> const rear = edge_center - along;
    Vec3<Length> const front = edge_center + along;
    double const reach_mm = max_reach.numerical_value_in(mm);
    double const front_distance_mm = magnitude(front - left_shoulder).numerical_value_in(mm);
    if (front_distance_mm <= reach_mm) return front;
    Vec3<Length> const segment = front - rear;
    Vec3<Length> const from_shoulder = rear - left_shoulder;
    double const a = dot(segment, segment).numerical_value_in(mm * mm);
    if (a <= 0.0) return std::nullopt;
    double const b = dot(segment, from_shoulder).numerical_value_in(mm * mm);
    double const c =
        dot(from_shoulder, from_shoulder).numerical_value_in(mm * mm) - reach_mm * reach_mm;
    double const discriminant = b * b - a * c;
    if (discriminant < 0.0) return std::nullopt;
    double const far_root = (-b + std::sqrt(discriminant)) / a;
    double const near_root = (-b - std::sqrt(discriminant)) / a;
    double const end_tolerance = k_steady_end_tolerance_mm / std::sqrt(a);
    if (far_root < -end_tolerance || near_root > 1.0 + end_tolerance) return std::nullopt;
    return rear + segment * std::clamp(far_root, 0.0, 1.0);
}

/// \brief The left wrist at swing `progress` of `state`'s latched melee swing, in the swing's
///   own frame (heading from `state.melee.swing_yaw`, pitch 0).
/// \pre `progress` in [0, 1]; `state.suit_type` valid.
/// \detail Target `pivot + meleeSwingDirection(yaw, pitch, h - 2*h*progress) * forearm_length`
///   with `pivot = eyePoint(state) - (0, 0, k_melee_pivot_below_eye_mm)`, `h` the melee half
///   angle (as `meleeBladePose`: `acos` of `meleeOf(w).half_angle_cos` of the melee slot's
///   occupant), `yaw`/`pitch` the latched swing angles; the result is the `solveTwoBone`
///   effector from the left shoulder joint centre at that heading (`feet - heading.right *
///   shoulder_half_width + up * shoulder_up`; `upper_arm_length`, `forearm_length`, hint `-right
///   - up`). Its distance to that shoulder never exceeds `upper_arm_length + forearm_length`; it
///   equals the target whenever the target is within reach.
[[nodiscard]] inline Vec3<Length> meleeHandPoint(PlayerState const& state, double progress) {
    weapon::WeaponType const melee_weapon =
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(melee_weapon);
    double const swing_yaw = yawFromQuantum(state.melee.swing_yaw);
    double const swing_pitch = pitchFromQuantum(state.melee.swing_pitch);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    double const sweep = half_angle - 2.0 * half_angle * progress;
    BodyProportions const& p = suitGeometry(state.suit_type).body_proportions;
    detail::HeadingBasis const heading = detail::headingBasis(aimDirFromYawPitch(swing_yaw, 0.0));
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    HumanArmPose const ready = detail::readyArmPose(state, heading, BodySide::k_left);
    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    Vec3<Length> const target = pivot + meleeSwingDirection(swing_yaw, swing_pitch, sweep) *
                                            MilliMeterF64{p.forearm_length};
    return detail::solvedArmPose(state, ready, target, -heading.right - world_up, HandHold::k_melee)
        .wrist;
}

/// \brief Whether `state`'s current slot is carried by the large carrier: `carrierClass(
///   state.suit_type, state.loadout.weapons, current) == k_large` (for an admitted loadout only a
///   heavy's large weapon slot). Pure.
/// \pre `state.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline bool largeCarrierCurrent(PlayerState const& state) {
    auto const current = static_cast<InventorySlot>(state.slots.current);
    return carrierClass(state.suit_type, state.loadout.weapons, current) ==
           weapon::WeaponCategoryType::k_large;
}

/// \brief Whether `state`'s wrist laser is on. When the current slot is occupied and carried by
///   the large carrier (`largeCarrierCurrent(state)`), the laser is always on unless the dumb-fire
///   latch is set: the result is
///   `!state.look.large_laser_off`, whatever `state.look.laser_on` says (the laser key toggles the
///   latch there, it does not light the laser). For every other current slot the result is
///   `state.look.laser_on` (`large_laser_off` is ignored). Pure.
/// \pre `state.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline bool laserShown(PlayerState const& state) {
    if (largeCarrierCurrent(state)) return !state.look.large_laser_off;
    return state.look.laser_on;
}

/// \brief Both human arms of `state` for `aim` at `now`.
/// \pre `aim.frame` unit; `state.slots.current < k_inventory_slot_count`; `state.suit_type` valid.
/// \detail `R = upper_arm_length + forearm_length` of the suit; shoulders are the `suitBody`
///   `k_shoulder_joint` centres placed by `detail::bodyPoint` at `detail::headingBasis(aim.frame)`
///   (the points `bodyPartPoses(state, aim.frame)` yields). Holds from `c =
///   carrierClass(state.suit_type, state.loadout.weapons, current)`, `weapon =
///   state.loadout.weapons[current]`, `B = firingWeaponPose(state, aim, current)` with its
///   `half_extents` replaced by `weaponFrameVec(weaponGripHalfExtents(weapon))` (same centre and
///   axes: the impaler's spine, every other weapon's own envelope), `h` the radius of the suit's
///   hand sphere (the `suitBody` `k_hand` part) and `B_h` = `B` with `center - B.up * h` (the box
///   lowered by one hand radius, so a hand sphere centred on its bottom face touches `B`'s bottom
///   face from below and never shows through `B`): `k_side_arm` -> right `k_grip` at
///   `fistGripPoint(B, weapon, h)` (under the trigger box, the fist's top on `B`'s bottom face),
///   left `k_ready`; `k_small`/`k_medium` -> right `k_grip` at `fistGripPoint(B, weapon, h)`, left
///   `k_steady` at `leftSteadyPoint(B_h, left shoulder, R * k_steady_reach_fraction)` or `k_ready`
///   when that is `nullopt`; `k_large`/`k_arm` -> right `k_ready`, left `k_ready`; `k_melee`/
///   `k_none` -> both `k_ready`. Then, whenever `laserShown(state)` or `c == k_arm`, the left arm
///   instead holds `k_laser` at `left shoulder + aim.frame * R * k_laser_reach_fraction` (pointing
///   the wrist laser along the aim) for every carrier; the right arm keeps its carrier's rule
///   (a side-arm, small or medium gun keeps its right grip while the left arm points). While
///   `meleeSwingProgress(state)` is a value `q < 1`, the left arm is `k_melee` at
///   `meleeHandPoint(state, q)` instead. With `t = slotSwitchProgress(state, now) < 1`, a
///   `k_grip`/`k_steady`/`k_laser` target `T` becomes `ready_wrist + (T - ready_wrist) * t` --
///   except for a pair-carried current slot (`c` is `k_small` or `k_medium`), whose carrier pair
///   swings the gun to a hand at the hand-over key `H = swingKeyframe(state, aim, current,
///   k_hand_over)`; with `B_grip` the grip box above, `C = blendWeaponPose(H, B_grip, 2t - 1)` the
///   gun carried from `H` to the firing pose and `fist(X) = fistGripPoint(X, weapon, h)`:
///   - `k_small` (H beside the right flank): the right target (`k_grip`) is `ready_wrist + (fist(H)
///     - ready_wrist) * 2t` while `t <= 1/2` (on `fist(H)` at `t = 1/2`, within reach on every
///     suit, `derivedHandover`) and `fist(C)` after; a `k_steady` or `k_laser` left target `T`
///     (the steady point, or the laser point when the laser is shown) is the ready wrist while
///     `t <= 1/2` and `ready_wrist + (T - ready_wrist) * (2t - 1)` after, keeping its hold (a
///     `k_laser` arm rests at the ready wrist for the first half of a small switch, then swings
///     up to point).
///   - `k_medium` (H beside the left flank; the left hand catches it and hands it to the right on
///     the way to the firing pose, developer 2026-09-29): the left arm is `k_grip` with target
///     `ready_left_wrist + (fist(H) - ready_left_wrist) * 2t` while `t <= 1/2`, `fist(C)` while
///     `t <= 3/4`, and `fist(C) + (T_left - fist(C)) * (4t - 3)` after, where `T_left` is its own
///     final target (the laser point when the laser is shown, else the steady point `T`, or the
///     ready wrist when that is `nullopt`), holding `k_laser` after `3/4` when the laser is shown,
///     `k_steady` when it steadies, else still `k_grip`; the right arm is exactly the
///     ready pose while `t <= 1/2`, then `k_grip` with target `ready_wrist + (fist(C) -
///     ready_wrist) * (4t - 2)` while `t <= 3/4` (on the gun with the left hand at `t = 3/4`)
///     and `fist(C)` after.
///   The outgoing gun (fix round 3, orchestrator decision 2026-09-29: no frame leaves a
///   pair-carried gun without a holder): when `slots.previous` differs from `slots.current`, `t <
///   1` and the previous slot is pair-carried (`k_small` or `k_medium` carrier), with `O(u) =
///   unequipSwingPose(state, aim, previous, u)`, `g(u) = fistGripPoint(O(u), previous weapon, h)`
///   and the targets `T_right`, `T_left` and holds of the rules above (the incoming slot's):
///   - The gun is handed back beside one flank at `t = 1/2` (`returnsBesideOwnFlank`: its own
///     flank when the incoming slot needs the hand on the other side, else the other flank: a
///     small gun normally the left, a medium gun the right). The hand on that flank holds it
///     until `t = 1/2`; the incoming slot never needs that hand before `1/2`.
///   - Right hand holding (a small gun beside its own flank, a medium gun beside the right flank):
///     `k_grip` on `g(t)` for `t < 1/2`.
///   - Left hand holding (a small gun beside the left flank, a medium gun beside its own flank):
///     the left hand cannot reach a gun still in the firing pose on every suit, so the right hand
///     holds it first: right `k_grip` on `g(t)` for `t < k_outgoing_hand_pass` (1/12); left
///     `k_grip` on `T_left + (g(t) - T_left) * (t / k_outgoing_hand_pass)` for `t <
///     k_outgoing_hand_pass` and on `g(t)` for `k_outgoing_hand_pass <= t < 1/2`.
///   - After its release time `r` (1/2, or `k_outgoing_hand_pass` for a right hand that passes
///     the gun on), a holding hand moves from `g(r)` to its incoming target: `g(r) + (T - g(r)) *
///     clamp((t - r) / (a - r), 0, 1)` with `T` its incoming target at `t` and the arrival `a`
///     1/2 for the right hand toward an incoming small gun's hand-over key, 3/4 for the right
///     hand toward an incoming medium gun, 1 otherwise; it holds its incoming hold, or `k_grip`
///     while that is `k_ready`.
///   From `t = 1/2` the gun's pair holds it (`carrierArmPoses`).
///   While `reloadMotion(state, now)` is engaged with progress `p` (only after a complete switch),
///   the left arm holds `k_reload` at the target `N + (X(p) - N) * (p / 0.2)` for `p < 0.2`,
///   `X(p)` for `0.2 <= p < 0.8` and `X(p) + (N - X(p)) * ((p - 0.8) / 0.2)` for `p >= 0.8`, with
///   `N` the left target the rules above give (the ready wrist for the side-arm pistol) and, on
///   `G = firingWeaponPose(state, aim, current)`: for `k_pistol_magazine` `X(p) =
///   detail::pistolMagazineCenter(G, p)` (the magazine's centre, `pistolMagazinePose`), or
///   `triggerGripPoint(G, k_pistol)` (seated) from `p = 0.8` on; for `k_shotgun_break` `X(p) =
///   detail::shotgunBreechPoint(G, detail::shotgunBreakShare(p) * detail::shotgunBreakMaxRad())`
///   (the centre of the broken barrels' rear faces, `shotgunBreakRad`), each then clamped to the
///   left arm's reach along the shoulder line (`detail::clampedToReach(left shoulder, ., R)`): the
///   wrist is on the plan's target where that is within reach, else at the arm's full reach
///   toward it (the magazine sticks out of that fist, `pistolMagazinePose`). When `N`'s hold was
///   `k_ready`, the reload arm bends toward `detail::readyElbowHint(ready left arm)` instead of
///   the usual left hint, and its elbow is blended toward the ready elbow by `1 - p / 0.2` for `p <
///   0.2` and `(p - 0.8) / 0.2` for `p >= 0.8` (`elbow = E + (ready_elbow - E) * share`, `E` the
///   solved elbow), so the arm equals the ready pose at `p = 0` and returns to it continuously: no
///   elbow jump. In those blend windows the two segment lengths may differ from the suit's by the
///   ready pose's own offset from a two-bone solve (no numeric bound is promised); the wrist is
///   still the solved one. The right arm is unchanged by a reload. A melee swing in flight still
///   takes the left hand (`k_melee`) and overrides a left-hand hold of the outgoing gun or a
///   reload. A reload, a melee swing and a left hand holding the outgoing gun each take the left
///   hand from the laser (`k_laser`) while they run, exactly as from any other left hold.
///   A `k_ready` arm is exactly the ready pose: `elbow`/`wrist` equal the `k_elbow_joint`/`k_hand`
///   centres of `bodyPartPoses(state, aim.frame)`. Every other arm is `solveTwoBone(shoulder,
///   target, upper_arm_length, forearm_length, hint)` with hint `heading.right - up` (right arm) or
///   `-heading.right - up` (left arm), `heading = detail::headingBasis(aim.frame)`. Hence
///   `|elbow - shoulder| == upper_arm_length` and `|wrist - elbow| == forearm_length` for every
///   non-ready arm (except the reload blend windows above), and the wrist is on its target
///   whenever the target is within reach. Pure.
[[nodiscard]] inline HumanArmPoses humanArmPoses(PlayerState const& state, WeaponAim const& aim,
                                                 TickPoint now) {
    using Category = weapon::WeaponCategoryType;
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    BodyProportions const& p = suitGeometry(state.suit_type).body_proportions;
    Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
    HumanArmPose const ready_left = detail::readyArmPose(state, heading, BodySide::k_left);
    HumanArmPose const ready_right = detail::readyArmPose(state, heading, BodySide::k_right);
    auto const current = static_cast<InventorySlot>(state.slots.current);
    weapon::WeaponType const held_weapon = state.loadout.weapons[static_cast<std::size_t>(current)];
    Category const carrier = carrierClass(state.suit_type, state.loadout.weapons, current);

    HandHold left_hold = HandHold::k_ready;
    HandHold right_hold = HandHold::k_ready;
    Vec3<Length> left_target = ready_left.wrist;
    Vec3<Length> right_target = ready_right.wrist;
    switch (carrier) {
        case Category::k_side_arm:
        case Category::k_small:
        case Category::k_medium: {
            WeaponBoxPose grip = firingWeaponPose(state, aim, current);
            grip.half_extents = weaponFrameVec(weaponGripHalfExtents(held_weapon));
            WeaponBoxPose const box = detail::loweredBox(grip, detail::handRadius(state.suit_type));
            right_hold = HandHold::k_grip;
            right_target = fistGripPoint(grip, held_weapon, detail::handRadius(state.suit_type));
            if (carrier == Category::k_side_arm) break;
            std::optional<Vec3<Length>> const steady =
                leftSteadyPoint(box, ready_left.shoulder, reach * k_steady_reach_fraction);
            if (steady.has_value()) {
                left_hold = HandHold::k_steady;
                left_target = *steady;
            }
            break;
        }
        case Category::k_large:
        case Category::k_arm:
        case Category::k_melee:
        case Category::k_none:
        case Category::k_count:
            break;
    }
    if (laserShown(state) || carrier == Category::k_arm) {
        left_hold = HandHold::k_laser;
        left_target = ready_left.shoulder + aim.frame * (reach * k_laser_reach_fraction);
    }

    double const switch_progress = slotSwitchProgress(state, now);
    bool const pair_carried = carrier == Category::k_small || carrier == Category::k_medium;
    if (switch_progress < 1.0 && pair_carried) {
        Length const hand_radius = detail::handRadius(state.suit_type);
        WeaponBoxPose const hand_over = swingKeyframe(state, aim, current, SwingKey::k_hand_over);
        Vec3<Length> const catch_point = fistGripPoint(hand_over, held_weapon, hand_radius);
        WeaponBoxPose grip = firingWeaponPose(state, aim, current);
        grip.half_extents = weaponFrameVec(weaponGripHalfExtents(held_weapon));
        WeaponBoxPose const carried = blendWeaponPose(hand_over, grip, 2.0 * switch_progress - 1.0);
        Vec3<Length> const carried_point = fistGripPoint(carried, held_weapon, hand_radius);
        if (carrier == Category::k_small) {
            if (switch_progress <= 0.5) {
                right_target =
                    ready_right.wrist + (catch_point - ready_right.wrist) * (2.0 * switch_progress);
                if (left_hold != HandHold::k_ready) left_target = ready_left.wrist;
            } else {
                right_target = carried_point;
                if (left_hold != HandHold::k_ready) {
                    left_target = ready_left.wrist +
                                  (left_target - ready_left.wrist) * (2.0 * switch_progress - 1.0);
                }
            }
        } else {
            Vec3<Length> const final_left = left_target;
            bool const steadies = left_hold == HandHold::k_steady;
            bool const lasers = left_hold == HandHold::k_laser;
            left_hold = HandHold::k_grip;
            if (switch_progress <= 0.5) {
                left_target =
                    ready_left.wrist + (catch_point - ready_left.wrist) * (2.0 * switch_progress);
                right_hold = HandHold::k_ready;
            } else if (switch_progress <= 0.75) {
                left_target = carried_point;
                right_target = ready_right.wrist +
                               (carried_point - ready_right.wrist) * (4.0 * switch_progress - 2.0);
            } else {
                left_target =
                    carried_point + (final_left - carried_point) * (4.0 * switch_progress - 3.0);
                if (steadies) left_hold = HandHold::k_steady;
                if (lasers) left_hold = HandHold::k_laser;
                right_target = carried_point;
            }
        }
    } else if (switch_progress < 1.0) {
        if (left_hold != HandHold::k_ready) {
            left_target = ready_left.wrist + (left_target - ready_left.wrist) * switch_progress;
        }
        if (right_hold != HandHold::k_ready) {
            right_target = ready_right.wrist + (right_target - ready_right.wrist) * switch_progress;
        }
    }
    auto const previous = static_cast<InventorySlot>(state.slots.previous);
    Category const outgoing = carrierClass(state.suit_type, state.loadout.weapons, previous);
    bool const outgoing_pair = outgoing == Category::k_small || outgoing == Category::k_medium;
    if (state.slots.previous != state.slots.current && switch_progress < 1.0 && outgoing_pair) {
        Length const hand_radius = detail::handRadius(state.suit_type);
        weapon::WeaponType const outgoing_weapon =
            state.loadout.weapons[static_cast<std::size_t>(previous)];
        auto const grip_at = [&](double t) {
            return fistGripPoint(unequipSwingPose(state, aim, previous, t), outgoing_weapon,
                                 hand_radius);
        };
        bool const reverse = returnsBesideOwnFlank(state, previous);
        bool const left_holds = (outgoing == Category::k_small) != reverse;
        double const right_release = left_holds ? k_outgoing_hand_pass : 0.5;
        if (switch_progress < right_release) {
            right_hold = HandHold::k_grip;
            right_target = grip_at(switch_progress);
        } else {
            double const arrival = carrier == Category::k_small    ? 0.5
                                   : carrier == Category::k_medium ? 0.75
                                                                   : 1.0;
            double const s =
                std::clamp((switch_progress - right_release) / (arrival - right_release), 0.0, 1.0);
            Vec3<Length> const release = grip_at(right_release);
            right_target = release + (right_target - release) * s;
            if (right_hold == HandHold::k_ready) right_hold = HandHold::k_grip;
        }
        if (left_holds) {
            if (switch_progress < k_outgoing_hand_pass) {
                left_target = left_target + (grip_at(switch_progress) - left_target) *
                                                (switch_progress / k_outgoing_hand_pass);
                left_hold = HandHold::k_grip;
            } else if (switch_progress < 0.5) {
                left_target = grip_at(switch_progress);
                left_hold = HandHold::k_grip;
            } else {
                Vec3<Length> const release = grip_at(0.5);
                left_target = release + (left_target - release) * (2.0 * switch_progress - 1.0);
                if (left_hold == HandHold::k_ready) left_hold = HandHold::k_grip;
            }
        }
    }
    std::optional<ReloadMotion> const reload = reloadMotion(state, now);
    Vec3<double> left_hint = -heading.right - world_up;
    double ready_elbow_share = 0.0;
    if (reload.has_value()) {
        WeaponBoxPose const held = firingWeaponPose(state, aim, current);
        double const p = reload->progress;
        Vec3<Length> const normal = left_target;
        Vec3<Length> on{};
        if (reload->kind == ReloadKind::k_pistol_magazine) {
            on = detail::pistolMagazineCenter(held, p).value_or(
                triggerGripPoint(held, weapon::WeaponType::k_pistol));
        } else {
            on = detail::shotgunBreechPoint(
                held, detail::shotgunBreakShare(p) * detail::shotgunBreakMaxRad());
        }
        on = detail::clampedToReach(ready_left.shoulder, on, reach);
        if (left_hold == HandHold::k_ready) {
            left_hint = detail::readyElbowHint(ready_left, left_hint);
            ready_elbow_share = p < k_reload_hand_in ? 1.0 - (p / k_reload_hand_in)
                                : p >= k_reload_hand_out
                                    ? (p - k_reload_hand_out) / (1.0 - k_reload_hand_out)
                                    : 0.0;
        }
        left_hold = HandHold::k_reload;
        if (p < k_reload_hand_in) {
            left_target = normal + (on - normal) * (p / k_reload_hand_in);
        } else if (p < k_reload_hand_out) {
            left_target = on;
        } else {
            left_target =
                on + (normal - on) * ((p - k_reload_hand_out) / (1.0 - k_reload_hand_out));
        }
    }
    std::optional<double> const swing = meleeSwingProgress(state);
    if (swing.has_value() && *swing < 1.0) {
        left_hold = HandHold::k_melee;
        left_target = meleeHandPoint(state, *swing);
    }

    HumanArmPoses poses{.left = ready_left, .right = ready_right};
    if (left_hold != HandHold::k_ready) {
        Vec3<double> const hint =
            left_hold == HandHold::k_reload ? left_hint : -heading.right - world_up;
        poses.left = detail::solvedArmPose(state, ready_left, left_target, hint, left_hold);
        if (left_hold == HandHold::k_reload && ready_elbow_share > 0.0) {
            poses.left.elbow =
                poses.left.elbow + (ready_left.elbow - poses.left.elbow) * ready_elbow_share;
        }
    }
    if (right_hold != HandHold::k_ready) {
        poses.right = detail::solvedArmPose(state, ready_right, right_target,
                                            heading.right - world_up, right_hold);
    }
    return poses;
}

/// \brief The laser box on `state`'s left wrist, built into the suit and drawn for every agent.
/// \pre as `humanArmPoses`.
/// \detail On the left arm of `humanArmPoses(state, aim, now)` with elbow `E`, wrist `W` and `a =
///   unit(W - E)`: `forward = a` (the forearm's direction); `up` = world up made orthogonal to
///   `a` and normalised, or, when that is shorter than 1e-6, `h.right` (`h =
///   detail::headingBasis(aim.frame)`) made orthogonal to `a` and normalised; `right =
///   cross(forward, up)`. The axes are unit and orthogonal with `up == cross(right, forward)`.
///   With `r` the suit's `arm_radius` and `h_r` its hand sphere radius (`r * 6/5`): half extents
///   `(r * 3/10, r / 5, r / 2)` (right, up, forward: a flat box half a hand long, every half
///   extent half of the PLAN-wrist-laser box), centre `W - a * (r / 2) + up * (h_r + r / 5)`. So
///   it sits on top of the fist like a watch: its bottom face lies in the plane tangent to the
///   hand sphere (centre `W`, radius `h_r`) at its top point `W + up * h_r`, touching the sphere
///   there at the centre of its bottom face's front edge, and its rear half reaches back over the
///   forearm; its front face centre is `W + up * (h_r + r / 5)`, straight above the wrist centre.
///   Why above the fist and not on the forearm behind it (PLAN-laser-beam-glow fix round 1,
///   orchestrator decision D21): the pointed arm runs from the shoulder, not the eye, so the
///   forearm deviates about 9 to 11 degrees from the line to the aim target; a beam leaving a box
///   on the forearm one hand radius behind the wrist at height `< 1.5 * r` passes through the
///   fist. Clearance promise (decision D22): while the left arm of `humanArmPoses(state, aim,
///   now)` is the pointed laser arm -- hold `k_laser` at its final laser target, i.e. not in a
///   slot switch (`slotSwitchProgress(state, now) == 1`) and not in a melee swing
///   (`meleeSwingProgress(state)` is not a value `< 1`) -- and `aim.target` is at least 0.5 m from
///   `eyePoint(state)`, the segment from `wristLaserPoint` to `aim.target` stays outside the hand
///   sphere (centre `W`, radius `h_r`) by at least `r / 10` (a pose-side clearance margin), for
///   every suit, every carrier and every pitch in [-45, 45] degrees (measured: at least 0.18 * r
///   for targets 0.5 m to 10 m out). No clearance is promised in the transient states where the
///   beam may still be drawn but the arm is not pointed: the first half of a small switch (arm
///   resting at the ready wrist), a `k_medium` switch while `t <= 3/4` (the left hand gripping)
///   and the blend after it, and a melee swing; nor for `aim.target` closer than 0.5 m, nor with
///   the laser not shown (no beam). Heading covariance: rotating
///   `aim.frame` (and with it the heading) about the world vertical by an angle, all else equal,
///   rotates the box (centre and axes) about the vertical line through `state.body.position` by
///   the same angle (except while `meleeSwingProgress(state)` (animation/weapon_progress.hpp) is a
///   value
///   `< 1`, when the left hand follows the latched `state.melee.swing_yaw`); translating
///   `state.body.position` translates it. Pure.
[[nodiscard]] inline WeaponBoxPose wristLaserBox(PlayerState const& state, WeaponAim const& aim,
                                                 TickPoint now) {
    HumanArmPose const left = humanArmPoses(state, aim, now).left;
    Vec3<double> const forward = normalized(left.wrist - left.elbow);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<double> up = world_up - forward * dot(world_up, forward);
    if (magnitude(up) < 1e-6) {
        Vec3<double> const side = detail::headingBasis(aim.frame).right;
        up = side - forward * dot(side, forward);
    }
    up = normalized(up);
    Vec3<double> const right = cross(forward, up);
    Length const r = MilliMeterF64{suitGeometry(state.suit_type).body_proportions.arm_radius};
    Length const hand_radius = detail::handRadius(state.suit_type);
    return WeaponBoxPose{
        .center = left.wrist - forward * (r * 0.5) + up * (hand_radius + r * (1.0 / 5.0)),
        .forward = forward,
        .right = right,
        .up = up,
        .half_extents = Vec3<Length>{r * (3.0 / 10.0), r * (1.0 / 5.0), r * 0.5}};
}

/// \brief Where the laser beam leaves: the front face centre of `wristLaserBox(state, aim, now)`,
///   `center + forward * half_extents.z`, i.e. `W + up * (h_r + r / 5)` in `wristLaserBox`'s
///   symbols. While the left arm is the pointed laser arm (not mid-switch, not mid-swing) and
///   `aim.target` is at least 0.5 m from `eyePoint(state)`, the segment from here to `aim.target`
///   clears the left hand sphere (centre `W`, radius `h_r`) by at least `r / 10` for every suit,
///   carrier and pitch in [-45, 45] degrees; the transient states make no promise (see
///   `wristLaserBox`). Heading covariant like `wristLaserBox` (rotates about the
///   vertical through `state.body.position` with the heading). Pure.
/// \pre as `humanArmPoses`.
[[nodiscard]] inline Vec3<Length> wristLaserPoint(PlayerState const& state, WeaponAim const& aim,
                                                  TickPoint now) {
    WeaponBoxPose const box = wristLaserBox(state, aim, now);
    return box.center + box.forward * box.half_extents.z;
}

}  // namespace unbound
