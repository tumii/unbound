# PLAN-grapple-physics: the grappling hook as a rubber band with a hard stop

Status: ready
Backlog source: docs/backlog/housekeeping.md, "feature: implement grappling hook. decide on physically correct implementation (max length, stretchiness + is there a max force before it snaps?)", plus the developer's brief given to the planner 2026-09-13, quoted in full under "Design brief" below.
Concept sources: csvs/unbound - weapons - public summary.csv row "grappling hook: as many shots as grenade slots, only clamps to 'hard' materials (this includes players and flags), cord can be cut by damage"; csvs/unbound - numbers - armors.csv row "mass [kg], 100, 300, 700"; csvs/unbound - loadout.csv row "alternatives: ... a grappling hook (with only a few shots); all movement enhancing options ... are bound to this single slot".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Design brief (developer, verbatim)

> grappling hook: model physically correctly like a rubber band that can stretch to a maximum length and exerts a force to the suit attached (assume structures have infinite weight and are not moveable by it; other objects (suits, the flag) have correct kinetic dynamic behavior, factoring in the weights and speeds of the involved objects and the acceleration towards each other as well as the hard constraints of the maximum length. I.e., attaching to a fix point while moving past it will lead to a circular turn with radius = max length, two moving bodies will circle each other etc. Hook is assumed to exert its force to the center of the player capsule (approximated center of mass) — the attachment point at the end of the arm (top right shoulder slot) is purely visual.

Decisions taken with the developer 2026-09-13 (recorded here so nothing below is a choice):

1. **Release**: a press of F (`throw_held`) while the cord is attached cuts it; costs no shot; the 1.5 s cast cooldown starts again from the cut. Death of either body cuts it too.
2. **Flag targets**: a `k_dropped` or `k_flying` flag is a hookable free body of mass `k_flag_mass_kg` (20 kg). A `k_home` flag is never hit (it stays nailed to its stand); a `k_carried` flag is reached by hooking its carrier. A pull never grabs the flag (`armCanHandleFlag` is unchanged).
3. **Failure**: the cord never fails under load. Below the rest length it is slack, between rest and max length it is a linear spring, at max length it is an inextensible constraint. No tension snap, no damage cut (follow-up).
4. **Stretch and strength**: max length = rest length + max(20 % of rest, 1 m); the band pulls with 3000 N at full stretch (3 g on a light suit, 1 g on a medium, 0.43 g on a heavy).

## Goal

The grapple arm becomes a real movement tool: a cast that lands stays attached and pulls the player (and a hooked player or flag) with a mass-aware rubber band that turns into a rope at its maximum length, so swinging round a tower, yanking a light off a ridge and two players orbiting each other all fall out of one constraint. This is the "movement-enhancing arm option" the loadout CSV bounds to the arm slot and the first item of the backlog's grappling-hook entry; TARGET.md's deterministic, server-authoritative sim is untouched (the tether is pure state advanced by `stepWorld`).

## Scope

- In:
  - A cast that hits a structure/deployable, another agent's capsule, or a dropped/flying flag attaches the cord (`PlayerState::grapple_target`), with the rest length measured centre-to-anchor at attach.
  - A per-tick tether pass in `stepWorld` (`physics/grapple_step.hpp`): slack / linear spring / hard stop at max length, impulses split by inverse mass between the two ends (a world anchor is immovable), applied to the owner's capsule centre and the target's centre (agent) or pole midpoint (flag).
  - Cutting the cord by an F press; automatic detach when the target agent is gone or spawn-held, when the flag is no longer dropped/flying, and when the owner dies (its state is pruned).
  - The live anchor rides `grapple_anchor` every tick so both renderers keep drawing the cord to the right place; the cord is visible while attached (and, as today, for 1 s after a miss).
  - Wire format 25 (three new `PlayerState` fields), replay determinism pinned.
- Out (non-goals and follow-ups):
  - Reeling in / letting out the cord, a hold-to-reel key, energy cost of the pull.
  - Damage cutting the cord (CSV) and any tension snap.
  - Hooking a `k_home` flag; hook-grabbing a flag.
  - Cord visuals beyond the endpoint: taut/slack look, a hook head, ending the cord on the target's surface instead of its centre, HUD "hooked" hint, sound.
  - Flag drag/air resistance in flight (backlog "flag shall behave physically (weight, drag)" — only the mass constant lands here, as the tether needs it).
  - Terrain and region walls as hook targets (kept "ground, ignored", PLAN-arm-alternatives decision 2).
  - Scene viewer scripting of a tether (a `--box` scene with a scripted F tap already shows a cord; the pull's screenshots are a viewer follow-up).

## Current state

- `physics/grapple.hpp` / `.cpp` (`:sim`): `grappleCast(origin, dir, range, solids, agents, self) -> Vec3Point<ExactLength>` — a 50 mm sphere swept 40 m in 1 m segments against `worldSolids` and every other agent's capsule; returns the hit point or the range end. No hit kind, no flag targets, no physics.
- `physics/world_step.cpp` `stepWorld`, the loop after the throw loop ("The grapple's own cast"): for `agent.grapple_requested_this_tick` computes the hand origin (`armPose(agent, aimDirFromViewAngles(agent)).hand`), the aim direction through `in.aim_target`, calls `grappleCast`, sets `agent.grapple_anchor` and `agent.grapple_remaining_ns = k_grapple_line_ns` (1 s).
- `physics/physics_world.cpp` `step()` (arm tail, ~lines 1440–1525): `arm_launches_grapple = arm_tick.launch && prev.arm_item == k_grapple`; `stepArm` (spin-up 0, cooldown `k_grapple_fire_cooldown_ns` 1.5 s) launches on F's release edge, decrements `grenades_ready`; `out.grapple_anchor = prev.grapple_anchor; out.grapple_remaining_ns` decays; `out.grapple_requested_this_tick = arm_launches_grapple`.
- `physics/state.hpp` `PlayerState`: `grapple_anchor`, `grapple_remaining_ns` (wire), `grapple_requested_this_tick` (transient).
- `physics/constants.hpp`: `k_grapple_reload_ns` 30 s, `k_grapple_fire_cooldown_ns` 1.5 s, `k_grapple_range_mm` 40 m, `k_grapple_hook_radius_mm` 50 mm, `k_grapple_line_ns` 1 s.
- Masses: `LightSuit/MediumSuit/HeavySuit::mass()` (100/300/700 kg, armors CSV); `massForSuitType(SuitType)` is a per-TU local copy in `explosion.cpp`, `physics_world.cpp`, `projectile.cpp` (house convention: dispatch at the call site, copy per TU). Capsule centre = `position + (0,0,suitHeightMm(suit_type)/2)` (`suit.hpp`; `grapple.cpp` and `resolveAgentCollisions` build it the same way).
- Between-tick velocity writes are the established pattern for cross-agent forces: `applyExplosionForce` (`explosion.cpp`) adds `impulse/mass` to `agent.velocity` after every agent's `step()`; `resolveBodyCollision` (`collision.hpp`) is the mass-aware two-body exchange; `resolveAgentCollisions` runs after `step()` and before the mine pass.
- Flags: `physics/flag.hpp` `FlagState{team_id, phase, stand, position (pole base), velocity, holder, return_remaining_ns}`; `applyFlagHits` (`flag_step.cpp`) sets `velocity` and `phase = k_flying` on a `k_dropped`/`k_flying` flag; `advanceFlags` integrates a flying flag under gravity, no drag, and settles it to `k_dropped` on the ground. The flag has no mass anywhere yet.
- Wire: `sync/serialization.hpp` `k_snapshot_format_version = 24`; `putPlayer/getPlayer` write `grapple_anchor` then `grapple_remaining_ns` (`checkedGrappleRemainingNs` rejects negatives).
- Renderers: `render/entity_effects.hpp` `addGrappleLine` (3D) and `render/renderer.cpp` `drawGrappleLine` (2D) both gate on `state.grapple_remaining_ns > 0` and draw hand → `grapple_anchor` in `k_grapple_line_color`.
- HUD (`render/hud.cpp` ~574): arm row shows the grapple's pips and its 1.5 s cooldown sweep; unchanged by this plan.
- Tests that pin today's behaviour and will change: `physics/grapple_test.cc` (returns a point), `physics/replay_test.cc` `ArmAlternativesWorldReSimulatesIdentically` (signature over `grapple_anchor`/`grapple_remaining_ns`), `sync/serialization_test.cc` (v24 comment block ~line 996).
- STATUS.md: "Arm alternatives: the arm as a weapon slot (railgun) and the grappling-hook dummy" (~line 779). ISSUES.md: "Arm-alternatives leftovers" (d) "the grapple cord is a 1–2 px hairline at 12 m" (visual, not touched); "Flag leftovers" Out list names "grapple-to-flag" (this plan delivers the dropped/flying part). KEYS.md row `bind_throw` mentions "fire the grapple on release (grapple arm)".

## Design

### Modules and files

| File | Change |
|---|---|
| `src/unbound/core/units.hpp` | add `using NewtonF64 = mp_units::quantity<mp_units::si::newton, double>;` (GUIDELINES: alias first) |
| `src/unbound/physics/grapple_state.hpp` (new, `:types` data leaf) | `enum class GrappleTargetKind`, `k_grapple_target_kind_count` |
| `src/unbound/physics/state.hpp` | three new `PlayerState` fields; `grappleCordVisible()` predicate |
| `src/unbound/physics/constants.hpp` | four new `k_grapple_*` constants |
| `src/unbound/physics/flag.hpp` | `k_flag_mass_kg` |
| `src/unbound/physics/grapple.hpp/.cpp` | `grappleCast` returns `GrappleHit`, takes `flags` |
| `src/unbound/physics/grapple_step.hpp/.cpp` (new, `:sim`) | `TetherEnd`, `TetherImpulse`, `tetherImpulse`, `grappleMaxLength`, `applyGrappleTethers` |
| `src/unbound/physics/world_step.cpp` | cast site sets the tether; `applyGrappleTethers` call |
| `src/unbound/physics/physics_world.cpp` | `step()` cut rule; carries the new fields |
| `src/unbound/physics/BUILD.bazel` | `grapple_state.hpp` under `:types` hdrs; `grapple_step.*` under `:sim`; new test target `grapple_step_test` |
| `src/unbound/sync/serialization.hpp/.cpp` | version 25; encode/decode + range checks |
| `src/unbound/render/entity_effects.hpp/.cpp`, `src/unbound/render/renderer.cpp` | gate on `grappleCordVisible(state)` |
| `docs/KEYS.md` | `bind_throw` row: "…fire the grapple on release, press again to cut the cord (grapple arm)" |
| tests | `physics/grapple_test.cc` (update), `physics/grapple_step_test.cc` (new), `physics/physics_world_test.cc` (cut rule), `physics/replay_test.cc` (signature), `sync/serialization_test.cc` (round trip + rejections) |

Dependency direction: `grapple_state.hpp` depends on nothing (`<cstdint>`, `<cstddef>`); `state.hpp` includes it (both `:types`). `grapple_step.hpp` (`:sim`) includes `state.hpp`, `world_state.hpp`, `flag.hpp`, `core/units.hpp`, `core/vec3.hpp`; `grapple_step.cpp` also `suit.hpp`, `constants.hpp`. `grapple.hpp` gains `#include "src/unbound/physics/flag.hpp"` and `grapple_state.hpp` (both `:types`). No new package edge; `scripts/dependency-graph.sh --check` must stay green.

### Threads and ownership

Everything runs inside `stepWorld` on the physics thread (host/server) and inside `GameClient`'s prediction replay (client). No new thread hand-off. The new fields ride every snapshot; a predicted client that dropped them would mispredict the pull.

### State (`PlayerState`, all authoritative, on the wire)

```cpp
/// \brief What the cord is attached to: `k_none` (no cord; `grapple_remaining_ns` alone may still
///   draw the 1 s miss line), `k_world` (a structure or deployable: the fixed point
///   `grapple_anchor`, immovable), `k_agent` (`grapple_target_id` is the hooked agent's
///   `agent_id`; the anchor is its capsule centre), `k_flag` (`grapple_target_id` is the index into
///   `WorldState::flags`; the anchor is the pole's midpoint). Set by stepWorld's cast, cleared by
///   step()'s cut rule or applyGrappleTethers's detach rules (physics/grapple_step.hpp).
GrappleTargetKind grapple_target = GrappleTargetKind::k_none;
/// \brief See `grapple_target`; meaningless (and 0) while `k_none`/`k_world`.
std::uint64_t grapple_target_id = 0;
/// \brief The band's rest length: the centre-to-anchor distance at attach, rounded to mm. Below
///   it the cord is slack; `grappleMaxLength(rest)` is the hard stop. 0 while `k_none`.
std::int32_t grapple_rest_length_mm = 0;
```

`grapple_anchor`'s doc changes to: the cast's hit point (`k_world`), the target's live centre / pole midpoint rewritten by `applyGrappleTethers` every tick (`k_agent`/`k_flag`), or the range end of a miss (drawn while `grapple_remaining_ns > 0`). `grapple_remaining_ns` is now the **miss line** timer only: a hit sets it to 0, a miss to `k_grapple_line_ns`.

### The tether pass (algorithm, `applyGrappleTethers`)

Runs once per tick in `stepWorld`, directly after `resolveAgentCollisions` (so it sees this tick's final positions) and before the mine pass; agents in vector order. For agent `a` with `grapple_target != k_none`:

1. Resolve the far end:
   - `k_world`: end = `{grapple_anchor, velocity 0, mass nullopt}`.
   - `k_agent`: find `t` in `next->agents` with `agent_id == grapple_target_id`. Missing, or `t.spawn_hold_remaining_ns > 0`, or `t.armor <= 0` → **detach** (target `k_none`, id 0, rest 0, `grapple_remaining_ns = 0`) and continue. Else end = `{centre(t), t.velocity, mass massForSuitType(t.suit_type)}`.
   - `k_flag`: `grapple_target_id < next->flags.size()` and phase ∈ {`k_dropped`, `k_flying`}, else **detach**. End = `{flag.position + (0,0,k_flag_pole_height_mm/2), flag.velocity, k_flag_mass_kg}`.
2. Owner end = `{centre(a), a.velocity, massForSuitType(a.suit_type)}` where `centre = position + (0,0,suitHeightMm(suit_type)/2)`.
3. `TetherImpulse d = tetherImpulse(owner_end, far_end, rest, grappleMaxLength(rest), k_physics_tick)`.
4. Apply: `a.velocity += d.delta_a` (rounded to `ExactSpeed` via `toExactSpeedVec`); `k_agent`: `t.velocity += d.delta_b`; `k_flag`: `flag.velocity += d.delta_b` and, if `d.delta_b` is non-zero and phase was `k_dropped`, phase becomes `k_flying` (the same re-launch `applyFlagHits` does, so `advanceFlags` later this tick integrates it; a flag dragged along the ground re-settles each tick and scoots — accepted).
5. `a.grapple_anchor = far_end.center` rounded to mm (for `k_world` this is a no-op).

Velocity-only, never position: the next tick's `step()` integrates and resolves collisions as usual; the positional drift of a velocity-level rope constraint is removed by the bias term in the kernel (below). A spawn-held owner is unreachable (a spawn rebuilds `PlayerState`, target `k_none`); a dead owner is pruned at the end of the same tick.

Both agents may hook each other: two tethers, applied in order; deterministic.

### The kernel (`tetherImpulse`)

Inputs: ends `a` (owner) and `b`, `rest`, `max` (`> rest`), `dt`. Let `d = b.center − a.center`, `L = |d|`. If `L < 1 mm` → zero. `n = d / L`. Inverse masses `w_a = 1/m_a` (0 when `mass` is nullopt), `w_b` likewise, `w = w_a + w_b`; `w == 0` → zero.

- Spring (`L > rest`): `F = k_grapple_full_stretch_force * clamp((L − rest)/(max − rest), 0, 1)`; impulse `P = F * dt`; `delta_a += n * P * w_a`, `delta_b −= n * P * w_b` (momentum-conserving; pulls the ends together).
- Hard stop (`L >= max`): separating speed after the spring `v_sep = dot((b.velocity + delta_b) − (a.velocity + delta_a), n)`; `bias = k_grapple_constraint_bias * (L − max) / dt`; if `v_sep + bias > 0`: `J = (v_sep + bias) / w`; `delta_a += n * J * w_a`, `delta_b −= n * J * w_b`. Removes only the separating radial component (tangential motion untouched → the circular turn), and eats the accumulated overshoot at `k_grapple_constraint_bias` per tick.
- Slack (`L <= rest`): zero.

Doubles throughout; the caller rounds to `ExactSpeed`.

### The cast (change to `stepWorld`'s cast loop)

`grappleCast` now returns `GrappleHit{anchor, kind, target_id}` and additionally sweeps the same 50 mm sphere against every `k_dropped`/`k_flying` flag's pole capsule (`flag.position` → `flag.position + (0,0,k_flag_pole_height_mm)`, radius `k_grapple_flag_hit_radius_mm`, via `sweptSphereCapsuleOverlap`). Nearest hit across solids, agents, flags wins; ties: solids, then agents (lower index), then flags (lower index). On a hit: `grapple_target = kind`, `grapple_target_id`, `grapple_anchor = anchor` (for `k_agent`/`k_flag` the anchor is the CENTRE/midpoint, not the surface point — the force acts there), `grapple_rest_length_mm = round(|anchor − centre(owner)|)`, `grapple_remaining_ns = 0`. On a miss: as today (`grapple_anchor` = range end, `grapple_remaining_ns = k_grapple_line_ns`, target `k_none`). A cast while attached cannot happen (the cut rule consumes the press first, see below).

### The cut (change to `step()`)

New rule, evaluated before `stepArm`: `cut = prev.arm_item == ArmItem::k_grapple && prev.grapple_target != k_none && input.throw_held` (a level: the first held tick cuts, the tether is then `k_none`, so it acts once). On a cut tick: `stepArm` is called with `held = false` (no commit from the same press), `out.grapple_target = k_none`, `grapple_target_id = 0`, `grapple_rest_length_mm = 0`, `grapple_remaining_ns = 0`, `out.arm_charge_ns = 0`, `out.arm_cooldown_remaining = max(arm_tick.cooldown, k_grapple_fire_cooldown_ns)`; `grenades_ready` is NOT decremented (the `arm_tick.launch` decrement cannot fire since `held` was false). Consequence documented in KEYS.md: holding F longer than 1.5 s after a cut commits a new cast on release. A `heldInput` (spawn-held) body never cuts (`throw_held` is false there). All other ticks carry `grapple_target`/`grapple_target_id`/`grapple_rest_length_mm` from `prev` unchanged.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_grapple_stretch_ratio` | `0.2` | `physics/constants.hpp` | developer decision 4 |
| `k_grapple_min_stretch_mm` | `1000.0 * mm` | `physics/constants.hpp` | developer decision 4 ("at least +1 m") |
| `k_grapple_full_stretch_force` | `3000.0 * N` (`NewtonF64`) | `physics/constants.hpp` | developer decision 4 (3 g light / 1 g medium / 0.43 g heavy, masses from the armors CSV) |
| `k_grapple_constraint_bias` | `0.2` | `physics/constants.hpp` | engineering choice: fraction of the over-length removed per tick (10 cm over → 2 m/s correction), standard Baumgarte term |
| `k_grapple_flag_hit_radius_mm` | `500.0 * mm` | `physics/constants.hpp` | engineering choice: half the 1 m patch, so the pole+patch are hookable without the 1.5 m grab cylinder's generosity |
| `k_flag_mass_kg` | `20.0 * kg` | `physics/flag.hpp` | developer decision 2 (engineering value) |
| masses 100/300/700 kg | existing | `suit.hpp` | armors CSV "mass [kg]" |
| `k_grapple_fire_cooldown_ns` 1.5 s | existing | `constants.hpp` | reused for the post-cut cooldown (decision 1) |

Wire: `k_snapshot_format_version` 24 → 25; `putPlayer` writes, immediately after `grapple_remaining_ns`: `u8 grapple_target`, `u64 grapple_target_id`, `i32 grapple_rest_length_mm`. `getPlayer` rejects `grapple_target >= k_grapple_target_kind_count` ("deserialize: bad grapple_target") and `grapple_rest_length_mm < 0` ("deserialize: bad grapple_rest_length_mm"). No back-compat reader. Config keys, bindings: none new (KEYS.md row text only). Map format: untouched.

### Public API sketch

`src/unbound/physics/grapple_state.hpp` (new, `:types`):

```cpp
/// \brief What a grapple cord is attached to -- see `PlayerState::grapple_target`. `k_none`: no
///   cord. `k_world`: a fixed point on a map structure or deployable (immovable, infinite mass).
///   `k_agent`: another agent's capsule centre (`grapple_target_id` = its `agent_id`). `k_flag`:
///   a `k_dropped`/`k_flying` flag's pole midpoint (`grapple_target_id` = index into
///   `WorldState::flags`).
enum class GrappleTargetKind : std::uint8_t { k_none, k_world, k_agent, k_flag };

/// \brief Number of `GrappleTargetKind` values -- the wire-decode range check rejects any raw
///   byte at/past this.
inline constexpr std::size_t k_grapple_target_kind_count = 4;
```

`src/unbound/physics/state.hpp` (beside `currentWeapon`):

```cpp
/// \brief Whether either renderer draws `s`'s grapple cord this tick: attached
///   (`s.grapple_target != k_none`) or the post-miss line still showing (`s.grapple_remaining_ns
///   > 0`). The cord runs from the arm's hand to `s.grapple_anchor` in both cases. Pure.
[[nodiscard]] inline bool grappleCordVisible(PlayerState const& s);
```

`src/unbound/physics/flag.hpp`:

```cpp
/// \brief The flag's mass as a free body a grapple can pull (PLAN-grapple-physics, developer
///   decision 2026-09-13; engineering value) -- nothing else reads it yet.
inline constexpr KilogramF64 k_flag_mass_kg = 20.0 * kg;
```

`src/unbound/physics/grapple.hpp` (`:sim`, replaces today's return type):

```cpp
/// \brief What a cast landed on: `kind == k_none` is a miss (`anchor` = the range end); `k_world`
///   the hit point on a structure/deployable; `k_agent` the hooked agent's capsule CENTRE (not the
///   surface point -- the cord pulls at the centre of mass) with `target_id` its `agent_id`;
///   `k_flag` the flag's pole midpoint (`position + (0,0,k_flag_pole_height_mm/2)`) with
///   `target_id` its index in `flags`.
struct GrappleHit {
    Vec3Point<ExactLength> anchor;
    GrappleTargetKind kind = GrappleTargetKind::k_none;
    std::uint64_t target_id = 0;
};

/// \brief The point and body the grappling hook attaches to: a sphere of `k_grapple_hook_radius_mm`
///   swept from `origin` along unit `dir` for `range_mm` against `solids` (map structures +
///   deployables, `worldSolids`), every agent's capsule except `self` (current positions, not
///   swept), and every `k_dropped`/`k_flying` flag's pole (an upright capsule from
///   `flag.position` to `flag.position + (0,0,k_flag_pole_height_mm)` of radius
///   `k_grapple_flag_hit_radius_mm`; `k_home`/`k_carried` flags are never hit).
/// \pre `dir` is a unit vector; `range_mm > 0`.
/// \detail The nearest hit (smallest sweep parameter) wins; on an exact tie solids beat agents
///   beat flags, lower index first. A `k_world` anchor is the sweep's contact point rounded to
///   int mm; a `k_agent`/`k_flag` anchor is the body's centre/pole midpoint at the time of the
///   cast, not the contact point. Terrain and region walls are never hit (not in `solids`). No
///   hit returns `{origin + dir * range_mm, k_none, 0}`. The sweep is split into fixed ~1 m
///   segments (nearest first) so the hit resolution does not degrade with `range_mm`. Pure.
[[nodiscard]] GrappleHit grappleCast(Vec3Point<ExactLength> const& origin, Vec3<double> const& dir,
                                     MilliMeterF64 range_mm,
                                     std::span<StructurePrimitive const> solids,
                                     std::vector<PlayerState> const& agents, std::uint64_t self,
                                     std::span<FlagState const> flags);
```

`src/unbound/physics/grapple_step.hpp` (new, `:sim`):

```cpp
/// \brief One end of a tether for `tetherImpulse`: a point mass. `mass == std::nullopt` means
///   immovable (a structure/deployable anchor: infinite mass, never moves, absorbs any impulse).
struct TetherEnd {
    Vec3<Length> center;
    Vec3<Speed> velocity;
    std::optional<KilogramF64> mass;
};

/// \brief The velocity changes `tetherImpulse` computes for its two ends this tick (zero for an
///   immovable end).
struct TetherImpulse {
    Vec3<Speed> delta_a;
    Vec3<Speed> delta_b;
};

/// \brief The hard stop of a band whose rest length is `rest`: `rest + max(rest *
///   k_grapple_stretch_ratio, k_grapple_min_stretch_mm)` -- developer decision 2026-09-13
///   ("+20 %, at least +1 m"). Strictly greater than `rest` for every `rest >= 0`. Pure.
[[nodiscard]] Length grappleMaxLength(Length rest);

/// \brief One tick of the rubber-band-with-hard-stop between `a` and `b`: the velocity change
///   each end receives so that, integrated over `dt`, the band pulls them together when
///   stretched and never lets them separate past `max`.
/// \pre `dt > 0`; `max > rest >= 0`; at least one end has a mass; a present `mass > 0 kg`.
/// \detail With `d = b.center - a.center`, `L = |d|`, `n = d / L`, inverse masses `w_a`/`w_b`
///   (0 for a nullopt mass), `w = w_a + w_b`: (1) `L < 1 mm` or `w == 0` returns zeros. (2) Slack,
///   `L <= rest`: zeros. (3) Spring, `rest < L`: a force `F = k_grapple_full_stretch_force *
///   clamp((L - rest) / (max - rest), 0, 1)` along the cord for `dt` -- impulse `P = F * dt`,
///   `delta_a = +n * P * w_a`, `delta_b = -n * P * w_b` (momentum is conserved; an immovable end
///   receives nothing and the other end the whole pull). (4) Hard stop, additionally when `L >=
///   max`: the post-spring separating speed `v_sep = dot((b.velocity + delta_b) - (a.velocity +
///   delta_a), n)` plus the position-error bias `k_grapple_constraint_bias * (L - max) / dt` is,
///   if positive, removed by the impulse `J = (v_sep + bias) / w` split the same way (`delta_a +=
///   n * J * w_a`, `delta_b -= n * J * w_b`). Only the radial component along `n` is ever
///   touched: velocity tangential to the cord passes through unchanged (a body flying past a fixed
///   anchor at the stop keeps its tangential speed and turns on a circle of radius `max`; two
///   free bodies orbit their common centre of mass). An approaching pair (`v_sep <= -bias`) at the
///   stop receives only the spring term. Pure; no rounding.
[[nodiscard]] TetherImpulse tetherImpulse(TetherEnd const& a, TetherEnd const& b, Length rest,
                                          Length max, SecondF64 dt);

/// \brief The per-tick tether pass of `stepWorld` (PLAN-grapple-physics): for every agent of
///   `next->agents` with `grapple_target != k_none`, in vector order, resolves the far end,
///   applies `tetherImpulse` to both ends' velocities and rewrites the owner's `grapple_anchor`
///   to the far end's live centre.
/// \pre `next` non-null; `dt > 0`.
/// \detail Far end by `grapple_target`: `k_world` -- `grapple_anchor`, immovable. `k_agent` --
///   the agent whose `agent_id == grapple_target_id`; absent, `spawn_hold_remaining_ns > 0` or
///   `armor <= 0` DETACHES (the owner's `grapple_target = k_none`, `grapple_target_id = 0`,
///   `grapple_rest_length_mm = 0`, `grapple_remaining_ns = 0`; the anchor is left as it was) --
///   otherwise its capsule centre (`position + (0,0,suitHeightMm(suit_type)/2)`), its velocity and
///   `massForSuitType`. `k_flag` -- `next->flags[grapple_target_id]` if the index is in range and
///   the phase is `k_dropped` or `k_flying`, else DETACHES; end = pole midpoint (`position +
///   (0,0,k_flag_pole_height_mm/2)`), `flag.velocity`, `k_flag_mass_kg`. The owner's end is its
///   own capsule centre, velocity and suit mass. Rest = `grapple_rest_length_mm`, max =
///   `grappleMaxLength(rest)`. Velocities (owner, hooked agent, flag) are updated by the impulse
///   rounded through `toExactSpeedVec`; a `k_dropped` flag receiving a non-zero impulse becomes
///   `k_flying` (same rule as `applyFlagHits`). Positions are never written. An owner hooked by
///   another agent and hooking one itself is handled by two independent tethers in vector order.
///   A map with no tethers is a no-op, byte-identical to before this plan (`replay_test`).
void applyGrappleTethers(WorldState* next, SecondF64 dt);
```

`src/unbound/physics/physics_world.hpp` `step()` doc gains one sentence (the cut rule): "With `prev.arm_item == k_grapple` and `prev.grapple_target != k_none`, a tick with `input.throw_held` CUTS the cord instead of charging the arm: the three tether fields reset, `grapple_remaining_ns = 0`, the arm's charge is 0 and its cooldown at least `k_grapple_fire_cooldown_ns`; `grenades_ready` is untouched."

`src/unbound/render/entity_effects.hpp` `addGrappleLine` and `renderer.cpp` `drawGrappleLine`: gate text changes from `grapple_remaining_ns > 0` to `grappleCordVisible(state)`; otherwise unchanged.

`src/unbound/sync/serialization.hpp` `deserializeWorldState` `@throws` list gains "a `grapple_target` at/past `k_grapple_target_kind_count`, a negative `grapple_rest_length_mm`".

## Acceptance criteria

- `grappleCast` returns `GrappleHit`; a structure hit is `k_world` with the contact point, an agent hit is `k_agent` with that agent's id and capsule centre, a dropped/flying flag hit is `k_flag` with its index and pole midpoint, a home/carried flag and terrain are never hit, a miss is `k_none` at the range end.
- After a hitting cast in `stepWorld`, the owner has `grapple_target`, `grapple_target_id`, `grapple_rest_length_mm = round(|anchor − centre|)`, `grapple_remaining_ns == 0`; after a miss `grapple_target == k_none` and `grapple_remaining_ns == k_grapple_line_ns`.
- `applyGrappleTethers` runs in `stepWorld` after `resolveAgentCollisions` and before the mine pass; it changes velocities only.
- `tetherImpulse`: slack → zero; spring → momentum-conserving pull with force `F(L)` linear from 0 at `rest` to `k_grapple_full_stretch_force` at `max`; at/past `max` no separating radial velocity remains after the impulse (up to the bias term) and tangential velocity is unchanged; an immovable end never moves.
- A light suit flying tangentially past a `k_world` anchor at the stop turns on a circle whose radius stays within 2 % of `grappleMaxLength(rest)` over 200 ticks with speed within 2 % of the initial speed (no gravity: use a `z`-free setup or subtract gravity, see test contract).
- Two hooked free agents: their centre of mass keeps its velocity (to rounding) over the pull; the light end moves 7× as far as the heavy end for a light↔heavy pair.
- Cut: an F press while attached clears the tether on that tick, spends no shot, sets the arm cooldown to ≥ 1.5 s, and the same held press never commits a cast.
- Detach: a hooked agent that dies, disappears or is spawn-held detaches the owner on the next tick; a hooked flag that is grabbed, captured or returns home detaches; a dead owner's tether vanishes with its state.
- `k_snapshot_format_version == 25`; the three fields round-trip; a forged `grapple_target` byte `>= 4` and a negative rest length throw.
- Both renderers draw the cord while `grappleCordVisible`, to `grapple_anchor`, which follows a hooked agent/flag every tick.
- `replay_test` pins a tethered world (agent hooked to a box, agent hooked to an agent) bit-for-bit.
- `bazel test //...` green; `scripts/dependency-graph.sh --check` green; KEYS.md `bind_throw` row updated.

## Test contract

Never test: the exact tuning values (`k_grapple_*`, `k_flag_mass_kg`), the internal segment length of the cast, the bias constant's exact convergence rate, internal state of `step()`.

**`grappleMaxLength(rest)`** — classes: `rest = 0` → `k_grapple_min_stretch_mm`; `rest` where 20 % < 1 m (e.g. 3 m → 4 m); `rest` where 20 % > 1 m (e.g. 20 m → 24 m); boundary `rest = 5 m` (both equal → 6 m). Always `> rest`.

**`tetherImpulse(a, b, rest, max, dt)`** — for every class assert both deltas; use `dt = k_physics_tick`:
- Degenerate: `L < 1 mm` → zeros; both masses nullopt → zeros.
- Slack: `L < rest`, any velocities → zeros. Boundary `L == rest` → zeros.
- Spring, world anchor (`b.mass` nullopt): `a` at rest, `L = (rest+max)/2` → `delta_a` points along `+n` with `|delta_a| == 0.5 * k_grapple_full_stretch_force / m_a * dt` (relative 1e-9); `delta_b == 0`. At `L = max` with zero velocities → the full force (bias is 0 at exactly `max`).
- Spring, two bodies: `m_a * delta_a + m_b * delta_b == 0` (momentum conservation, 1e-9 of either term); `delta_a / delta_b` magnitudes in ratio `m_b / m_a`.
- Hard stop, world anchor: `a` moving straight away at `L = max` → after adding `delta_a` the radial component of `a.velocity` is 0 (1e-6 m/s), and a purely tangential velocity is returned unchanged (only the spring's radial term is added). `L = max + 100 mm`, zero velocity → `delta_a` is inward with magnitude ≥ the pure bias `k_grapple_constraint_bias * 0.1 m / dt` (do not pin the sum with the spring exactly; assert ≥ and direction).
- Hard stop, two bodies separating: post-impulse relative radial speed `== 0` (1e-6), momentum conserved.
- Approaching pair at `max` (`v_sep` negative, larger than the bias): only the spring term (equals the spring-only case computed with the same inputs at `L = max`).
- Precondition violations (`dt <= 0`, `max <= rest`, `mass <= 0`) are undefined; do not test.

**`grappleCast(...)`** (update `grapple_test.cc`): existing structure/agent/miss/terrain-ignored cases keep their geometry and additionally assert `kind`/`target_id`; agent hit's `anchor == that agent's capsule centre` (exact, from `suitHeightMm`); new: a `k_dropped` flag straight ahead at 8 m (pole capsule, radius `k_grapple_flag_hit_radius_mm`) → `k_flag`, `target_id` = its index, anchor = pole midpoint; the same flag `k_home`/`k_carried` → not hit (`k_none`, range end); a flag behind a box → the box (`k_world`); a flag closer than an agent → the flag; an empty `flags` span behaves exactly as today.

**`applyGrappleTethers(next, dt)`** (new `grapple_step_test.cc`, build worlds by hand, no `stepWorld`):
- No tethered agent → `next` unchanged (compare agents/flags field-wise).
- `k_world`, owner stretched → owner velocity changed toward the anchor, position unchanged, `grapple_anchor` unchanged.
- `k_agent` present → both velocities changed, momentum conserved; owner's `grapple_anchor == target centre`.
- `k_agent` absent / `spawn_hold_remaining_ns > 0` / `armor <= 0` → owner detached (four fields), target untouched.
- `k_flag` dropped, stretched → flag velocity non-zero and phase `k_flying`; owner's anchor = pole midpoint. `k_flag` slack → phase stays `k_dropped`. `k_flag` index out of range / phase `k_home` / `k_carried` → detached.
- Two agents hooking each other → both anchors track the other's centre; both velocities move toward each other.

**`step()` cut rule** (`physics_world_test.cc`): grapple arm, `grapple_target = k_world`, rest 5000, `throw_held = true` one tick → target `k_none`, id 0, rest 0, `grapple_remaining_ns == 0`, `arm_charge_ns == 0`, `arm_cooldown_remaining >= k_grapple_fire_cooldown_ns`, `grenades_ready` unchanged, `grapple_requested_this_tick == false`. Holding F for 3 more ticks then releasing → no `grapple_requested_this_tick` (cooldown blocks the commit). Same state with `arm_item = k_grenade` → no cut (fields carried). With `throw_held = false` → fields carried unchanged.

**`stepWorld` smoke** (in `grapple_step_test.cc`, flat map from `testing/map_fixtures.hpp`, a 2 m box as the anchor): (1) agent at 20 m from the box, F held one tick then released → `grapple_target == k_world`, rest ≈ 20 m ± 0.5 m, `grapple_remaining_ns == 0`. (2) Give the agent 40 m/s tangential to the cord and no jets; step 200 ticks: on every tick the horizontal distance to the anchor stays `<= grappleMaxLength(rest) + 200 mm`, and the velocity direction rotates monotonically (sign of the cross product with the cord never flips). Gravity is present in `stepWorld`; keep the anchor at the agent's own height and assert horizontal quantities only, or spawn the agent grounded on the flat map so gravity is cancelled by the ground. (3) Two agents (light at x = 0, heavy at x = 10 m), light casts at the heavy → `k_agent`; after 100 ticks with the light given 20 m/s away from the heavy, the heavy's x has decreased and the light's x-velocity has reversed. (4) Miss into open air → `k_none`, `grapple_remaining_ns == k_grapple_line_ns`, no velocity change.

**Serialization** (`serialization_test.cc`): round trip of an agent with `k_agent` target, id 7, rest 12345 and of a `k_flag` target; version byte 25; forged target byte 4 → throws; forged rest −1 → throws (mirror the existing `arm_item` forging test's pattern of locating the byte after `grapple_remaining_ns`).

**Replay** (`replay_test.cc`): extend `ArmAlternativesWorldReSimulatesIdentically`'s signature with the three new fields; aim the grappler at the railgunner's capsule so a tether forms; add a box scenario. Bit-identical re-simulation from the input stream.

**Renderers**: no unit test (ImGui/SDL); the gate predicate `grappleCordVisible` gets its own three-case test in `physics_world_test.cc` or a tiny `state_test`: attached, miss-line, neither.

## Playtest steps

Settings: `./play --serve` or local; loadout arm = Grapple (`loadout_N_arm_item = grapple`), light suit, map `testbed`, third person for the swing.

1. **Swing.** Stand 20 m from a tall structure, aim at it, tap F, then ski/jet past it sideways at speed. Correct: the pink cord stays attached, the body swings round the structure on a steady circle and keeps its speed; releasing with a second F tap sends you off on the tangent. Wrong: the cord vanishes after 1 s, you are dragged straight in, or the circle shrinks visibly every tick. Over-corrected: a rubber-ball bounce back and forth along the cord.
2. **Pull a heavy, be pulled by a heavy.** Two clients: light hooks a heavy standing still. Correct: the light is reeled toward the heavy; the heavy barely moves (about 1/7 of the light's travel). Swap roles: the heavy hooks the light → the light comes flying. Wrong: both move equally.
3. **Flag.** On a CTF map, throw the flag away, hook it from 10 m. Correct: the flag scoots toward you along the ground and can be hooked mid-air; it is never grabbed by the pull (you need the normal arm). Home flag: a cast at the stand goes through and shows the miss line.
4. **Cut and cooldown.** Hooked: tap F → cord gone, arm row's reload sweep runs 1.5 s; hold F for 2 s after a cut and release → a new cast. Wrong: the cut costs a pip; the tap re-casts.
5. **Death.** Hook a bot, kill it → the cord disappears the next tick. Die while hooked → after respawn no cord.
6. **2D slice view.** The cord draws to the hooked agent's centre and follows it.

## Sequencing

Each step leaves `bazel build //... && bazel test //...` green.

1. `core/units.hpp` `NewtonF64`; new `physics/grapple_state.hpp` (+ BUILD `:types` hdrs); `PlayerState` fields + `grappleCordVisible`; `constants.hpp` constants; `flag.hpp` `k_flag_mass_kg`; `step()` carries the three fields (`out.x = prev.x`). No behaviour change.
2. `serialization` v25 (+ tests). No behaviour change.
3. `grappleCast` → `GrappleHit` with `flags`; `world_step.cpp` cast site writes the tether fields; update `grapple_test.cc`.
4. `grapple_step.hpp/.cpp` (`grappleMaxLength`, `tetherImpulse`, `applyGrappleTethers`) + BUILD (`:sim` srcs, `grapple_step_test` target) + kernel/pass tests; then the one-line call in `stepWorld` after `resolveAgentCollisions`; smoke tests; `replay_test` extension.
5. `step()` cut rule + `physics_world.hpp` doc + tests.
6. Renderers gate on `grappleCordVisible`; `entity_effects.hpp` doc; KEYS.md row.

Parallel with other plans: everything touches `physics/`, `sync/serialization.*` and both renderers' cord functions; a plan bumping the wire format at the same time must serialise after this one (version numbers). Independent of `docs/backlog` items on the map editor and minimap.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (decisions 1–4, the armors CSV, or a stated engineering choice).
- [x] No new dependency edge violates MAP.md; `grapple_state.hpp` is a dependency-free leaf, `grapple_step` sits in `:sim` beside `flag_step`; no include cycle (`grapple.hpp` → `flag.hpp` is `:sim` → `:types`).
- [x] Simulation invariants hold: the pass is a pure function of `WorldState` inside `stepWorld`, the new state is integer mm / raw ids, time stays the affine tick, no wall clock or RNG.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not verified by the planner: that `mp_units` converts `NewtonF64 / KilogramF64` to `Acceleration` without an explicit cast (the coder may need `.in(mm / (s * s))` or `numerical_value_in`); the exact numerical drift of the velocity-level constraint at 100 Hz (the 2 % / 200 mm bounds in the criteria are the intended tolerance, tighten only if the tests pass with margin); no build was run.
