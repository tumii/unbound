#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/weapon_parts.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

// How a weapon is drawn, never read by the simulation: the posed parts of a weapon box, barrel
// and crossbow spin, the idle (//unbound/modelling:suit idle positions) and switch-blended box of
// every slot, the swap progress and the melee blade's swept pose. Built on
// physics/weapon_pose.hpp's firing-aligned held pose (firingWeaponPose, heldWeaponPose), which
// stays in physics because the muzzle reads the same firing point. Pure, a function of state (plus
// a caller-supplied aim direction and time) alone.
namespace unbound {
/// \brief One posed part: its solid kind and the world pose of that solid (for a cylinder:
///   `pose.forward` is the axis, `half_extents = (radius, radius, half_length)`).
struct WeaponPartPose {
    WeaponPartShape shape;
    WeaponBoxPose pose;
};

/// \brief A fixed-capacity list of posed parts (no allocation in the pose path).
struct WeaponPartPoses {
    std::array<WeaponPartPose, k_weapon_part_max> parts{};
    std::size_t count = 0;
};

/// \brief The parts of `type` (//unbound/modelling:weapon `weaponParts`) placed in `envelope`'s
///   frame: each part's centre is `envelope.center + right*o.x + up*o.y + forward*o.z` with `o`
///   the part's `weaponFrameVec(offset)` rotated by `roll = part.roll (in radians) +
///   (part.spins ? spin_rad : 0)` about the line through `weaponFrameVec(spin_axis_offset)`
///   parallel to `forward` (right-hand rule) -- the same offset-rotation shape
///   every part used before PLAN-impaler, just fed the more general `roll` angle instead of the
///   bare spin angle (a roll-free, non-spinning part has `roll == 0`, an identity rotation, so
///   every pre-existing box/shotgun part is unaffected). PLAN-impaler additionally rolls the
///   returned pose's own `right`/`up` basis by that same `roll` (`right' = right*cos(roll) +
///   up*sin(roll)`, `up' = up*cos(roll) - right*sin(roll)`) -- a cylinder's shape is unaffected by
///   this (its `half_extents.x == .y`), so a chaingun barrel's pose is unchanged; a non-cylinder
///   part (a crossbow limb) is rolled visibly, matching its own rotated position. `forward` is the
///   envelope's; `half_extents` is the part's own `weaponFrameVec(half_extents)`. When
///   `weaponParts(type)` is empty the result is exactly one `k_box` part equal to `envelope`.
///   `count` equals `weaponParts(type).size()` or 1.
/// \pre `envelope`'s axes are unit and mutually orthogonal (as `weaponBoxPoses` yields).
[[nodiscard]] inline WeaponPartPoses weaponPartPoses(WeaponBoxPose const& envelope,
                                                     weapon::WeaponType type, double spin_rad) {
    WeaponPartPoses result;
    std::span<WeaponPart const> const parts = weaponParts(type);
    if (parts.empty()) {
        result.parts[0] = WeaponPartPose{WeaponPartShape::k_box, envelope};
        result.count = 1;
        return result;
    }

    std::size_t const n = std::min(parts.size(), k_weapon_part_max);
    for (std::size_t i = 0; i < n; ++i) {
        WeaponPart const& part = parts[i];
        double const roll_rad = static_cast<double>(part.roll.numerical_value_in(deg)) *
                                std::numbers::pi_v<double> / 180.0;
        double const roll = roll_rad + (part.spins ? spin_rad : 0.0);
        double const cos_roll = std::cos(roll);
        double const sin_roll = std::sin(roll);
        Vec3<Length> const spin_axis = weaponFrameVec(part.spin_axis_offset);
        Vec3<Length> const rel = weaponFrameVec(part.offset) - spin_axis;
        Length const rx = rel.x * cos_roll - rel.y * sin_roll;
        Length const ry = rel.x * sin_roll + rel.y * cos_roll;
        Vec3<Length> const local_offset = spin_axis + Vec3<Length>{rx, ry, rel.z};

        Vec3<Length> const center = envelope.center + envelope.right * local_offset.x +
                                    envelope.up * local_offset.y +
                                    envelope.forward * local_offset.z;
        Vec3<double> const right_rolled = envelope.right * cos_roll + envelope.up * sin_roll;
        Vec3<double> const up_rolled = envelope.up * cos_roll - envelope.right * sin_roll;
        result.parts[i] =
            WeaponPartPose{part.shape, WeaponBoxPose{center, envelope.forward, right_rolled,
                                                     up_rolled, weaponFrameVec(part.half_extents)}};
    }
    result.count = n;
    return result;
}

/// \brief Barrel spin angle in radians for the weapon in `slot`: 0 unless the weapon is a chaingun
///   AND `state.slots.cooldown_remaining[slot] > 0` (the slot is cycling); then
///   `2*pi * ((toNanos(now) mod period) / period)` with `period =
///   chaingunBarrelCount(w) * toNanos(weapon::describe(w).cooldown)` -- one barrel step per shot.
///   Pure; in [0, 2*pi).
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] inline double chaingunSpinAngle(PlayerState const& state, InventorySlot slot,
                                              TickPoint now) {
    weapon::WeaponType const weapon = state.loadout.weapons[static_cast<std::size_t>(slot)];
    int const barrels = chaingunBarrelCount(weapon);
    if (barrels <= 0) return 0.0;
    if (state.slots.cooldown_remaining[static_cast<std::size_t>(slot)] <= 0 * ns) return 0.0;

    std::int64_t const period_ns = barrels * toNanos(weapon::describe(weapon).cooldown);
    if (period_ns <= 0) return 0.0;
    std::int64_t const t_ns = toNanos(now);
    std::int64_t const wrapped = ((t_ns % period_ns) + period_ns) % period_ns;
    double const fraction = static_cast<double>(wrapped) / static_cast<double>(period_ns);
    return 2.0 * std::numbers::pi_v<double> * fraction;
}

