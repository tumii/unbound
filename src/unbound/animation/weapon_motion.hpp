#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_blend.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// How a weapon is drawn, never read by the simulation: the posed parts of a weapon box, barrel
// and crossbow spin, the resting box of every slot on its carrier (//unbound/modelling:suit
// stows, the posed forearms) and its switch-blended box, the swap progress and the melee blade's
// swept pose. Built on kinematics/weapon_pose.hpp's firing-aligned held pose (firingWeaponPose,
// heldWeaponPose), which stays in physics because the muzzle reads the same firing point. Pure, a
// function of state (plus a caller-supplied aim and time) alone.
namespace unbound {
/// \brief How much of a magazine reload folds the impaler, at each end: it folds in over the first
///   this fraction and out over the last.
inline constexpr double k_fold_reload_fraction = 0.2;

/// \brief How much of the swing the drawn melee blade takes to extend from
///   `k_melee_folded_length` to its full reach.
inline constexpr double k_melee_extend_fraction = 0.2;

/// \brief One posed part: its solid kind (`k_box`, `k_cylinder` or `k_frustum`) and the world pose
///   of that solid (for a cylinder: `pose.forward` is the axis, `half_extents = (radius, radius,
///   half_length)`; for a frustum: `pose.forward` is the axis, `half_extents = (front radius, rear
///   radius, half_length)`, the front end at `+forward`).
struct WeaponPartPose {
    WeaponPartShape shape;
    WeaponBoxPose pose;
    /// The part's `WeaponPart::corner_radius` (a `k_rounded_box`'s); 0 for every other shape.
    Length corner_radius{};
};

/// \brief A fixed-capacity list of posed parts (no allocation in the pose path): room for
///   `k_weapon_part_max` parts plus the trigger box or the rail.
struct WeaponPartPoses {
    std::array<WeaponPartPose, k_weapon_part_max + 1> parts{};
    std::size_t count = 0;
};

/// \brief The parts of `type` (//unbound/modelling:weapon `weaponParts`) placed in `envelope`'s
///   frame, spinning parts rolled by `spin_rad`, folding parts folded by `fold` (clamped to [0, 1];
///   0 open, 1 folded), breaking parts (the shotgun's barrels) tilted muzzle down by `break_rad`.
/// \detail Non-folding parts, for every `fold`: each part's centre is `envelope.center + right*o.x
///   + up*o.y + forward*o.z` with `o` the part's `weaponFrameVec(offset)` rotated by `roll =
///   part.roll (in radians) + (part.spins ? spin_rad : 0)` about the line through
///   `weaponFrameVec(spin_axis_offset)` parallel to `forward` (right-hand rule); the returned
///   pose's `right`/`up` basis is the envelope's rolled by that same `roll` (`right' =
///   right*cos(roll) + up*sin(roll)`, `up' = up*cos(roll) - right*sin(roll)`; a cylinder's shape is
///   unaffected, its `half_extents.x == .y`); `forward` is the envelope's; `half_extents` is the
///   part's own `weaponFrameVec(half_extents)`. A `k_frustum` part is
///   posed like a box part; its `half_extents` keep the frustum meaning (x front radius, y rear
///   radius, z half length).
///
///   A folding part (`folds == true`) with `offset (σ s, f, r)`, `σ = ±1`, `s =
///   half_extents.right`, `α = fold * π / 2`, in the unrolled weapon frame: hinge `H = (0, f, r)`,
///   long axis `a = σ*right*cos α - forward*sin α`, width axis `b = forward*cos α + σ*right*sin α`,
///   centre `H + a*s`; the pose has `right = a`, `forward = b`, `up` the envelope's `up`, and
///   `half_extents = (s, half_extents.up, half_extents.forward)` along (right, up, forward). Then
///   the centre and all three axes are rolled by `roll` about the spin axis exactly as a
///   non-folding part. So at `fold = 0` the two halves of a limb (centres `±s` along the rolled bar
///   axis) together cover the whole bar; at `fold = 1` each half's `right` is `-envelope.forward`
///   and it lies back from its hinge; the hinge (`centre - right*s`) never moves with `fold`. The
///   returned axes are unit and mutually orthogonal; the minus half-limb's basis (`σ = -1`) is
///   left-handed (`up == -cross(right, forward)`), every other part's matches the envelope's.
///
///   A breaking part (`breaks == true`), before any roll or spin (both zero for the shotgun's
///   barrels): with `(x, y, z) = envelope.half_extents` (right, up, forward) the hinge line runs
///   parallel to `right` through the local point `H = (0, -y, -z)` (the rear edge of the
///   envelope's bottom face); the part's local centre `o` and its local `up`/`forward` axes are
///   rotated about that line by `-break_rad` (right-hand rule about `right`), so for `break_rad >
///   0` its muzzle end tips down: `o' = H + (rel.x, rel.y cos b - rel.z sin b, rel.z cos b + rel.y
///   sin b)` with `rel = o - H`, `b = break_rad`, `up' = up cos b + forward sin b`, `forward' =
///   forward cos b - up sin b`, `right` unchanged. So the part moves rigidly: its distance to the
///   hinge line is the same for every `break_rad`, and `break_rad = 0` gives exactly the unbroken
///   pose. Non-`breaks` parts, the trigger box and the rail never move with `break_rad`.
///
///   When `weaponParts(type)` is empty the first part is exactly one `k_box` equal to `envelope`.
///
///   Then, with the last part chosen by `carrier`: when `weaponTriggerBox(type, carrier)` or
///   `weaponRail(type, carrier)` is engaged (never both), one more `k_box` part, the last: that
///   part posed like a non-spinning, non-folding part with roll 0, whatever `spin_rad`, `fold` and
///   `break_rad` (centre `envelope.center + right*o.x + up*o.y + forward*o.z` with `o =
///   weaponFrameVec(part.offset)`, the envelope's own `forward`/`right`/`up`, `half_extents =
///   weaponFrameVec(part.half_extents)`); it does not read `envelope.half_extents`. So a side-arm,
///   small or medium gun ends in its trigger box on a hand-held carrier (`k_side_arm`, `k_small`,
///   `k_medium`), and every gun (side arm through large, the railgun, the grapple launcher) ends in
///   its rail on a robot carrier (`k_arm`, `k_large`); `weaponPartPoses(box, k_grapple, 0, 0, 0,
///   k_arm)` is the launcher's envelope (`weaponParts(k_grapple)` is empty) plus its rail. The
///   same gun on two carriers differs at most in that last part. `count` is `max(1,
///   weaponParts(type).size()) + (either engaged ? 1 : 0)`, at most `k_weapon_part_max + 1`.
/// \pre `envelope`'s axes are unit and mutually orthogonal (as `weaponBoxPoses` yields).
/// \todo ISSUE 26-09-19-01 Fix held weapon and pose art defects
[[nodiscard]] inline WeaponPartPoses weaponPartPoses(WeaponBoxPose const& envelope,
                                                     weapon::WeaponType type, double spin_rad,
                                                     double fold, double break_rad,
                                                     weapon::WeaponCategoryType carrier) {
    WeaponPartPoses result;
    std::optional<WeaponPart> const trigger_box = weaponTriggerBox(type, carrier);
    std::optional<WeaponPart> const underside =
        trigger_box.has_value() ? trigger_box : weaponRail(type, carrier);
    auto const append_underside = [&] {
        if (!underside.has_value()) return;
        Vec3<Length> const o = weaponFrameVec(underside->offset);
        Vec3<Length> const center =
            envelope.center + envelope.right * o.x + envelope.up * o.y + envelope.forward * o.z;
        result.parts[result.count] =
            WeaponPartPose{WeaponPartShape::k_box,
                           WeaponBoxPose{center, envelope.forward, envelope.right, envelope.up,
                                         weaponFrameVec(underside->half_extents)}};
        ++result.count;
    };
    std::span<WeaponPart const> const parts = weaponParts(type);
    if (parts.empty()) {
        result.parts[0] = WeaponPartPose{WeaponPartShape::k_box, envelope};
        result.count = 1;
        append_underside();
        return result;
    }

    double const fold_angle = std::clamp(fold, 0.0, 1.0) * std::numbers::pi_v<double> / 2.0;
    double const cos_fold = std::cos(fold_angle);
    double const sin_fold = std::sin(fold_angle);
    std::size_t const n = std::min(parts.size(), k_weapon_part_max);
    for (std::size_t i = 0; i < n; ++i) {
        WeaponPart const& part = parts[i];
        double const roll_rad = static_cast<double>(part.roll.numerical_value_in(deg)) *
                                std::numbers::pi_v<double> / 180.0;
        double const roll = roll_rad + (part.spins ? spin_rad : 0.0);
        double const cos_roll = std::cos(roll);
        double const sin_roll = std::sin(roll);
        auto const rolled = [&](Vec3<double> const& v) {
            return Vec3<double>{v.x * cos_roll - v.y * sin_roll, v.x * sin_roll + v.y * cos_roll,
                                v.z};
        };
        auto const to_world = [&](Vec3<double> const& v) {
            return envelope.right * v.x + envelope.up * v.y + envelope.forward * v.z;
        };
        Vec3<Length> const spin_axis = weaponFrameVec(part.spin_axis_offset);
        Vec3<Length> offset = weaponFrameVec(part.offset);
        Vec3<double> local_right{1.0, 0.0, 0.0};
        Vec3<double> local_up{0.0, 1.0, 0.0};
        Vec3<double> local_forward{0.0, 0.0, 1.0};
        Vec3<Length> half_extents = weaponFrameVec(part.half_extents);
        if (part.breaks) {
            double const cos_break = std::cos(break_rad);
            double const sin_break = std::sin(break_rad);
            Vec3<Length> const hinge{0.0 * mm, -envelope.half_extents.y, -envelope.half_extents.z};
            Vec3<Length> const rel = offset - hinge;
            offset = hinge + Vec3<Length>{rel.x, (rel.y * cos_break) - (rel.z * sin_break),
                                          (rel.z * cos_break) + (rel.y * sin_break)};
            local_up = Vec3<double>{0.0, cos_break, sin_break};
            local_forward = Vec3<double>{0.0, -sin_break, cos_break};
        }
        if (part.folds) {
            double const side = offset.x < 0.0 * mm ? -1.0 : 1.0;
            Length const span = half_extents.x;
            local_right = Vec3<double>{side * cos_fold, 0.0, -sin_fold};
            local_forward = Vec3<double>{side * sin_fold, 0.0, cos_fold};
            Vec3<Length> const hinge{0.0 * mm, offset.y, offset.z};
            offset = hinge + local_right * span;
            half_extents = Vec3<Length>{span, half_extents.y, half_extents.z};
        }
        Vec3<Length> const rel = offset - spin_axis;
        Length const rx = rel.x * cos_roll - rel.y * sin_roll;
        Length const ry = rel.x * sin_roll + rel.y * cos_roll;
        Vec3<Length> const local_offset = spin_axis + Vec3<Length>{rx, ry, rel.z};

        Vec3<Length> const center = envelope.center + envelope.right * local_offset.x +
                                    envelope.up * local_offset.y +
                                    envelope.forward * local_offset.z;
        Vec3<double> const forward = to_world(rolled(local_forward));
        Vec3<double> const right = to_world(rolled(local_right));
        Vec3<double> const up = to_world(rolled(local_up));
        result.parts[i] =
            WeaponPartPose{part.shape, WeaponBoxPose{center, forward, right, up, half_extents},
                           MilliMeterF64{part.corner_radius}};
    }
    result.count = n;
    append_underside();
    return result;
}

/// \brief The shotgun's break angle in radians for `slot` at `now`: when `slot` is
///   `state.live.slots.current` and `reloadMotion(state, now)` is `k_shotgun_break` with progress
///   `p`, `k_shotgun_break_deg * s(p)` (in radians) with `s = p / 0.25` on `[0, 0.25)`, `1` on
///   `[0.25, 0.75)` and `(1 - p) / 0.25` on `[0.75, 1]` (the barrels tip down over the first
///   quarter, stay open, close over the last); 0 otherwise (another slot, another weapon, no break
///   running, a switch in progress). In `[0, k_shotgun_break_deg]`; 0 at `p = 0` and `p = 1`. Pure.
/// \pre `slot < k_inventory_slot_count`; `state.live.slots.current < k_inventory_slot_count`; `now
///   >= *state.live.slots.switched_at` when set.
[[nodiscard]] inline double shotgunBreakRad(PlayerState const& state, InventorySlot slot,
                                            TickPoint now) {
    if (static_cast<std::size_t>(slot) != state.live.slots.current) return 0.0;
    std::optional<ReloadMotion> const motion = reloadMotion(state, now);
    if (!motion.has_value() || motion->kind != ReloadKind::k_shotgun_break) return 0.0;
    return detail::shotgunBreakShare(motion->progress) * detail::shotgunBreakMaxRad();
}

/// \brief The loose pistol magazine to draw at `now`, in world space, while `reloadMotion(state,
///   now)` is `k_pistol_magazine` with progress `p < k_pistol_magazine_seated_from` (0.8);
///   `nullopt` otherwise (no pistol reload, a switch in progress, `p >= 0.8`: seated, part of the
///   gun). Placeholder (the draft lets the magazine appear out of thin air and vanish into the
///   grip), placed so it is never hidden inside a hand: it rides just ahead of the left fist, and
///   when it slides out of the grip it goes below the right hand closed on that grip.
///   With `G = heldWeaponPose(state, aim)`, `L = humanArmPoses(state, aim, now, motion).left`, `R`
///   the suit's `upper_arm_length + forearm_length`, `e = |k_pistol_magazine_half_extents|` (the
///   box's half diagonal), `(a, b, c) = suitHand(suit).palm_half`, `t` the hand's digit half
///   thickness, `grip_span = suitHand(suit).grip_span`, `S = triggerGripPoint(G, k_pistol)` and `O
///   = detail::pistolMagazineCenter(G, 0.2)` (the out point):
///   - for `p < 0.2`: when `|O - L.shoulder| <= R`, `S - G.up * (D * p / 0.2)` with `D =
///     max(k_pistol_magazine_out_mm, 2 * grip_span - k_weapon_trigger_half_extents.up + e)`
///     (sliding out of the grip to a point whose box is wholly below `2 * grip_span` under the
///     gun's bottom face, where the right hand gripping the pistol no longer reaches); otherwise
///     `nullopt` (the magazine appears in the hand at 0.2);
///   - for `0.2 <= p < 0.8`: `palmCenter(suit, L) + L.hand_forward * (b + t + e)` (just ahead of
///     the closed left hand; the hand holds `k_reload` on the target where reachable, else
///     at the arm's reach toward it, and the magazine vanishes into the grip at 0.8).
///   Promise: while it rides in the left hand (`0.2 <= p < 0.8`) no point of the magazine box
///   lies strictly inside a box of the left hand (`humanHandPoses`): the hand is `k_fist` (the
///   reload's hold, or a melee swing's), whose every point lies at or behind `b + t` along
///   `hand_forward` from the palm centre, and every point of the magazine lies at or ahead of it.
///   Axes `G`'s `forward`/`right`/`up`, `half_extents =
///   weaponFrameVec(k_pistol_magazine_half_extents)`. Pure.
/// \pre `aim.frame` unit; `state.live.slots.current < k_inventory_slot_count`;
///   `state.spawn.suit_type` valid; `now >= *state.live.slots.switched_at` when set; every field
///   of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. The magazine rides on the held gun (`G`, unchanged by `motion`)
///   or in the left hand of `humanArmPoses` with `motion` and `presentation`.
[[nodiscard]] inline std::optional<WeaponBoxPose> pistolMagazinePose(
    PlayerState const& state, WeaponAim const& aim, TickPoint now, BodyMotion const& motion = {},
    AgentPresentation const& presentation = {}) {
    std::optional<ReloadMotion> const reload = reloadMotion(state, now);
    if (!reload.has_value() || reload->kind != ReloadKind::k_pistol_magazine) return std::nullopt;
    double const p = reload->progress;
    if (p >= k_pistol_magazine_seated_from) return std::nullopt;
    WeaponBoxPose const held = heldWeaponPose(state, aim);
    HumanArmPose const left = humanArmPoses(state, aim, now, motion, presentation).left;
    HandGeometry const& hand = suitHand(state.spawn.suit_type);
    Vec3<Length> const half_extents = weaponFrameVec(k_pistol_magazine_half_extents);
    Length const half_diagonal = magnitude(half_extents);
    Vec3<Length> center{};
    if (p < k_reload_hand_in) {
        BodyProportions const& body = suitGeometry(state.spawn.suit_type).body_proportions;
        Length const reach = MilliMeterF64{body.upper_arm_length + body.forearm_length};
        Vec3<Length> const out = *detail::pistolMagazineCenter(held, k_reload_hand_in);
        if (magnitude(out - left.shoulder) > reach) return std::nullopt;
        Length const travel = std::max<Length>(
            k_pistol_magazine_out_mm,
            MilliMeterF64{(2 * hand.grip_span) - k_weapon_trigger_half_extents.up} + half_diagonal);
        center = triggerGripPoint(held, weapon::WeaponType::k_pistol) -
                 held.up * (travel * (p / k_reload_hand_in));
    } else {
        Length const ahead = MilliMeterF64{
            hand.palm_half.forward + hand.digits[toUnderlying(Digit::k_index)].half_thickness};
        center =
            palmCenter(state.spawn.suit_type, left) + left.hand_forward * (ahead + half_diagonal);
    }
    return WeaponBoxPose{center, held.forward, held.right, held.up, half_extents};
}

/// \brief Barrel spin angle in radians for the weapon in `slot`, in [0, 2*pi).
/// \detail 0 unless the weapon `w` is a chaingun (`chaingunBarrelCount(w) > 0`), `slot` is
///   `state.live.slots.current` and `state.live.slots.spin_ns > 0`. Then, with `S =
///   weaponSpinup(w)`, `s = spin_ns`, `period = chaingunBarrelCount(w) *
///   toNanos(weapon::describe(w).cooldown)` (one barrel step per shot at full spin) and `omega =
///   2*pi / period`:
///   - `s >= S` and `presentation.spin_rising`: `2*pi * ((toNanos(now) mod period) / period)`
///     (full spin);
///   - `spin_rising`, `s < S`: `omega * s^2 / (2 S)` reduced mod 2*pi (accelerating from rest);
///   - not `spin_rising`: `-omega * s^2 / (2 S)` reduced mod 2*pi into [0, 2*pi) (decelerating
///     to rest, still turning the same way).
///   So the angle is 0 at `s = 0` on both branches (continuous with rest); while rising, the angle
///   advanced per tick grows with `s`, while falling it shrinks. The phase may jump on the tick
///   full spin is reached and on the tick the fire level drops (one frame). Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] inline double chaingunSpinAngle(PlayerState const& state,
                                              AgentPresentation const& presentation,
                                              InventorySlot slot, TickPoint now) {
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    int const barrels = chaingunBarrelCount(weapon);
    if (barrels <= 0) return 0.0;
    if (state.live.slots.current != static_cast<std::uint8_t>(slot)) return 0.0;
    if (state.live.slots.spin_ns <= 0 * ns) return 0.0;

    std::int64_t const period_ns = barrels * toNanos(weapon::describe(weapon).cooldown);
    if (period_ns <= 0) return 0.0;
    double constexpr k_full_turn = 2.0 * std::numbers::pi_v<double>;
    std::int64_t const spinup_ns = toNanos(weaponSpinup(weapon));
    std::int64_t const spin_ns = toNanos(state.live.slots.spin_ns);
    if (presentation.spin_rising && spin_ns >= spinup_ns) {
        std::int64_t const t_ns = toNanos(now);
        std::int64_t const wrapped = ((t_ns % period_ns) + period_ns) % period_ns;
        return k_full_turn * (static_cast<double>(wrapped) / static_cast<double>(period_ns));
    }
    double const omega = k_full_turn / static_cast<double>(period_ns);
    double const s = static_cast<double>(spin_ns);
    double const travelled = omega * s * s / (2.0 * static_cast<double>(spinup_ns));
    double const signed_angle = presentation.spin_rising ? travelled : -travelled;
    double const reduced = std::fmod(signed_angle, k_full_turn);
    double const angle = reduced < 0.0 ? reduced + k_full_turn : reduced;
    return angle >= k_full_turn ? 0.0 : angle;
}

