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
#include "src/unbound/animation/hand_carry.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/reload_pose.hpp"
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
#include "unbound/kinematics/buckler.hpp"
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

/// \brief How much of the arc the drawn blade takes to grow from `k_melee_folded_length` to its
///   full reach: 1/18 (12.5 ms of the 225 ms arc).
inline constexpr double k_melee_extend_fraction = 1.0 / 18.0;

/// \brief One posed part: its solid kind (`k_box`, `k_cylinder` or `k_frustum`) and the world pose
///   of that solid (for a cylinder: `pose.forward` is the axis, `half_extents = (radius, radius,
///   half_length)`; for a frustum: `pose.forward` is the axis, `half_extents = (front radius, rear
///   radius, half_length)`, the front end at `+forward`).
struct WeaponPartPose {
    WeaponPartShape shape;
    WeaponBoxPose pose;
    /// The part's `WeaponPart::corner_radius` (a `k_rounded_box`'s); 0 for every other shape.
    Length corner_radius{};
    /// The part's `WeaponPart::dark`; false for the trigger box, the rail and the magazine.
    bool dark = false;
};

/// \brief A fixed-capacity list of posed parts (no allocation in the pose path): room for
///   `k_weapon_part_max` parts plus the trigger box or the rail plus the seated magazine.
struct WeaponPartPoses {
    std::array<WeaponPartPose, k_weapon_part_max + 2> parts{};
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
///   radius, z half length). Every posed part carries its `WeaponPart::dark`.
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
///   Then, with the underside parts chosen by `carrier`: when `weaponTriggerBox(type, carrier)` or
///   `weaponRail(type, carrier)` is engaged (never both), one more `k_box` part: that
///   part posed like a non-spinning, non-folding part with roll 0, whatever `spin_rad`, `fold` and
///   `break_rad` (centre `envelope.center + right*o.x + up*o.y + forward*o.z` with `o =
///   weaponFrameVec(part.offset)`, the envelope's own `forward`/`right`/`up`, `half_extents =
///   weaponFrameVec(part.half_extents)`); it does not read `envelope.half_extents`. After it, when
///   `weaponMagazineBox(type, carrier)` is engaged, one more `k_box` part, the last: the seated
///   magazine, posed the same way from its own offset and half extents, whatever `spin_rad`,
///   `fold` and `break_rad`. Neither is dark. So the light pistol on a hand-held carrier
///   (`k_side_arm`, `k_small`, `k_medium`) ends in its trigger box, then its magazine; every other
///   side-arm, small or medium gun ends in its trigger box there, and every gun (side arm through
///   large, the railgun, the grapple launcher) ends in its rail on a robot carrier (`k_arm`,
///   `k_large`); `weaponPartPoses(box, k_grapple, 0, 0, 0, k_arm)` is the launcher's envelope
///   (`weaponParts(k_grapple)` is empty) plus its rail. The same gun on two carriers differs at
///   most in those trailing underside parts. `count` is `max(1, weaponParts(type).size()) +
///   (trigger or rail engaged ? 1 : 0) + (magazine engaged ? 1 : 0)`, at most `k_weapon_part_max +
///   2`.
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
    std::optional<WeaponPart> const magazine = weaponMagazineBox(type, carrier);
    auto const append_box = [&](std::optional<WeaponPart> const& part) {
        if (!part.has_value()) return;
        Vec3<Length> const o = weaponFrameVec(part->offset);
        Vec3<Length> const center =
            envelope.center + envelope.right * o.x + envelope.up * o.y + envelope.forward * o.z;
        result.parts[result.count] = WeaponPartPose{
            WeaponPartShape::k_box, WeaponBoxPose{center, envelope.forward, envelope.right,
                                                  envelope.up, weaponFrameVec(part->half_extents)}};
        ++result.count;
    };
    auto const append_underside = [&] {
        append_box(underside);
        append_box(magazine);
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
                           MilliMeterF64{part.corner_radius}, part.dark};
    }
    result.count = n;
    append_underside();
    return result;
}

