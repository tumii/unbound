# PLAN-rope-deployable: a rope holds the box it hooked, and lets go when the box is gone

Status: ready
Branch: feature/physics-exact
Pair: normal
Backlog source: none; second half of piece PX-9 (PX-9b) of `PLAN-RUNWAY-physics-exact.md`, finding R6 of the physics review
Concept sources: none
Owner of the plan: planner + developer.

## Goal

A player who swings on a rope hooked to a box or turret drops when it is destroyed, instead of hanging in empty air.
While the box falls, the rope's end stays on it.

## Scope

- In: a rope target of its own for deployables; letting go when it is gone; the anchor carried by a falling one; the wire byte and the snapshot version.
- Out:
  - a rope that wraps a deployable: crossing one still snaps the rope, also the box it is hooked to, at rest and while it falls, and with the arm's cooldown as at every snap. Only a deployable that is gone lets go without it;
  - a rope that moves a deployable: it stays immovable for the band, also while it falls;
  - the mass of a falling box in the band; what a hook can attach to.

## Current state

- `grappleCast` (`src/unbound/physics/grapple.cpp`) reports a hit on a deployable as `k_world` with its index in `solids`, at or above `map.structures.size()`. `advanceGrappleHook` (`grapple_step.cpp`) stores that. `resolveFarEnd` returns the fixed anchor for `k_world` and looks at nothing else.
- Index `map.structures.size() + k` is `deployables[k]` for the whole tick: `stepWorld` (`world_step.cpp`) builds `solids` once before the agents step, new deployables are appended, and the dead ones are erased at the end of the tick.
- The fall pass runs after `solids` is built and before `applyGrappleTethers`. So the rope meets a falling box where it stood at the start of the tick.
- Step 6 of `updateRopePivots` snaps a rope whose leg meets a deployable.
- `GrappleTargetKind` is a byte on the wire, checked against `k_grapple_target_kind_count`. `k_snapshot_format_version` (`src/unbound/sync/serialization.hpp`) is 88.

## Design

Modules: `state` (one enum value), `physics:sim`, `sync`. No new dependency, file, thread, config key or number.

1. `GrappleTargetKind` gets `k_deployable`, last, and `k_grapple_target_kind_count` becomes 5. `target_id` is the deployable's `spawn.id`.
2. `advanceGrappleHook`, on attach: a `k_world` hit with an index at or above `map.structures.size()` becomes `k_deployable` with the id of `world->deployables[index - map.structures.size()]`. `grappleCast` and `GrappleHit` stay as they are. From then on `k_world` means a map structure.
3. `resolveFarEnd`, `k_deployable`: no deployable with that id, or one with `hitpoints <= 0`: detached, the rope clears without the arm cooldown, as for a hooked agent that dies. Else the stored anchor, the deployable's `fall_velocity` (zero at rest) and no mass (immovable).
4. New `carryRopeAnchors`, called by `stepWorld` right after `applyGrappleTethers`: the anchor of every attached `k_deployable` rope moves by the way its deployable made in this tick.

The order in 4 matters. The rope is solved against the box's place at the start of the tick, so the anchor must still be there. Moved first, an anchor on top of a falling box lies inside the old box and step 6 snaps the rope.
The snapshot then holds box and anchor at the same tick, so the drawn rope ends on the drawn box.

A box destroyed in a tick keeps its rope until the next tick's `applyGrappleTethers`, as a hooked agent does.

### Public API