/// \brief Crossbow spin angle in radians for the weapon in `slot` (Design "Spin"):
///   0 for a non-crossbow weapon (`crossbowLimbCount(w) <= 0`) or a full magazine (`fired == 0`
///   below). Otherwise, with `step = 2*pi / limbs` and `fired = magazineRounds(spec.type) -
///   state.live.slots.magazine_rounds[slot]`: while
///   `state.live.slots.magazine_reload_remaining[slot] > 0` the angle is frozen at `step * fired`
///   (the crossbow rearms in place); otherwise it is `step * (fired - 1 + progress)` with `progress
///   = spec.cooldown > 0 ? clamp(1 - state.live.slots.cooldown_remaining[slot] / spec.cooldown, 0,
///   1) : 1` -- one step advances smoothly over each burst interval. `progress` is clamped because
///   a weapon switch may leave the slot's cooldown above `spec.cooldown` (state/agent.hpp
///   `AgentSlots::cooldown_remaining`), so the angle never runs backward. Wrapped to [0, 2*pi).
///   Positive is counter-clockwise looking along `forward` (right-hand rotation about `forward`),
///   matching `weaponPartPoses`' own `roll` convention. Pure.
/// \pre `slot < k_inventory_slot_count`.
/// \todo ISSUE 26-09-16-03 Impaler model reads poorly (limb spin, silhouette)
[[nodiscard]] inline double crossbowSpinAngle(PlayerState const& state, InventorySlot slot) {
    std::size_t const i = static_cast<std::size_t>(slot);
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[i];
    int const limbs = crossbowLimbCount(weapon);
    if (limbs <= 0) return 0.0;

    weapon::WeaponDescription const& spec = weapon::describe(weapon);
    double const step = 2.0 * std::numbers::pi_v<double> / static_cast<double>(limbs);
    std::uint8_t const fired =
        static_cast<std::uint8_t>(magazineRounds(spec.type) - state.live.slots.magazine_rounds[i]);
    if (fired == 0) return 0.0;

    double angle;
    if (state.live.slots.magazine_reload_remaining[i] > 0 * ns) {
        angle = step * static_cast<double>(fired);
    } else {
        std::int64_t const cooldown_ns = toNanos(spec.cooldown);
        std::int64_t const remaining_ns = toNanos(state.live.slots.cooldown_remaining[i]);
        double const progress = cooldown_ns > 0
                                    ? std::clamp(1.0 - static_cast<double>(remaining_ns) /
                                                           static_cast<double>(cooldown_ns),
                                                 0.0, 1.0)
                                    : 1.0;
        angle = step * (static_cast<double>(fired) - 1.0 + progress);
    }
    double const two_pi = 2.0 * std::numbers::pi_v<double>;
    double const wrapped = std::fmod(angle, two_pi);
    return wrapped < 0.0 ? wrapped + two_pi : wrapped;
}