/// \brief Crossbow spin angle in radians for the weapon in `slot` (PLAN-impaler, Design "Spin"):
///   0 for a non-crossbow weapon (`crossbowLimbCount(w) <= 0`) or a full magazine (`fired == 0`
///   below). Otherwise, with `step = 2*pi / limbs` and `fired = magazineRounds(spec.type) -
///   state.slots.magazine_rounds[slot]`: while `state.slots.magazine_reload_remaining[slot] > 0`
///   the angle is frozen at `step * fired` (the crossbow rearms in place); otherwise it is `step *
///   (fired - 1 + progress)` with `progress = spec.cooldown > 0 ? clamp(1 -
///   state.slots.cooldown_remaining[slot] / spec.cooldown, 0, 1) : 1` -- one step advances
///   smoothly over each burst interval. `progress` is clamped because a weapon switch may leave the
///   slot's cooldown above `spec.cooldown` (physics/state.hpp `AgentSlots::cooldown_remaining`),
///   so the angle never runs backward. Wrapped to [0, 2*pi). Positive is counter-clockwise looking
///   along `forward` (right-hand rotation about `forward`), matching `weaponPartPoses`' own `roll`
///   convention. Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] inline double crossbowSpinAngle(PlayerState const& state, InventorySlot slot) {
    std::size_t const i = static_cast<std::size_t>(slot);
    weapon::WeaponType const weapon = state.loadout.weapons[i];
    int const limbs = crossbowLimbCount(weapon);
    if (limbs <= 0) return 0.0;

    weapon::WeaponDescription const& spec = weapon::describe(weapon);
    double const step = 2.0 * std::numbers::pi_v<double> / static_cast<double>(limbs);
    std::uint8_t const fired =
        static_cast<std::uint8_t>(magazineRounds(spec.type) - state.slots.magazine_rounds[i]);
    if (fired == 0) return 0.0;

    double angle;
    if (state.slots.magazine_reload_remaining[i] > 0 * ns) {
        angle = step * static_cast<double>(fired);
    } else {
        std::int64_t const cooldown_ns = toNanos(spec.cooldown);
        std::int64_t const remaining_ns = toNanos(state.slots.cooldown_remaining[i]);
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

namespace detail {

/// \brief `feet + heading.right * o.right + heading.horizontal * o.forward + world_up * o.up`
///   for `o` in the body frame (origin at the feet, `state.body.position`; `right`/`forward` along
///   the horizontal heading, `up` world up). Independent of pitch. Shared with arm_pose.hpp and
///   the thruster drawing.
[[nodiscard]] inline Vec3<Length> bodyPoint(PlayerState const& state, HeadingBasis const& heading,
                                            FrameOffsetMm o) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    return feet + heading.right * MilliMeterF64{o.right} +
           heading.horizontal * MilliMeterF64{o.forward} + world_up * MilliMeterF64{o.up};
}

}  // namespace detail

