/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/tube_switch.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/hand_carry.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_shape.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/slot_path.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;

/// \brief Spline samples per Catmull-Rom segment for the arc-length table.
constexpr std::size_t k_arc_samples = 32;

/// \brief The most keys a leg's path has (the incoming and outgoing paths: two or three).
constexpr std::size_t k_max_leg_keys = 3;

/// \brief The most entries of a leg's arc table: the start plus `k_arc_samples` per segment.
constexpr std::size_t k_max_leg_arc_entries = 1 + (k_arc_samples * (k_max_leg_keys - 1));

/// \brief `v` in mm.
V mmOf(Vec3<Length> const& v) {
    return V{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief `v` (mm) as lengths.
Vec3<Length> lengthOf(V const& v) {
    return Vec3<Length>{MilliMeterF64{v.x * mm}, MilliMeterF64{v.y * mm}, MilliMeterF64{v.z * mm}};
}

/// \brief `d` as a unit vector (right, forward, up components).
V unitOf(DirectionMilli d) {
    return normalized(
        V{static_cast<double>(d.right), static_cast<double>(d.forward), static_cast<double>(d.up)});
}

/// \brief A unit quaternion (w, x, y, z).
struct Quat {
    double w;
    double x;
    double y;
    double z;
};

/// \brief The rotation taking the world axes onto the orthonormal frame `(right, forward, up)` as
///   (x, y, z) columns.
Quat quatOf(V const& r, V const& f, V const& u) {
    double const m00 = r.x;
    double const m01 = f.x;
    double const m02 = u.x;
    double const m10 = r.y;
    double const m11 = f.y;
    double const m12 = u.y;
    double const m20 = r.z;
    double const m21 = f.z;
    double const m22 = u.z;
    double const trace = m00 + m11 + m22;
    Quat q{};
    if (trace > 0.0) {
        double const s = std::sqrt(trace + 1.0) * 2.0;
        q = {0.25 * s, (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s};
    } else if (m00 > m11 && m00 > m22) {
        double const s = std::sqrt(1.0 + m00 - m11 - m22) * 2.0;
        q = {(m21 - m12) / s, 0.25 * s, (m01 + m10) / s, (m02 + m20) / s};
    } else if (m11 > m22) {
        double const s = std::sqrt(1.0 + m11 - m00 - m22) * 2.0;
        q = {(m02 - m20) / s, (m01 + m10) / s, 0.25 * s, (m12 + m21) / s};
    } else {
        double const s = std::sqrt(1.0 + m22 - m00 - m11) * 2.0;
        q = {(m10 - m01) / s, (m02 + m20) / s, (m12 + m21) / s, 0.25 * s};
    }
    double const n = std::sqrt((q.w * q.w) + (q.x * q.x) + (q.y * q.y) + (q.z * q.z));
    return {q.w / n, q.x / n, q.y / n, q.z / n};
}

/// \brief `v` rotated by `q`.
V rotated(Quat const& q, V const& v) {
    V const u{q.x, q.y, q.z};
    V const t = cross(u, v) * 2.0;
    return v + t * q.w + cross(u, t);
}

/// \brief The shortest-arc slerp of `a` and `b` at `s`.
Quat slerp(Quat const& a, Quat b, double s) {
    double d = (a.w * b.w) + (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
    if (d < 0.0) {
        b = {-b.w, -b.x, -b.y, -b.z};
        d = -d;
    }
    double wa = 1.0 - s;
    double wb = s;
    if (d < 0.9995) {
        double const angle = std::acos(std::clamp(d, -1.0, 1.0));
        double const sin_angle = std::sin(angle);
        wa = std::sin((1.0 - s) * angle) / sin_angle;
        wb = std::sin(s * angle) / sin_angle;
    }
    Quat q{(wa * a.w) + (wb * b.w), (wa * a.x) + (wb * b.x), (wa * a.y) + (wb * b.y),
           (wa * a.z) + (wb * b.z)};
    double const n = std::sqrt((q.w * q.w) + (q.x * q.x) + (q.y * q.y) + (q.z * q.z));
    return {q.w / n, q.x / n, q.y / n, q.z / n};
}

/// \brief One path key: the anchor (rear-face centre, mm), the muzzle face centre (mm) and the
///   frame.
struct Key {
    V anchor;
    V muzzle;
    V forward;
    V right;
    V up;
};

/// \brief `box`'s key: its rear-face centre and axes.
Key keyOf(WeaponBoxPose const& box) {
    return Key{.anchor = mmOf(box.center - box.forward * box.half_extents.z),
               .muzzle = mmOf(box.center + box.forward * box.half_extents.z),
               .forward = box.forward,
               .right = box.right,
               .up = box.up};
}

/// \brief The centripetal Catmull-Rom point of segment `i` of `points` at `u` (Barry-Goldman,
///   knot spacing the square root of the chord), the phantom ends the end points reflected through
///   their neighbours.
V catmullRom(std::span<V const> points, std::size_t i, double u) {
    std::size_t const n = points.size();
    V const p1 = points[i];
    V const p2 = points[i + 1];
    V const p0 = i == 0 ? (p1 * 2.0) - p2 : points[i - 1];
    V const p3 = i + 2 < n ? points[i + 2] : (p2 * 2.0) - p1;
    auto const knot = [](V const& a, V const& b) {
        return std::max(std::sqrt(magnitude(b - a)), 1e-6);
    };
    double const t0 = 0.0;
    double const t1 = t0 + knot(p0, p1);
    double const t2 = t1 + knot(p1, p2);
    double const t3 = t2 + knot(p2, p3);
    double const t = t1 + ((t2 - t1) * u);
    V const a1 = (p0 * ((t1 - t) / (t1 - t0))) + (p1 * ((t - t0) / (t1 - t0)));
    V const a2 = (p1 * ((t2 - t) / (t2 - t1))) + (p2 * ((t - t1) / (t2 - t1)));
    V const a3 = (p2 * ((t3 - t) / (t3 - t2))) + (p3 * ((t - t2) / (t3 - t2)));
    V const b1 = (a1 * ((t2 - t) / (t2 - t0))) + (a2 * ((t - t0) / (t2 - t0)));
    V const b2 = (a2 * ((t3 - t) / (t3 - t1))) + (a3 * ((t - t1) / (t3 - t1)));
    return (b1 * ((t2 - t) / (t2 - t1))) + (b2 * ((t - t1) / (t2 - t1)));
}

/// \brief The pose at leg share `s` in [0, 1] of the leg over segments `[first, last)` of the path
///   `keys`: the driven point (each key's anchor, or each key's muzzle face centre when
///   `by_muzzle`) at uniform arc-length speed along the spline through those points, the frame
///   slerped by the segment parameter. The result's `anchor` (or `muzzle` when `by_muzzle`) is the
///   driven point. The arc table lives in fixed buffers, so the call does not allocate.
///   A path longer than `k_max_leg_keys` does not compile.
/// \pre `first < last < N`.
template <std::size_t N>
    requires(N <= k_max_leg_keys)
Key legPose(std::array<Key, N> const& keys, std::size_t first, std::size_t last, double s,
            bool by_muzzle = false) {
    std::array<V, k_max_leg_keys> point_buffer{};
    for (std::size_t i = 0; i < keys.size(); ++i) {
        point_buffer[i] = by_muzzle ? keys[i].muzzle : keys[i].anchor;
    }
    std::span<V const> const points(point_buffer.data(), keys.size());
    std::array<double, k_max_leg_arc_entries> length_buffer{};
    std::array<std::pair<std::size_t, double>, k_max_leg_arc_entries> param_buffer{};
    std::size_t count = 1;
    param_buffer[0] = {first, 0.0};
    for (std::size_t seg = first; seg < last; ++seg) {
        V previous = catmullRom(points, seg, 0.0);
        for (std::size_t k = 1; k <= k_arc_samples; ++k) {
            double const u = static_cast<double>(k) / static_cast<double>(k_arc_samples);
            V const point = catmullRom(points, seg, u);
            length_buffer[count] = length_buffer[count - 1] + magnitude(point - previous);
            param_buffer[count] = {seg, u};
            ++count;
            previous = point;
        }
    }
    std::span<double const> const lengths(length_buffer.data(), count);
    std::span<std::pair<std::size_t, double> const> const params(param_buffer.data(), count);
    double const total = lengths.back();
    double const target = std::clamp(s, 0.0, 1.0) * total;
    std::size_t seg = first;
    double u = 0.0;
    if (total <= 1e-9) {
        seg = first;
        u = std::clamp(s, 0.0, 1.0);
    } else {
        auto const it = std::lower_bound(lengths.begin(), lengths.end(), target);
        auto const index = static_cast<std::size_t>(std::distance(lengths.begin(), it));
        if (index == 0) {
            seg = params[0].first;
            u = params[0].second;
        } else {
            std::size_t const hi = std::min(index, lengths.size() - 1);
            std::size_t const lo = hi - 1;
            double const span = lengths[hi] - lengths[lo];
            double const w = span > 1e-12 ? (target - lengths[lo]) / span : 0.0;
            seg = params[hi].first;
            double const u_lo = params[lo].first == seg ? params[lo].second : 0.0;
            u = u_lo + ((params[hi].second - u_lo) * w);
        }
    }
    if (seg >= last) {
        seg = last - 1;
        u = 1.0;
    }
    Key const& a = keys[seg];
    Key const& b = keys[seg + 1];
    Quat const q = slerp(quatOf(a.right, a.forward, a.up), quatOf(b.right, b.forward, b.up), u);
    V const forward = normalized(rotated(q, V{0.0, 1.0, 0.0}));
    V const up = normalized(rotated(q, V{0.0, 0.0, 1.0}));
    V const driven = catmullRom(points, seg, u);
    return Key{.anchor = driven,
               .muzzle = driven,
               .forward = forward,
               .right = normalized(cross(forward, up)),
               .up = up};
}

/// \brief The box of `weapon` with half extents `half_extents` on `key`.
WeaponBoxPose boxOn(Key const& key, Vec3<Length> const& half_extents) {
    return WeaponBoxPose{.center = lengthOf(key.anchor) + key.forward * half_extents.z,
                         .forward = key.forward,
                         .right = key.right,
                         .up = key.up,
                         .half_extents = half_extents};
}

/// \brief The box with half extents `half_extents` whose muzzle face centre is `key.muzzle`.
WeaponBoxPose boxOnMuzzle(Key const& key, Vec3<Length> const& half_extents) {
    return WeaponBoxPose{.center = lengthOf(key.muzzle) - key.forward * half_extents.z,
                         .forward = key.forward,
                         .right = key.right,
                         .up = key.up,
                         .half_extents = half_extents};
}

/// \brief The envelope of `weapon` at open fraction `open`: the folded envelope blended linearly
///   toward the held one.
Vec3<Length> envelopeOf(weapon::WeaponType weapon, double open) {
    Vec3<Length> const folded = weaponFrameVec(weaponFoldedHalfExtents(weapon));
    Vec3<Length> const held = detail::heldGunHalfExtents(weapon);
    return folded + ((held - folded) * std::clamp(open, 0.0, 1.0));
}

/// \brief `x` with the linear share `a` toward `y`.
V lerp(V const& x, V const& y, double a) { return x + ((y - x) * std::clamp(a, 0.0, 1.0)); }

/// \brief The share of `[from, to]` that `p` has covered, clamped to [0, 1].
double shareOf(double p, double from, double to) {
    return std::clamp((p - from) / (to - from), 0.0, 1.0);
}

/// \brief The smoothstep `u^2 (3 - 2u)` of `u` clamped to [0, 1].
double ease(double u) {
    double const t = std::clamp(u, 0.0, 1.0);
    return t * t * (3.0 - (2.0 * t));
}

/// \brief Bezier parameter steps of the tube leg's arc-length table.
constexpr int k_tube_arc_steps = 64;

/// \brief The point at arc-length share `a` in [0, 1] along the quadratic Bezier `p0 -> k -> p1`,
///   its length tabulated on `k_tube_arc_steps` equal parameter steps and inverted linearly
///   between them.
V bezierAtArcShare(V const& p0, V const& k, V const& p1, double a) {
    auto const at = [&](double t) {
        double const r = 1.0 - t;
        return (p0 * (r * r)) + (k * (2.0 * r * t)) + (p1 * (t * t));
    };
    std::array<double, k_tube_arc_steps + 1> lengths{};
    V previous = p0;
    for (int i = 1; i <= k_tube_arc_steps; ++i) {
        V const point = at(static_cast<double>(i) / k_tube_arc_steps);
        lengths[static_cast<std::size_t>(i)] =
            lengths[static_cast<std::size_t>(i - 1)] + magnitude(point - previous);
        previous = point;
    }
    double const target = std::clamp(a, 0.0, 1.0) * lengths.back();
    std::size_t i = 1;
    while (i < lengths.size() - 1 && lengths[i] < target) ++i;
    double const span = lengths[i] - lengths[i - 1];
    double const w = span > 1e-12 ? (target - lengths[i - 1]) / span : 0.0;
    return at((static_cast<double>(i - 1) + w) / k_tube_arc_steps);
}

/// \brief The tube leg `L(stow, hand, offset, lift_mm, side_sign, s)` of `tubeSwitchPosesAt`: the
///   box at leg share `s` (0 the stow box, 1 the hand key's box) of a gun whose gun-frame pivot is
///   `offset` (mm about the folded centre), pulled `lift_mm` along `-F` off its stow, turned about
///   the pivot and arced round the hip, on the chest bone `chest` (`R`, `F` its right and forward
///   axes). `stow` and `hand` are folded boxes; the result has `stow`'s half extents.
WeaponBoxPose tubeLegBox(WeaponBoxPose const& stow, WeaponBoxPose const& hand, V const& offset,
                         double lift_mm, double side_sign, BoneFrame const& chest, double s) {
    V const right_w = boneDirection(chest, V{1.0, 0.0, 0.0});
    V const forward_w = boneDirection(chest, V{0.0, 1.0, 0.0});
    V const up_w = normalized(cross(right_w, forward_w));
    auto const pivot_of = [&](WeaponBoxPose const& box) {
        return mmOf(box.center) + (box.right * offset.x) + (box.forward * offset.y) +
               (box.up * offset.z);
    };
    V const p_s = pivot_of(stow);
    V const p_h = pivot_of(hand);
    V const p_l = p_s - (forward_w * lift_mm);
    V const d = p_h - p_l;
    V const control = p_l + (right_w * (side_sign * std::max(side_sign * dot(d, right_w), 0.0))) +
                      (up_w * dot(d, up_w));
    V pivot = p_l;
    if (s <= k_tube_lift_end) {
        pivot = p_s + ((p_l - p_s) * ease(s / k_tube_lift_end));
    } else if (s >= k_tube_arc_start) {
        pivot = bezierAtArcShare(p_l, control, p_h,
                                 ease((s - k_tube_arc_start) / (1.0 - k_tube_arc_start)));
    }
    double const turn = ease((s - k_tube_turn_start) / (k_tube_turn_end - k_tube_turn_start));
    Quat const q = slerp(quatOf(stow.right, stow.forward, stow.up),
                         quatOf(hand.right, hand.forward, hand.up), turn);
    V const forward = normalized(rotated(q, V{0.0, 1.0, 0.0}));
    V const up = normalized(rotated(q, V{0.0, 0.0, 1.0}));
    V const right = normalized(cross(forward, up));
    V const center = pivot - ((right * offset.x) + (forward * offset.y) + (up * offset.z));
    return WeaponBoxPose{.center = lengthOf(center),
                         .forward = forward,
                         .right = right,
                         .up = up,
                         .half_extents = stow.half_extents};
}

/// \brief `a` and `b` blended by `s` and normalised (`b` when the blend vanishes).
V blendedDirection(V const& a, V const& b, double s) {
    V const mixed = lerp(a, b, s);
    return magnitude(mixed) < 1e-9 ? b : normalized(mixed);
}

/// \brief `v` rotated by `angle` (rad, right-handed) about the unit axis `u` (Rodrigues).
V rotatedAbout(V const& v, V const& u, double angle) {
    return (v * std::cos(angle)) + (cross(u, v) * std::sin(angle)) +
           (u * (dot(u, v) * (1.0 - std::cos(angle))));
}

/// \brief The direction `s` (clamped to [0, 1]) of the way from `a` to `b`, turning about `axis`.
/// \detail The parts of `a` and `b` across `axis` turn into each other by their signed angle
///   about it (exactly opposite parts by `+pi`, right-handed), their lengths blend linearly, and
///   the parts along `axis` blend linearly; the sum is normalised (`b` when it vanishes). Falls
///   back to `blendedDirection` when `axis` is zero or either direction lies along it.
V turnedDirection(V const& a, V const& b, double s, V const& axis) {
    if (magnitude(axis) < 1e-9) return blendedDirection(a, b, s);
    V const u = normalized(axis);
    V const a_perp = a - (u * dot(a, u));
    V const b_perp = b - (u * dot(b, u));
    double const la = magnitude(a_perp);
    double const lb = magnitude(b_perp);
    if (la < 1e-9 || lb < 1e-9) return blendedDirection(a, b, s);
    V const ah = a_perp * (1.0 / la);
    V const bh = b_perp * (1.0 / lb);
    double phi = std::atan2(dot(u, cross(ah, bh)), dot(ah, bh));
    if (std::abs(phi) > std::numbers::pi - 1e-6) phi = std::numbers::pi;
    double const t = std::clamp(s, 0.0, 1.0);
    V const in_plane = rotatedAbout(ah, u, phi * t) * (la + ((lb - la) * t));
    V const along = u * (dot(a, u) + ((dot(b, u) - dot(a, u)) * t));
    V const mixed = in_plane + along;
    return magnitude(mixed) < 1e-9 ? b : normalized(mixed);
}

/// \brief One tube end: the point (mm), its tangent, whether it holds the gun, and the axis a
///   moving end's tangent turns about (the held gun's up; zero when free).
struct TubeEnd {
    V point;
    V tangent;
    bool attached;
    V axis{0.0, 0.0, 0.0};
};

/// \brief The stow slots of the guns a switch moves on the tube paths, before the progress test.
struct TubeEngagement {
    std::optional<StowSlot> incoming;
    std::optional<StowSlot> outgoing;
    InventorySlot outgoing_slot = InventorySlot::k_melee;
    bool outgoing_from_carry = false;
};

/// \brief Which tube-stowed guns the latest switch of `state` moves: `incoming` is
///   `tubeSlotOf(state, current)` unless `drawnFromCarry(state, presentation)` (the gun rises out
///   of the hand carry); `outgoing` is `tubeSlotOf(state, previous)` when `previous_slot` differs
///   from the current slot and is not `carriedHandSlot(state, presentation)` (the kept gun goes to
///   the carry, not to its stow); else `tubeSlotOf(state, X)` with `X = carryPutAwaySlot(state,
///   presentation)` when engaged (the kept gun is put away from the carry); else empty.
///   `outgoing_slot` is the slot `outgoing` belongs to, `outgoing_from_carry` whether it is `X`.
TubeEngagement tubeEngagement(PlayerState const& state, AgentPresentation const& presentation) {
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    auto const previous = static_cast<InventorySlot>(presentation.previous_slot);
    TubeEngagement engagement;
    if (!drawnFromCarry(state, presentation)) engagement.incoming = tubeSlotOf(state, current);
    if (presentation.previous_slot != state.live.slots.current &&
        carriedHandSlot(state, presentation) != previous) {
        engagement.outgoing = tubeSlotOf(state, previous);
        engagement.outgoing_slot = previous;
    }
    if (!engagement.outgoing.has_value()) {
        if (std::optional<InventorySlot> const put_away = carryPutAwaySlot(state, presentation)) {
            engagement.outgoing = tubeSlotOf(state, *put_away);
            engagement.outgoing_slot = *put_away;
            engagement.outgoing_from_carry = true;
        }
    }
    return engagement;
}

}  // namespace

std::optional<StowSlot> tubeSlotOf(PlayerState const& state, InventorySlot slot) {
    if (state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] == weapon::WeaponType::k_none) {
        return std::nullopt;
    }
    return tubeStowSlot(carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot));
}

WeaponBoxPose tubeKeyPose(PlayerState const& state, WeaponAim const& aim, InventorySlot slot,
                          GunKey const& key, BodyMotion const& motion) {
    return tubeKeyPoseOn(state.spawn.suit_type, torsoSkeletonPose(state, aim.frame, motion),
                         state.spawn.loadout.weapons[static_cast<std::size_t>(slot)], key);
}

WeaponBoxPose tubeKeyPoseOn(suit::SuitType suit, SkeletonPose const& torso,
                            weapon::WeaponType weapon, GunKey const& key) {
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    V const forward_local = unitOf(key.forward);
    V const up_raw = unitOf(key.up);
    V const up_local = normalized(up_raw - forward_local * dot(up_raw, forward_local));
    V const forward = boneDirection(chest, forward_local);
    V const up = boneDirection(chest, up_local);
    Vec3<Length> const half_extents = weaponFrameVec(weaponFoldedHalfExtents(weapon));
    Vec3<Length> const anchor = restPointOn(suit, torso, Bone::k_chest, key.anchor);
    return WeaponBoxPose{.center = anchor + forward * half_extents.z,
                         .forward = forward,
                         .right = normalized(cross(forward, up)),
                         .up = up,
                         .half_extents = half_extents};
}

WeaponBoxPose tubeStowPose(PlayerState const& state, WeaponAim const& aim, InventorySlot slot,
                           BodyMotion const& motion) {
    std::optional<TubeSwitchKeys> const keys =
        tubeSwitchKeys(state.spawn.suit_type, *tubeSlotOf(state, slot),
                       state.spawn.loadout.weapons[static_cast<std::size_t>(slot)]);
    return tubeKeyPose(state, aim, slot, keys->stow, motion);
}

double tubeIncomingProgress(PlayerState const& state, TickPoint now) {
    if (!state.live.slots.switched_at.has_value()) return 1.0;
    double const elapsed = static_cast<double>(toNanos(now - *state.live.slots.switched_at));
    double const duration = static_cast<double>(
        toNanos(slotSwitchDuration(state.spawn.suit_type, state.spawn.loadout.weapons,
                                   static_cast<InventorySlot>(state.live.slots.current))));
    return std::clamp(elapsed / duration, 0.0, 1.0);
}

double tubeOutgoingProgress(PlayerState const& state, TickPoint now) {
    return handPutAwayProgress(state, now);
}

TubeGunPaths tubeGunPaths(PlayerState const& state, TickPoint now,
                          AgentPresentation const& presentation) {
    TubeGunPaths paths;
    std::array<std::optional<TubeGunPath>, k_stow_slot_count> stowing{};
    std::size_t stowing_count = 0;
    std::optional<InventorySlot> const kept = carriedHandSlot(state, presentation);
    std::optional<InventorySlot> const put_away = carryPutAwaySlot(state, presentation);
    bool const raised = drawnFromCarry(state, presentation);
    for (std::size_t i = toUnderlying(InventorySlot::k_weapon_1);
         i <= toUnderlying(InventorySlot::k_weapon_4); ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        std::optional<StowSlot> const stow = tubeSlotOf(state, slot);
        if (!stow.has_value()) continue;
        bool const current = i == state.live.slots.current;
        if (kept == slot || (current && raised)) continue;
        if (put_away == slot) {
            double const q = handPutAwayProgress(state, now);
            if (q < 1.0) {
                if (stowing_count == k_stow_slot_count) continue;
                stowing[stowing_count++] = TubeGunPath{.slot = slot,
                                                       .stow = *stow,
                                                       .kind = SlotPathKind::k_stow,
                                                       .p = q,
                                                       .reversed = false,
                                                       .from_carry = true};
                continue;
            }
        }
        std::optional<SlotPathPoint> const point = slotPathAt(state, presentation, slot, now);
        if (!point.has_value()) continue;
        double const duration = static_cast<double>(toNanos(slotPathDuration(
            state.spawn.suit_type, state.spawn.loadout.weapons, slot, point->kind)));
        TubeGunPath const path{.slot = slot,
                               .stow = *stow,
                               .kind = point->kind,
                               .p = static_cast<double>(toNanos(point->time)) / duration,
                               .reversed = point->reversed,
                               .from_carry = false};
        if (point->kind == SlotPathKind::k_stow) {
            if (stowing_count < k_stow_slot_count) stowing[stowing_count++] = path;
        } else if (current) {
            paths.incoming = path;
        } else {
            paths.returning[toUnderlying(*stow)] = path;
        }
    }
    if (stowing_count == 1) {
        paths.outgoing = stowing[0];
    } else if (stowing_count == 2) {
        TubeGunPath const& earlier = *stowing[0];
        TubeGunPath const& later = *stowing[1];
        bool const earlier_followed = earlier.reversed || (!later.reversed && earlier.p < later.p);
        paths.outgoing = earlier_followed ? earlier : later;
        paths.outgoing_other = earlier_followed ? later : earlier;
    }
    return paths;
}

SwitchGunPose tubeIncomingPoseOn(PlayerState const& state, WeaponAim const& aim, InventorySlot slot,
                                 TubeSwitchKeys const& keys, double p, BodyMotion const& motion) {
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    suit::SuitType const suit = state.spawn.suit_type;
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    WeaponBoxPose const hand_over = tubeKeyPoseOn(suit, torso, weapon, keys.hand_over);
    if (p < k_tube_in_end) {
        StowSlot const stow_slot = *tubeSlotOf(state, slot);
        return SwitchGunPose{
            .box = tubeLegBox(tubeKeyPoseOn(suit, torso, weapon, keys.stow), hand_over,
                              tubePivotOffset(suit, stow_slot, weapon, TubeSide::k_right),
                              static_cast<double>(keys.lift.numerical_value_in(mm)), 1.0,
                              torso.bones[toUnderlying(Bone::k_chest)],
                              std::max(p, 0.0) / k_tube_in_end),
            .holder = Holder::k_right_tube,
            .slot = slot,
            .p = p};
    }
    std::array<Key, 2> const path{keyOf(hand_over), keyOf(firingWeaponPose(state, aim, slot))};
    double const share = shareOf(p, k_tube_in_end, 1.0);
    return SwitchGunPose{.box = boxOn(legPose(path, 0, 1, share), envelopeOf(weapon, share)),
                         .holder = Holder::k_right_hand,
                         .slot = slot,
                         .p = p};
}

SwitchGunPose tubeOutgoingPoseOn(PlayerState const& state, WeaponAim const& aim, InventorySlot slot,
                                 TubeSwitchKeys const& keys, double p, BodyMotion const& motion,
                                 std::optional<WeaponBoxPose> const& start) {
    weapon::WeaponType const weapon = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    suit::SuitType const suit = state.spawn.suit_type;
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    WeaponBoxPose const hand_back = tubeKeyPoseOn(suit, torso, weapon, keys.hand_back);
    if (p >= k_hand_back_end) {
        StowSlot const stow_slot = *tubeSlotOf(state, slot);
        return SwitchGunPose{
            .box = tubeLegBox(tubeKeyPoseOn(suit, torso, weapon, keys.stow), hand_back,
                              tubePivotOffset(suit, stow_slot, weapon, TubeSide::k_left),
                              static_cast<double>(keys.lift.numerical_value_in(mm)), -1.0,
                              torso.bones[toUnderlying(Bone::k_chest)],
                              1.0 - shareOf(p, k_hand_back_end, 1.0)),
            .holder = Holder::k_left_tube,
            .slot = slot,
            .p = p};
    }
    std::array<Key, 3> path{keyOf(start.value_or(firingWeaponPose(state, aim, slot))),
                            keyOf(tubeKeyPoseOn(suit, torso, weapon, keys.take_over)),
                            keyOf(hand_back)};
    if (p < k_take_over_end) {
        double const share = std::max(p, 0.0) / k_take_over_end;
        return SwitchGunPose{
            .box = boxOn(legPose(path, 0, 1, share), envelopeOf(weapon, 1.0 - share)),
            .holder = Holder::k_right_hand,
            .slot = slot,
            .p = p};
    }
    if (start.has_value()) path[0] = keyOf(firingWeaponPose(state, aim, slot));
    return SwitchGunPose{
        .box = boxOnMuzzle(legPose(path, 1, 2, shareOf(p, k_take_over_end, k_hand_back_end), true),
                           envelopeOf(weapon, 0.0)),
        .holder = Holder::k_left_hand,
        .slot = slot,
        .p = p};
}

TubeSwitchPoses tubeSwitchPosesAt(PlayerState const& state, WeaponAim const& aim, double p_in,
                                  double p_out, BodyMotion const& motion,
                                  AgentPresentation const& presentation) {
    TubeSwitchPoses result;
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    TubeEngagement const engagement = tubeEngagement(state, presentation);
    std::optional<StowSlot> const& incoming_slot = engagement.incoming;
    if (incoming_slot.has_value() && p_in < 1.0) {
        result.incoming = tubeIncomingPoseOn(
            state, aim, current,
            *tubeSwitchKeys(state.spawn.suit_type, *incoming_slot,
                            state.spawn.loadout.weapons[static_cast<std::size_t>(current)]),
            p_in, motion);
    }
    InventorySlot const leaving = engagement.outgoing_slot;
    std::optional<StowSlot> const& outgoing_slot = engagement.outgoing;
    if (outgoing_slot.has_value() && p_out < 1.0) {
        std::optional<WeaponBoxPose> start;
        if (engagement.outgoing_from_carry) start = handCarryPose(state, aim, leaving, motion);
        result.outgoing = tubeOutgoingPoseOn(
            state, aim, leaving,
            *tubeSwitchKeys(state.spawn.suit_type, *outgoing_slot,
                            state.spawn.loadout.weapons[static_cast<std::size_t>(leaving)]),
            p_out, motion, start);
    }
    return result;
}

TubeSwitchPoses tubeSwitchPoses(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                                BodyMotion const& motion, AgentPresentation const& presentation) {
    TubeGunPaths const paths = tubeGunPaths(state, now, presentation);
    auto const keys_of = [&](TubeGunPath const& path) {
        return *tubeSwitchKeys(state.spawn.suit_type, path.stow,
                               state.spawn.loadout.weapons[static_cast<std::size_t>(path.slot)]);
    };
    TubeSwitchPoses result;
    if (paths.incoming.has_value()) {
        TubeGunPath const& g = *paths.incoming;
        result.incoming = tubeIncomingPoseOn(state, aim, g.slot, keys_of(g), g.p, motion);
    }
    for (std::size_t s = 0; s < k_stow_slot_count; ++s) {
        if (!paths.returning[s].has_value()) continue;
        TubeGunPath const& g = *paths.returning[s];
        result.returning[s] = tubeIncomingPoseOn(state, aim, g.slot, keys_of(g), g.p, motion);
    }
    auto const stow_pose = [&](std::optional<TubeGunPath> const& path) {
        std::optional<SwitchGunPose> pose;
        if (!path.has_value()) return pose;
        TubeGunPath const& g = *path;
        std::optional<WeaponBoxPose> start;
        if (g.from_carry) start = handCarryPose(state, aim, g.slot, motion);
        pose = tubeOutgoingPoseOn(state, aim, g.slot, keys_of(g), g.p, motion, start);
        return pose;
    };
    result.outgoing = stow_pose(paths.outgoing);
    result.outgoing_other = stow_pose(paths.outgoing_other);
    return result;
}

Vec3<Length> tubeAttachPoint(WeaponBoxPose const& box, weapon::WeaponType type, TubeSide side) {
    FrameOffsetMm const o =
        side == TubeSide::k_right ? tubeRearAttach(type) : tubeMuzzleAttach(type);
    return box.center + box.right * MilliMeterF64{o.right} + box.up * MilliMeterF64{o.up} +
           box.forward * MilliMeterF64{o.forward};
}

Vec3<Length> tubeGraspPoint(WeaponBoxPose const& box, weapon::WeaponType type, TubeSide side,
                            MilliMeterI32 radius, MilliMeterI32 right_offset) {
    FrameOffsetMm const o = tubeGraspOffset(type, side, radius, right_offset);
    return box.center + box.right * MilliMeterF64{o.right} + box.up * MilliMeterF64{o.up} +
           box.forward * MilliMeterF64{o.forward};
}

Vec3<double> tubePivotOffset(suit::SuitType suit, StowSlot slot, weapon::WeaponType weapon,
                             TubeSide side) {
    MilliMeterI32 const radius = tubeArm(suit, slot, side)->radius;
    FrameOffsetMm const h = weaponFoldedHalfExtents(weapon);
    double const r = static_cast<double>(radius.numerical_value_in(mm));
    double const b = tubeBendRadiusMm(radius);
    double const g =
        static_cast<double>(tubeGraspRight(suit, slot, weapon, radius).numerical_value_in(mm));
    double const along = static_cast<double>(h.forward.numerical_value_in(mm)) + b;
    return V{g, side == TubeSide::k_right ? -along : along,
             static_cast<double>(h.up.numerical_value_in(mm)) - r + b};
}

Vec3<Length> tubePivotPoint(WeaponBoxPose const& box, suit::SuitType suit, StowSlot slot,
                            weapon::WeaponType weapon, TubeSide side) {
    V const o = tubePivotOffset(suit, slot, weapon, side);
    MilliMeterF64 const folded_half{weaponFoldedHalfExtents(weapon).forward};
    Vec3<Length> const center = box.center - box.forward * (box.half_extents.z - folded_half);
    return center + box.right * MilliMeterF64{o.x * mm} + box.forward * MilliMeterF64{o.y * mm} +
           box.up * MilliMeterF64{o.z * mm};
}

double tubeLiftWeight(PlayerState const& state, TickPoint now,
                      AgentPresentation const& presentation) {
    TubeGunPaths const paths = tubeGunPaths(state, now, presentation);
    double weight = 0.0;
    auto const lift = [&](std::optional<TubeGunPath> const& g) {
        if (!g.has_value()) return;
        double const w =
            std::min({1.0, g->p / k_switch_lift_blend, (1.0 - g->p) / k_switch_lift_blend});
        weight = std::max(weight, std::clamp(w, 0.0, 1.0));
    };
    lift(paths.incoming);
    lift(paths.outgoing);
    lift(paths.outgoing_other);
    for (std::optional<TubeGunPath> const& g : paths.returning) lift(g);
    return weight;
}

std::vector<TubeCurve> tubeCurves(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                                  BodyMotion const& motion, AgentPresentation const& presentation) {
    std::vector<TubeCurve> curves;
    suit::SuitType const suit = state.spawn.suit_type;
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    auto const point = [&](FrameOffsetMm o) {
        return mmOf(restPointOn(suit, torso, Bone::k_chest, o));
    };
    auto const direction = [&](DirectionMilli d) { return boneDirection(chest, unitOf(d)); };
    V const back = boneDirection(chest, V{0.0, -1.0, 0.0});
    TubeSwitchPoses const poses = tubeSwitchPoses(state, aim, now, motion, presentation);
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    std::optional<InventorySlot> const kept = carriedHandSlot(state, presentation);

    for (std::size_t s = 0; s < k_stow_slot_count; ++s) {
        auto const stow_slot = static_cast<StowSlot>(s);
        std::optional<TubeArmGeometry> const right_tube =
            tubeArm(suit, stow_slot, TubeSide::k_right);
        if (!right_tube.has_value()) continue;
        std::optional<InventorySlot> gun_slot;
        for (std::size_t i = toUnderlying(InventorySlot::k_weapon_1);
             i <= toUnderlying(InventorySlot::k_weapon_4); ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            if (tubeSlotOf(state, slot) == stow_slot) {
                gun_slot = slot;
                break;
            }
        }
        for (TubeSide const side : {TubeSide::k_right, TubeSide::k_left}) {
            weapon::WeaponType const weapon =
                gun_slot.has_value()
                    ? state.spawn.loadout.weapons[static_cast<std::size_t>(*gun_slot)]
                    : weapon::WeaponType::k_none;
            TubeArmGeometry const tube = *tubeArm(suit, stow_slot, side);
            V const root = point(tube.base);
            V const root_tangent = direction(tube.base_tangent);
            TubeEnd const rest{
                .point = point(tube.rest_end), .tangent = root_tangent, .attached = false};
            TubeEnd end = rest;
            if (gun_slot.has_value()) {
                auto const on = [&](WeaponBoxPose const& box) {
                    return TubeEnd{
                        .point = mmOf(
                            tubeGraspPoint(box, weapon, side, tube.radius,
                                           tubeGraspRight(suit, stow_slot, weapon, tube.radius))),
                        .tangent = side == TubeSide::k_right ? box.forward : box.forward * -1.0,
                        .attached = true,
                        .axis = box.up};
                };
                auto const moving = [&](TubeEnd const& from, TubeEnd const& to, double a) {
                    V const axis = from.attached ? from.axis : to.axis;
                    return TubeEnd{.point = lerp(from.point, to.point, a),
                                   .tangent = turnedDirection(from.tangent, to.tangent, a, axis),
                                   .attached = false};
                };
                TubeSwitchKeys const keys = *tubeSwitchKeys(suit, stow_slot, weapon);
                std::optional<SwitchGunPose> drawing;
                if (poses.incoming.has_value() && poses.incoming->slot == *gun_slot) {
                    drawing = poses.incoming;
                } else if (poses.returning[s].has_value() &&
                           poses.returning[s]->slot == *gun_slot) {
                    drawing = poses.returning[s];
                }
                std::optional<SwitchGunPose> outgoing;
                if (poses.outgoing.has_value() && poses.outgoing->slot == *gun_slot) {
                    outgoing = poses.outgoing;
                } else if (poses.outgoing_other.has_value() &&
                           poses.outgoing_other->slot == *gun_slot) {
                    outgoing = poses.outgoing_other;
                }
                if (drawing.has_value()) {
                    double const p_in = drawing->p;
                    if (side == TubeSide::k_right) {
                        if (p_in < k_tube_in_end) {
                            end = on(drawing->box);
                        } else {
                            TubeEnd const released =
                                on(tubeKeyPose(state, aim, *gun_slot, keys.hand_over, motion));
                            double const a =
                                shareOf(p_in, k_tube_in_end, k_tube_in_end + k_tube_release_share);
                            V const away = released.point + back * k_tube_release_retreat_mm;
                            end = moving(released, rest, a);
                            end.point =
                                lerp(lerp(released.point, away, a), lerp(away, rest.point, a), a);
                        }
                    } else {
                        end = moving(on(tubeKeyPose(state, aim, *gun_slot, keys.stow, motion)),
                                     rest, shareOf(p_in, 0.0, k_tube_in_end));
                    }
                } else if (outgoing.has_value()) {
                    double const p_out = outgoing->p;
                    if (side == TubeSide::k_left) {
                        if (p_out >= k_hand_back_end) {
                            end = on(outgoing->box);
                        } else {
                            end = moving(
                                rest,
                                on(tubeKeyPose(state, aim, *gun_slot, keys.hand_back, motion)),
                                shareOf(p_out, k_hand_back_end - k_tube_in_end, k_hand_back_end));
                        }
                    } else {
                        end =
                            moving(rest, on(tubeKeyPose(state, aim, *gun_slot, keys.stow, motion)),
                                   shareOf(p_out, k_hand_back_end, 1.0));
                    }
                } else if (*gun_slot != current && gun_slot != kept) {
                    end = on(tubeStowPose(state, aim, *gun_slot, motion));
                }
            }
            curves.push_back(
                TubeCurve{.shape = tubeShapeBetween(root, root_tangent, end.point, end.tangent,
                                                    tubeBendRadiusMm(tube.radius)),
                          .radius_mm = static_cast<double>(tube.radius.numerical_value_in(mm)),
                          .base_flatten = static_cast<double>(tube.base_flatten),
                          .slot = stow_slot,
                          .side = side,
                          .attached = end.attached});
        }
    }
    return curves;
}

Vec3<double> tubeCurvePoint(TubeCurve const& curve, double t) {
    return tubeShapePoint(curve.shape, t);
}

}  // namespace unbound