/// \brief How open the weapon in `slot` is drawn at `now`, in [0, 1] (0 folded, 1 open).
/// \detail With `t = slotSwitchProgress(state, now)`, `t_out = slotStowProgress(state,
///   presentation, now)` and "tube-stowed" meaning `tubeSlotOf(state, slot)` is engaged (a small-
///   or medium-carrier gun, animation/tube_switch.hpp; it travels folded on its tube legs and opens
///   on the right hand's way to the aim): the current slot `t * reloadOpen`, or for a tube-stowed
///   slot 0 while `t < k_tube_in_end` and `((t - k_tube_in_end) / (1 - k_tube_in_end)) *
///   reloadOpen` after; the just-left previous slot (`presentation.previous_slot`, when it differs
///   from `current`, `t_out < 1`) `1 - t_out`, or for a tube-stowed slot `1 - t_out /
///   k_take_over_end` while `t_out < k_take_over_end` (it folds as the right hand passes it to the
///   left) and 0 after; any other slot 0. `reloadOpen` is 1 unless
///   `magazine_reload_remaining[slot] > 0` and `R = magazineReload(weapon) > 0`; then with `e = R -
///   remaining` and `k = k_fold_reload_fraction`: `1 - e/(kR)` for `e < kR`, 0 for `kR <= e <=
///   (1-k)R`, `(e - (1-k)R)/(kR)` above, clamped to [0, 1]. So a reloading slot that is not current
///   is 0 like any resting slot. Defined for every weapon, `k_none` included; only folding parts
///   show it. Pure.
/// \pre `slot < k_inventory_slot_count`; `now >= *state.live.slots.switched_at` when set.
[[nodiscard]] inline double weaponOpenFraction(PlayerState const& state,
                                               AgentPresentation const& presentation, TickPoint now,
                                               InventorySlot slot) {
    auto const i = static_cast<std::size_t>(slot);
    double const t = slotSwitchProgress(state, now);
    double const t_out = slotStowProgress(state, presentation, now);
    bool const tube_stowed = tubeSlotOf(state, slot).has_value();
    if (i == state.live.slots.current) {
        double reload_open = 1.0;
        std::int64_t const total_ns = toNanos(magazineReload(state.spawn.loadout.weapons[i]));
        std::int64_t const remaining_ns = toNanos(state.live.slots.magazine_reload_remaining[i]);
        if (remaining_ns > 0 && total_ns > 0) {
            double const total = static_cast<double>(total_ns);
            double const elapsed = total - static_cast<double>(remaining_ns);
            double const edge = k_fold_reload_fraction * total;
            if (elapsed < edge) {
                reload_open = 1.0 - (elapsed / edge);
            } else if (elapsed <= total - edge) {
                reload_open = 0.0;
            } else {
                reload_open = (elapsed - (total - edge)) / edge;
            }
            reload_open = std::clamp(reload_open, 0.0, 1.0);
        }
        if (!tube_stowed) return t * reload_open;
        return t < k_tube_in_end ? 0.0
                                 : ((t - k_tube_in_end) / (1.0 - k_tube_in_end)) * reload_open;
    }
    if (presentation.previous_slot != state.live.slots.current && i == presentation.previous_slot &&
        t_out < 1.0) {
        if (!tube_stowed) return 1.0 - t_out;
        return t_out < k_take_over_end ? 1.0 - (t_out / k_take_over_end) : 0.0;
    }
    return 0.0;
}

