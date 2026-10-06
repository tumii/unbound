#pragma once

#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// PLAN-compact-pods: the deterministic search that moves a suit's thruster orbs from its current
// rows until every orb sits within one orb radius of the body or pack (C1), clear of the stowed
// guns (C5), with both stows fitting above the main cluster and the pack never moved up (C6), no
// fired flame meets a mount and as few as possible meet the body or a stow, keeping the placement
// relations R1 to R7; then grows the pans. A tool library: nothing in the game links it; its
// output is pasted into `k_suit_geometry_inputs` and `k_thruster_mount_rows`.
namespace unbound::tools {

/// \brief The pack-adjusted copy of `body` for `layout` (PLAN-thruster-layout L3, kept by
///   PLAN-compact-pods E1): `backpack_bottom_up = L.up + pod_radius` and
///   `backpack_bottom_half_right = L.right + pod_radius` with `L` the `k_main_lower` twin of
///   `layout`; every other field as `body`. Pure.
/// \pre `layout` has a `k_main_lower` twin.
[[nodiscard]] BodyProportions packFollowingInnerMains(BodyProportions body,
                                                      ThrusterLayout const& layout);

/// \brief A searched candidate and its keys.
struct SearchResult {
    ThrusterCandidate candidate;
    ThrusterLayoutKeys keys;
};

/// \brief The keys the search compares: `thrusterLayoutKeys(type, c, k_thruster_flame_length_mm *
///   mm)` (render/entity_visual_tuning.hpp). Pure.
/// \pre as `thrusterLayoutKeys`.
[[nodiscard]] ThrusterLayoutKeys searchKeys(suit::SuitType type, ThrusterCandidate const& c);

/// \brief PLAN-compact-pods Design §The search for `type`.
/// \pre `type` valid.
/// \detail Row body `B` (`k_suit_geometry_inputs[type].body_proportions`), every candidate `{
///   packFollowingInnerMains(B, layout), layout, mounts}`, keys `searchKeys`.
///   - Starts: s1 the row's `.thrusters` layout with every main twin moved down by the largest
///     amount any main twin lies above its `k_main_thruster_up_cap` (orchestrator D35; the cluster
///     moves as one, so the main steps of R3 hold); s2 s1 with every twin but the `k_main_lower`
///     one, in table order, whose `gap = thrusterOrbGapMm(buildBody(body), orb)` exceeds its radius
///     `r` moved to `c - n (gap - floor(r / 2))` rounded componentwise to whole mm (`n` the outward
///     unit gradient, central difference 0.5 mm, of the obstacle part nearest `c`), each move kept
///     only when the layout with it still keeps `thrusterPlacementRelationsHold` (with the pack
///     following) and the twin's `right > 0`; s3 s1 with the shoulder twin moved to the R4
///     point of least gap (orchestrator D34; `shoulderSeeded` in the source, a 2 mm scan). All
///     descend; the best final keys win (ties to the earlier start).
///   - Descent, with an all-zero pan row: each step evaluates every admissible move (each twin in
///     table order, axis right, forward, up, step 5, 10, 20, 40, 80 mm, sign `-` first; admissible
///     iff the moved layout with the pack following keeps `thrusterPlacementRelationsHold`, the
///     twin's `right > 0` and every main twin's `up <= k_main_thruster_up_cap` (D35, a hard bound);
///     the pack cap is a key term, not a condition), takes the smallest keys
///     (ties to the earliest move) and applies it iff strictly smaller than the current keys; it
///     ends when none is. Every candidate's shoulder struts are `thrusterShoulderStrutRow` of it.
///     A final descent then repeats this with the steps 1, 5, 10, 20, 40, 80 mm (developer
///     2026-10-06).
///   - Pan growth: for each `k_pan_only` pair in table order, with the other pans as found so far,
///     the largest whole `β` in `[k_pan_min_deg, k_pan_max_deg]` whose keys add no mount hit and no
///     excess compared with that pair having no pan (`mount_hits` and `excess` not above the
///     no-pan values; found by bisection, as a larger pan only adds hits and samples), else 0;
///     repeated until a pass changes no entry.
///   Every visited state keeps `thrusterPlacementRelationsHold(type, candidate.body, layout)`;
///   `candidate.body == packFollowingInnerMains(B, candidate.layout)`; `keys ==
///   searchKeys(type, candidate)`; `keys` are not above s1's keys with an all-zero pan row;
///   `thrusterMountRowHolds(candidate.mounts, type)`. Deterministic.
[[nodiscard]] SearchResult searchThrusterLayout(suit::SuitType type);

}  // namespace unbound::tools