/// \brief `parts` without the seated magazine: when `weaponMagazineBox(type, carrier)` is engaged,
///   `parts` with its last entry dropped (`count - 1`; the entries before it unchanged); `parts`
///   unchanged otherwise. Meant for `weaponPartPoses(..., type, ..., carrier)` or
///   `drawnWeaponParts` of the same `type` and `carrier`, while the loose magazine of a reload is
///   drawn instead. Pure.
/// \pre `parts.count >= 1` when the magazine is engaged (it is the last entry).
[[nodiscard]] inline WeaponPartPoses withoutSeatedMagazine(WeaponPartPoses parts,
                                                           weapon::WeaponType type,
                                                           weapon::WeaponCategoryType carrier) {
    if (weaponMagazineBox(type, carrier).has_value()) --parts.count;
    return parts;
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

/// \brief The loose magazine of the reloading pistol or revolver to draw at `now`, in world
///   space, while `reloadMotion(state, now)` is `k_pistol_magazine` with progress `p <
///   k_pistol_magazine_seated_from` (0.8); `nullopt` otherwise (no magazine reload, a switch in
///   progress, `p >= 0.8`: seated, part of the gun). Placeholder (the draft lets the magazine
///   appear out of thin air and vanish into the grip), placed so it is never hidden inside a hand:
///   it rides just ahead of the left fist, and when it slides out of the grip it goes below the
///   right hand closed on that grip. With `G = heldWeaponPose(state, reloadHoldAim(state, aim,
///   now))` (reload_pose.hpp: the gun at its reload pitch), `L = humanArmPoses(state, aim, now,
///   motion).left`, `R` the suit's `upper_arm_length + forearm_length`, `e =
///   |k_pistol_magazine_half_extents|` (the box's half diagonal), `(a, b, c) =
///   suitHand(suit).palm_half`, `t` the hand's digit half thickness, `grip_span =
///   suitHand(suit).grip_span`, `w = state.spawn.loadout.weapons[state.live.slots.current]` (the
///   reloading weapon), `S = triggerGripPoint(G, w) - G.up * k_pistol_magazine_seat_drop` (the
///   seat: for the light pistol the centre of its seated magazine part, so at `p = 0` the loose
///   magazine coincides with the seated one) and `O = detail::pistolMagazineCenter(G, w, 0.2)`
///   (the out point):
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
///   weaponFrameVec(k_pistol_magazine_half_extents)` (the seated magazine's size). Pure.
/// \pre `aim.frame` unit; `state.live.slots.current < k_inventory_slot_count`;
///   `state.spawn.suit_type` valid; `now >= *state.live.slots.switched_at` when set; every field
///   of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. The magazine rides on the held gun (`G`, unchanged by `motion`)
///   or in the left hand of `humanArmPoses` with `motion` and `presentation`.
/// \todo ISSUE 26-11-28-10 The pistol's loose reload magazine hovers ahead of the left fist
[[nodiscard]] inline std::optional<WeaponBoxPose> pistolMagazinePose(
    PlayerState const& state, WeaponAim const& aim, TickPoint now, BodyMotion const& motion = {},
    AgentPresentation const& presentation = {}) {
    std::optional<ReloadMotion> const reload = reloadMotion(state, now);
    if (!reload.has_value() || reload->kind != ReloadKind::k_pistol_magazine) return std::nullopt;
    double const p = reload->progress;
    if (p >= k_pistol_magazine_seated_from) return std::nullopt;
    WeaponBoxPose const held = heldWeaponPose(state, reloadHoldAim(state, aim, now));
    weapon::WeaponType const reloading =
        state.spawn.loadout.weapons[static_cast<std::size_t>(state.live.slots.current)];
    HumanArmPose const left = humanArmPoses(state, aim, now, motion, presentation).left;
    HandGeometry const& hand = suitHand(state.spawn.suit_type);
    Vec3<Length> const half_extents = weaponFrameVec(k_pistol_magazine_half_extents);
    Length const half_diagonal = magnitude(half_extents);
    Vec3<Length> center{};
    if (p < k_reload_hand_in) {
        BodyProportions const& body = suitGeometry(state.spawn.suit_type).body_proportions;
        Length const reach = MilliMeterF64{body.upper_arm_length + body.forearm_length};
        Vec3<Length> const out = *detail::pistolMagazineCenter(held, reloading, k_reload_hand_in);
        if (magnitude(out - left.shoulder) > reach) return std::nullopt;
        Length const travel = std::max<Length>(
            k_pistol_magazine_out_mm,
            MilliMeterF64{(2 * hand.grip_span) - k_weapon_trigger_half_extents.up} + half_diagonal);
        Vec3<Length> const seat = triggerGripPoint(held, reloading) -
                                  held.up * MilliMeterF64{k_pistol_magazine_seat_drop};
        center = seat - held.up * (travel * (p / k_reload_hand_in));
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
///   `state.live.slots.current` and `state.live.slots.spin_ns > 0`. Then, with `n =
///   chaingunBarrelCount(w)`, `S = weaponSpinup(w)`, `s = spin_ns`, `C =
///   toNanos(weapon::describe(w).cooldown)` and `omega = 2*pi / (n * C)`:
///   - `s >= S` and `presentation.spin_rising` (full spin): `(2*pi / n) * clamp((C - r) / C, 0,
///     1)` with `r = toNanos(state.live.slots.cooldown_remaining[slot])`. A state whose
///     cooldown is `C` (the tick a shot is fired: step() sets the slot's cooldown to the
///     weapon's cooldown on a shot) gives 0, so a drawn barrel lies on every muzzle of
///     `weaponMuzzles(w)`. The ring then turns one barrel step as the cooldown runs out, and
///     rests at `2*pi / n` (again a barrel on every muzzle) while it is 0. `now` is not read in
///     this branch.
///   - `spin_rising`, `s < S`: `omega * s^2 / (2 S)` reduced mod 2*pi (accelerating from rest);
///   - not `spin_rising`: `-omega * s^2 / (2 S)` reduced mod 2*pi into [0, 2*pi) (decelerating
///     to rest, still turning the same way).
///   The angle is 0 at `s = 0` on both lower branches. The phase may jump on the tick full spin
///   is reached and on the tick the fire level drops (one frame). Because barrels are identical,
///   the ring drawn at `a` and at `a + 2*pi / n` look the same. Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] inline double chaingunSpinAngle(PlayerState const& state,
                                              AgentPresentation const& presentation,
                                              InventorySlot slot, TickPoint /*now*/) {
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
        std::int64_t const cooldown_ns = toNanos(weapon::describe(weapon).cooldown);
        std::int64_t const remaining_ns =
            toNanos(state.live.slots.cooldown_remaining[static_cast<std::size_t>(slot)]);
        double const elapsed = std::clamp(
            static_cast<double>(cooldown_ns - remaining_ns) / static_cast<double>(cooldown_ns), 0.0,
            1.0);
        return (k_full_turn / static_cast<double>(barrels)) * elapsed;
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
///   0 for a weapon of fewer than two bars (`crossbowLimbCount(w) < 2`: a non-crossbow, or a wrist
///   crossbow, whose single bar has nothing to turn to) or a full magazine (`fired == 0` below).
///   Otherwise, with `step = 2*pi / limbs` and `fired = magazineRounds(spec.type) -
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
    if (limbs < 2) return 0.0;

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
///   on the right hand's way to the aim): a slot that is not tube-stowed is `t * reloadOpen` as the
///   current slot, `1 - t_out` as the just-left previous slot (`presentation.previous_slot`, when
///   it differs from `current`, `t_out < 1`) and 0 otherwise. A tube-stowed slot, with `g` the gun
///   of `tubeGunPaths(state, now, presentation)` whose slot it is: on a draw path (`incoming` or
///   `returning`) 0 while `g.p < k_tube_in_end` and `((g.p - k_tube_in_end) / (1 -
///   k_tube_in_end)) * reloadOpen` after; on a stow path (`outgoing` or `outgoing_other`) `1 - g.p
///   / k_take_over_end` while `g.p < k_take_over_end` (it folds as the right hand passes it to the
///   left) and 0 after; on no path `reloadOpen` as the current slot and 0 otherwise. So a gun that
///   turns back at a switch plays its fold backward from where it was. With every `slot_paths`
///   record `k_none` `g.p` is `t` for the current slot and `t_out` for the previous one. The slot
///   `carriedHandSlot(state, presentation)` (hand_carry.hpp: the gun kept in the right hand while a
///   robot-carried gun is selected) is 1. The current slot while `drawnFromCarry(state,
///   presentation)` and `t < 1` is `reloadOpen` (it is already open). Both rules come before the
///   current, previous and tube rules. The slot `carryPutAwaySlot(state, presentation)` (the kept
///   gun put away from the carry) with `t_x = handPutAwayProgress(state, now) < 1` follows the
///   previous-slot rule on its own clock: a tube-stowed slot `1 - t_x / k_take_over_end` while `t_x
///   < k_take_over_end` and 0 after, the side arm `1 - t_x`; 0 from `t_x = 1` on. `reloadOpen` (of
///   `slot`) is 1 unless `magazine_reload_remaining[slot] > 0` and `R = magazineReload(weapon) >
///   0`; then with `e = R - remaining` and `k = k_fold_reload_fraction`: `1 - e/(kR)` for `e < kR`,
///   0 for `kR <= e <= (1-k)R`, `(e - (1-k)R)/(kR)` above, clamped to [0, 1]. So a reloading slot
///   that is not current is 0 like any resting slot. Defined for every weapon, `k_none` included;
///   only folding parts show it. Pure.
/// \pre `slot`, `state.live.slots.current`, `presentation.previous_slot` and
///   `*presentation.hand_slot` (when engaged) < `k_inventory_slot_count`; `now >=
///   *state.live.slots.switched_at` when set.
[[nodiscard]] inline double weaponOpenFraction(PlayerState const& state,
                                               AgentPresentation const& presentation, TickPoint now,
                                               InventorySlot slot) {
    auto const i = static_cast<std::size_t>(slot);
    double const t = slotSwitchProgress(state, now);
    double const t_out = slotStowProgress(state, presentation, now);
    bool const tube_stowed = tubeSlotOf(state, slot).has_value();
    if (carriedHandSlot(state, presentation) == slot) return 1.0;
    if (carryPutAwaySlot(state, presentation) == slot) {
        double const t_x = handPutAwayProgress(state, now);
        if (t_x >= 1.0) return 0.0;
        if (!tube_stowed) return 1.0 - t_x;
        return t_x < k_take_over_end ? 1.0 - (t_x / k_take_over_end) : 0.0;
    }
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
    bool const current = i == state.live.slots.current;
    if (current && drawnFromCarry(state, presentation) && t < 1.0) return reload_open;
    if (tube_stowed) {
        TubeGunPaths const paths = tubeGunPaths(state, now, presentation);
        std::optional<TubeGunPath> drawing;
        if (paths.incoming.has_value() && paths.incoming->slot == slot) drawing = paths.incoming;
        for (std::optional<TubeGunPath> const& g : paths.returning) {
            if (g.has_value() && g->slot == slot) drawing = g;
        }
        if (drawing.has_value()) {
            double const p = drawing->p;
            return p < k_tube_in_end ? 0.0
                                     : ((p - k_tube_in_end) / (1.0 - k_tube_in_end)) * reload_open;
        }
        std::optional<TubeGunPath> stowing;
        if (paths.outgoing.has_value() && paths.outgoing->slot == slot) {
            stowing = paths.outgoing;
        } else if (paths.outgoing_other.has_value() && paths.outgoing_other->slot == slot) {
            stowing = paths.outgoing_other;
        }
        if (stowing.has_value()) {
            double const p = stowing->p;
            return p < k_take_over_end ? 1.0 - (p / k_take_over_end) : 0.0;
        }
        return current ? reload_open : 0.0;
    }
    if (current) return t * reload_open;
    if (presentation.previous_slot != state.live.slots.current && i == presentation.previous_slot &&
        t_out < 1.0) {
        return 1.0 - t_out;
    }
    return 0.0;
}

/// \brief The resting box of the weapon in `slot`, by the carrier that holds it (`c =
///   carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot)`): `k_side_arm` on the
///   right forearm armour's ridge, its muzzle at the armour's front edge pointing toward the hand
///   (`sidearmRestBox(suit, weapon, forearmBone(T, A.right, k_right))` with `T =
///   torsoSkeletonPose(state, aim.frame, motion)` and `A = humanArmPoses(state, aim, now, motion,
///   presentation)`: carried by the posed right forearm bone, never turned by the wrist),
///   `k_melee` its grip flat on the left forearm armour's ridge, front at the armour's front edge
///   (`meleeRestBox(suit, weapon, forearmBone(T, A.left, k_left))`, carried by the posed left
///   forearm bone), `k_small`/`k_medium` on their tube stow
///   (`tubeStowPose(state, aim, slot, motion)`, animation/tube_switch.hpp: lying across the
///   pack, barrel left, grip back, the small gun on the lower pack, the medium gun on the upper
///   pack), `k_large` hanging muzzle up from the large arm's claws
///   (`armReadyPose(state, aim, -1, weapon, 0, motion).gun`, the ready path's hang end: exactly
///   `hangingWeaponPose(state, aim.frame, -1, weapon, motion)`, the claw anchor on the hanging
///   arm's effector; the slot's weapon, medium guns included). Any other class
///   (`k_arm`, `k_none`, `k_count`: only on a loadout `capacityHolds` rejects) rests on the small
///   slot's stow key (`tubeKeyPose` of `*tubeStowKey(suit, k_small, weapon)`).
///   `half_extents` are `weaponFoldedHalfExtents` of the slot's weapon (the folded impaler, the
///   melee grip `k_melee_grip_half_extents`, every other weapon its `weaponBoxHalfExtents`).
/// \pre `aim.frame` unit; `slot` is `k_melee` or `k_weapon_1..4` and occupied (the arm-slot weapon
///   rests in the utility arm, `armWeaponBoxPose`); `state.live.slots.current <
///   k_inventory_slot_count`; every field of `motion` finite.
/// \detail Motion. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. For a settled state (no switch in progress) the small, medium and large rests are `C`
///   of their zero-motion boxes (centre and axes), `C` the rigid map that takes the rest chest
///   frame onto the posed one; the melee and side-arm rests follow the posed forearm bones of
///   `humanArmPoses` with `motion`.
///
///   The small, medium and large rests depend on `aim.frame` only through its heading; the melee
///   and side-arm rests follow the posed forearm (a switch that moves the arm moves them; a hand
///   turned on the same wrist does not). Neither forearm rest promises any clearance.
///   `presentation` is passed to `humanArmPoses` for the melee and side-arm rests (default: an
///   agent that never switched).
/// \todo ISSUE 26-09-16-02 Fix stowed/drawn weapon placement and trigger boxes
[[nodiscard]] inline WeaponBoxPose idleWeaponPose(PlayerState const& state, WeaponAim const& aim,
                                                  TickPoint now, InventorySlot slot,
                                                  BodyMotion const& motion = {},
                                                  AgentPresentation const& presentation = {}) {
    using Category = weapon::WeaponCategoryType;
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    Category const carrier = carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot);

    switch (carrier) {
        case Category::k_side_arm:
            return sidearmRestBox(
                state.spawn.suit_type, weapon,
                forearmBone(torsoSkeletonPose(state, aim.frame, motion),
                            humanArmPoses(state, aim, now, motion, presentation).right,
                            BodySide::k_right));
        case Category::k_melee:
            return meleeRestBox(
                state.spawn.suit_type, weapon,
                forearmBone(torsoSkeletonPose(state, aim.frame, motion),
                            humanArmPoses(state, aim, now, motion, presentation).left,
                            BodySide::k_left));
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
///   `sidearmPutAwayHandShare(t_out)`; the side-arm slot equal to `carryPutAwaySlot(state,
///   presentation)` (put away from the hand carry) with `t_x = handPutAwayProgress(state, now) <
///   1` -> `sidearmPutAwayHandShare(t_x)`; otherwise 0. 0 while `speedLanceOut(state)` (with a side
///   arm); that rule comes first. Before the draw and put-away rules: 1 when the side-arm slot is
///   `carriedHandSlot(state, presentation)`, or is current with `drawnFromCarry(state,
///   presentation)` and `slotSwitchProgress < 1` (the gun is in the hand; the strap follows it).
///   Pure.
/// \pre as `weaponBoxPoses`.
[[nodiscard]] inline std::optional<double> sidearmHandShare(PlayerState const& state,
                                                            AgentPresentation const& presentation,
                                                            TickPoint now) {
    std::optional<InventorySlot> const slot = sidearmSlot(state);
    if (!slot.has_value()) return std::nullopt;
    if (speedLanceOut(state)) return 0.0;
    if (carriedHandSlot(state, presentation) == *slot) return 1.0;
    auto const i = static_cast<std::size_t>(*slot);
    if (i == state.live.slots.current) {
        double const t = slotSwitchProgress(state, now);
        if (drawnFromCarry(state, presentation)) return 1.0;
        return t < 1.0 ? sidearmDrawHandShare(t) : 1.0;
    }
    double const t_out = slotStowProgress(state, presentation, now);
    if (i == presentation.previous_slot && presentation.previous_slot != state.live.slots.current &&
        t_out < 1.0) {
        return sidearmPutAwayHandShare(t_out);
    }
    if (carryPutAwaySlot(state, presentation) == *slot) {
        double const t_x = handPutAwayProgress(state, now);
        if (t_x < 1.0) return sidearmPutAwayHandShare(t_x);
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

/// \brief The sword at the arc's progress `arc_progress` in [0, 1] (`meleeArcProgress`) at full
///   length: from the left hand to the reach tip (the swept arc the melee trail draws).
/// \pre `arc_progress` in [0, 1].
/// \detail `tip = pivot + meleeSwingDirection(swing_yaw, swing_pitch, h - 2*h*arc_progress) *
///   meleeOf(w).range` (pivot and `h` as before: `eyePoint - (0, 0,
///   k_melee_pivot_below_eye_mm)`, the half angle of `meleeOf(w).half_angle_cos`; left end at 0,
///   right end at 1); `rear = meleeHandPoint(state, arc_progress)`; `forward = unit(tip - rear)`;
///   `center = (tip + rear)/2`; `half_extents = (x, y, |tip - rear|/2)` with x/y from
///   `weaponBoxHalfExtents` of the melee slot's occupant (the shock baton
///   and the speed lance share the blade's own box); `up` = `meleeSwingNormal(swing_yaw,
///   swing_pitch)` minus its `forward` component, normalised (if shorter than 1e-6:
///   `detail::aimBasis(forward).up`); `right = cross(forward, up)`. The tip is on the sim's
///   `resolveMeleeHits` range for every arc progress.
[[nodiscard]] inline WeaponBoxPose meleeBladeReachPose(PlayerState const& state,
                                                       double arc_progress) {
    weapon::WeaponType const melee_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(melee_weapon);
    double const swing_yaw = yawFromQuantum(state.live.melee.swing_yaw);
    double const swing_pitch = pitchFromQuantum(state.live.melee.swing_pitch);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    double const sweep = half_angle - 2.0 * half_angle * arc_progress;

    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    Vec3<Length> const tip =
        pivot + meleeSwingDirection(swing_yaw, swing_pitch, sweep) * spec.range;
    Vec3<Length> const rear = meleeHandPoint(state, arc_progress);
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

/// \brief The drawn sword at the arc's progress `arc_progress` in [0, 1] (`meleeArcProgress`):
///   `meleeBladeReachPose(state, arc_progress)` growing out of its grip over the first
///   `k_melee_extend_fraction` of the arc.
/// \pre `arc_progress` in [0, 1].
/// \detail With `P = meleeBladeReachPose(state, arc_progress)`, `rear = P.center - P.forward *
///   P.half_extents.z` (the left hand, `meleeHandPoint`) and `full = 2 * P.half_extents.z`: the
///   blade length is `l = lerp(k_melee_folded_length, full, min(1, arc_progress /
///   k_melee_extend_fraction))`, `center = rear + P.forward * l/2`, `half_extents.z = l/2`;
///   `forward`, `right`, `up`, `half_extents.x`/`.y` are `P`'s. So at arc progress 0 the blade is
///   `k_melee_folded_length` long from the hand, its length is non-decreasing in the arc progress
///   while `full` is, and at `arc_progress >= k_melee_extend_fraction` the result is exactly `P`
///   (tip on the sim's `resolveMeleeHits` range).
/// \todo ISSUE 26-09-30-10 Movable body rig: measure from posed body, tests
[[nodiscard]] inline WeaponBoxPose meleeBladePose(PlayerState const& state, double arc_progress) {
    WeaponBoxPose pose = meleeBladeReachPose(state, arc_progress);
    double const extension = std::min(1.0, arc_progress / k_melee_extend_fraction);
    if (extension >= 1.0) return pose;
    Length const full = pose.half_extents.z * 2.0;
    Vec3<Length> const rear = pose.center - pose.forward * pose.half_extents.z;
    Length const folded = MilliMeterF64{k_melee_folded_length};
    Length const blade = folded + (full - folded) * extension;
    pose.center = rear + pose.forward * (blade * 0.5);
    pose.half_extents.z = blade * 0.5;
    return pose;
}

/// \brief The melee slot's drawn box.
/// \pre as `weaponBoxPoses`; the melee slot holds a melee-category weapon.
/// \detail `T = torsoSkeletonPose(state, aim.frame, motion)`, `L = humanArmPoses(state, aim, now,
///   motion, presentation).left`, `Fb = forearmBone(T, L, k_left)`, `R = meleeRestBox(suit, w,
///   Fb)`, `G* = meleeGripInHandBox(suit, w, L')` with `L'` = `L`'s joints and the axes
///   `meleeGrabHandAxes(suit, Fb)`, `q = meleeSwingProgress(state)`, `p =
///   meleeStowProgress(state)`:
///   - `q < k_melee_grab_end`: `blendWeaponPose(R, G*, sidearmDrawHandShare(q /
///     k_melee_grab_end))` (the grip slides in a straight line off the rail into the bent hand);
///   - `q < 1`: `meleeBladePose(state, meleeArcProgress(q))`;
///   - `p < k_melee_stow_return_end`: `meleeGripInHandBox(suit, w, L)` (blade in, grip in the
///     returning hand);
///   - `p < 1`: `blendWeaponPose(R, G*, meleeStowGripShare(p))`;
///   - otherwise `R`.
///   So `R` exactly before the grab's grip share leaves 0, `G*` from its share 1 to the arc, `R`
///   again once the put-back ends. Pure.
[[nodiscard]] inline WeaponBoxPose meleeSlotBox(PlayerState const& state, WeaponAim const& aim,
                                                TickPoint now, BodyMotion const& motion = {},
                                                AgentPresentation const& presentation = {}) {
    suit::SuitType const suit = state.spawn.suit_type;
    weapon::WeaponType const w =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    std::optional<double> const swing = meleeSwingProgress(state);
    if (swing.has_value() && *swing >= k_melee_grab_end && *swing < 1.0) {
        return meleeBladePose(state, meleeArcProgress(*swing));
    }
    HumanArmPose const left = humanArmPoses(state, aim, now, motion, presentation).left;
    std::optional<double> const stow = meleeStowProgress(state);
    if (stow.has_value() && *stow < k_melee_stow_return_end) {
        return meleeGripInHandBox(suit, w, left);
    }
    BoneFrame const forearm =
        forearmBone(torsoSkeletonPose(state, aim.frame, motion), left, BodySide::k_left);
    WeaponBoxPose const rest = meleeRestBox(suit, w, forearm);
    bool const grabbing = swing.has_value() && *swing < k_melee_grab_end;
    bool const stowing = stow.has_value() && *stow < 1.0;
    if (!grabbing && !stowing) return rest;
    HandAxes const grab = meleeGrabHandAxes(suit, forearm);
    HumanArmPose grab_hand = left;
    grab_hand.hand_forward = grab.forward;
    grab_hand.hand_up = grab.up;
    WeaponBoxPose const in_hand = meleeGripInHandBox(suit, w, grab_hand);
    double const share =
        grabbing ? sidearmDrawHandShare(*swing / k_melee_grab_end) : meleeStowGripShare(*stow);
    return blendWeaponPose(rest, in_hand, share);
}

/// \brief Every box to draw for `state` this frame, indexed by `InventorySlot`; `nullopt` for a
///   slot holding `k_none` and, always, for `InventorySlot::k_arm` (the
///   arm-slot weapon's box is `arm_pose.hpp`'s `armWeaponBoxPose`, hand-attached rather than
///   mount-based -- callers draw it separately, the same way they draw the arm itself), and for
///   `InventorySlot::k_melee` while `speedLanceOut(state)` (the held-out lance is drawn from
///   `speedLancePose`, animation/speed_lance_pose.hpp, not as a slot box). While `bucklerUp(state)`
///   (kinematics/buckler.hpp) `InventorySlot::k_melee` is `meleeGripInHandBox(suit, k_buckler,
///   humanArmPoses(state, aim, now, motion, presentation).left)`: the projector's grip closed in
///   the raised left fist, not its rest on the forearm. Every numbered slot's box is the one of
///   the same state with the buckler down.
/// \detail Per other occupied slot, with every idle pose `idleWeaponPose(state, aim, now, slot,
///   motion)`, `t = slotSwitchProgress(state, now)` (the current slot's draw) and `t_out =
///   slotStowProgress(state, presentation, now)` (the just-left previous slot's put-away: over
///   `k_robot_arm_draw_duration` for the large carrier's slot, over the suit's
///   `slot_switch_duration` otherwise): the melee slot -> `meleeSlotBox(state, aim, now, motion,
///   presentation)` (its rest, the grab, the blade's arc and the put-back); the current slot ->
///   exactly `heldWeaponPose(state, aim)` once `t
///   >= 1` (the settled gun in the hands, every carrier; the side-arm carrier's reload below),
///   before that `blendWeaponPose(idle, heldWeaponPose(state, aim), t)`;
///   `presentation.previous_slot` (when it differs from `slots.current`, is occupied and `t_out <
///   1`) -> `blendWeaponPose(firingWeaponPose(state, aim, previous), idle, t_out)`; every other
///   slot -> its idle pose. A slot of the large carrier (`carrierClass` `k_large`) instead follows
///   the large arm's ready path: `armReadyPose(state, aim, -1, w, tau, motion).gun`
///   (arm_ready_pose.hpp, `w` the slot's weapon) with `tau = t` as the current slot (exactly
///   `heldWeaponPose(state, aim)` from `t = 1`), `tau = 1 - t_out` as the just-left previous slot
///   (`t_out < 1`) and `tau = 0` (its idle pose, the hang) otherwise; the path's clearance is
///   promised as `armReadyViolationAsserted` states; see `armReadyViolations` of
///   animation/arm_layout.hpp. The side-arm carrier's slot (`carrierClass` `k_side_arm`) instead
///   rides its link: as the current slot `sidearmSnapPoseOf(state, aim, now, motion,
///   presentation)->gun` while `t < 1` (the gun's arc about the pin into the hand) and exactly
///   `heldWeaponPose(state, reloadHoldAim(state, aim, now))` from `t = 1` (`aim` itself outside a
///   side-arm magazine reload); as the just-left previous slot (`t_out < 1`), or as
///   `carryPutAwaySlot(state, presentation)` with `handPutAwayProgress(state, now) < 1` (put away
///   from the hand carry, starting on the carry's grip; at `handPutAwayProgress = 0` the box's
///   centre and axes are the carry's, `handCarryPose(state, aim, slot, motion)`; its half extents
///   are the rest box's, as everywhere on the snap path), `sidearmSnapPoseOf(...)->gun` (the arc
///   back onto the forearm); otherwise its idle pose (the rest on the right forearm armour). A
///   tube-stowed slot (`tubeSlotOf(state, slot)` engaged: a `k_small` or `k_medium` carrier; the
///   same rule for both) runs its tube switch path instead (`tubeSwitchPoses(state, aim, now,
///   motion, presentation)`, animation/tube_switch.hpp): the box of whichever of its `incoming`,
///   `outgoing`, `outgoing_other` and `returning[*]` poses has this slot; else exactly
///   `heldWeaponPose(state, aim)` as the current slot; else its idle pose (the stow). With every
///   `slot_paths` record `k_none` that is: as the current slot its `incoming` box while `t < 1`,
///   `heldWeaponPose` from `t = 1`; as the just-left previous slot, or as `carryPutAwaySlot` (put
///   away from the hand carry, its path starting at the carry), its `outgoing` box while its
///   put-away share `tubeOutgoingProgress < 1` (the suit's `slot_switch_duration`), its idle pose
///   after. A switch that finds a tube gun on its path carries the gun on from its box (forward
///   when its goal is unchanged, back along the same path when it flipped). When the two durations
///   are equal (every switch except one to the side-arm carrier, from a hand-held slot to a
///   robot-carried one, or from the large slot to a hand-held one) `t == t_out`. While
///   `speedLanceOut(state)` (both hands on the lance) every occupied numbered slot is at its rest,
///   whatever the switch progress: a large-carrier slot `armReadyPose(state, aim, -1, w, 0,
///   motion).gun` (the hang), every other one `idleWeaponPose(state, aim, now, slot, motion,
///   presentation)`. Kept hand gun (after the melee and lance rules, before the tube, large and
///   side-arm rules): the slot `handCarryBox(state, aim, now, motion, presentation)->slot`, when
///   engaged, is that box (lowering into the carry, carried, or raised out of it, hand_carry.hpp);
///   no other rule poses it. Colour is the caller's
///   (`weaponColor(state.spawn.loadout.weapons[i])`). Pure; both renderers draw exactly this set
///   (plus their own separate `armWeaponBoxPose` draw).
/// \pre `aim.frame` is a unit vector; `state.live.slots.current`, `presentation.previous_slot` and
///   `*presentation.hand_slot` (when engaged) < `k_inventory_slot_count`; every field of `motion`
///   finite; an occupied melee slot holds a melee-category weapon (`meleeSlotBox`).
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. The held and firing poses and the melee blade are world-referenced and unchanged by
///   `motion`; each end of a switch blend is computed in its own frame and the blend is unchanged.
///   `presentation`: the agent's presentation (kinematics/presentation_fold.hpp); its
///   `previous_slot` (the outgoing slot of a swap) and `hand_slot` (the hands' slot, through
///   `handCarryBox`) are read, through the swap and kept-gun rules above. The default is the
///   presentation of an agent that never switched (`previous_slot` 0, `hand_slot` empty).
///   For a settled state (no switch in progress) the box of every tube-stowed or large-carried
///   slot that is not the current slot and not `carriedHandSlot(state, presentation)` (every such
///   slot while `speedLanceOut(state)`) is `C` of its
///   zero-motion box (centre and axes), `C` the rigid map that takes the rest chest frame onto the
///   posed one; the current slot's settled box (a numbered slot, `t >= 1`, the lance not out) is
///   `heldWeaponPose(state, aim)` exactly (`heldWeaponPose(state, reloadHoldAim(state, aim, now))`
///   for the side-arm carrier, `aim` itself outside a side-arm magazine reload) and so independent
///   of `motion`.
[[nodiscard]] inline std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count>
weaponBoxPoses(PlayerState const& state, WeaponAim const& aim, TickPoint now,
               BodyMotion const& motion = {}, AgentPresentation const& presentation = {}) {
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> result{};
    double const progress = slotSwitchProgress(state, now);
    double const stow_progress = slotStowProgress(state, presentation, now);
    TubeSwitchPoses const tube = tubeSwitchPoses(state, aim, now, motion, presentation);
    std::optional<HandCarryBox> const kept = handCarryBox(state, aim, now, motion, presentation);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (state.spawn.loadout.weapons[i] == weapon::WeaponType::k_none) continue;
        auto const slot = static_cast<InventorySlot>(i);
        if (slot == InventorySlot::k_arm) continue;

        if (slot == InventorySlot::k_melee) {
            if (speedLanceOut(state)) continue;
            if (bucklerUp(state)) {
                result[i] =
                    meleeGripInHandBox(state.spawn.suit_type, weapon::WeaponType::k_buckler,
                                       humanArmPoses(state, aim, now, motion, presentation).left);
                continue;
            }
            result[i] = meleeSlotBox(state, aim, now, motion, presentation);
            continue;
        }

        weapon::WeaponCategoryType const carrier =
            carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot);
        if (speedLanceOut(state)) {
            result[i] =
                carrier == weapon::WeaponCategoryType::k_large
                    ? armReadyPose(state, aim, -1.0, state.spawn.loadout.weapons[i], 0.0, motion)
                          .gun
                    : idleWeaponPose(state, aim, now, slot, motion, presentation);
            continue;
        }
        if (kept.has_value() && kept->slot == slot) {
            result[i] = kept->box;
            continue;
        }
        if (tubeSlotOf(state, slot).has_value()) {
            std::optional<WeaponBoxPose> on_path;
            for (std::optional<SwitchGunPose> const& g : tube.returning) {
                if (g.has_value() && g->slot == slot) on_path = g->box;
            }
            if (tube.incoming.has_value() && tube.incoming->slot == slot) {
                result[i] = tube.incoming->box;
            } else if (tube.outgoing.has_value() && tube.outgoing->slot == slot) {
                result[i] = tube.outgoing->box;
            } else if (tube.outgoing_other.has_value() && tube.outgoing_other->slot == slot) {
                result[i] = tube.outgoing_other->box;
            } else if (on_path.has_value()) {
                result[i] = on_path;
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
                result[i] = heldWeaponPose(state, reloadHoldAim(state, aim, now));
            } else if (drawing || leaving ||
                       (carryPutAwaySlot(state, presentation) == slot &&
                        handPutAwayProgress(state, now) < 1.0)) {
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