/// \brief The gap between the strapped sword box and the forearm's radius at the elbow
///   grown by the full inflation (`forearm_radius.start + inflation`, the forearm capsule's widest
///   end; a clearance envelope at or outside the drawn forearm, which grows by half of it).
inline constexpr MilliMeterF64 k_forearm_rest_gap_mm = 5.0 * mm;

namespace detail {

/// \brief The melee rest of `idleWeaponPose` on the left arm `arm` for the heading `heading`, a
///   weapon of half extents `half_extents` and body proportions `proportions`: exactly the box
///   `idleWeaponPose` documents with `S`, `E`, `W` the arm's shoulder, elbow and wrist. Pure.
/// \pre `arm`'s segments non-degenerate.
[[nodiscard]] inline WeaponBoxPose forearmRestPose(HumanArmPose const& arm,
                                                   HeadingBasis const& heading,
                                                   Vec3<Length> const& half_extents,
                                                   BodyProportions const& proportions) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    double const side = -1.0;
    Vec3<double> const axis = normalized(arm.wrist - arm.elbow);
    Vec3<double> const upper = normalized(arm.shoulder - arm.elbow);
    Vec3<double> const outward = heading.right * side;
    Vec3<double> const outward_across = outward - axis * dot(outward, axis);
    double const droop = magnitude(outward_across) < 1e-6
                             ? 0.0
                             : std::max(0.0, -dot(normalized(outward_across), world_up));
    Vec3<double> const away = outward + heading.horizontal * droop;
    Vec3<double> const across = away - axis * dot(away, axis);
    Vec3<double> n = magnitude(across) < 1e-6 ? world_up : normalized(across);
    Vec3<double> const bend_normal = cross(axis, upper);
    if (dot(n, upper) > 0.0 && magnitude(bend_normal) >= 1e-6) {
        n = normalized(bend_normal);
        if (dot(n, outward) < 0.0) n = n * -1.0;
    }
    Vec3<double> const forward = axis * -1.0;
    Vec3<double> const right = n * side;
    Vec3<double> const up = cross(right, forward);
    Length const offset = MilliMeterF64{proportions.forearm_radius.start + proportions.inflation} +
                          half_extents.x + k_forearm_rest_gap_mm;
    Vec3<Length> const along_forearm = arm.wrist + forward * half_extents.z;
    Vec3<Length> const center = along_forearm + n * offset;
    return WeaponBoxPose{center, forward, right, up, half_extents};
}

}  // namespace detail

