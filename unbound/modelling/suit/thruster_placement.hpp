/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// Where every thruster orb of a suit sits: the role set per suit and one fixed rule per role from
// the body proportions (`derivedThrusterLayout`), the layout's mirror pairs (`derivedThrusters`)
// and each orb's carrying bone. The fields of fire the rules are made for are thruster_field.hpp;
// the per-suit table is suit_geometry.hpp. Constexpr, integer mm.
namespace unbound {
inline namespace modelling {

/// \brief Capacity of one suit's orb table (`k_suit_thruster_tables` row); `thrusterEntries` says
///   how many entries are used.
inline constexpr std::size_t k_max_thrusters = 16;

/// \brief One right-twin orb of a layout: its role and centre in the body frame (`right > 0`).
struct ThrusterPlacement {
    ThrusterRole role;
    FrameOffsetMm center;
    constexpr bool operator==(ThrusterPlacement const&) const = default;
};

/// \brief Capacity of `ThrusterLayout::right`: one pair per `ThrusterRole`.
inline constexpr std::size_t k_max_thruster_pairs = 8;

/// \brief A suit's orbs: one ball radius, `pair_count` right twins in role order.
struct ThrusterLayout {
    MilliMeterI32 pod_radius;
    std::array<ThrusterPlacement, k_max_thruster_pairs> right;
    U8 pair_count;
};

/// \brief `2 * layout.pair_count`.
[[nodiscard]] constexpr U8 thrusterEntries(ThrusterLayout const& layout) {
    return static_cast<U8>(2 * I32{layout.pair_count});
}

/// \brief The orbs of `layout` in mirror pairs: entry `2q` is
/// `{mirroredAcrossRight(right[q].center),
///   pod_radius, k_left, right[q].role}`, entry `2q + 1` is `{right[q].center, pod_radius,
///   k_right, right[q].role}`; entries from `thrusterEntries(layout)` on are `{}`. Pure.
/// \pre `pair_count <= k_max_thruster_pairs`; every `right[q].center.right > 0`.
[[nodiscard]] constexpr std::array<ThrusterGeometry, k_max_thrusters> derivedThrusters(
    ThrusterLayout const& layout) {
    std::array<ThrusterGeometry, k_max_thrusters> thrusters{};
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        ThrusterPlacement const& twin = layout.right[q];
        thrusters[2 * q] = {.center = mirroredAcrossRight(twin.center),
                            .radius = layout.pod_radius,
                            .side = ThrusterSide::k_left,
                            .role = twin.role};
        thrusters[(2 * q) + 1] = {.center = twin.center,
                                  .radius = layout.pod_radius,
                                  .side = ThrusterSide::k_right,
                                  .role = twin.role};
    }
    return thrusters;
}

/// \brief Whether `role` is an orb set into a boot: true exactly for `k_heel_outer` and
///   `k_heel_inner`. Pure, constexpr.
[[nodiscard]] constexpr bool isHeelThruster(ThrusterRole role) {
    return role == ThrusterRole::k_heel_outer || role == ThrusterRole::k_heel_inner;
}

/// \brief Whether `role` is a main thruster: `k_main_lower`, `k_main_upper`,
///   `k_main_lower_outer` or `k_main_rear`. Pure, constexpr.
[[nodiscard]] constexpr bool isMainThruster(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
}

/// \brief The bone that carries `g`: `k_left_foot`/`k_right_foot` (by `g.side`) for the heel roles
///   (`isHeelThruster`), so a heel orb stays in its boot; `k_chest` otherwise (the mains,
///   `k_shoulder`, `k_waist`, which ride the chest with the pack).
[[nodiscard]] constexpr Bone thrusterBone(ThrusterGeometry const& g) {
    if (isHeelThruster(g.role)) {
        return g.side == ThrusterSide::k_left ? Bone::k_left_foot : Bone::k_right_foot;
    }
    return Bone::k_chest;
}

/// \brief The roles of `type`'s orb pairs in table order, and how many: light {`k_main_lower`,
///   `k_shoulder`}; medium {`k_main_lower`, `k_main_upper`, `k_shoulder`, `k_heel_outer`}; heavy
///   all eight in enum order. The count is `describe(type).thruster_count` (static_asserted per
///   suit).
/// \pre `type` valid (as `suit::describe`).
[[nodiscard]] constexpr std::pair<std::array<ThrusterRole, k_max_thruster_pairs>, std::size_t>
thrusterRoles(suit::SuitType type) {
    using R = ThrusterRole;
    switch (type) {
        case suit::SuitType::k_light:
            return {{R::k_main_lower, R::k_shoulder}, 2};
        case suit::SuitType::k_medium:
            return {{R::k_main_lower, R::k_main_upper, R::k_shoulder, R::k_heel_outer}, 4};
        default:
            break;
    }
    return {{R::k_main_lower, R::k_main_upper, R::k_main_lower_outer, R::k_main_rear, R::k_shoulder,
             R::k_waist, R::k_heel_outer, R::k_heel_inner},
            8};
}

static_assert(thrusterRoles(suit::SuitType::k_light).second ==
              suit::describe(suit::SuitType::k_light).thruster_count);
static_assert(thrusterRoles(suit::SuitType::k_medium).second ==
              suit::describe(suit::SuitType::k_medium).thruster_count);
static_assert(thrusterRoles(suit::SuitType::k_heavy).second ==
              suit::describe(suit::SuitType::k_heavy).thruster_count);

}  // namespace modelling

