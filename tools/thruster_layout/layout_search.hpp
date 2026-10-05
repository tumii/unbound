#pragma once

#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// PLAN-thruster-layout: the deterministic greedy descent that moves a suit's thruster orbs from
// PLAN-thruster-orbs' first-pass rows until every orb's field of fire is strictly clear
// (`thrusterFieldViolations`), keeping the placement relations R1 to R7. A tool library: nothing
// in the game links it; its output is pasted into `k_suit_geometry_inputs`. The rows deviate from
// it where PLAN-thruster-layout B1 logs a hand edit (the heavy's hip twin, the light's shoulder
// twin; documented on `k_suit_geometry_inputs`), so `searchThrusterLayout` need not return the
// rows.
namespace unbound::tools {

/// \brief A searched layout and its pack-adjusted body proportions, with its remaining strict-
///   field violation count and compactness score (PLAN-thruster-layout L2).
struct SearchResult {
    BodyProportions body;
    ThrusterLayout layout;
    std::size_t violations;
    I64 score;
};

/// \brief PLAN-thruster-orbs' first-pass thruster layout of `type` (the rows merged in
///   `f1f4cc6`), the fixed origin of `layoutScore` and start s1 of `searchThrusterLayout`. It has
///   the role set and order of `type` and keeps R1 to R7 with `type`'s row body.
/// \pre `type` valid.
[[nodiscard]] ThrusterLayout firstPassThrusterLayout(suit::SuitType type);

/// \brief The compactness score of `layout` for suit `type` (L2), integer mm: the sum over right
///   twins `q < layout.pair_count` of `|Δright| + |Δup| + (Δforward < 0 ? 2 : 1) * |Δforward|`,
///   `Δ` the twin's centre minus the centre of twin `q` of `firstPassThrusterLayout(type)`, plus
///   `4 * max(0, ceil(sqrt(right² + forward²)) + layout.pod_radius - describe(type).radius)` of
///   the twin's own centre (the horizontal poke outside the suit's capsule). Moving one twin back
///   by `d` adds `2 d`, forward by `d` adds `d`, sideways or vertically by `d` adds `d` (while it
///   stays inside the capsule). The first-pass layout itself scores only its poke terms: 0 iff
///   none of its twins pokes outside the capsule (measured on the current rows, not promised: the
///   light's first-pass shoulder pokes, the medium's and heavy's twins do not). Pure.
/// \pre `type` valid; `layout` has the role set of `type` (`layout.pair_count` at most the
///   first-pass layout's).
[[nodiscard]] I64 layoutScore(suit::SuitType type, ThrusterLayout const& layout);

/// \brief The pack-adjusted copy of `body` for `layout` (L3): `backpack_bottom_up =
///   L.up + pod_radius` and `backpack_bottom_half_right = L.right + pod_radius` with `L` the
///   `k_main_lower` twin of `layout`; every other field as `body`. Pure.
/// \pre `layout` has a `k_main_lower` twin.
[[nodiscard]] BodyProportions packFollowingInnerMains(BodyProportions body,
                                                      ThrusterLayout const& layout);

/// \brief The strict-field violation count of `layout` on `body`:
///   `thrusterFieldViolations(buildBody(body), derivedThrusters(layout), k_thruster_flame_length_mm
///   * mm).size()` (render/entity_visual_tuning.hpp). Pure.
/// \pre `layout.pair_count <= k_max_thruster_pairs`; every twin's `right > 0` and `pod_radius > 0`.
[[nodiscard]] std::size_t layoutViolationCount(BodyProportions const& body,
                                               ThrusterLayout const& layout);

/// \brief The best layout the descent of PLAN-thruster-layout Design §The search finds for
///   `type`, from starts s1..s4 (s1 the first-pass layout; s2 every chest-borne twin, i.e. every
///   role but the ankles, moved back by `K = 16 r / 10 + 5` mm, `r` the pod radius; s3 the
///   main pair at 0-based index `k` among the main roles in table order moved outward by `k * K /
///   2` mm, so the inner mains stay; s4 s2 and s3 combined). A start that breaks
///   `thrusterPlacementRelationsHold` is skipped (s1 never is). Each descent step evaluates every
///   admissible move (each twin in table order, axis right, forward, up, step 10, 20, 40, 80 mm,
///   sign `-` first; admissible iff the moved layout with `packFollowingInnerMains` keeps
///   `thrusterPlacementRelationsHold` and the twin's `right > 0`), takes the smallest
///   `(violations, score)` (ties to the earliest move) and applies it iff strictly better than the
///   current state; it ends when none is. The best final state (fewest violations, then lowest
///   score, then earliest start) is returned.
///   Every state it visits satisfies `thrusterPlacementRelationsHold`; `result.violations ==
///   layoutViolationCount(result.body, result.layout)`; `result.violations` is at most the
///   first-pass layout's count; `result.score == layoutScore(type, result.layout)`;
///   `result.body == packFollowingInnerMains(row body, result.layout)`, so every body field other
///   than `backpack_bottom_up` and `backpack_bottom_half_right` equals the suit's row.
///   Deterministic: two calls return equal results.
/// \pre `type` valid.
[[nodiscard]] SearchResult searchThrusterLayout(suit::SuitType type);

}  // namespace unbound::tools