/// \brief The resting box of the weapon in `slot`, by the carrier that holds it (`c =
///   carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot)`): `k_side_arm` on the
///   right forearm armour's ridge, its muzzle at the armour's front edge pointing toward the hand
///   (`sidearmRestBox(suit, weapon, forearmBone(T, A.right, k_right))` with `T =
///   torsoSkeletonPose(state, aim.frame, motion)` and `A = humanArmPoses(state, aim, now, motion,
///   presentation)`: carried by the posed right forearm bone, never turned by the wrist),
///   `k_melee` along the outside of the left forearm, `k_small`/`k_medium` on their tube stow
///   (`tubeStowPose(state, aim, slot, motion)`, animation/tube_switch.hpp: lying across the
///   pack, barrel left, grip back, the small gun on the lower pack, the medium gun on the upper
///   pack), `k_large` hanging muzzle up from the large arm's claws
///   (`armReadyPose(state, aim, -1, weapon, 0, motion).gun`, the ready path's hang end: exactly
///   `hangingWeaponPose(state, aim.frame, -1, weapon, motion)`, the claw anchor on the hanging
///   arm's effector; the slot's weapon, medium guns included). Any other class
///   (`k_arm`, `k_none`, `k_count`: only on a loadout `capacityHolds` rejects) rests on the small
///   slot's stow key (`tubeKeyPose` of `*tubeStowKey(suit, k_small, weapon)`).
///   `half_extents` are `weaponFoldedHalfExtents` of the slot's weapon (the folded impaler, the 200
///   mm strapped melee weapon, every other weapon its `weaponBoxHalfExtents`), and every placement
///   below reads them.
/// \pre `aim.frame` unit; `slot` is `k_melee` or `k_weapon_1..4` and occupied (the arm-slot weapon
///   rests in the utility arm, `armWeaponBoxPose`); `state.live.slots.current <
///   k_inventory_slot_count`; every field of `motion` finite.
/// \detail With `h = detail::headingBasis(aim.frame)` (world-referenced: the forearm rests'
///   outward rule reads the heading, not the chest) and `(x, y, z)` the weapon's half extents:
///   Forearm (the melee weapon, left arm, `s = -1`) with shoulder
///   `S`, elbow `E`, wrist `W` of that arm of `humanArmPoses(state, aim, now, motion)`, forearm
///   axis `a = unit(W - E)` and upper-arm axis `u = unit(S - E)`: with `m` = `s*h.right` minus
///   its `a` component, normalised, and `d = max(0, -m.z)` (how far `m` points down; 0 when `m`
///   is shorter than 1e-6), `n` = `o = s*h.right + h.horizontal*d` minus its `a` component,
///   normalised (world up if shorter than 1e-6). So `n = m` while `m` is level or points up (a
///   forearm pointing forward: outward), and `n` turns forward as `m` turns down (a forearm lying
///   across the belly, where `m` alone hung the box straight down into the hip joint); if
///   `dot(n, u) > 0` (the outward normal leans toward the upper arm) and `|cross(a, u)| >= 1e-6`,
///   `n` is replaced by `normalize(cross(a, u))`, negated when its dot with `s*h.right`
///   is negative (the elbow's bend-plane normal on the arm's outer side). So `dot(n, u) <= 0`
///   always. `forward = -a` (the blade points back along the forearm, its tip past the elbow, so
///   the strapped sword stays out of the chest, the face and the first-person view), `right = s*n`,
///   `up = cross(right, forward)`, `center = C + n*(r_f + x + k_forearm_rest_gap_mm)` (`r_f =
///   forearm_radius.start + inflation` of the suit's body proportions) with `C = W + forward*z`
///   (its hilt, the rear face, level with the wrist, so the blade runs from the wrist back past the
///   elbow and never reaches forward past the hand toward the other arm): the box's inner face is 5
///   mm beyond `r_f` from the forearm's axis along `n`, and because `dot(n, u) <= 0` every point of
///   the upper arm's axis lies on the far side of the forearm axis along `n`, so the box clears the
///   own upper arm and elbow.
///
///   Motion. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. For a settled state (no switch in progress) the small, medium and large rests are `C`
///   of their zero-motion boxes (centre and axes), `C` the rigid map that takes the rest chest
///   frame onto the posed one; the melee rest follows the left forearm and the side-arm rest the
///   right hand of `humanArmPoses` with `motion`.
///
///   Clearance contract of the melee rest: at view pitches
///   -45..+45 deg the melee rest box has no point strictly inside any part of
///   `posedBodyPartPoses(state, aim, now)` except its own forearm, elbow and hand, and
///   except every part that the own posed forearm capsule itself enters at that pose; the own upper
///   arm is not excluded. The small, medium and large rests depend on `aim.frame` only through its
///   heading; the melee and side-arm rests follow the posed arm (a switch that moves the arm moves
///   them). The side-arm rest promises no clearance. `presentation` is passed to `humanArmPoses`
///   for the melee and side-arm rests (default: an agent that never switched).
/// \todo ISSUE 26-09-16-02 Fix stowed/drawn weapon placement and trigger boxes
[[nodiscard]] inline WeaponBoxPose idleWeaponPose(PlayerState const& state, WeaponAim const& aim,
                                                  TickPoint now, InventorySlot slot,
                                                  BodyMotion const& motion = {},
                                                  AgentPresentation const& presentation = {}) {
    using Category = weapon::WeaponCategoryType;
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    Vec3<Length> const half_extents = weaponFrameVec(weaponFoldedHalfExtents(weapon));
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    SuitGeometry const& geometry = suitGeometry(state.spawn.suit_type);
    Category const carrier = carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot);

    switch (carrier) {
        case Category::k_side_arm:
            return sidearmRestBox(
                state.spawn.suit_type, weapon,
                forearmBone(torsoSkeletonPose(state, aim.frame, motion),
                            humanArmPoses(state, aim, now, motion, presentation).right,
                            BodySide::k_right));
        case Category::k_melee:
            return detail::forearmRestPose(
                humanArmPoses(state, aim, now, motion, presentation).left, heading, half_extents,
                geometry.body_proportions);
        case Category::k_large:
            return armReadyPose(state, aim, -1.0, weapon, 0.0, motion).gun;
        case Category::k_small:
        case Category::k_medium:
        case Category::k_arm:
        case Category::k_none:
        case Category::k_count:
            break;
    }
    if (carrier == Category::k_small || carrier == Category::k_medium) {
        return tubeStowPose(state, aim, slot, motion);
    }
    return tubeKeyPose(state, aim, slot,
                       *tubeStowKey(state.spawn.suit_type, StowSlot::k_small,
                                    state.spawn.loadout.weapons[static_cast<std::size_t>(slot)]),
                       motion);
}