/// \brief The resting box of the weapon in `slot`: `half_extents` from `weaponBoxHalfExtents`;
///   `right = detail::headingBasis(aim_dir).right`;
///   `forward = world_up * cos(tilt) - heading.horizontal * sin(tilt)`;
///   `up = cross(forward, right)`; `center = rear_face_world + forward * half_extents.z`, where
///   `rear_face_world = bodyPoint(state, heading, p.rear_face)`, `tilt = p.back_tilt`, and `p` is
///   the idle position (`suitGeometry(state.suit_type).idle`, //unbound/modelling:suit) of
///   `idleMount(category of the weapon)`. For `k_back`, `p` is `idle.back[slot index - 1]`
///   (`k_weapon_1` -> 0 .. `k_weapon_4` -> 3).
/// \pre `aim_dir` unit; `slot` is `k_melee` or `k_weapon_1..4` and occupied (the arm-slot weapon
///   rests in the utility arm, `armWeaponBoxPose`).
/// \detail Depends on `aim_dir` only through its horizontal heading (pitch-invariant). A melee or
///   sidearm box stands upright at the hip, a small or medium one in the back stack, a large one
///   tilted behind the left shoulder.
[[nodiscard]] inline WeaponBoxPose idleWeaponPose(PlayerState const& state,
                                                  Vec3<double> const& aim_dir, InventorySlot slot) {
    weapon::WeaponType const weapon = state.loadout.weapons[static_cast<std::size_t>(slot)];
    IdlePositions const& idle = suitGeometry(state.suit_type).idle;
    IdlePosition position = idle.left_side;
    switch (idleMount(weapon::describe(weapon).category)) {
        case IdleMount::k_left_side:
            position = idle.left_side;
            break;
        case IdleMount::k_right_side:
            position = idle.right_side;
            break;
        case IdleMount::k_back:
            position = idle.back[static_cast<std::size_t>(slot) - 1];
            break;
        case IdleMount::k_left_shoulder_stowed:
            position = idle.left_shoulder_stowed;
            break;
    }

    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    double const tilt_rad = static_cast<double>(position.back_tilt.numerical_value_in(deg)) *
                            std::numbers::pi_v<double> / 180.0;
    Vec3<double> const forward =
        world_up * std::cos(tilt_rad) - heading.horizontal * std::sin(tilt_rad);
    Vec3<double> const right = heading.right;
    Vec3<double> const up = cross(forward, right);
    Vec3<Length> const half_extents = weaponFrameVec(weaponBoxHalfExtents(weapon));
    Vec3<Length> const center =
        detail::bodyPoint(state, heading, position.rear_face) + forward * half_extents.z;
    return WeaponBoxPose{center, forward, right, up, half_extents};
}

/// \brief Fraction of the swap elapsed at `now`: 1 when `state.slots.switched_at` is empty;
///   otherwise `clamp((now - switched_at) / suit::describe(state.suit_type).slot_switch_duration,
///   0, 1)`. It reaches 1 on the first tick the switch gate admits a fire of the new slot, so the
///   weapon arrives at its firing position exactly when it is ready.
/// \pre `now >= *state.slots.switched_at` when set.
[[nodiscard]] inline double slotSwitchProgress(PlayerState const& state, TickPoint now) {
    if (!state.slots.switched_at.has_value()) return 1.0;
    double const elapsed_ns = static_cast<double>(toNanos(now - *state.slots.switched_at));
    double const duration_ns =
        static_cast<double>(toNanos(suit::describe(state.suit_type).slot_switch_duration));
    return std::clamp(elapsed_ns / duration_ns, 0.0, 1.0);
}

