/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"

// The promise model of the tube switch: the guns a stow slot holds, a state that stows one of them
// there, and the clearance of its switch paths against the core body, the thruster orbs,
// caller-given sphere obstacles, the other stowed guns and the right arm, the hands' reach at the
// keys and the tubes' stretch. Read by the tube search (tools/arm_layout
// --tubes) and the tube tests; never by the game.
namespace unbound {

/// \brief The gun box inflation every clearance below keeps: `k_stow_gap`, 5 mm.
inline constexpr double k_tube_gun_inflation_mm = 5.0;

/// \brief The clearance sampling step along a switch: 2 ms of the 150 ms switch (a fifth of the
///   10 ms tick), as a share of the switch.
inline constexpr double k_tube_sample_share = 2.0 / 150.0;

/// \brief The largest move (mm) of any corner of a measured gun box between two consecutive
///   shares that `tubeSampleShares` leaves unsplit: 20 mm (engineering: the least main-orb
///   clearance found stays within 0.6 mm of a 1/16 ms reference on every shipped suit, slot and
///   gun).
inline constexpr double k_tube_sample_move_mm = 20.0;

/// \brief The finest gap `tubeSampleShares` splits down to: `k_tube_sample_share / 32` (1/16 ms
///   of the 150 ms switch).
inline constexpr double k_tube_sample_share_min = k_tube_sample_share / 32.0;

/// \brief A sphere obstacle for the tube measures: centre (mm) in the layout state's frame (the
///   body at rest at the origin facing +y: `x` right, `y` forward, `z` up, the frame of
///   `FrameOffsetMm` body offsets) and radius (mm).
struct TubeObstacleSphere {
    Vec3<double> center_mm;
    double radius_mm;
};

/// \brief The guns a stow slot's tubes carry: `k_small` every small weapon; `k_medium` every
///   small and medium weapon, each in the weapon table's order; empty when the suit has no such
///   slot (`tubeArm` nullopt). A side arm is never stowed on a tube.
/// \pre `suit` valid.
[[nodiscard]] std::vector<weapon::WeaponType> tubeSlotGuns(suit::SuitType suit, StowSlot slot);

/// \brief A layout state: `state` stows the measured gun in its numbered slot `slot`.
struct TubeLayoutState {
    PlayerState state;
    InventorySlot slot;
};

/// \brief A state of `suit` at the origin facing +y (world `x` its right) whose numbered slot
///   carried by `slot`'s carrier holds `gun`, and that slot: the loadout fills the side-arm
///   carriers with pistols and, for `k_medium`, the small carriers with chainguns S at the lower
///   positions, then `gun`; nullopt when no such loadout puts `gun` on that carrier (so
///   `tubeSlotOf` of the returned slot is always `slot`). Nothing else of the state is set (no
///   switch, current slot melee). Pure.
/// \pre `suit` valid.
[[nodiscard]] std::optional<TubeLayoutState> tubeLayoutState(suit::SuitType suit, StowSlot slot,
                                                             weapon::WeaponType gun);

/// \brief The switch shares (path fractions in [0, 1]) at which `measureTubePaths` samples
///   `layout`'s gun on the paths of `keys`.
/// \detail With `N = lround(1 / k_tube_sample_share)`: starts from the grid `i / N`, `i = 0..N`;
///   a gap `[a, b]` of consecutive shares is split at `(a + b) / 2`, recursively, while `b - a >
///   1.5 k_tube_sample_share_min` and some corner of the folded gun box (`weaponFoldedHalfExtents`
///   of the gun about the posed box's rear-face centre; corners matched by their signs along
///   `right`, `up`, `forward`) moves more than `k_tube_sample_move_mm` between `a` and `b` on the
///   incoming path (`tubeIncomingPoseOn(layout.state, aim, layout.slot, keys, ·)` with `aim` the
///   `WeaponAim` of frame `{0, 1, 0}` and target `{}`) or on the outgoing path
///   (`tubeOutgoingPoseOn`, same arguments). So the result is strictly ascending, starts at 0 and
///   ends at 1, contains every grid share `i / N`, every gap is `1 / (N 2^j)` for some `j` in 0..5,
///   and in every gap with `j < 5` no corner of either path's box moves more than
///   `k_tube_sample_move_mm`. Pure, deterministic.
/// \pre `layout` from `tubeLayoutState`; `keys`' directions unit within 1/1000.
[[nodiscard]] std::vector<double> tubeSampleShares(TubeLayoutState const& layout,
                                                   TubeSwitchKeys const& keys);

/// \brief The measured switch paths of one gun on one slot.
/// \detail Every clearance is the least, over the samples, of the signed distance (mm) from the
///   surface of the gun box (its folded envelope `weaponFoldedHalfExtents` about the posed box's
///   rear-face centre: an impaler's unfolding limbs are the hold table's to clear, not this
///   model's) (sampled on a grid of at most `sample_mm` spacing per face) to the obstacle, minus
///   `k_tube_gun_inflation_mm`: negative means the inflated box meets it. `body_mm`: the core body
///   (`suitCoreBody`, `bodyPartOutsideMm`) without the human arm parts
///   (`k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand`, which move with the hands); its part
///   index in `body_part`. `main_mm`: the main thruster orbs (roles `k_main_lower`, `k_main_upper`,
///   `k_main_lower_outer`, `k_main_rear`; exact box-to-sphere distance). `waist_mm`: the waist
///   orbs (`k_waist`), `+inf` without any. Each orb is a sphere at the rest centre of its
///   `suitThrusters(suit)` pod, `(right, forward, up)` mm in `TubeObstacleSphere`'s frame, of the
///   pod's `radius`. `body_ms`, `main_ms`, `waist_ms`: the switch time (ms
///   of 150) of each minimum, and `body_incoming`, `main_incoming`, `waist_incoming` whether it was
///   on the incoming path. The samples: the incoming and the outgoing path of the gun at every
///   share of `tubeSampleShares(layout, keys)` (`share_count` of them per path), at pitch 0, zero
///   motion; a sample's time is its share times the suit's switch duration. `stowed_gun_mm`: the
///   suit's other stowed guns, placed as `measureTubeClearance` places them (the layout's loadout
///   plus its stand-in guns, by the rule stated there), each the box `idleWeaponPose` gives it with
///   the current slot melee and no switch, counted when its `carrierClass` is small, medium or
///   large (so `stowed_gun_mm` is `+inf` exactly when no other numbered slot of that state holds a
///   gun on such a carrier): the least, over the surface points of either box (`sample_mm` grid),
///   of the point's signed distance to the other box, minus `k_tube_gun_inflation_mm`. `extra_mm`:
///   the spheres of `extra`, exact box-to-sphere signed distance minus the sphere's radius and
///   `k_tube_gun_inflation_mm`. Each with the time and path of its minimum (`*_ms`, `*_incoming`);
///   `+inf` (time 0, not incoming) with nothing to measure. Both are measurements, like `body_mm`.
///   `incoming_length_mm` (tube leg, hand leg) and `outgoing_length_mm` (right hand, left hand,
///   tube leg): the driven point's path length per leg (see `held_step_mm`), from the same samples.
///   `right_reach_mm`: the right wrist target's distance at the hand-over key (`gripTarget` on the
///   hand-over box) beyond `k_hold_reach_fraction` of the right arm's reach from its shoulder
///   (`readyArmPose`); `left_reach_mm` likewise for the left hand's `frontAttachTarget` on the
///   take-over and the hand-back box, the larger; negative means within reach. `held_step_mm`: the
///   largest distance the driven point moves between consecutive 1 ms samples of either path
///   (the suit's switch duration) at pitches -60, 0 and 60: both samples measured at the driven
///   point of the earlier sample's leg (rear face; muzzle face on the outgoing left-hand and tube
///   legs). `body_mm`, `main_mm`, `waist_mm` (and their parts and times)
///   are measurements: negative values are reported residuals, not contract violations.
struct TubePathMeasure {
    double body_mm;
    std::size_t body_part;
    double body_ms;
    bool body_incoming;
    double main_mm;
    double main_ms;
    bool main_incoming;
    double waist_mm;
    double waist_ms;
    bool waist_incoming;
    std::array<double, 2> incoming_length_mm;
    std::array<double, 3> outgoing_length_mm;
    double right_reach_mm;
    double left_reach_mm;
    double held_step_mm;
    double stowed_gun_mm;
    double stowed_gun_ms;
    bool stowed_gun_incoming;
    double extra_mm;
    double extra_ms;
    bool extra_incoming;
    std::size_t share_count;
};

/// \brief The measure of `layout`'s gun on the paths of `keys` (see `TubePathMeasure`), with the
///   caller's sphere obstacles `extra` (none by default).
/// \detail Measured on the shipped rows (`k_tube_rows`) by `tools/arm_layout --tubes --report`
///   (15 mm surface sampling, `extra` the rest thruster trunks), every gun of `tubeSlotGuns`;
///   measured, promised only where stated below. Least per suit and slot, with gun, path and ms
///   of the switch:
///   - light small: body 0.0 (in 0); main 19.0 (chaingun S, out 128.0); trunks 6.3 (chaingun S,
///     in 0); stowed guns none;
///   - medium small: body 0.0 (in 0); main 0.0 (chaingun S, in 0); trunks 0.8 (chaingun S, in 0);
///     stowed guns 28.2 (disc launcher S, in 0);
///   - medium medium: body 0.0 (in 0); main 79.6 (chaingun S, in 26.5); trunks 3.3 (chaingun S,
///     in 0); stowed guns 2.1 (chaingun S, in 31.0);
///   - heavy small: body 0.0 (chaingun S, in 0); main 4.2 (chaingun S, in 0); waist 49.7
///     (shuriken launcher S, in 0); trunks -4.0 (chaingun S, in 0); stowed guns 86.8 (chaingun
///     S, out 138.0);
///   - heavy medium: body 0.0 (chaingun S, in 0); main 17.9 (chaingun M, in 25.2); waist 48.1
///     (disc launcher M, in 43.5); trunks 35.0 (chaingun M, in 25.2); stowed guns 8.0 (chaingun
///     M, in 15.25).
///   Shares per path: 250 to 329 on average per suit and slot, 334 at most. `held_step_mm`:
///   promised at most 35 mm per ms (`k_tube_rows`; measured 31.5, heavy medium chaingun S).
///   Promised on the heavy: `stowed_gun_mm >= 0` for every gun of `tubeSlotGuns` on both slots
///   (asserted).
///   Deviation: heavy small: a stowed gun lies 4.0 mm into a rest trunk at its stow.
/// \todo ISSUE 26-10-19-02 Tube clearance residuals
/// \pre `sample_mm > 0`; `keys`' directions unit within 1/1000; every sphere of `extra` has a
///   finite centre and `radius_mm >= 0`.
[[nodiscard]] TubePathMeasure measureTubePaths(TubeLayoutState const& layout,
                                               TubeSwitchKeys const& keys, double sample_mm,
                                               std::span<TubeObstacleSphere const> extra = {});

/// \brief A switching tube gun against the utility arm's hanging arm-slot gun: `gun_mm` the least
///   clearance (mm), `gun_ms` the switch time (ms) of that minimum, `gun_incoming` whether it was
///   on the incoming path.
struct TubeArmGunClearance {
    double gun_mm;
    double gun_ms;
    bool gun_incoming;
};

/// \brief The clearance of `layout`'s gun on the paths of `keys` from the gun `arm_gun` hanging
///   idle on the utility arm (side +1).
/// \detail The samples are exactly `measureTubePaths`' (same `layout`, `keys`): the incoming and
///   the outgoing path at every share of `tubeSampleShares(layout, keys)`, pitch 0, zero motion,
///   each the folded box about its rear-face centre; a sample's time is its share times the suit's
///   switch duration. The obstacle is `hangingWeaponPose(S, (0, 1, 0), +1, arm_gun)` with `S` =
///   `layout.state` with `arm_gun` in `InventorySlot::k_arm`, the melee slot current and no switch
///   (whatever `layout.state` holds in its arm slot is replaced, so the result does not depend on
///   it). `gun_mm` is the least, over the surface points of either box on a `sample_mm` grid, of
///   the point's signed distance to the other box, minus `k_tube_gun_inflation_mm` (as
///   `stowed_gun_mm`); negative means the inflated box meets the hanging gun. `gun_ms` and
///   `gun_incoming` are those of the first sample in share order that reaches the minimum. The
///   arm-slot gun is not part of `measureTubePaths`' `stowed_gun_mm`. Measured on the shipped rows
///   at `sample_mm` 15 with the table's keys (`tubeSwitchKeys`), least per suit and slot over
///   `tubeSlotGuns` and every gun the utility arm carries (railgun, grapple and every small
///   weapon), with the tube gun, path and ms:
///   - heavy small: 44.0 (railgun; chaingun S, out 135.0);
///   - heavy medium: 8.0 (chaingun M, in 15.25) for every arm gun but `k_impaler_s` and
///     `k_imploder_s`, which reach -15.0 (chaingun M, in 15.25);
///   - light small: 13.0 (chaingun S, in 15.0); `k_impaler_s`, `k_imploder_s` -10.0 (chaingun S,
///     out 135.0);
///   - medium small: 218.0 (chaingun S, in 18.5) for every arm gun but `k_impaler_s` and
///     `k_imploder_s`, which reach 215.6 (chaingun S, in 11.5);
///   - medium medium: 98.0 (`k_impaler_s`; chaingun M, in 15.25).
///   Promised on the medium and the heavy (asserted): `gun_mm >= 0` on both slots for every arm
///   gun except `k_impaler_s` and `k_imploder_s` on the heavy's medium slot, a recorded deviation
///   of at most 15 mm. On the light (asserted): `gun_mm >= 0` for every arm gun except
///   `k_impaler_s` and `k_imploder_s`, a recorded deviation of at most 10 mm. Pure,
///   deterministic.
/// \pre as `measureTubePaths` (`sample_mm > 0`, `keys`' directions unit within 1/1000);
///   `weaponRail(arm_gun, k_arm)` engaged (as `hangingWeaponPose` side +1).
[[nodiscard]] TubeArmGunClearance measureTubeArmGun(TubeLayoutState const& layout,
                                                    TubeSwitchKeys const& keys, double sample_mm,
                                                    weapon::WeaponType arm_gun);

/// \brief How many tube radii from its root a tube sample must lie to count in
///   `measureTubeClearance`: the root itself is seated in the back.
inline constexpr double k_tube_root_skip = 2.5;

/// \brief The measured clearance of the tubes over the switches of one gun, each entry `[0]` for
///   the incoming switch (from the melee slot to the gun) and `[1]` for the outgoing one (back to
///   the melee slot); every clearance is the least, over the samples (every 1 ms of the suit's
///   switch duration, ends included, pitch 0, zero motion) and over every tube of the suit
///   (`tubeCurves`, each curve sampled at 33 evenly spaced parameters, those within
///   `k_tube_root_skip` radii of the root skipped), of the signed distance (mm) from the sample to
///   the obstacle minus the tube's radius: negative means the tube enters it. `body_mm`: the core
///   body (`suitCoreBody`) without the human arm parts and without `k_backpack` (an undrawn
///   landmark on the ridge suits, inside MERC's drawn panel); `main_mm`: the main thruster orbs;
///   `gun_mm`: every other stowed gun's box (`idleWeaponPose`; the guns of the other tube slot and
///   of the large carrier that `measureTubeClearance` adds), the tube's own gun excluded. `+inf`
///   when there is no such obstacle. `end_step_mm`: the largest move of any tube's end between
///   consecutive 1 ms samples. `own_stow_mm`: the stowed state (current slot melee, no switch):
///   the least clearance of the measured gun's two tubes to that gun's folded stow box.
///   `own_gun_mm[i]`: the same over the path's 1 ms samples against the gun's current folded box
///   (`tubeSwitchPoses` while on its path, its stow box while stowed, none while drawn), attached
///   or free. Both sample `tubeCurvePoint` at 33 even parameters and skip samples within
///   `k_tube_root_skip` radii of the root and within 2 radii of the end (the grip); `+inf` when
///   nothing is measured. `shape_step_mm[i]`: the largest symmetric Hausdorff distance (from a
///   vertex of either polyline to the other polyline) between a tube's 33-point polylines at
///   consecutive samples, over every tube of the suit. `stow_body_mm`: the stowed state's two
///   tubes of the measured gun's slot against the core body (as `body_mm`: same parts, 33
///   samples, root skip). `rest_body_mm` and `rest_main_mm`: the drawn state (the measured gun's
///   slot current, no switch), that slot's two free rest stubs against the core body and the main
///   thruster orbs (as `body_mm` and `main_mm`). `extra_mm[i]`, `stow_extra_mm`, `rest_extra_mm`:
///   as `main_mm[i]`, `stow_body_mm` and `rest_main_mm` (same tubes, samples and root skip)
///   against the spheres of `extra`: the least `|p - c| - radius_mm - r` over tube samples `p`
///   (tube radius `r`) and spheres; `+inf` with no sphere. Promised on the shipped rows below.
/// \detail Promised on the shipped rows (asserted, every suit, slot and gun of `tubeSlotGuns`):
///   `own_stow_mm >= 0` (measured least: 3.82 on heavy small `shuriken_launcher_s`, at least 3.9
///   on every other suit and slot); `shape_step_mm[i] <= end_step_mm[i] + 20` (measured excess
///   `shape_step_mm[i] - end_step_mm[i]` at most 0.0); `stow_body_mm >= 0`, `rest_body_mm >= 0`
///   and `rest_main_mm >= 0` (measured least: 15.95, 15.03 and 80.89);
///   `main_mm[i] >= 0` (measured least: 63.7 incoming, 63.7 outgoing); and with `extra` the rest
///   thruster trunks (`render::trunkObstacles(render::restThrusterTrunks(suit))`,
///   render/thruster_trunk.hpp): `extra_mm[i] >= 0`, `stow_extra_mm >= 0` and `rest_extra_mm >= 0`
///   (measured least: 30.2 incoming, 39.0 outgoing, 48.6 and 49.2).
struct TubeClearance {
    std::array<double, 2> body_mm;
    std::array<double, 2> main_mm;
    std::array<double, 2> gun_mm;
    std::array<double, 2> end_step_mm;
    double own_stow_mm;
    std::array<double, 2> own_gun_mm;
    std::array<double, 2> shape_step_mm;
    double stow_body_mm;
    double rest_body_mm;
    double rest_main_mm;
    std::array<double, 2> extra_mm;
    double stow_extra_mm;
    double rest_extra_mm;
};

/// \brief The most time (ms) of a fresh tube switch a switching gun may be inside the turning
///   utility arm: one frame at 60 Hz.
inline constexpr double k_switch_lift_inside_max_ms = 17.0;

/// \brief The sampling step (ms) of `measureLiftArmClearance` over the switch.
inline constexpr double k_lift_arm_sample_ms = 0.1;

/// \brief The turning utility arm against a switching gun: `inside_ms` how long (ms, a whole
///   number of `k_lift_arm_sample_ms` samples) the arm is inside the gun box over the switch,
///   `return_mm` the least distance over the arm's turn back after the switch.
struct LiftArmClearance {
    double inside_ms;
    double return_mm;
};

/// \brief The utility arm, turning into its switch lift as the arm follower draws it on a fresh
///   switch (`tubeLiftWeight`'s blend with the follower's slew on top), against the folded gun box
///   of `layout`'s gun on both switch paths of `keys`, pitch 0, zero motion.
/// \detail The arm at hand direction `h` is `armForward` from the utility root
///   (`detail::weaponArmRootOn(state, torso, 1)`) with the first two segment directions of
///   `armKeyframeDirections(k_idle, suit, 1)` and `h` as the third; its distance to a box is the
///   least `liftBoxDistance - segment_radius` over 41 evenly spaced points of each segment axis
///   (negative: inside, at most minus the segment radius). With `h_0`, `h_1` the hand directions
///   of `k_idle` and `k_switch_lift`, `D` the suit's switch duration in ms, `s =
///   k_lift_arm_sample_ms` and `N = round(D / s)`:
///   - `inside_ms`: `s` times the number of `k` in `0, 1, ..., N` at which the drawn hand `h_k`
///     has a negative distance to the incoming or the outgoing box at switch share `k / N`. The
///     drawn hand follows the authored one as the arm follower does: with `L_k =
///     tubeLiftWeight(S, t_0 + k s, P)` (`S` the layout state drawing `layout.slot` fresh from
///     melee at `t_0`, `P` its folded presentation) the authored hand is `unit((1 - L_k) h_0 + L_k
///     h_1)` (a hand-direction blend that approximates `armPose`'s joint-position blend toward
///   `k_switch_lift`), `h_0` is the drawn hand at `k = 0`,
///     and `h_k = slewedAxis(h_{k-1}, authored_k, r_k s / 1000)` with `r_k =
///     max(k_switch_lift_turn_rad_s, k_arm_follow_floor_rad_s)` while `L_k > 0`, else
///     `k_arm_follow_floor_rad_s` (the idle arm's authored rate is 0);
///   - `return_mm`: the least distance, over `i = 0..40`, of the arm at `h = slewedAxis(h_1, h_0,
///     (i / 40) * angle(h_0, h_1))` to both boxes at share 1.
///   Pure.
/// \pre `layout` from `tubeLayoutState`; `keys`' directions unit within 1/1000.
[[nodiscard]] LiftArmClearance measureLiftArmClearance(TubeLayoutState const& layout,
                                                       TubeSwitchKeys const& keys);

/// \brief The stand-in large gun the tube checks place on the large carrier: the large-category
///   weapon with the largest `weaponBoxHalfExtents(...).right` (the lowest `weapon::WeaponType` on
///   a tie), so the broadest large gun is the one the tubes must clear. Pure.
[[nodiscard]] weapon::WeaponType tubeStandInLargeGun();

/// \brief The tube clearance (`TubeClearance`) over the switches of `layout`'s gun, with the suit's
///   other stowed guns present: the layout's loadout plus stand-in guns, in this order: a chaingun
///   M when `layout.slot` is on the small tube slot and the suit's capacity has a medium carrier, a
///   chaingun S when it is on the medium tube slot and the capacity has a small carrier, and
///   `tubeStandInLargeGun()` when the capacity has a large carrier. Each stand-in tries only the
///   first numbered position (`k_weapon_1` to `k_weapon_4`) still empty at that point; it is
///   placed there unless that would move `layout.slot` off its tube slot (`tubeSlotOf`), in which
///   case it is dropped and no other position is tried; with no empty position it is dropped.
///   Also measures the caller's sphere obstacles `extra` (none by default). Promised where
///   `TubeClearance` says so. Reads the table's keys. Pure.
/// \pre `layout` from `tubeLayoutState`; `extra` as `measureTubePaths`.
[[nodiscard]] TubeClearance measureTubeClearance(TubeLayoutState const& layout,
                                                 std::span<TubeObstacleSphere const> extra = {});

/// \brief How close the switching gun comes to the right arm while the right hand does not hold
///   it: per capsule the least distance (mm) and the time (ms of the switch) and path of that
///   least.
struct TubeRightArmClearance {
    double upper_arm_mm;
    double upper_arm_ms;
    bool upper_arm_incoming;
    double forearm_mm;
    double forearm_ms;
    bool forearm_incoming;
};

/// \brief The right arm against `layout`'s switching gun on the table's keys
///   (`tubeSwitchKeys`); equals the keys overload with the table's keys.
/// \detail At every share `s` of `tubeSampleShares(layout, keys)` and on each path whose gun pose
///   at `s` (`tubeIncomingPoseOn` / `tubeOutgoingPoseOn`) has a `holder` other than
///   `Holder::k_right_hand`: the layout state switched at `t0` (incoming: current `layout.slot`,
///   `previous_slot` melee; outgoing: current melee, `previous_slot` `layout.slot`), at `now = t0
///   + llround(s D)` with `D` the suit's switch duration in ns, its right arm `R =
///   humanArmPoses(state, aim, now, {}, presentation).right` (`aim` the `WeaponAim` of frame
///   `{0, 1, 0}`, target `{}`). `upper_arm_mm`: the capsule
///   from `R.shoulder` to `R.elbow` with radius `max(radius, end_radius)` of `suitCoreBody`'s right
///   `k_upper_arm` part; `forearm_mm`: the capsule from `R.elbow` to the midpoint of `R.elbow` and
///   `R.wrist` with the right `k_forearm` part's radius likewise (the wrist half closes on the grip
///   at the hand-over and is not counted). Each: the least, over the surface points of the folded
///   gun box at `sample_mm`, of the point's distance to the capsule surface, minus
///   `k_tube_gun_inflation_mm`; negative means the inflated box meets the arm. `+inf` (time 0,
///   not incoming) when no sample qualifies. Pure.
///   Promised on the shipped rows (asserted, every suit, slot and gun of `tubeSlotGuns`):
///   `upper_arm_mm >= 0` and `forearm_mm >= 0` (measured least: 105.7 and 28.0).
///   Measured on the shipped rows by `tools/arm_layout --tubes` (15 mm), least per suit and slot
///   (upper arm; forearm), with gun, path and ms: light small 122.5 (impaler S, out 20.0); 37.8
///   (impaler S, in 57.0); medium small 126.9 (disc launcher S, out 20.0); 49.5 (impaler S, in
///   58.0); medium medium 105.7 (disc launcher M, out 20.0); 28.0 (impaler M, in 57.5); heavy
///   small 162.3 (impaler S, out 20.0); 66.1 (impaler S, in 58.5); heavy medium 139.3 (disc
///   launcher M, out 20.0); 45.4 (impaler M, in 58.0).
/// \pre `layout` from `tubeLayoutState`; `sample_mm > 0`.
[[nodiscard]] TubeRightArmClearance measureTubeRightArm(TubeLayoutState const& layout,
                                                        double sample_mm);

/// \brief `measureTubeRightArm` with the switching gun on the paths of `keys` in place of the
///   table's: the same samples (`tubeSampleShares(layout, keys)`), the same legs (holder other
///   than `Holder::k_right_hand`), the same capsules and inflation; the gun pose at each share is
///   `tubeIncomingPoseOn` / `tubeOutgoingPoseOn` with `keys`. The right arm is `humanArmPoses` of
///   the layout state, which reads the table's keys; on these legs it depends only on the
///   `hand_over` and `take_over` keys, hence the precondition. With the table's keys
///   (`*tubeSwitchKeys(suit, slot, gun)`) every field equals `measureTubeRightArm(layout,
///   sample_mm)`. Pure.
/// \pre `layout` from `tubeLayoutState`; `sample_mm > 0`; `keys`' directions unit within 1/1000;
///   `keys.hand_over` and `keys.take_over` equal the table's for the layout's suit, slot and gun
///   (otherwise the arm and the gun disagree: the result is unspecified).
[[nodiscard]] TubeRightArmClearance measureTubeRightArm(TubeLayoutState const& layout,
                                                        TubeSwitchKeys const& keys,
                                                        double sample_mm);

/// \brief The largest stretch of `suit`'s tubes over every switch of `layout`'s gun (incoming and
///   outgoing, `k_tube_sample_share` steps, pitch 0): the greatest ratio of a tube curve's length
///   (`tubeCurves`, 64 chords) to its rest length (the same tube free, its end on `rest_end`).
///   Reads the table's keys. Pure.
/// \pre `layout` from `tubeLayoutState`.
[[nodiscard]] double tubeMaxStretch(TubeLayoutState const& layout);

/// \brief The least clearance between the drawn parts of two guns over one switch, and how long
///   it is negative.
/// \detail `least_mm` (mm, negative: the parts interpenetrate by that much); `least_ms` (ms
///   after the switch stamp) of the first sample reaching it; `first`, `second` the weapons of
///   that pair, the lower slot first; `below_zero_ms` the number of 1 ms samples whose least is
///   below 0. With no pair measured: `+inf`, 0, `k_none`, `k_none`, 0.
struct SwitchPartClearance {
    double least_mm;
    double least_ms;
    weapon::WeaponType first;
    weapon::WeaponType second;
    int below_zero_ms;
};

/// \brief The drawn guns of `state`'s loadout against each other over a single switch from
///   `from` to `to` (no switch in progress when it starts).
/// \pre `state.spawn.suit_type` valid; `from != to`; `from` and `to` are `k_melee` or a numbered
///   slot (`k_weapon_1..4`) holding a weapon; `sample_mm > 0`. Anything else is undefined.
/// \detail With `t0 = tickFromNanos(2'000'000'000)`: `S0` is `state` with current slot `k_melee`
///   and no switch stamp; `S1` is `S0` with current `from` and `switched_at = t0 - 1 s`; `S2` is
///   `S1` with current `to` and `switched_at = t0`; `P1 = foldPresentation({}, S0, S1, nullptr,
///   t0 - 1 s)`, `P2 = foldPresentation(P1, S1, S2, nullptr, t0)` (kinematics/
///   presentation_fold.hpp), so the switch to `from` has ended and no slot path is recorded. At
///   every whole millisecond `k = 0 .. D` (`D` the longer of `slotPathDuration(suit, weapons,
///   to, k_draw)` and, when `from` is a numbered slot, `slotPathDuration(suit, weapons, from,
///   k_stow)`, in whole ms rounded up), `now = t0 + k ms`, `aim` the `WeaponAim` of frame
///   `{0, 1, 0}` and target `{}`, zero motion: every numbered slot's box of
///   `weaponBoxPoses(S2, aim, now, {}, P2)` (the melee and arm slots are not measured) gives its
///   parts `weaponPartPoses(box, weapon, 0, 1 - weaponOpenFraction(S2, P2, now, slot), 0,
///   carrierClass(suit, weapons, slot))`; a pair of slots counts at `now` when at least one of
///   the two is on a tube path (a slot of `tubeSwitchPoses(S2, aim, now, {}, P2)`'s `incoming`,
///   `outgoing`, `outgoing_other` or `returning`); its distance is the least, over every part of
///   one and every part of the other, of the signed distance between the two parts' oriented
///   boxes (`WeaponPartPose::pose`; a cylinder as its box) over both boxes' surface points on a
///   `sample_mm` grid; no inflation. A sample's least is the least over its counted pairs.
///   Pure, deterministic.
///   Measured on the shipped rows at `sample_mm` 5 (loadouts light `{sword, S, pistol}`, medium
///   `{sword, S, M, pistol}`, heavy `{sword, S, M, pistol, mortar}`; S every gun of
///   `tubeSlotGuns(suit, k_small)`, M the medium-category guns of `tubeSlotGuns(suit,
///   k_medium)`: on the medium every S with every M; on the heavy one M per S, the `i`-th S with
///   the `(i mod count)`-th M, so every S and every M runs), least with pair, ms and ms below 0,
///   per suit and switch kind (melee to S, S to melee on the light, S to M, M to S):
///   - light, melee to S: -13.8 (impaler S vs pistol, 55 ms), 6 ms below 0;
///   - light, S to melee: 22.6 (disc launcher S vs pistol, 0 ms), 0 ms below 0;
///   - medium, melee to S: -19.9 (disc launcher S vs disc launcher M, 6 ms), at most 16 ms below
///     0 (shuriken launcher S with disc launcher M);
///   - medium, S to M: -12.5 (impaler M vs pistol, 60 ms), at most 2 ms below 0;
///   - medium, M to S: 3.4 (disc launcher M vs pistol, 15 ms), 0 ms below 0;
///   - heavy, melee to S: 10.0 (impaler S vs pistol, 56 ms), 0 ms below 0;
///   - heavy, S to M: 4.0 (chaingun M vs mortar, 16 ms), 0 ms below 0;
///   - heavy, M to S: -0.3 (chaingun M vs mortar, 125 ms), 1 ms below 0.
///   At rest (all stowed; measured by probe, not by this function): light 135.3, medium 5.5
///   (disc launcher S vs disc launcher M), heavy 20.8.
///   Promised (asserted): `below_zero_ms <= 50` for every switch of that matrix.
///   Not measured here, recorded: overlapping or interrupted switches clip longer, e.g. on the
///   heavy a small gun into the medium gun by 66 mm for 30 ms (switches at 1000, 1020, 1040 ms),
///   and the medium gun on the right tube into the right upper arm by 56 mm (medium) and 23 mm
///   (heavy) for up to 8 ms when a switch back interrupts a draw 60 ms in.
[[nodiscard]] SwitchPartClearance measureSwitchParts(PlayerState const& state, InventorySlot from,
                                                     InventorySlot to, double sample_mm);

}  // namespace unbound