/// \brief The slot of `state`'s side arm: the first numbered slot (`k_weapon_1` to `k_weapon_4`)
///   that is occupied and carried by the side-arm carrier (`carrierClass` `k_side_arm`); nullopt
///   when there is none. Pure.
[[nodiscard]] inline std::optional<InventorySlot> sidearmSlot(PlayerState const& state) {
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] ==
            weapon::WeaponType::k_none) {
            continue;
        }
        if (carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot) ==
            weapon::WeaponCategoryType::k_side_arm) {
            return slot;
        }
    }
    return std::nullopt;
}

/// \brief The hand share of `state`'s side arm (`sidearmSlot`): `nullopt` without one; that slot
///   current with `t = slotSwitchProgress(state, now) < 1` -> `sidearmDrawHandShare(t)`; current
///   and settled -> 1; the just-left previous slot (`presentation.previous_slot`, differing from
///   the current slot) with `t_out = slotStowProgress(state, presentation, now) < 1` ->
///   `sidearmPutAwayHandShare(t_out)`; otherwise 0. Pure.
/// \pre as `weaponBoxPoses`.
[[nodiscard]] inline std::optional<double> sidearmHandShare(PlayerState const& state,
                                                            AgentPresentation const& presentation,
                                                            TickPoint now) {
    std::optional<InventorySlot> const slot = sidearmSlot(state);
    if (!slot.has_value()) return std::nullopt;
    auto const i = static_cast<std::size_t>(*slot);
    if (i == state.live.slots.current) {
        double const t = slotSwitchProgress(state, now);
        return t < 1.0 ? sidearmDrawHandShare(t) : 1.0;
    }
    double const t_out = slotStowProgress(state, presentation, now);
    if (i == presentation.previous_slot && presentation.previous_slot != state.live.slots.current &&
        t_out < 1.0) {
        return sidearmPutAwayHandShare(t_out);
    }
    return 0.0;
}