/// \brief `from` at `t == 0`, `to` at `t == 1`, in between a lerp of `center` and of the
///   `forward`/`right` axes re-orthonormalised (`forward` normalised, `right` made orthogonal to
///   it and normalised, `up = cross(right, forward)`); `half_extents` are `to`'s. `t` is clamped
///   to [0, 1]. If a lerped axis is shorter than 1e-6 (anti-parallel ends) the basis is `to`'s.
///   The result's axes are always unit length and mutually orthogonal.
[[nodiscard]] inline WeaponBoxPose blendWeaponPose(WeaponBoxPose const& from,
                                                   WeaponBoxPose const& to, double t) {
    double const clamped_t = std::clamp(t, 0.0, 1.0);
    Vec3<Length> const center = from.center + (to.center - from.center) * clamped_t;
    Vec3<double> const forward_lerp = from.forward * (1.0 - clamped_t) + to.forward * clamped_t;
    Vec3<double> const right_lerp = from.right * (1.0 - clamped_t) + to.right * clamped_t;

    Vec3<double> forward = to.forward;
    Vec3<double> right = to.right;
    Vec3<double> up = to.up;
    double const forward_len = magnitude(forward_lerp);
    if (forward_len >= 1e-6) {
        Vec3<double> const forward_unit = forward_lerp * (1.0 / forward_len);
        Vec3<double> const right_ortho = right_lerp - forward_unit * dot(right_lerp, forward_unit);
        double const right_len = magnitude(right_ortho);
        if (right_len >= 1e-6) {
            forward = forward_unit;
            right = right_ortho * (1.0 / right_len);
            up = cross(right, forward);
        }
    }
    return WeaponBoxPose{center, forward, right, up, to.half_extents};
}

/// \brief Progress of the melee swing in flight or fading, per the "Melee swing" section:
///   `nullopt` when `state.melee.cooldown_remaining <= 0`, else `clamp((cooldown - remaining) /
///   swing, 0, 1)` with `cooldown`/`swing` from `meleeOf` of the weapon in the melee slot.
[[nodiscard]] inline std::optional<double> meleeSwingProgress(PlayerState const& state) {
    if (state.melee.cooldown_remaining <= 0 * ns) return std::nullopt;
    weapon::WeaponType const melee_weapon =
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(melee_weapon);
    if (spec.swing <= 0 * ns) return std::nullopt;
    NanosecondI64 const elapsed = meleeCooldown(melee_weapon) - state.melee.cooldown_remaining;
    double const progress =
        static_cast<double>(toNanos(elapsed)) / static_cast<double>(toNanos(spec.swing));
    return std::clamp(progress, 0.0, 1.0);
}