```cpp
// unbound/state/agent.hpp
/// ... `k_world`: a fixed point on a map structure (immovable, infinite mass). ...
///   `k_deployable`: a point on a deployable (`grapple.target_id` = its `spawn.id`); it moves with
///   the deployable and is immovable for the rope.
enum class GrappleTargetKind : std::uint8_t { k_none, k_world, k_agent, k_flag, k_deployable };

// src/unbound/physics/grapple_step.hpp
/// \brief Carries the anchor of every rope attached to a deployable along with it.
/// \pre `next` non-null; `before` holds the deployables as they stood when the `solids` of
///   `applyGrappleTethers` were built; called after `applyGrappleTethers`.
/// \detail For every agent in vector order with `phase == k_attached` and `target ==
///   k_deployable`: `anchor` moves by the deployable's centre in `next->deployables` less its
///   centre in `before`. A deployable missing in either: nothing. Writes only `anchor`.
void carryRopeAnchors(WorldState* next, std::span<DeployableState const> before);
```

- `applyGrappleTethers`: `\detail` gets the `k_deployable` far end of rule 3.
- `advanceGrappleHook`: the attach line names rule 2.
- `AgentGrapple`: `target` lists `k_deployable`; `target_id` for `k_world` is the index into `map.structures`; `anchor` moves with a deployable.
- `src/unbound/sync/serialization.hpp`: the version goes up by one (89, or the next free one when `main` has taken it).

### Evidence

Probe `probes/rope-deployable-1` (`prototype.patch` with `-p0` on `d89027a31`), an agent hooked to a box on a flat map, through `stepWorld`:

| | today | anchor moved before the rope is solved | this plan |
|---|---|---|---|
| Box destroyed, hook on its side or on top | rope holds in the air | gone next tick, no cooldown | gone next tick, no cooldown |
| Box falls 4.4 m, hook on its side | anchor stays 4.4 m above | on the box | on the box |
| same, hook on top | anchor stays 4.4 m above | rope snaps in mid-fall | on the box |

The main kernel hash does not change with the prototype, and `grapple_step_test` passes.

Random falls (`probes/rope-deployable-coder`, coder's head `d21d5b32e`): 3,000 falls of box, protector, marker and mine past 0 to 2 map boxes, 250 ticks, attached ropes only:

| | today | this plan |
|---|---|---|
| Owner held in place (1,310): rope there at the end | 700, its end in empty air | 745, its end on the deployable |
| Owner free, pulled by the band (1,289): rope there at the end | 673, its end in empty air | 254, its end on the deployable |
| Snapped ropes, median time held, owner held / free | 0 / 0 ticks | 67 / 87 ticks |
| At rest (2,998) | | same end and same time held as today |

Most snaps are at the rope's own box: it falls past the owner, or the band pulls the owner past it. A free owner 12 m to the side and 10 m below, hooked to the side facing them, keeps the rope down a 20 m fall; hooked on top from above, it snaps after 1.2 s.

### Blast radius

`//unbound/state:agent` has 966 dependents, `physics:sim` 432: the enum value is a commit of its own.
About eight files: `agent.hpp`, `grapple_step.hpp`, `grapple_step.cpp`, `world_step.cpp`, `serialization.hpp`, three tests. About 30 coder turns.

### Derived data

- Snapshot version up by one; replays recorded before it are refused, as after every bump. No replay file is in the repo.
- Kernel hashes: expected to stay. If one moves, find out why before pinning it.

## Acceptance criteria

- A rope attached to a deployable is stored as `k_deployable` with its `spawn.id`; `k_world` never carries an index at or above `map.structures.size()`.
- One tick after its deployable is gone the rope is `k_idle`, and the arm's cooldown is what it was.
- While the deployable falls and after it lands, the anchor's offset from its centre is the one at attach, to the millimetre.
- A `k_deployable` rope round-trips through the snapshot; a target byte of 5 is refused.
- `carryRopeAnchors` is called once per tick, after `applyGrappleTethers`.

## Test contract

- `advanceGrappleHook`: a hook on a map structure stores `k_world`, one on the second of two deployables stores that one's id.
- `applyGrappleTethers`: target missing; `hitpoints` 0; alive and at rest (pull as on a wall, the deployable unchanged); alive and falling.
- `carryRopeAnchors`: a moved, an unmoved and a missing deployable; two ropes on one; a `k_world`, `k_agent` and flying hook stay as they are.
- `stepWorld`: hook a box on its side and on top; destroy it; let it fall and land. Another deployable dying earlier in the list does not change which one the rope holds.
- `serialization_test`: round trip with the new kind; one past the count is refused (the existing test's comment names the count 4).

Not to be tested: the length of the fall, the strength of the pull.

## Playtest steps

- `./play --host` with a second client, `testbed`: the client places a box high on a structure, the host hooks it and hangs; the client shoots it. Correct: the host drops at once and can cast again without waiting. Wrong: the host keeps hanging in the air.
- The client places a box from high in the air; the host stands on the ground a good 10 m to the side and hooks the face turned to them while it falls. Correct: the rope's end stays on the box all the way down. Wrong: the end stays behind in the air, or the rope vanishes although nothing is between host and hook. Not wrong: it snaps when the box itself comes between host and hook, as when hooked from below or on top.

## Issues to file

- low, physics: **a rope snaps at the box it is hooked to.** A deployable is no wrap target, so the rope is cut when its own box comes between owner and hook. Free owner: 899 of 1,289 ropes on falling deployables, 521 of 1,499 on resting ones (`probes/rope-deployable-coder`). A cure is a rope that bends round deployables: pivots would need the deployable's id and would have to move with it.

## Sequencing

After `PLAN-rope-pivots.md`: both change `grapple_step`.

1. Enum value, count, comments, snapshot version.
2. Rules 2 and 3.
3. `carryRopeAnchors` and its call.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (`probes/rope-deployable-1`, `BASE`); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms; none is superseded.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