/// \brief The side arm on the drawn right arm: `nullopt` without a side arm; else
///   `sidearmSnapPose(suit, w, forearmBone(T, A.right, k_right), A.right, *sidearmHandShare(state,
///   presentation, now))` with `w` the weapon in `sidearmSlot(state)`, `T =
///   torsoSkeletonPose(state, aim.frame, motion)`, `A = humanArmPoses(state, aim, now, motion,
///   presentation)`. Pure.
/// \pre as `weaponBoxPoses`.
[[nodiscard]] inline std::optional<SidearmSnapPose> sidearmSnapPoseOf(
    PlayerState const& state, WeaponAim const& aim, TickPoint now, BodyMotion const& motion = {},
    AgentPresentation const& presentation = {}) {
    std::optional<double> const share = sidearmHandShare(state, presentation, now);
    if (!share.has_value()) return std::nullopt;
    HumanArmPose const right = humanArmPoses(state, aim, now, motion, presentation).right;
    return sidearmSnapPose(
        state.spawn.suit_type,
        state.spawn.loadout.weapons[static_cast<std::size_t>(*sidearmSlot(state))],
        forearmBone(torsoSkeletonPose(state, aim.frame, motion), right, BodySide::k_right), right,
        *share);
}

/// \brief The sword at swing `progress` in [0, 1] at full length: from the left hand to the
///   reach tip (the swept arc the melee trail draws).
/// \pre `progress` in [0, 1].
/// \detail `tip = pivot + meleeSwingDirection(swing_yaw, swing_pitch, h - 2*h*progress) *
///   meleeOf(w).range` (pivot and `h` as before: `eyePoint - (0, 0,
///   k_melee_pivot_below_eye_mm)`, the half angle of `meleeOf(w).half_angle_cos`; left end at 0,
///   right end at 1); `rear = meleeHandPoint(state, progress)`; `forward = unit(tip - rear)`;
///   `center = (tip + rear)/2`; `half_extents = (x, y, |tip - rear|/2)` with x/y from
///   `weaponBoxHalfExtents` of the melee slot's occupant (the shock lance
///   shares the blade's own box); `up` = `meleeSwingNormal(swing_yaw, swing_pitch)` minus its
///   `forward` component, normalised (if shorter than 1e-6: `detail::aimBasis(forward).up`);
///   `right = cross(forward, up)`. The tip is on the sim's `resolveMeleeHits` range for every
///   progress.
[[nodiscard]] inline WeaponBoxPose meleeBladeReachPose(PlayerState const& state, double progress) {
    weapon::WeaponType const melee_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(melee_weapon);
    double const swing_yaw = yawFromQuantum(state.live.melee.swing_yaw);
    double const swing_pitch = pitchFromQuantum(state.live.melee.swing_pitch);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    double const sweep = half_angle - 2.0 * half_angle * progress;

    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    Vec3<Length> const tip =
        pivot + meleeSwingDirection(swing_yaw, swing_pitch, sweep) * spec.range;
    Vec3<Length> const rear = meleeHandPoint(state, progress);
    Vec3<double> const forward = normalized(tip - rear);
    Vec3<double> const swing_normal = meleeSwingNormal(swing_yaw, swing_pitch);
    Vec3<double> const normal_across = swing_normal - forward * dot(swing_normal, forward);
    Vec3<double> const up =
        magnitude(normal_across) < 1e-6 ? detail::aimBasis(forward).up : normalized(normal_across);
    Vec3<double> const right = cross(forward, up);

    Vec3<Length> const silhouette = weaponFrameVec(weaponBoxHalfExtents(melee_weapon));
    Vec3<Length> const half_extents{silhouette.x, silhouette.y, magnitude(tip - rear) * 0.5};
    Vec3<Length> const center = rear + (tip - rear) * 0.5;
    return WeaponBoxPose{center, forward, right, up, half_extents};
}

/// \brief The drawn sword at swing `progress` in [0, 1]: `meleeBladeReachPose(state, progress)`
///   extending out of its strap over the first `k_melee_extend_fraction` of the swing.
/// \pre `progress` in [0, 1].
/// \detail With `P = meleeBladeReachPose(state, progress)`, `rear = P.center - P.forward *
///   P.half_extents.z` (the left hand, `meleeHandPoint`) and `full = 2 * P.half_extents.z`: the
///   blade length is `l = lerp(k_melee_folded_length, full, min(1, progress /
///   k_melee_extend_fraction))`, `center = rear + P.forward * l/2`, `half_extents.z = l/2`;
///   `forward`, `right`, `up`, `half_extents.x`/`.y` are `P`'s. So at progress 0 the blade is
///   `k_melee_folded_length` long from the hand, its length is non-decreasing in progress while
///   `full` is, and at `progress >= k_melee_extend_fraction` the result is exactly `P` (tip on the
///   sim's `resolveMeleeHits` range).
/// \todo ISSUE 26-09-30-10 Movable body rig: measure from posed body, tests
[[nodiscard]] inline WeaponBoxPose meleeBladePose(PlayerState const& state, double progress) {
    WeaponBoxPose pose = meleeBladeReachPose(state, progress);
    double const extension = std::min(1.0, progress / k_melee_extend_fraction);
    if (extension >= 1.0) return pose;
    Length const full = pose.half_extents.z * 2.0;
    Vec3<Length> const rear = pose.center - pose.forward * pose.half_extents.z;
    Length const folded = MilliMeterF64{k_melee_folded_length};
    Length const blade = folded + (full - folded) * extension;
    pose.center = rear + pose.forward * (blade * 0.5);
    pose.half_extents.z = blade * 0.5;
    return pose;
}