/// \brief The blade slab at swing `progress` in [0, 1]: tilted to the swing plane latched at
///   (`state.melee.swing_yaw`, `state.melee.swing_pitch`) -- `forward =
///   meleeSwingDirection(swing_yaw, swing_pitch, half_angle - 2 * half_angle * progress)` (left
///   end at 0, right end at 1), pivot `eyePoint - (0, 0, k_melee_pivot_below_eye_mm)`, spanning
///   the pivot to `meleeOf(...).range` (`half_extents.z = range / 2`), blade half
///   width/height from `weaponBoxHalfExtents` of the melee slot's own occupant (PLAN-night8-shock-
///   lance: the shock lance shares the blade's own box, so this reads identically for either).
///   `up = meleeSwingNormal(swing_yaw, swing_pitch)`, `right = forward x up` -- at
///   `swing_pitch == 0` this reduces exactly to the old horizontal fan (`up` world up,
///   `right = (sin yaw, -cos yaw, 0)`).
/// \pre `progress` in [0, 1].
[[nodiscard]] inline WeaponBoxPose meleeBladePose(PlayerState const& state, double progress) {
    weapon::WeaponType const melee_weapon =
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(melee_weapon);
    double const swing_yaw = yawFromQuantum(state.melee.swing_yaw);
    double const swing_pitch = pitchFromQuantum(state.melee.swing_pitch);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    double const sweep = half_angle - 2.0 * half_angle * progress;

    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    Vec3<double> const forward = meleeSwingDirection(swing_yaw, swing_pitch, sweep);
    Vec3<double> const up = meleeSwingNormal(swing_yaw, swing_pitch);
    Vec3<double> const right = cross(forward, up);

    Vec3<Length> const silhouette = weaponFrameVec(weaponBoxHalfExtents(melee_weapon));
    Vec3<Length> const half_extents{silhouette.x, silhouette.y, spec.range * 0.5};
    Vec3<Length> const center = pivot + forward * (spec.range * 0.5);
    return WeaponBoxPose{center, forward, right, up, half_extents};
}

/// \brief Every box to draw for `state` this frame, indexed by `InventorySlot`; `nullopt` for a
///   slot holding `k_none` and, always, for `InventorySlot::k_arm` (PLAN-weapon-presentation: the
///   arm-slot weapon's box is `arm_pose.hpp`'s `armWeaponBoxPose`, hand-attached rather than
///   mount-based -- callers draw it separately, the same way they draw the arm itself).
/// \detail Per other occupied slot: the melee slot -> `meleeBladePose` while `meleeSwingProgress`
///   is below 1, else its idle pose (`idleWeaponPose`); the current slot ->
///   `blendWeaponPose(idle, heldWeaponPose(state, aim_dir), slotSwitchProgress(state, now))`;
///   `slots.previous` (when it differs from `slots.current`, is occupied and
///   `slotSwitchProgress(state, now) < 1`) -> `blendWeaponPose(firingWeaponPose(state, aim_dir,
///   previous), idle, slotSwitchProgress(state, now))`;
///   every other slot -> its idle pose. Colour is the caller's
///   (`weaponColor(state.loadout.weapons[i])`). Pure; both renderers draw exactly this set (plus
///   their own separate `armWeaponBoxPose` draw).
/// \pre `aim_dir` is a unit vector; `state.slots.current`, `state.slots.previous` <
///   `k_inventory_slot_count`.
[[nodiscard]] inline std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count>
weaponBoxPoses(PlayerState const& state, Vec3<double> const& aim_dir, TickPoint now) {
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> result{};
    double const progress = slotSwitchProgress(state, now);
    std::optional<double> const swing = meleeSwingProgress(state);

    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (state.loadout.weapons[i] == weapon::WeaponType::k_none) continue;
        auto const slot = static_cast<InventorySlot>(i);
        if (slot == InventorySlot::k_arm) continue;

        if (slot == InventorySlot::k_melee) {
            result[i] = (swing.has_value() && *swing < 1.0) ? meleeBladePose(state, *swing)
                                                            : idleWeaponPose(state, aim_dir, slot);
            continue;
        }

        if (i == state.slots.current) {
            WeaponBoxPose const idle = idleWeaponPose(state, aim_dir, slot);
            WeaponBoxPose const held = heldWeaponPose(state, aim_dir);
            result[i] = blendWeaponPose(idle, held, progress);
            continue;
        }

        if (state.slots.previous != state.slots.current && i == state.slots.previous &&
            progress < 1.0) {
            WeaponBoxPose const held_as_if_current = firingWeaponPose(state, aim_dir, slot);
            WeaponBoxPose const idle = idleWeaponPose(state, aim_dir, slot);
            result[i] = blendWeaponPose(held_as_if_current, idle, progress);
            continue;
        }

        result[i] = idleWeaponPose(state, aim_dir, slot);
    }
    return result;
}

}  // namespace unbound