namespace detail {

/// \brief The smallest multiple of 5 that is `>= x`.
[[nodiscard]] constexpr I64 ceilToFive(I64 x) {
    I64 const r = ((x % 5) + 5) % 5;
    return r == 0 ? x : x + (5 - r);
}

/// \brief The largest multiple of 5 that is `<= x`.
[[nodiscard]] constexpr I64 floorToFive(I64 x) { return x - (((x % 5) + 5) % 5); }

/// \brief `v` in whole millimetres.
[[nodiscard]] constexpr I64 wholeMm(MilliMeterI32 v) { return v.numerical_value_in(mm); }

/// \brief The centre `(right, forward, up)` in whole millimetres as a `FrameOffsetMm`.
[[nodiscard]] constexpr FrameOffsetMm offsetMm(I64 right, I64 forward, I64 up) {
    return {.right = static_cast<I32>(right) * mm,
            .forward = static_cast<I32>(forward) * mm,
            .up = static_cast<I32>(up) * mm};
}

/// \brief Whether `roles` (the first `count`) contains `role`.
[[nodiscard]] constexpr bool hasThrusterRole(
    std::array<ThrusterRole, k_max_thruster_pairs> const& roles, std::size_t count,
    ThrusterRole role) {
    for (std::size_t q = 0; q < count; ++q) {
        if (roles[q] == role) return true;
    }
    return false;
}

}  // namespace detail

