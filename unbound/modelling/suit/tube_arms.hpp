#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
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
/// \detail `base` is the root on the back against the spine ridge's flank, `base_tangent` the
///   direction the tube leaves it in, `radius` its round section's radius, `base_flatten` the base
///   section's width : depth ratio (the base is that much wider than deep, so it sits between body
///   and gun; the section rounds out along the tube), and `rest_end` where the free tube's end
///   rests (its U around the pack side).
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
///   base, base tangent, radius and rest end are hand-set and not searched; the stows themselves
///   follow the rule of `tubeStowKey`.
/// \detail The stows lie across the pack, barrel left, grip back (`tubeStowKey`). The swing points
///   back with the grip up, just behind and right of the stows' right ends. `hand_over` points down
///   beside the right hip with the grip back; `take_over` lies in front of the upper chest at or
///   just above shoulder height, pointing left with the grip down. The tube bases sit on the back
///   against the spine ridge's flank at the slot's stow height: `right` the smallest multiple of 5
///   at or past the ridge's half width there, `forward` 8 mm inside the core back, leaving out
///   along the back (a steeper tangent would drive the tube into the gun's pack-side face). The
///   rest ends stay beside the back, below and behind. `stow_right` is 0 on every row; on the heavy
///   that leaves every hanging large gun 15 mm into the medium chaingun's medium stow (accepted,
///   asserted in arm_layout_test; any `stow_right` that clears it puts the medium stows into the
///   right shoulder thruster's downward jet). Small and medium stows of one suit may overlap each
///   other (accepted; no tool measures their depth). Measured on these rows by `tools/arm_layout
///   --tubes --report` (animation/tube_layout.hpp, 15 mm surface sampling, both paths every 2 ms at
///   pitch 0), every gun of `tubeSlotGuns`; measured, not promised (developer decision): the folded
///   gun box grown by 5 mm against the core body, main orbs and waist orbs, least per suit and
///   slot: light small body 0.0, main 29.0 (2 ms in); medium small body 0.0, main 0.0 (0 ms);
///   medium medium body 0.0, main 128.9; heavy small body -2.7 (2 ms in), main -42.7 (2 ms in),
///   waist -1.2 (20 ms in); heavy medium body -1.3 (2 ms in), main 76.1, waist -22.3 (28 ms in).
///   Promised and asserted: every hand target at the keys within `k_hold_reach_fraction` of its
///   arm's reach, and the driven point (rear face; muzzle face on the outgoing left-hand and tube
///   legs) at most 18.6 mm per ms (pitches -60, 0, 60). The tubes stretch at most 3.14 times
///   their rest length. Asserted: the utility arm, blended from `k_idle` toward `k_switch_lift` by
///   the lift weight at every 1 ms, keeps clear of the gun box on both paths
///   (`measureLiftArmClearance`); least per suit and slot: light 205.0 mm, medium small 194.6,
///   medium medium 25.0 (at rest), heavy small 232.8, heavy medium 73.8 (149 ms, lift 0.22).
///   The tubes' own clearance per path is in the report.
/// \todo ISSUE 26-10-19-02 Tube clearance residuals
inline constexpr std::array<TubeSuitRow, 3> k_tube_rows{{
    {.slots = {{TubeSlotRow{
                    .swing = {.anchor = {.right = 220 * mm, .forward = -259 * mm, .up = 1100 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .stow_right = 0 * mm,
                    .right_tube =
                        {.base = {.right = 40 * mm, .forward = -78 * mm, .up = 1080 * mm},
                         .base_tangent = {940, -342, 0},
                         .radius = 14 * mm,
                         .base_flatten = 2,
                         .rest_end = {.right = 207 * mm, .forward = -225 * mm, .up = 990 * mm}}},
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
                        {.base = {.right = 50 * mm, .forward = -92 * mm, .up = 1200 * mm},
                         .base_tangent = {940, -342, 0},
                         .radius = 16 * mm,
                         .base_flatten = 2,
                         .rest_end = {.right = 216 * mm, .forward = -253 * mm, .up = 1110 * mm}}},
                TubeSlotRow{
                    .swing = {.anchor = {.right = 330 * mm, .forward = -269 * mm, .up = 1435 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .stow_right = 0 * mm,
                    .right_tube =
                        {.base = {.right = 75 * mm, .forward = -110 * mm, .up = 1475 * mm},
                         .base_tangent = {940, -342, 0},
                         .radius = 16 * mm,
                         .base_flatten = 2,
                         .rest_end = {.right = 227 * mm, .forward = -253 * mm, .up = 1385 * mm}}}}},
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
                        {.base = {.right = 60 * mm, .forward = -115 * mm, .up = 1280 * mm},
                         .base_tangent = {940, -342, 0},
                         .radius = 18 * mm,
                         .base_flatten = 2,
                         .rest_end = {.right = 231 * mm, .forward = -295 * mm, .up = 1190 * mm}}},
                TubeSlotRow{
                    .swing = {.anchor = {.right = 280 * mm, .forward = -323 * mm, .up = 1675 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .stow_right = 0 * mm,
                    .right_tube =
                        {.base = {.right = 95 * mm, .forward = -146 * mm, .up = 1635 * mm},
                         .base_tangent = {940, -342, 0},
                         .radius = 18 * mm,
                         .base_flatten = 2,
                         .rest_end = {.right = 284 * mm, .forward = -295 * mm, .up = 1545 * mm}}}}},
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
    MilliMeterI32 const up =
        slot == StowSlot::k_small ? stow_floor_up + k_stow_gap + h.right : medium_top - h.right;
    return GunKey{.anchor = {.right = stow_right + h.forward,
                             .forward = land.backpack_rear - k_stow_gap - h.up,
                             .up = up},
                  .forward = {-1000, 0, 0},
                  .up = {0, 1000, 0}};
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
///   (`forward (-1000, 0, 0)`), grip back (`up (0, 1000, 0)`, the top face against the pack).
/// \detail `tubeStowKeyAt(suit, slot, weapon, suitGeometry(suit).stow_floor_up)`. With `h =
///   weaponFoldedHalfExtents(weapon)` and `L = bodyLandmarks(suitGeometry(suit).body_proportions)`:
///   the gun's own right, `cross(forward, up)`, is the body's down, so `h.right` is its vertical
///   half height and `h.up` its depth. Envelope centre `(row stow_right, L.backpack_rear -
///   k_stow_gap - h.up, z)` (the top face `k_stow_gap` behind the pack's rear face) with `z =
///   suitGeometry(suit).stow_floor_up + k_stow_gap + h.right` for `k_small` (the lower side
///   `k_stow_gap` above the stow floor) and `min(L.backpack_top - k_stow_gap,
///   G.arm.root.up - G.arm.segment_radius - k_stow_arm_root_gap) - h.right` for `k_medium` (the
///   upper side below both the pack's top and the utility arm's root ball, `G =
///   suitGeometry(suit)`); `anchor` (the rear attach, the right end) is that centre plus
///   `(h.forward, 0, 0)`. nullopt when the suit has no such slot (the light's medium). Holds for
///   every weapon type.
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
