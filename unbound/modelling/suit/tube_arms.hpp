#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/round_size.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The CORE-style aux arms: one flexible, extensible tube per stow slot and side, rooted on the
// back beside the spine, and the keys of the path a stowed gun takes between its stow and the
// hands. Plain data and constexpr lookups; the poses built on it are animation/tube_switch.hpp's.
// Every point and direction here is in the body frame: origin the feet, axes the heading's right,
// horizontal forward and world up.
namespace unbound {
inline namespace modelling {

/// \brief The stow slots a tube pair serves: the small carrier's, low on the pack, and the medium
///   carrier's, high on the pack.
enum class StowSlot : U8 { k_small, k_medium };

/// \brief Which of a slot's two tubes: the right one holds a gun by its rear face, the left one by
///   its muzzle face.
enum class TubeSide : U8 { k_right, k_left };

/// \brief How many `StowSlot` values there are.
inline constexpr std::size_t k_stow_slot_count = 2;

/// \brief A tube's root on the back and its section, body frame.
/// \detail `base` is the root inside the spine ridge at the slot's root height (`k_tube_rows`),
///   `base_tangent` the direction it leaves in (straight out to its side), `radius` its round
///   section's radius, `base_flatten` the root section's width : depth ratio (1 on every row:
///   round), and `rest_end` the free tube's end: the root moved along `base_tangent` to `|right|` =
///   the drawn torso's half width at the row's height less `radius`, same `forward` and `up` (a
///   straight folded stub, gripper outward, its tip inside the torso's outline seen from behind):
///   `bodySilhouette(p).chest - radius` on the medium slots (chest height, `bodySilhouette` in
///   body_proportions.hpp); on the small slots (waist height) the largest multiple of 5 at or below
///   the drawn torso's half width at `base.up` less `radius`. That half width is the outermost
///   `right`, over every `forward`, at which `bodyPartOutsideMm` (body_solid.hpp) of some `k_yoke`,
///   `k_chest`, `k_abdomen` or `k_pelvis` part of `suitCoreBody(suit)` is `<= 0`, plus `inflation /
///   2`
///   (`suitGeometry(suit).body_proportions.inflation`, the drawn torso's growth). So on the small
///   rows `rest_end.right + radius` is at most that half width.
struct TubeArmGeometry {
    FrameOffsetMm base;
    DirectionMilli base_tangent;
    MilliMeterI32 radius;
    U8 base_flatten;
    FrameOffsetMm rest_end;
    constexpr bool operator==(TubeArmGeometry const&) const = default;
};

/// \brief A gun's pose on its switch path, body frame: `anchor` is the gun's rear attach point
///   (`tubeRearAttach`, the centre of its rear face), `forward` its barrel axis, `up` its up axis
///   (the grip hangs along `-up`). Both directions are unit within 1/1000 and orthogonal.
struct GunKey {
    FrameOffsetMm anchor;
    DirectionMilli forward;
    DirectionMilli up;
    constexpr bool operator==(GunKey const&) const = default;
};

/// \brief The keys of a stowed gun's paths: `stow` across the pack, `swing` turned about its right
///   end to point back,
///   `hand_over` beside the right hip where the right hand takes it, `take_over` in front of the
///   upper chest at about shoulder height where the left hand takes it over, `hand_back` beside the
///   left hip, the gun hanging below its muzzle end, where the left tube takes it, `swing_back`
///   beside the left end of the stow, pointing forward.
/// \todo ISSUE 26-10-19-04 Tube switch motion reads
struct TubeSwitchKeys {
    GunKey stow;
    GunKey swing;
    GunKey hand_over;
    GunKey take_over;
    GunKey hand_back;
    GunKey swing_back;
    constexpr bool operator==(TubeSwitchKeys const&) const = default;
};

/// \brief One slot's own rows: its swing key, the stowed envelope centre's `right` and its right
///   tube (the left tube is its mirror image).
struct TubeSlotRow {
    GunKey swing;
    MilliMeterI32 stow_right;
    TubeArmGeometry right_tube;
};

/// \brief One suit's rows: its slots (nullopt where the suit has no such stow slot) and the keys
///   both slots share.
struct TubeSuitRow {
    std::array<std::optional<TubeSlotRow>, k_stow_slot_count> slots;
    GunKey hand_over;
    GunKey take_over;
};

/// \brief How far behind the muzzle end the front attach point sits: 30 mm (engineering: on the
///   barrel's top, clear of the muzzle face).
inline constexpr MilliMeterI32 k_tube_front_attach_setback = 30 * mm;

/// \brief How far further out (left) than the mirrored right hand-over the left hand-over key
///   sits: 60 mm. Engineering (measured with `tools/arm_layout --tubes --report`: fewer
///   clearances worse than without it).
inline constexpr MilliMeterI32 k_tube_hand_back_out = 60 * mm;

/// \brief Light, medium and heavy rows (indexed by `suit::SuitType`), hand-authored from the pack,
///   hip and thruster geometry; `tools/arm_layout --tubes` then refines only the anchors of the
///   `hand_over`, `take_over` and `swing` keys. The key directions, `stow_right` and every tube's
///   radius are hand-set and not searched; the tubes follow the rule below and the stows the rule
///   of `tubeStowKey`.
/// \detail The stows lie across the pack, barrel left, grip back (`tubeStowKey`). The swing points
///   back with the grip up, just behind and right of the stows' right ends. `hand_over` points down
///   beside the right hip with the grip back; `take_over` lies in front of the upper chest at or
///   just above shoulder height, pointing left with the grip down. Every right tube:
///   `base_tangent (1000, 0, 0)`, `base_flatten 1`, `rest_end` as `TubeArmGeometry` says;
///   `base.up` the slot's root height: with `H_min` the smallest `stowHalfHeight` over the
///   slot's tube guns (`tubeSlotGuns`, animation/tube_layout.hpp) and `E` their common stow edge
///   (`k_small`: the lowest corner `stow_floor_up + k_stow_gap`; `k_medium`: the highest corner of
///   `tubeStowKey`'s rule), `E + 2 H_min - radius - k_stow_gap` on `k_small` and `E - 2 H_min +
///   radius + k_stow_gap` on `k_medium`, so every tube gun's end face spans the root's height with
///   the tube's ball and `k_stow_gap` to spare, as near the widest gun's stowed centre as that
///   allows (26 to 30 mm below it on the small rows, 57 and 59 mm above it on the medium rows);
///   `base.forward = max(-(torsoHalfForwardAt(p, base.up) + inflation / 2) - radius -
///   k_stow_gap, backpack_rear + radius)` (5 mm behind the drawn back, the tube's rear surface at
///   least `k_stow_gap` in front of the stows' front plane); `base.right` the largest multiple of
///   5 at or below `x_s - radius`, `x_s` the outermost `right` (0.25 mm steps) at which the spine
///   ridge (`spineRidgeOutsideMm`, inset 0, render/pack_ridge.hpp) is inside on the line
///   `(·, base.forward, base.up)`: the root's centre lies inside the ridge, one radius in from its
///   flank. The tubes grip every gun at the root's height (`tubeGraspRight`), so a stowed tube is
///   a flat U on every gun. The tubes' measured figures:
///   `measureTubeClearance` (animation/tube_layout.hpp). `stow_right` is 0 on every row; on the
///   heavy that leaves every hanging large gun 15 mm into the medium chaingun's medium stow
///   (accepted, asserted in arm_layout_test; any `stow_right` that clears it puts the medium stows
///   into the right shoulder thruster's downward jet). Small and medium stows of one suit never
///   overlap: `stowFitDepthMm` (animation/thruster_layout_check.hpp) is 0 on every suit, and on a 2
///   mm surface grid every small stow solid keeps at least `k_stow_gap` from every medium one
///   (least: medium 5.5 mm, heavy 24.8 mm), the flat launchers' shingle tilt (`isFlatStow`) making
///   room on the medium. Measured on these rows by `tools/arm_layout --tubes --report`
///   (animation/tube_layout.hpp, 15 mm surface sampling, both paths every 2 ms at pitch 0), every
///   gun of `tubeSlotGuns`; measured, not promised (developer decision): the folded gun box grown
///   by 5 mm against the core body, main orbs and waist orbs, least per suit and slot: light small
///   body 0.0, main 29.0 (2 ms in); medium small body 0.0, main 0.0 (0 ms); medium medium body 0.0,
///   main 149.1; heavy small body 0.0, main -42.7 (2 ms in), waist -1.2 (20 ms in);
///   heavy medium body -2.6 (2 ms in), main 76.1, waist -26.4 (28 ms in). Promised and asserted:
///   every hand target at the keys within `k_hold_reach_fraction` of its arm's reach, and the
///   driven point (rear face; muzzle face on the outgoing left-hand and tube legs) at most 18.6 mm
///   per ms (pitches -60, 0, 60). Asserted: a switching gun is inside the utility arm, which turns
///   into `k_switch_lift` at `k_switch_lift_turn_rad_s`, for at most `k_switch_lift_inside_max_ms`
///   samples of a switch, and the arm's turn back clears the gun
///   (`measureLiftArmClearance`); measured: light 0 ms, medium 3 ms, heavy 11 ms.
/// \todo ISSUE 26-10-19-02 Tube clearance residuals
/// \todo ISSUE 26-11-24-11 DEEP's resting tube roots stand clear of the shallow ridge
inline constexpr std::array<TubeSuitRow, 3> k_tube_rows{{
    {.slots = {{TubeSlotRow{
                    .swing = {.anchor = {.right = 220 * mm, .forward = -259 * mm, .up = 1100 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .stow_right = 0 * mm,
                    .right_tube =
                        {.base = {.right = 15 * mm, .forward = -116 * mm, .up = 1096 * mm},
                         .base_tangent = {1000, 0, 0},
                         .radius = 14 * mm,
                         .base_flatten = 1,
                         .rest_end = {.right = 110 * mm, .forward = -116 * mm, .up = 1096 * mm}}},
                std::nullopt}},
     .hand_over = {.anchor = {.right = 380 * mm, .forward = 170 * mm, .up = 1170 * mm},
                   .forward = {0, 0, -1000},
                   .up = {0, 1000, 0}},
     .take_over = {.anchor = {.right = 40 * mm, .forward = 240 * mm, .up = 1480 * mm},
                   .forward = {-1000, 0, 0},
                   .up = {0, 0, 1000}}},
    {.slots = {{TubeSlotRow{
                    .swing = {.anchor = {.right = 210 * mm, .forward = -279 * mm, .up = 1240 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .stow_right = 0 * mm,
                    .right_tube =
                        {.base = {.right = 15 * mm, .forward = -142 * mm, .up = 1215 * mm},
                         .base_tangent = {1000, 0, 0},
                         .radius = 16 * mm,
                         .base_flatten = 1,
                         .rest_end = {.right = 140 * mm, .forward = -142 * mm, .up = 1215 * mm}}},
                TubeSlotRow{
                    .swing = {.anchor = {.right = 330 * mm, .forward = -269 * mm, .up = 1435 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .stow_right = 0 * mm,
                    .right_tube =
                        {.base = {.right = 30 * mm, .forward = -153 * mm, .up = 1476 * mm},
                         .base_tangent = {1000, 0, 0},
                         .radius = 16 * mm,
                         .base_flatten = 1,
                         .rest_end = {.right = 219 * mm, .forward = -153 * mm, .up = 1476 * mm}}}}},
     .hand_over = {.anchor = {.right = 480 * mm, .forward = 160 * mm, .up = 1310 * mm},
                   .forward = {0, 0, -1000},
                   .up = {0, 1000, 0}},
     .take_over = {.anchor = {.right = 130 * mm, .forward = 285 * mm, .up = 1650 * mm},
                   .forward = {-1000, 0, 0},
                   .up = {0, 0, 1000}}},
    {.slots = {{TubeSlotRow{
                    .swing = {.anchor = {.right = 230 * mm, .forward = -303 * mm, .up = 1300 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .stow_right = 0 * mm,
                    .right_tube =
                        {.base = {.right = 25 * mm, .forward = -177 * mm, .up = 1293 * mm},
                         .base_tangent = {1000, 0, 0},
                         .radius = 18 * mm,
                         .base_flatten = 1,
                         .rest_end = {.right = 175 * mm, .forward = -177 * mm, .up = 1293 * mm}}},
                TubeSlotRow{
                    .swing = {.anchor = {.right = 280 * mm, .forward = -323 * mm, .up = 1675 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .stow_right = 0 * mm,
                    .right_tube =
                        {.base = {.right = 35 * mm, .forward = -195 * mm, .up = 1638 * mm},
                         .base_tangent = {1000, 0, 0},
                         .radius = 18 * mm,
                         .base_flatten = 1,
                         .rest_end = {.right = 272 * mm, .forward = -195 * mm, .up = 1638 * mm}}}}},
     .hand_over = {.anchor = {.right = 550 * mm, .forward = 150 * mm, .up = 1390 * mm},
                   .forward = {0, 0, -1000},
                   .up = {0, 1000, 0}},
     .take_over = {.anchor = {.right = 220 * mm, .forward = 400 * mm, .up = 1820 * mm},
                   .forward = {-1000, 0, 0},
                   .up = {0, 0, 1000}}},
}};

/// \brief `d` mirrored across the body's mid-plane: its `right` component negated.
[[nodiscard]] constexpr DirectionMilli mirroredDirection(DirectionMilli d) {
    return DirectionMilli{
        .right = static_cast<std::int16_t>(-d.right), .forward = d.forward, .up = d.up};
}

/// \brief `d` reversed: every component negated.
[[nodiscard]] constexpr DirectionMilli reversedDirection(DirectionMilli d) {
    return DirectionMilli{.right = static_cast<std::int16_t>(-d.right),
                          .forward = static_cast<std::int16_t>(-d.forward),
                          .up = static_cast<std::int16_t>(-d.up)};
}

/// \brief `key` mirrored across the body's mid-plane: the anchor's, `forward`'s and `up`'s
///   `right` components negated (the gun's own `right`, `cross(forward, up)`, then follows from
///   them, so the mirrored gun stays right-handed).
[[nodiscard]] constexpr GunKey mirroredKey(GunKey key) {
    return GunKey{.anchor = mirroredAcrossRight(key.anchor),
                  .forward = mirroredDirection(key.forward),
                  .up = mirroredDirection(key.up)};
}

/// \brief The stow slot a carrier class is stowed in by tubes: `k_small` for `k_small`, `k_medium`
///   for `k_medium`, nullopt for every other class (side-arm, large, arm, melee, none: no tube
///   holds those).
[[nodiscard]] constexpr std::optional<StowSlot> tubeStowSlot(weapon::WeaponCategoryType carrier) {
    if (carrier == weapon::WeaponCategoryType::k_small) return StowSlot::k_small;
    if (carrier == weapon::WeaponCategoryType::k_medium) return StowSlot::k_medium;
    return std::nullopt;
}

/// \brief The tube of `suit`'s `slot` on `side`; nullopt when the suit has no such stow slot (the
///   light's medium slot).
/// \detail The right tube is the row's `right_tube`; the left tube its mirror image: `base` and
///   `rest_end` with `right` negated, `base_tangent` with its `right` component negated, the same
///   `radius` and `base_flatten`.
/// \pre `suit` valid (`< suit::SuitType::k_count`).
[[nodiscard]] constexpr std::optional<TubeArmGeometry> tubeArm(suit::SuitType suit, StowSlot slot,
                                                               TubeSide side) {
    std::optional<TubeSlotRow> const& row =
        k_tube_rows[static_cast<std::size_t>(suit)].slots[static_cast<std::size_t>(slot)];
    if (!row.has_value()) return std::nullopt;
    TubeArmGeometry tube = row->right_tube;
    if (side == TubeSide::k_left) {
        tube.base = mirroredAcrossRight(tube.base);
        tube.base_tangent = mirroredDirection(tube.base_tangent);
        tube.rest_end = mirroredAcrossRight(tube.rest_end);
    }
    return tube;
}

/// \brief How far a medium stow's upper face stays below the utility arm's root ball: 25 mm (the
///   idle tilt rule's 20 mm stow margin plus `k_stow_gap`).
inline constexpr MilliMeterI32 k_stow_arm_root_gap = 25 * mm;

/// \brief The stow tilt of a flat launcher, as the per-mille cosine and sine of 13 degrees
///   (974, 225): turned about its barrel so the face against the pack faces forward and down and
///   its lower edge stands back from the pack (a shingle the gun below tucks under).
inline constexpr std::int16_t k_flat_stow_tilt_cos = 974;
inline constexpr std::int16_t k_flat_stow_tilt_sin = 225;

/// \brief Whether `weapon` stows tilted: true exactly when it fires `k_disc`
///   (`isDiscLikeProjectile(weapon::describe(weapon).projectile)`: the disc and shuriken
///   launchers, every size), false for every other type including `k_none`. The same in both
///   slots of every suit. Pure.
[[nodiscard]] constexpr bool isFlatStow(weapon::WeaponType weapon) {
    return isDiscLikeProjectile(weapon::describe(weapon).projectile);
}

/// \brief The stowed box's vertical half extent (mm): `h.right` for an untilted weapon, and for a
///   flat one `ceil((h.right * 974 + h.up * 225) / 1000)` with `h =
///   weaponFoldedHalfExtents(weapon)`, the height of its corners above and below its centre,
///   rounded up to whole mm. Pure.
[[nodiscard]] constexpr MilliMeterI32 stowHalfHeight(weapon::WeaponType weapon) {
    FrameOffsetMm const h = weaponFoldedHalfExtents(weapon);
    if (!isFlatStow(weapon)) return h.right;
    return (h.right * k_flat_stow_tilt_cos + h.up * k_flat_stow_tilt_sin + 999 * mm) / 1000;
}

/// \brief The stowed box's half extent along the body's `forward` (mm): `h.up` untilted, else
///   `ceil((h.right * 225 + h.up * 974) / 1000)`. Pure.
[[nodiscard]] constexpr MilliMeterI32 stowHalfDepth(weapon::WeaponType weapon) {
    FrameOffsetMm const h = weaponFoldedHalfExtents(weapon);
    if (!isFlatStow(weapon)) return h.up;
    return (h.right * k_flat_stow_tilt_sin + h.up * k_flat_stow_tilt_cos + 999 * mm) / 1000;
}

}  // namespace modelling

namespace detail {

/// \brief The stow key of `weapon` in `slot` of `suit` with the stowed envelope centre's `right`
///   at `stow_right` and the stow floor at `stow_floor_up`: the rule of `tubeStowKey`.
/// \pre `suit` valid.
[[nodiscard]] constexpr GunKey tubeStowKeyWith(suit::SuitType suit, StowSlot slot,
                                               weapon::WeaponType weapon, MilliMeterI32 stow_right,
                                               MilliMeterI32 stow_floor_up) {
    FrameOffsetMm const h = weaponFoldedHalfExtents(weapon);
    BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
    ArmGeometry const& arm = suitGeometry(suit).arm;
    MilliMeterI32 const pack_top = land.backpack_top - k_stow_gap;
    MilliMeterI32 const root_low = arm.root.up - arm.segment_radius - k_stow_arm_root_gap;
    MilliMeterI32 const medium_top = pack_top < root_low ? pack_top : root_low;
    MilliMeterI32 const half_height = stowHalfHeight(weapon);
    MilliMeterI32 const up = slot == StowSlot::k_small ? stow_floor_up + k_stow_gap + half_height
                                                       : medium_top - half_height;
    bool const flat = isFlatStow(weapon);
    return GunKey{.anchor = {.right = stow_right + h.forward,
                             .forward = land.backpack_rear - k_stow_gap - stowHalfDepth(weapon),
                             .up = up},
                  .forward = {-1000, 0, 0},
                  .up = flat ? DirectionMilli{0, k_flat_stow_tilt_cos, -k_flat_stow_tilt_sin}
                             : DirectionMilli{0, 1000, 0}};
}

}  // namespace detail

inline namespace modelling {

/// \brief `tubeStowKey` with the stow floor `stow_floor_up` in place of the suit's (only the small
///   slot depends on it), for the layout checks that move the floor. So
///   `tubeStowKeyAt(s, k, w, suitGeometry(s).stow_floor_up) == tubeStowKey(s, k, w)`, and a floor
///   raised by `d` raises the small slot's anchor by `d` and leaves the medium slot's unchanged.
///   nullopt exactly when `tubeStowKey` is.
/// \pre `suit` valid (`< suit::SuitType::k_count`).
[[nodiscard]] constexpr std::optional<GunKey> tubeStowKeyAt(suit::SuitType suit, StowSlot slot,
                                                            weapon::WeaponType weapon,
                                                            MilliMeterI32 stow_floor_up) {
    std::optional<TubeSlotRow> const& row =
        k_tube_rows[static_cast<std::size_t>(suit)].slots[static_cast<std::size_t>(slot)];
    if (!row.has_value()) return std::nullopt;
    return detail::tubeStowKeyWith(suit, slot, weapon, row->stow_right, stow_floor_up);
}

/// \brief The stow key of `weapon` in `suit`'s `slot`: lying across the pack, barrel left
///   (`forward (-1000, 0, 0)`); `up (0, 1000, 0)` (grip back, top face against the pack) for an
///   untilted weapon, `up (0, k_flat_stow_tilt_cos, -k_flat_stow_tilt_sin)` when
///   `isFlatStow(weapon)`.
/// \detail `tubeStowKeyAt(suit, slot, weapon, suitGeometry(suit).stow_floor_up)`. With `L =
///   bodyLandmarks(suitGeometry(suit).body_proportions)`, `G = suitGeometry(suit)`: envelope centre
///   `(row stow_right, L.backpack_rear - k_stow_gap - stowHalfDepth(weapon), z)` with `z =
///   G.stow_floor_up + k_stow_gap + stowHalfHeight(weapon)` for `k_small` and `min(L.backpack_top -
///   k_stow_gap, G.arm.root.up - G.arm.segment_radius - k_stow_arm_root_gap) -
///   stowHalfHeight(weapon)` for `k_medium`; `anchor` (the rear attach, the right end) is that
///   centre plus `(h.forward, 0, 0)`. Consequences over the box's eight corners (`h` its folded
///   half extents, axes `forward`, `up`, `cross(forward, up)`): the most forward corner lies in
///   `[L.backpack_rear - k_stow_gap - 1, L.backpack_rear - k_stow_gap]`; on `k_small` the lowest
///   corner in `[floor + k_stow_gap, floor + k_stow_gap + 1]`; on `k_medium` the highest corner in
///   `[top - 1, top]` with `top` that `min`. For an untilted weapon those hold with equality and
///   the key is the untilted rule's. nullopt when the suit has no such slot (the light's medium).
///   Holds for every weapon type.
/// \pre `suit` valid (`< suit::SuitType::k_count`).
[[nodiscard]] constexpr std::optional<GunKey> tubeStowKey(suit::SuitType suit, StowSlot slot,
                                                          weapon::WeaponType weapon) {
    return tubeStowKeyAt(suit, slot, weapon, suitGeometry(suit).stow_floor_up);
}

/// \brief The keys `row` gives `weapon` in `suit`'s `slot`: `stow` the stow rule
///   (`tubeStowKey`'s, with `row`'s `stow_right` for the slot and the suit's stow floor); `swing`
///   the slot's own; `hand_over` and `take_over` the suit's, so both slots of a suit share them.
///   `hand_back` is `mirroredKey(hand_over)` with `forward` then reversed (the barrel up instead
///   of down, the grip still back) and its anchor moved by `(-k_tube_hand_back_out, 0, -2 *
///   h.forward)` (`h = weaponFoldedHalfExtents(weapon)`): its muzzle face centre is at the
///   height of the right hand-over's anchor and the gun hangs below it, `k_tube_hand_back_out`
///   further from the mid-plane. It depends on the weapon through `h`. `swing_back` points the
///   barrel forward (`(0, 1000, 0)`) with the grip up (`up (0, 0, -1000)`), its muzzle face centre
///   on `mirroredAcrossRight(swing.anchor)`: anchor (the rear attach) that point minus `(0, 2
///   h.forward, 0)` with `h = weaponFoldedHalfExtents(weapon)`. So it is `swing` mirrored about the
///   held end: from `hand_back` to `swing_back` the gun tilts about the right axis, from
///   `swing_back` to the stow it turns about its left (muzzle) end and rolls the grip from up to
///   back, the mirror of the incoming `stow -> swing` turn about its right (rear) end.
/// \pre `row.slots[slot]` engaged; `suit` valid.
[[nodiscard]] constexpr TubeSwitchKeys tubeSwitchKeysOf(TubeSuitRow const& row, suit::SuitType suit,
                                                        StowSlot slot, weapon::WeaponType weapon) {
    TubeSlotRow const& own = *row.slots[static_cast<std::size_t>(slot)];
    FrameOffsetMm const h = weaponFoldedHalfExtents(weapon);
    GunKey hand_back = mirroredKey(row.hand_over);
    hand_back.forward = reversedDirection(hand_back.forward);
    hand_back.anchor.up = hand_back.anchor.up - (2 * h.forward);
    hand_back.anchor.right = hand_back.anchor.right - k_tube_hand_back_out;
    FrameOffsetMm rear = mirroredAcrossRight(own.swing.anchor);
    rear.forward = rear.forward - (2 * h.forward);
    GunKey const swing_back{.anchor = rear, .forward = {0, 1000, 0}, .up = {0, 0, -1000}};
    return TubeSwitchKeys{.stow = detail::tubeStowKeyWith(suit, slot, weapon, own.stow_right,
                                                          suitGeometry(suit).stow_floor_up),
                          .swing = own.swing,
                          .hand_over = row.hand_over,
                          .take_over = row.take_over,
                          .hand_back = hand_back,
                          .swing_back = swing_back};
}

/// \brief The keys of `weapon` in `suit`'s `slot`, `tubeSwitchKeysOf(k_tube_rows[suit], suit,
///   slot, weapon)`; nullopt when the suit has no such stow slot (the light's medium slot).
/// \detail `stow == *tubeStowKey(suit, slot, weapon)`: barrel left `(-1000, 0, 0)`, grip back
///   (`up (0, 1000, 0)`). On every row: `swing.forward` points back (`(0, -1000, 0)`) and
///   `swing.up` down (`(0, 0, -1000)`, the grip up); `hand_over.forward` points down (`(0, 0,
///   -1000)`) with `hand_over.up` forward (`(0, 1000, 0)`, the grip back), and so
///   `hand_back.forward` points up, its muzzle face centre (`anchor + (0, 0, 2 h.forward)`) at
///   `hand_over.anchor.up`; `take_over.forward` points left (`(-1000, 0, 0)`) with
///   `take_over.up` up (the grip down); `swing_back.forward` `(0, 1000, 0)`, `swing_back.up` `(0,
///   0, -1000)`, its muzzle face centre (`anchor + (0, 2 h.forward, 0)`) on
///   `mirroredAcrossRight(swing.anchor)`. Every direction is unit within 1/1000.
/// \pre `suit` valid (`< suit::SuitType::k_count`).
[[nodiscard]] constexpr std::optional<TubeSwitchKeys> tubeSwitchKeys(suit::SuitType suit,
                                                                     StowSlot slot,
                                                                     weapon::WeaponType weapon) {
    TubeSuitRow const& row = k_tube_rows[static_cast<std::size_t>(suit)];
    if (!row.slots[static_cast<std::size_t>(slot)].has_value()) return std::nullopt;
    return tubeSwitchKeysOf(row, suit, slot, weapon);
}

/// \brief Where the right tube holds `type`: the centre of its rear face, in the weapon frame
///   (right, forward, up) relative to the centre of its folded envelope
///   (`weaponFoldedHalfExtents`):
///   `(0, -h.forward, 0)`. The grip (`weaponGripPoint`) stays free for the hand. Pure.
[[nodiscard]] constexpr FrameOffsetMm tubeRearAttach(weapon::WeaponType type) {
    FrameOffsetMm const h = weaponFoldedHalfExtents(type);
    return FrameOffsetMm{.right = 0 * mm, .forward = -h.forward, .up = 0 * mm};
}

/// \brief Where the left tube holds `type`: the centre of its muzzle face, `(0, h.forward, 0)` in
///   the weapon frame about the folded envelope's centre (`h = weaponFoldedHalfExtents(type)`; the
///   mirror of `tubeRearAttach`). Pure.
[[nodiscard]] constexpr FrameOffsetMm tubeMuzzleAttach(weapon::WeaponType type) {
    FrameOffsetMm const h = weaponFoldedHalfExtents(type);
    return FrameOffsetMm{.right = 0 * mm, .forward = h.forward, .up = 0 * mm};
}

/// \brief Where a tube of `radius` on `side` grips `type`, weapon frame (right, forward, up)
///   about the folded envelope's centre: on the end face, `right_offset` along the gun's right
///   axis, the ball's rim flush with the top face: `(right_offset, -h.forward, h.up - radius)` for
///   `k_right` (the rear face), `(right_offset, h.forward, h.up - radius)` for `k_left` (the
///   muzzle face), `h = weaponFoldedHalfExtents(type)`. With `right_offset` 0 the grip is at the
///   face's vertical centre. Pure.
[[nodiscard]] constexpr FrameOffsetMm tubeGraspOffset(weapon::WeaponType type, TubeSide side,
                                                      MilliMeterI32 radius,
                                                      MilliMeterI32 right_offset = 0 * mm) {
    FrameOffsetMm const h = weaponFoldedHalfExtents(type);
    return FrameOffsetMm{.right = right_offset,
                         .forward = side == TubeSide::k_right ? -h.forward : h.forward,
                         .up = h.up - radius};
}

/// \brief The `right_offset` (weapon frame, whole mm) at which the tubes of `suit`'s `slot` grip a
///   stowed `type`, so the grip lies at the slot's root height: `ρ = (R - A.anchor.up - (h.up -
///   radius) u_z) / r_z` with `R = tubeArm(suit, slot, k_right)->base.up`, `A =
///   *tubeStowKey(suit, slot, type)`, `h = weaponFoldedHalfExtents(type)`, `u_z = A.up.up /
///   1000`, `r_z = (A.forward.right A.up.forward - A.forward.forward A.up.right) / 10^6` (the
///   `up` component of the gun's right axis `cross(forward, up)`), clamped to `[-(h.right -
///   radius), h.right - radius]` (the ball stays on the face), rounded half away from zero. 0 for
///   `k_none` and where the suit has no such slot (`tubeArm` nullopt). The same offset serves the
///   left tube (the muzzle face; the left root has the same height). Consequence on the shipped
///   rows, asserted: for every gun of `tubeSlotGuns(suit, slot)` the offset is unclamped (`|ρ| <
///   h.right - radius`) and the stowed grip's height `A.anchor.up + ρ r_z + (h.up - radius) u_z`
///   lies within 1 mm of `R` (measured within 0.4 mm). Pure.
/// \pre `suit` valid.
[[nodiscard]] constexpr MilliMeterI32 tubeGraspRight(suit::SuitType suit, StowSlot slot,
                                                     weapon::WeaponType type,
                                                     MilliMeterI32 radius) {
    if (type == weapon::WeaponType::k_none) return 0 * mm;
    std::optional<TubeArmGeometry> const tube = tubeArm(suit, slot, TubeSide::k_right);
    std::optional<GunKey> const stow = tubeStowKey(suit, slot, type);
    if (!tube.has_value() || !stow.has_value()) return 0 * mm;
    FrameOffsetMm const h = weaponFoldedHalfExtents(type);
    double const up_z = static_cast<double>(stow->up.up) / 1000.0;
    double const right_z = (static_cast<double>(stow->forward.right) * stow->up.forward -
                            static_cast<double>(stow->forward.forward) * stow->up.right) /
                           1.0e6;
    double const lever = static_cast<double>((h.up - radius).numerical_value_in(mm));
    double const want =
        static_cast<double>((tube->base.up - stow->anchor.up).numerical_value_in(mm)) -
        (lever * up_z);
    double const rho = want / right_z;
    double const limit = static_cast<double>((h.right - radius).numerical_value_in(mm));
    double const clamped = rho < -limit ? -limit : (rho > limit ? limit : rho);
    return static_cast<std::int32_t>(clamped < 0.0 ? clamped - 0.5 : clamped + 0.5) * mm;
}

/// \brief Where the human left hand holds `type` at the take-over and on the hand leg (no tube
///   holds it there): on the top face of its folded envelope, `min(k_tube_front_attach_setback,
///   h.forward)` behind the muzzle face, in the weapon frame relative to the envelope's centre:
///   `(0, h.forward - setback, h.up)`. Pure.
[[nodiscard]] constexpr FrameOffsetMm tubeFrontAttach(weapon::WeaponType type) {
    FrameOffsetMm const h = weaponFoldedHalfExtents(type);
    MilliMeterI32 const setback =
        h.forward < k_tube_front_attach_setback ? h.forward : k_tube_front_attach_setback;
    return FrameOffsetMm{.right = 0 * mm, .forward = h.forward - setback, .up = h.up};
}

}  // namespace modelling
}  // namespace unbound