inline namespace modelling {

/// \brief How far suit `type`'s main thrusters sit below belt height beyond the bottom row's top
///   at the belt: light `2 R`, medium `3 R`, heavy `4 R` with `R = k_thruster_pod_radius` (one,
///   one and a half and two orb diameters). Pure, constexpr.
/// \pre `type` valid (as `suit::describe`).
[[nodiscard]] constexpr MilliMeterI32 mainThrusterDrop(suit::SuitType type) {
    switch (type) {
        case suit::SuitType::k_light:
            return 2 * k_thruster_pod_radius;
        case suit::SuitType::k_medium:
            return 3 * k_thruster_pod_radius;
        case suit::SuitType::k_heavy:
        case suit::SuitType::k_count:
            break;
    }
    return 4 * k_thruster_pod_radius;
}

/// \brief A heel orb's move from the core foot box's rear-bottom corner (mm): `setback` toward
///   `-forward`, `outset` away from the foot's axis (`+right` for the outer orb, `-right` for the
///   inner one, right twins), `lift` up.
struct HeelThrusterOffset {
    MilliMeterI32 setback;
    MilliMeterI32 outset;
    MilliMeterI32 lift;
    constexpr bool operator==(HeelThrusterOffset const&) const = default;
};

/// \brief The heel orbs' offset on suit `type`: medium `{0, 0, 10}` mm, heavy `{25, 10, 0}` mm
///   (engineering: the least move from the corner that keeps every allowed direction clear of
///   the ankle, shin and other orbs at rest); light `{0, 0, 0}` (no heel orb). Pure, constexpr.
/// \pre `type` valid.
[[nodiscard]] constexpr HeelThrusterOffset heelThrusterOffset(suit::SuitType type) {
    switch (type) {
        case suit::SuitType::k_light:
            return {.setback = 0 * mm, .outset = 0 * mm, .lift = 0 * mm};
        case suit::SuitType::k_medium:
            return {.setback = 0 * mm, .outset = 0 * mm, .lift = 10 * mm};
        case suit::SuitType::k_heavy:
        case suit::SuitType::k_count:
            break;
    }
    return {.setback = 25 * mm, .outset = 10 * mm, .lift = 0 * mm};
}

/// \brief How far the shoulder orbs sit behind the depth the shoulder rule's capsule bound gives:
/// \todo ISSUE 26-10-12-02 Suit back and up-jet read after the pack was removed
///   one orb diameter.
inline constexpr MilliMeterI32 k_shoulder_thruster_setback = 2 * k_thruster_pod_radius;

static_assert(k_thruster_pod_radius + (k_thruster_pod_radius / 2) + k_thruster_exhaust_margin +
                      k_thruster_layout_slack >
                  detail::ceilToFive(((3 * detail::wholeMm(k_thruster_pod_radius)) + 1) / 2) * mm,
              "K > h: the rear pair's height alone does not clear the bottom row");

/// \brief The orb layout of suit `type` on proportions `p`: `pod_radius = k_thruster_pod_radius`,
///   one right twin per role of `thrusterRoles(type)` in that order, each centre by its role's
///   rule. With `R` the pod radius, `e = R / 2`, `c = e + k_thruster_exhaust_margin +
///   k_thruster_layout_slack`, `K = R + c`, `L = bodyLandmarks(p)`, `⌈·⌉₅`/`⌊·⌋₅` rounding to a
///   multiple of 5 mm up/down, integer mm throughout:
///   - `d` the smallest multiple of 5 with `2 d² >= K²`; `F_m = ⌊L.backpack_rear - c⌋₅`;
///     `U_m = p.abdomen_joint_up - R - D` with `D = mainThrusterDrop(type)` (every bottom-row
///     ball's top `D` below belt height).
///   - `k_main_lower = (d, F_m, U_m)`; `k_main_lower_outer = (3 d, F_m, U_m)`.
///   - `k_main_upper = B + (⌈K⌉₅, 0, ⌈K⌉₅)`, `B` the `k_main_lower_outer` twin if the suit has one,
///     else the `k_main_lower` twin.
///   - `k_main_rear = (2 d, F_m - b, U_m + h)`, `h = ⌈3 R / 2⌉₅`, `b` the smallest multiple of 5
///     with `b >= d` and `(b - d)² >= 2 (K² - h²)`.
///   - `k_waist`: `up` = the largest `up` of the main twins plus `D + 2 R` (the waist keeps the
///     height of a layout without the drop); `right = ⌈max(T + c, u.right + K)⌉₅` with `T =
///     max(chest.bottom_half_right, abdomen.top_half_right, abdomen.bottom_half_right,
///     pelvis.top_half_right) + inflation / 2` and `u` the `k_main_upper` twin; `forward = s0`
///     (below).
///   - `k_shoulder`: `right = ⌈max(S + R, chest.top_half_right + inflation / 2 + c, m)⌉₅` with `S`
///     = `weaponClassTarget(k_medium).forward` if `describe(type).capacity.medium > 0`, else
///     `weaponClassTarget(k_small).forward` if `capacity.small > 0`, else 0,
///     and `m` = `w.right + K` when the suit has a `k_waist` twin `w` (the shoulder's straight-down
///     flame then passes beside the waist orb at every forward or backward lean), else the largest
///     `right` of the suit's other twins whose `thrusterBone` is `k_chest` (0 when none); `up =
///     ⌈shoulder_up + shoulder_joint_radius + inflation / 2 + c⌉₅`; `forward = s0 -
///     k_shoulder_thruster_setback` with `s0 = -min(chest.half_forward + inflation / 2, q)` and `q`
///     the largest multiple of 5 such that `q² + right² <= (describe(type).radius - R)²`.
///   - heel roles, with `(s, o, h) = heelThrusterOffset(type)`, `X = p.foot_half.right`, `Y =
///     p.foot_forward - p.foot_half.forward`: `k_heel_outer = (p.hip_half_width + X + o, Y - s,
///     p.inflation + h)`; `k_heel_inner = (p.hip_half_width - X - o, Y - s, p.inflation + h)`: the
///     core foot box's rear-bottom corner on the orb's side moved by the offset. Every heel
///     `right` is positive on the rows.
///   Rules a role lacks on `type` are skipped; the waist and the shoulder are evaluated after the
///   mains. `inflation / 2` truncates. So every main, waist and shoulder `right` and `forward` is a
///   multiple of 5, every main and waist `up` differs from `abdomen_joint_up` by a multiple of 5,
///   and the shoulder's `up` is a multiple of 5 itself (`D` is a multiple of 5); the heel orbs'
///   `right` is `hip_half_width ± (foot_half.right + outset)`, their `forward` `foot_forward -
///   foot_half.forward - setback` and their `up` `inflation + lift`. An orb may
///   lie outside the hit capsule (presentation only; measured, not promised). Pure, constexpr.
/// \pre `type` valid; `p` is a row's proportions (`k_suit_geometry_inputs`), on which every
///   `right` is positive and `right + R <= describe(type).radius` (static_asserted per row).
/// \todo ISSUE 26-10-10-02 Thruster stow-violation and placement-rule tests pass vacuously or
/// cannot be written
[[nodiscard]] constexpr ThrusterLayout derivedThrusterLayout(suit::SuitType type,
                                                             BodyProportions const& p) {
    using detail::ceilToFive;
    using detail::floorToFive;
    using detail::offsetMm;
    using detail::wholeMm;
    static_assert(k_thruster_pod_radius.numerical_value_in(mm) % 2 == 0, "the exhaust is R / 2");
    I64 const r = wholeMm(k_thruster_pod_radius);
    I64 const c = (r / 2) + wholeMm(k_thruster_exhaust_margin) + wholeMm(k_thruster_layout_slack);
    I64 const k = r + c;
    I64 const half_inflation = wholeMm(p.inflation / 2);
    BodyLandmarks const land = bodyLandmarks(p);
    auto const [roles, count] = thrusterRoles(type);
    auto const has = [&](ThrusterRole role) { return detail::hasThrusterRole(roles, count, role); };

    I64 d = 0;
    while (2 * d * d < k * k) d += 5;
    I64 const f_m = floorToFive(wholeMm(land.backpack_rear) - c);
    I64 const drop = wholeMm(mainThrusterDrop(type));
    I64 const u_m = wholeMm(p.abdomen_joint_up) - r - drop;
    I64 const step = ceilToFive(k);
    I64 const h = ceilToFive((3 * r + 1) / 2);
    I64 b = d;
    while ((b - d) * (b - d) < 2 * ((k * k) - (h * h))) b += 5;

    FrameOffsetMm const lower = offsetMm(d, f_m, u_m);
    FrameOffsetMm const lower_outer = offsetMm(3 * d, f_m, u_m);
    FrameOffsetMm const outermost = has(ThrusterRole::k_main_lower_outer) ? lower_outer : lower;
    FrameOffsetMm const upper = offsetMm(wholeMm(outermost.right) + step,
                                         wholeMm(outermost.forward), wholeMm(outermost.up) + step);
    FrameOffsetMm const rear = offsetMm(2 * d, f_m - b, u_m + h);

    I64 main_top = u_m;
    I64 chest_right = 0;
    for (std::size_t q = 0; q < count; ++q) {
        switch (roles[q]) {
            case ThrusterRole::k_main_lower:
                main_top = std::max(main_top, wholeMm(lower.up));
                chest_right = std::max(chest_right, wholeMm(lower.right));
                break;
            case ThrusterRole::k_main_upper:
                main_top = std::max(main_top, wholeMm(upper.up));
                chest_right = std::max(chest_right, wholeMm(upper.right));
                break;
            case ThrusterRole::k_main_lower_outer:
                main_top = std::max(main_top, wholeMm(lower_outer.up));
                chest_right = std::max(chest_right, wholeMm(lower_outer.right));
                break;
            case ThrusterRole::k_main_rear:
                main_top = std::max(main_top, wholeMm(rear.up));
                chest_right = std::max(chest_right, wholeMm(rear.right));
                break;
            case ThrusterRole::k_shoulder:
            case ThrusterRole::k_waist:
            case ThrusterRole::k_heel_outer:
            case ThrusterRole::k_heel_inner:
                break;
        }
    }

    FrameOffsetMm waist{};
    if (has(ThrusterRole::k_waist)) {
        I64 const side =
            std::max({wholeMm(p.chest.bottom_half_right), wholeMm(p.abdomen.top_half_right),
                      wholeMm(p.abdomen.bottom_half_right), wholeMm(p.pelvis.top_half_right)}) +
            half_inflation;
        I64 const right = ceilToFive(std::max(side + c, wholeMm(upper.right) + k));
        waist = offsetMm(right, 0, main_top + drop + (2 * r));
        chest_right = std::max(chest_right, right);
    }

    suit::SuitDescription const& description = suit::describe(type);
    I64 stow_half = 0;
    if (description.capacity.medium > 0) {
        stow_half = wholeMm(weaponClassTarget(weapon::WeaponCategoryType::k_medium).forward);
    } else if (description.capacity.small > 0) {
        stow_half = wholeMm(weaponClassTarget(weapon::WeaponCategoryType::k_small).forward);
    }
    I64 const shoulder_clear = has(ThrusterRole::k_waist) ? wholeMm(waist.right) + k : chest_right;
    I64 const shoulder_right = ceilToFive(std::max(
        {stow_half + r, wholeMm(p.chest.top_half_right) + half_inflation + c, shoulder_clear}));
    I64 const shoulder_up =
        ceilToFive(wholeMm(p.shoulder_up) + wholeMm(p.shoulder_joint_radius) + half_inflation + c);
    I64 const capsule = wholeMm(description.radius) - r;
    I64 q = 0;
    while (((q + 5) * (q + 5)) + (shoulder_right * shoulder_right) <= capsule * capsule) q += 5;
    I64 const capsule_forward = -std::min(wholeMm(p.chest.half_forward) + half_inflation, q);
    FrameOffsetMm const shoulder = offsetMm(
        shoulder_right, capsule_forward - wholeMm(k_shoulder_thruster_setback), shoulder_up);
    waist.forward = static_cast<I32>(capsule_forward) * mm;

    HeelThrusterOffset const heel = heelThrusterOffset(type);
    I64 const hip = wholeMm(p.hip_half_width);
    I64 const heel_side = wholeMm(p.foot_half.right) + wholeMm(heel.outset);
    I64 const heel_forward =
        wholeMm(p.foot_forward) - wholeMm(p.foot_half.forward) - wholeMm(heel.setback);
    I64 const heel_up = wholeMm(p.inflation) + wholeMm(heel.lift);
    FrameOffsetMm const heel_outer = offsetMm(hip + heel_side, heel_forward, heel_up);
    FrameOffsetMm const heel_inner = offsetMm(hip - heel_side, heel_forward, heel_up);

    ThrusterLayout layout{
        .pod_radius = k_thruster_pod_radius, .right = {}, .pair_count = static_cast<U8>(count)};
    for (std::size_t i = 0; i < count; ++i) {
        FrameOffsetMm center{};
        switch (roles[i]) {
            case ThrusterRole::k_main_lower:
                center = lower;
                break;
            case ThrusterRole::k_main_upper:
                center = upper;
                break;
            case ThrusterRole::k_main_lower_outer:
                center = lower_outer;
                break;
            case ThrusterRole::k_main_rear:
                center = rear;
                break;
            case ThrusterRole::k_shoulder:
                center = shoulder;
                break;
            case ThrusterRole::k_waist:
                center = waist;
                break;
            case ThrusterRole::k_heel_outer:
                center = heel_outer;
                break;
            case ThrusterRole::k_heel_inner:
                center = heel_inner;
                break;
        }
        layout.right[i] = {.role = roles[i], .center = center};
    }
    return layout;
}

}  // namespace modelling
}  // namespace unbound
