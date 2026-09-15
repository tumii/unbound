# PLAN-grapple-rope: the tether wraps around corners, and a miss is visibly a miss

Status: ready
Backlog source: docs/backlog/misc-fixes-pre-twoplayer-test.md ("feature: grappling hook physics")
Concept sources: csvs/unbound - numbers - weapons.csv row "grenades / the arm-slot: ... b) grapling-hook (only attaches to some surfaces, only 1/2/2 shots)"; csvs/unbound - loadout.csv row "alternatives: ... a grappling hook (with only a few shots); all movement enhancing options ... are bound to this single slot"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Sequence position: plan 2 of 7. Independent of plan 1 (touches `physics/grapple*`, `world_step.cpp`, `state.hpp`, `sync/serialization`, both renderers' cord drawers). PLAN-weapon-presentation later moves the cast origin to the right-shoulder muzzle; this plan keeps today's origin.

## Goal

The grapple cord stops passing through geometry: when a structure comes between the player and the anchor the cord bends around it (up to two bends) and pulls from the bend, so swinging past a pillar turns the player around it; a third obstruction cuts the cord. A cast that hits nothing attached is made legible: into open space the whole cord flies off and vanishes, into terrain the hook comes back to the hand. All of it is sim state, deterministic, on the wire, so both renderers and every client draw the same rope.

## Scope

- In:
  - Cast outcome: `GrappleHit::outcome` ∈ {attached, ground, miss}; terrain and region walls count as "ground" (via `clearanceAlong`), structures/deployables/agents/flags attach as before.
  - `PlayerState`: `grapple_bends[2]`, `grapple_bend_count`, `grapple_miss` (`GrappleMissKind`), `grapple_cast_origin`; snapshot format bump.
  - `applyGrappleTethers`: per-tick wrap/unwrap against map solids + deployables, pull from the nearest bend, cut on a third bend; `grappleMaxLength`/`tetherImpulse` unchanged.
  - `physics/grapple_pose.hpp` (`:types`): `grappleRopeGeometry(state, hand_mm)` — the polyline and alpha both renderers draw for attached / flying-off / retracting.
  - Both renderers draw the polyline from `grappleRopeGeometry` instead of the hand→anchor line.
- Out (non-goals and follow-ups):
  - Reel in/out, tension snap, hooking a home flag, terrain as an attach target, a hook head model (ISSUES "Grapple leftovers"; hook head is PLAN-weapon-presentation territory).
  - The cast's 8–11° downward bias (ISSUES "Grapple leftovers" (a)) — separate finding.
  - Wrapping around agents or flags (only immovable solids bend the rope).
  - Partial rope collision with terrain (the rope may still clip terrain; only solids bend it).

## Current state

- `physics/grapple_state.hpp` (`GrappleTargetKind`, count 4), `physics/grapple.hpp` (`grappleCast`: sphere sweep of `k_grapple_hook_radius_mm` 50 mm over `k_grapple_range_mm` 40 m against `worldSolids` + agents + free flags; terrain/regions ignored; miss returns `{origin + dir*range, k_none, 0}`), `physics/grapple_step.hpp` (`grappleMaxLength`, `tetherImpulse`, `applyGrappleTethers(next, dt)`), `physics/world_step.cpp:289` (the cast site, origin = `toExactLengthPoint(origin)`; on a miss it sets `grapple_remaining_ns = k_grapple_line_ns` 1 s and `grapple_anchor` = range end).
- `PlayerState` fields (`physics/state.hpp:220–248`): `grapple_target`, `grapple_target_id`, `grapple_rest_length_mm`, `grapple_anchor`, `grapple_remaining_ns`, `grapple_requested_this_tick` (never serialized); `grappleCordVisible(s)`.
- Constants `physics/constants.hpp:266–302` (`k_grapple_*`). Wire format 25 (`sync/serialization.hpp`). `world/jet_clearance.hpp`: `ClearanceHit clearanceAlong(map, start_mm, direction, range_mm)` — marching cast against terrain + regions + structures.
- STATUS "Grapple physics — a rubber band with a hard stop"; ISSUES "Grapple leftovers".

## Design

### Cast outcome

- `physics/grapple_state.hpp` gains `enum class GrappleCastOutcome : uint8_t { k_attached, k_ground, k_miss }` and `enum class GrappleMissKind : uint8_t { k_none, k_flying_off, k_retracting }` (+ `k_grapple_miss_kind_count = 3`).
- `grappleCast` gains `GameMap const& map` and returns `outcome`: let `d_solid` be the nearest attach hit distance (∞ if none) and `d_ground = clearanceAlong(map, origin, dir, range).distance` if it hit (∞ otherwise; coder reads `ClearanceHit`'s fields). `d_solid <= d_ground` → `k_attached` (anchor/kind/id as today). Else `d_ground < range` → `k_ground`, `anchor = origin + dir * d_ground` (rounded int mm), `kind = k_none`. Else `k_miss`, `anchor = origin + dir * range`.
  Note `clearanceAlong` also samples structures; since structures are in `solids`, `d_solid <= d_ground` holds for them within the march's sample spacing — the tie goes to attach.
- `world_step.cpp` cast site: `k_attached` as today; `k_ground` → `grapple_miss = k_retracting`, `grapple_remaining_ns = k_grapple_retract_ns`; `k_miss` → `grapple_miss = k_flying_off`, `grapple_remaining_ns = k_grapple_flyoff_ns`. In both miss cases `grapple_cast_origin = origin` (the cast's own start point, rounded) and `grapple_anchor` = the outcome's anchor. `grapple_remaining_ns` decays as today; when it reaches 0, `grapple_miss = k_none`. A new cast or an attach clears `grapple_miss`.

### Wrap / unwrap (in `applyGrappleTethers`, before the impulse, per attached owner)

- Rope polyline P = [owner_end, bends[0..n-1], far_end] where `owner_end` = the owner's capsule centre (not the hand — physics never depends on the arm animation) and `far_end` = the resolved far end (world anchor / agent centre / flag pole midpoint, as today).
- Wrap test: sweep a sphere of `k_grapple_hook_radius_mm` from the point *after* the owner (`bends[0]` if `n > 0`, else `far_end`) toward `owner_end` against `worldSolids(next, map)` (structures + deployables; same kernel `grappleCast` uses). If it hits at contact point `c` with contact normal `nrm` before reaching `owner_end` (minus one hook radius): new bend `b = round(c + nrm * k_grapple_hook_radius_mm)`. If `n == k_grapple_max_bends` (2) the cord is CUT: detach exactly like the F-cut (`grapple_target = k_none`, id 0, rest 0, `grapple_remaining_ns = 0`, bends cleared, cooldown as today's cut). Otherwise insert `b` at the front of `bends` (nearest the owner), `n += 1`.
- Unwrap test (run before the wrap test each tick, at most one unwrap per tick): if `n > 0`, sweep from the point after `bends[0]` (`bends[1]` or `far_end`) toward `owner_end`; if it reaches `owner_end` without a hit, drop `bends[0]`.
- Pull: the owner's tether end for `tetherImpulse` is `owner_end`; the other end is `bends[0]` as an immovable `TetherEnd` (mass nullopt) when `n > 0`, else the far end as today. Rest for the owner segment = `max(0, grapple_rest_length_mm − polyline length from bends[0] through far_end)` (in mm, rounded). `max = grappleMaxLength(rest_total) − same tail length` clamped ≥ rest + 1 mm. With `n > 0` the far end (a hooked agent or flag) receives no impulse this tick (the rope is pinned at the bend; deliberate simplification).
- `grapple_anchor` keeps being rewritten to the far end's live centre (today's rule).
- Detach (lost target, F-cut, death) clears bends.

### Presentation (`physics/grapple_pose.hpp`, `:types`, header-only, deps `core` + `state.hpp`)

- `GrappleRope { std::vector<Vec3<double>> points_mm; double alpha; }`; empty `points_mm` = draw nothing.
- Attached: `[hand, bends..., anchor]`, alpha 1.
- `k_retracting`: `t = 1 − remaining / k_grapple_retract_ns`; hook = `lerp(anchor, hand, t)`; `[hand, hook]`, alpha 1.
- `k_flying_off`: `t = 1 − remaining / k_grapple_flyoff_ns`; `dir = normalize(anchor − cast_origin)`; shift = `dir * k_grapple_flyoff_speed_mm_s * t * k_grapple_flyoff_s`; `[cast_origin + shift, anchor + shift]`, alpha `1 − t`.
- `grappleCordVisible` unchanged in meaning (attached or `grapple_remaining_ns > 0`). Both renderers replace their hand→anchor line with the polyline (same width logic per segment).

### Wire

- `sync/serialization.hpp` format 26: after the existing grapple fields append `u8 grapple_bend_count` (decode rejects > 2), `2 × (i32 x, y, z)` bends (always both slots written, unused zeros), `u8 grapple_miss` (rejects ≥ 3), `i32 ×3 grapple_cast_origin`. No back-compat reader.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_grapple_max_bends` | 2 | draft "max two, break at third point" |
| `k_grapple_retract_ns` | 400 ms | engineering (readable, shorter than the 1.5 s cooldown) |
| `k_grapple_flyoff_ns` | 1 s | today's `k_grapple_line_ns` (reused) |
| `k_grapple_flyoff_speed_mm_s` | 30 000 | engineering (leaves a 40 m range in ~1.3 s) |
| hook radius, range, spring, stop | unchanged | PLAN-grapple-physics |

### Public API sketch

```cpp
// physics/grapple_state.hpp
/// \brief How a cast ended: attached to a body, stopped by terrain/regions ("ground"), or
///   nothing within range.
enum class GrappleCastOutcome : std::uint8_t { k_attached, k_ground, k_miss };
/// \brief The post-miss presentation a `PlayerState` carries while `grapple_remaining_ns > 0`.
enum class GrappleMissKind : std::uint8_t { k_none, k_flying_off, k_retracting };
inline constexpr std::size_t k_grapple_miss_kind_count = 3;
inline constexpr std::uint8_t k_grapple_max_bends = 2;

// physics/grapple.hpp
struct GrappleHit {
    Vec3Point<ExactLength> anchor;
    GrappleTargetKind kind = GrappleTargetKind::k_none;
    std::uint64_t target_id = 0;
    GrappleCastOutcome outcome = GrappleCastOutcome::k_miss;
};
/// \brief As before, plus `map`: terrain and region walls stop the cast without attaching.
/// \pre `dir` unit; `range_mm > 0`.
/// \detail `d_solid <= d_ground` (both measured along `dir`) → `k_attached` with today's anchor
///   rules; else a `clearanceAlong` hit before `range_mm` → `k_ground`, anchor = the hit point,
///   `kind = k_none`; else `k_miss`, anchor = `origin + dir * range_mm`. Pure.
[[nodiscard]] GrappleHit grappleCast(Vec3Point<ExactLength> const& origin, Vec3<double> const& dir,
                                     MilliMeterF64 range_mm, GameMap const& map,
                                     std::span<StructurePrimitive const> solids,
                                     std::vector<PlayerState> const& agents, std::uint64_t self,
                                     std::span<FlagState const> flags);

// physics/grapple_step.hpp
/// \brief One wrap/unwrap pass over `owner`'s rope against `solids`: at most one unwrap then at
///   most one wrap per call. Returns true when a third bend would have formed (the caller cuts).
/// \pre `owner->grapple_target != k_none`; `owner->grapple_bend_count <= k_grapple_max_bends`.
/// \detail Unwrap: if `bend_count > 0` and a `k_grapple_hook_radius_mm` sphere swept from the
///   point after `bends[0]` reaches `owner_end` unobstructed, drop `bends[0]`. Wrap: sweep from
///   the point after `owner_end` toward it; a contact `c` with normal `n` inserts `round(c + n *
///   k_grapple_hook_radius_mm)` at the front, or returns true when already at the cap. Pure
///   apart from writing `owner->grapple_bends/_count`.
[[nodiscard]] bool updateGrappleBends(PlayerState* owner, Vec3<Length> const& owner_end,
                                      Vec3<Length> const& far_end,
                                      std::span<StructurePrimitive const> solids);
/// (applyGrappleTethers: doc extended — bends, pull from bends[0], cut on a third bend, far end
///  unaffected while bent, detach clears bends.)

// physics/grapple_pose.hpp
struct GrappleRope { std::vector<Vec3<double>> points_mm; double alpha = 1.0; };
/// \brief The polyline both renderers draw for `s`'s cord with the arm hand at `hand_mm`:
///   attached → `[hand, bends..., anchor]` alpha 1; `k_retracting` → `[hand, lerp(anchor, hand,
///   t)]` alpha 1; `k_flying_off` → the cast line `[cast_origin, anchor]` shifted by `dir *
///   k_grapple_flyoff_speed_mm_s * t * k_grapple_flyoff_s`, alpha `1 − t`; else empty. `t = 1 −
///   grapple_remaining_ns / phase duration`, clamped [0, 1]. Pure.
[[nodiscard]] inline GrappleRope grappleRopeGeometry(PlayerState const& s, Vec3<double> const& hand_mm);
```

`PlayerState` additions (Doxygen on each: authoritative, rides the wire): `std::array<Vec3Point<ExactLength>, 2> grapple_bends; std::uint8_t grapple_bend_count = 0; GrappleMissKind grapple_miss = k_none; Vec3Point<ExactLength> grapple_cast_origin;`.

## Acceptance criteria

- `grappleCast` returns `k_ground` for a cast into flat terrain, `k_miss` into the sky, `k_attached` on a box, per the distance rule.
- A miss into open space shows a cord that leaves along the cast direction and fades within 1 s; into terrain the hook returns to the hand within 400 ms; neither affects the owner's velocity.
- With an anchor behind a box and the owner swinging past its side, one bend appears at the box's silhouette, the owner is pulled toward the bend, and the bend disappears when the straight line is clear again.
- A third obstruction cuts the cord (same state as the F-cut, including cooldown).
- Wire format 26; decode rejects `bend_count > 2` and `grapple_miss >= 3`.
- `replay_test` pins one wrap→unwrap sequence and one three-pillar cut bit-for-bit; a scene with no grapples is byte-identical to before.
- Both renderers draw `grappleRopeGeometry`; no other hand→anchor line remains.

## Test contract

- `grappleCast` (map fixtures in `testing/map_fixtures.hpp`): (a) flat map, aim 30° down, no solids → `k_ground`, anchor z ≈ ground within the march step; (b) aim up → `k_miss`, anchor at range; (c) box at 10 m, aim at it → `k_attached`, `k_world`; (d) box at 10 m but terrain rising to block at 5 m → `k_ground`; (e) `range_mm <= 0` / non-unit `dir` are precondition violations (undefined, not tested).
- `updateGrappleBends`: (a) clear line → no change, returns false; (b) box between → one bend at `contact + n*50 mm` (within 1 mm), count 1; (c) same call again with an unchanged geometry → no second bend (the bend→owner line is clear); (d) two boxes → two bends, ordered nearest-owner first; (e) third box → returns true, state untouched; (f) owner moved back to a clear line → unwrap drops `bends[0]` (one per call).
- `applyGrappleTethers`: (a) bent rope: owner's impulse points toward `bends[0]`, hooked agent's velocity unchanged; (b) rest split: with a tail of 5 m and rest 8 m the owner segment's rest is 3 m (assert via the slack/spring boundary: at 2.9 m separation no impulse, at 3.5 m an impulse).
- `grappleRopeGeometry`: (a) attached, 2 bends → 4 points in order, alpha 1; (b) retracting at remaining = half → hook at the midpoint; (c) flying off at t=0 → the cast line unshifted, alpha 1; at t=1 → shifted by speed × duration, alpha 0; (d) `k_none` and not attached → empty.
- Serialization round-trip of every new field; decode rejection of out-of-range bytes.
- Smoke (`replay_test`): scripted agent hooked to a wall anchor swings around a pillar (`k_box` fixture), acquires and releases one bend; second scenario with three pillars ends detached.
- Must not be tested: the flyoff speed value, retract duration, the exact bend point on a curved arc surface, the renderer's line width.

## Playtest steps

1. `./play` on `dangerous_crossing_t2` with the grapple arm (loadout screen N → arm: grapple). Fire F into the sky: the pink cord detaches from you and flies away along your aim, gone in about a second. Wrong: a static line for 1 s (old behaviour).
2. Fire at open ground: a short cord runs out to the ground and the hook end comes straight back to your hand within half a second.
3. Hook a base wall, jet sideways so a pillar/box gets between you and the anchor: the cord folds at the pillar's edge and you are pulled toward that edge (you swing around it). Move back into line: the fold vanishes. Wrong: cord through the pillar, or a fold that never releases.
4. Weave past three separate structures while hooked: at the third fold the cord drops (same as pressing F). 

## Sequencing

1. `grapple_state.hpp` enums + constants; `PlayerState` fields; serialization format 26 + tests. Build green (fields unused).
2. `grappleCast` outcome + `map` parameter; update the `world_step.cpp` cast site (miss kinds); tests.
3. `updateGrappleBends` + `applyGrappleTethers` changes; `grapple_step_test`; `replay_test` scenarios.
4. `grapple_pose.hpp` + both renderers' cord drawers; scene-viewer shots (`grapple*` scenes; add a three-pillar scene using `--box`).

Disjoint from plans 1, 3, 4, 5; plan 6 later edits the cast origin only.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md (`physics:sim` already depends on `world`; `grapple_pose` is `:types` with `core` + `state`).
- [x] Simulation invariants hold: all wrap logic inside `stepWorld`, int-mm bends, no clock; render reads state only.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