/// \brief Every box to draw for `state` this frame, indexed by `InventorySlot`; `nullopt` for a
///   slot holding `k_none` and, always, for `InventorySlot::k_arm` (the
///   arm-slot weapon's box is `arm_pose.hpp`'s `armWeaponBoxPose`, hand-attached rather than
///   mount-based -- callers draw it separately, the same way they draw the arm itself).
/// \detail Per other occupied slot, with every idle pose `idleWeaponPose(state, aim, now, slot,
///   motion)`, `t = slotSwitchProgress(state, now)` (the current slot's draw) and `t_out =
///   slotStowProgress(state, presentation, now)` (the just-left previous slot's put-away: over
///   `k_robot_arm_draw_duration` for the large carrier's slot, over the suit's
///   `slot_switch_duration` otherwise): the melee slot -> `meleeBladePose` while
///   `meleeSwingProgress` is below 1, else its idle pose; the current slot -> exactly
///   `heldWeaponPose(state, aim)` once `t
///   >= 1` (the settled gun in the hands, every carrier), before that `blendWeaponPose(idle,
///   heldWeaponPose(state, aim), t)`; `presentation.previous_slot` (when it differs from
///   `slots.current`, is
///   occupied and `t_out < 1`) -> `blendWeaponPose(firingWeaponPose(state, aim, previous), idle,
///   t_out)`; every other slot -> its idle pose. A slot of the large carrier (`carrierClass`
///   `k_large`) instead follows the large arm's ready path:
///   `armReadyPose(state, aim, -1, w, tau, motion).gun` (arm_ready_pose.hpp, `w` the slot's weapon)
///   with `tau = t` as the current slot (exactly `heldWeaponPose(state, aim)` from `t = 1`), `tau
///   = 1 - t_out` as the just-left previous slot (`t_out < 1`) and `tau = 0` (its idle pose, the
///   hang) otherwise; the path's clearance is promised as `armReadyViolationAsserted` states; see
///   `armReadyViolations` of animation/arm_layout.hpp. The side-arm carrier's slot (`carrierClass`
///   `k_side_arm`) instead rides its link: as the current slot `sidearmSnapPoseOf(state, aim, now,
///   motion, presentation)->gun` while `t < 1` (the gun's arc about the pin into the hand) and
///   exactly `heldWeaponPose(state, aim)` from `t = 1`; as the just-left previous slot (`t_out <
///   1`) `sidearmSnapPoseOf(...)->gun` (the arc back onto the forearm); otherwise its idle pose
///   (the rest on the right forearm armour). A tube-stowed slot (`tubeSlotOf(state,
///   slot)` engaged: a `k_small` or `k_medium` carrier; the same rule for both) runs its tube
///   switch path instead (`tubeSwitchPoses(state, aim, now, motion, presentation)`,
///   animation/tube_switch.hpp): as the current slot its `incoming` box while that is engaged (`t <
///   1`), exactly `heldWeaponPose(state, aim)` from `t = 1`; as the just-left previous slot its
///   `outgoing` box while that is engaged (its put-away share `tubeOutgoingProgress < 1`, the
///   suit's `slot_switch_duration`), its idle pose (the stow) after. When the two durations are
///   equal (every switch except one to the side-arm carrier, from a hand-held slot to a
///   robot-carried one, or from the large slot to a hand-held one) `t == t_out`. Colour is the
///   caller's
///   (`weaponColor(state.spawn.loadout.weapons[i])`). Pure; both renderers draw exactly this set
///   (plus their own separate `armWeaponBoxPose` draw).
/// \pre `aim.frame` is a unit vector; `state.live.slots.current`, `presentation.previous_slot` <
///   `k_inventory_slot_count`; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. The held and firing poses and the melee blade are world-referenced and unchanged by
///   `motion`; each end of a switch blend is computed in its own frame and the blend is unchanged.
///   `presentation`: the agent's presentation (kinematics/presentation_fold.hpp); only its
///   `previous_slot` (the outgoing slot of a swap) is read, through the swap rules above. The
///   default is the presentation of an agent that never switched (`previous_slot` 0).
///   For a settled state (no switch in progress) the box of every tube-stowed or large-carried
///   slot that is not the current slot is `C` of its zero-motion box (centre and axes), `C` the
///   rigid map that takes the rest chest frame onto the posed one; the current slot's settled box
///   (a numbered slot, `t >= 1`) is `heldWeaponPose(state, aim)` exactly and so independent of
///   `motion`.
[[nodiscard]] inline std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count>
weaponBoxPoses(PlayerState const& state, WeaponAim const& aim, TickPoint now,
               BodyMotion const& motion = {}, AgentPresentation const& presentation = {}) {
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> result{};
    double const progress = slotSwitchProgress(state, now);
    double const stow_progress = slotStowProgress(state, presentation, now);
    std::optional<double> const swing = meleeSwingProgress(state);

    TubeSwitchPoses const tube = tubeSwitchPoses(state, aim, now, motion, presentation);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (state.spawn.loadout.weapons[i] == weapon::WeaponType::k_none) continue;
        auto const slot = static_cast<InventorySlot>(i);
        if (slot == InventorySlot::k_arm) continue;

        if (slot == InventorySlot::k_melee) {
            result[i] = (swing.has_value() && *swing < 1.0)
                            ? meleeBladePose(state, *swing)
                            : idleWeaponPose(state, aim, now, slot, motion, presentation);
            continue;
        }

        weapon::WeaponCategoryType const carrier =
            carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot);
        if (tubeSlotOf(state, slot).has_value()) {
            if (tube.incoming.has_value() && tube.incoming->slot == slot) {
                result[i] = tube.incoming->box;
            } else if (tube.outgoing.has_value() && tube.outgoing->slot == slot) {
                result[i] = tube.outgoing->box;
            } else if (i == state.live.slots.current) {
                result[i] = heldWeaponPose(state, aim);
            } else {
                result[i] = idleWeaponPose(state, aim, now, slot, motion, presentation);
            }
            continue;
        }

        bool const leaving = presentation.previous_slot != state.live.slots.current &&
                             i == presentation.previous_slot && stow_progress < 1.0;
        if (carrier == weapon::WeaponCategoryType::k_large) {
            double const tau = i == state.live.slots.current ? progress
                               : leaving                     ? 1.0 - stow_progress
                                                             : 0.0;
            result[i] =
                armReadyPose(state, aim, -1.0, state.spawn.loadout.weapons[i], tau, motion).gun;
            continue;
        }

        if (carrier == weapon::WeaponCategoryType::k_side_arm) {
            bool const drawing = i == state.live.slots.current && progress < 1.0;
            if (i == state.live.slots.current && !drawing) {
                result[i] = heldWeaponPose(state, aim);
            } else if (drawing || leaving) {
                result[i] = sidearmSnapPoseOf(state, aim, now, motion, presentation)->gun;
            } else {
                result[i] = idleWeaponPose(state, aim, now, slot, motion, presentation);
            }
            continue;
        }

        if (i == state.live.slots.current) {
            WeaponBoxPose const idle = idleWeaponPose(state, aim, now, slot, motion, presentation);
            WeaponBoxPose const held = heldWeaponPose(state, aim);
            result[i] = progress >= 1.0 ? held : blendWeaponPose(idle, held, progress);
            continue;
        }

        if (leaving) {
            WeaponBoxPose const held_as_if_current = firingWeaponPose(state, aim, slot);
            WeaponBoxPose const idle = idleWeaponPose(state, aim, now, slot, motion, presentation);
            result[i] = blendWeaponPose(held_as_if_current, idle, stow_progress);
            continue;
        }

        result[i] = idleWeaponPose(state, aim, now, slot, motion, presentation);
    }
    return result;
}

}  // namespace unbound
