# PLAN-net-17-carried-remote-controls: predict remotes with the controls they were holding

Status: ready (runs after PLAN-net-16-replicated-held-controls has merged)
Pair: normal
Backlog source: docs/backlog/carry-remote-presentation.md (absorbs 26-10-17-03, 26-10-17-04, 26-10-29-16, 26-10-29-17, 26-10-29-18, 26-09-26-08; this plan closes the first two and the fourth, decides on the third in playtest, and leaves the last two to their own plans). Developer decisions:
- netcode review: remotes extrapolated with their carried controls, not neutral input;
- session 11-04g: a remote's view is held between snapshots; issue 26-10-29-16 stays open until a playtest judges the 20 Hz steps.

Concept sources: guidance/unbound - netcode.csv rows "(user): local filter gets updated continuously with local input and as often as possible by server data" and "movement: no instantanious movement (warping) possible due to approach …". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After net-16 every agent's state carries the levels it was holding (`AgentLook::held`) next to its view and laser bit. A joined client predicts every remote, between snapshots and in each snapshot's replay, with exactly those controls instead of neutral input. One rule replaces the carried look, jet bit and jet direction that are patched in after each step today. So:
- jetting, skiing, strafing and attaching remotes move as they did on the server until the next snapshot says otherwise;
- a remote's chaingun keeps spinning while its owner holds fire (26-10-17-03);
- ski dish, wall lock and attach show as on the host (26-10-29-17).

Snapshot-revealed dash and shield-block flashes are stamped at the client's present tick instead of the snapshot's, so the whole 150 ms flash shows at any render lead (26-10-17-04).

## Scope

- In:
  - `GameClient::buildInput` for remotes;
  - removal of `rememberCarried`, `applyCarriedRemotes`, `CarriedRemote` and `m_carried`;
  - the dash and shield-block stamps in `foldAuthoritativeChanges`;
  - Doxygen of `game_client.hpp`;
  - P-NET-30.
- Out:
  - view extrapolation or smoothing (decided: hold);
  - remote discrete actions (fire, jump, dash stay snapshot- and event-driven: remotes get no actions);
  - remote round reconstruction (26-09-26-08);
  - the minimap heading (26-10-29-18);
  - forwarding future controls.

## Current state

- `GameClient::buildInput` (`src/unbound/client/game_client.cpp:42-53`) gives the local agent its input and every other agent `AgentInput{PlayerControls{}, std::vector<AgentAction>{}}`: neutral levels, view 0/0, no aim target, an empty action list (so the sim takes no fire decision for it).
- After every predicted and replayed step, `applyCarriedRemotes` (`:164-173`) overwrites each remote's `look`, `body.jetting` and `body.jet_thrust_dir` from `m_carried`. `rememberCarried(authoritative)` (`:152-161`) refills `m_carried` from each applied snapshot; net-14 keeps uncovered agents' entries. `game_client.hpp`'s `applySnapshot` and `predict` contracts describe this ("every remote agent carries its look, jet bit and jet direction").
- `foldAuthoritativeChanges` (`:255-300`):
  - stamps a remote's dash at `authoritative.tick`;
  - sets `last_shield_block = *hit_at` (the hit tick), advancing only.

  The client renders `state()`, which runs about one round trip plus the input lead ahead of the snapshot tick (issue 26-10-17-04). The dash flash window is 150 ms per that issue.
- Chaingun spin rises only while `fire_held` (`physics_world.cpp:1664-1672`).
- After net-16:
  - `AgentLook::held` (`HeldControls`);
  - `withHeld(PlayerControls, HeldControls)` and `heldOf` in `unbound/state/controls.hpp`;
  - step() writes `look.view_yaw/view_pitch/aim_target/laser_on` and `look.held` from the controls it applied.
- Public records carry no aim target (net-3), and step() aims an agent without one along its view (`effectiveAimTarget`).

## Design

All changes are in `src/unbound/client/game_client.hpp/.cpp`.

### Remote input

For every agent other than the local one, `buildInput` passes `AgentInput{remoteControls(agent, tick), std::vector<AgentAction>{}}`:
- `remoteControls` = `withHeld(PlayerControls{.tick = tick, .laser_held = look.laser_on, .view_yaw = look.view_yaw, .view_pitch = look.view_pitch}, look.held)`;
- no aim target;
- `tick` is the tick the step produces (`m_world.tick + k_physics_tick_ns`).

Since step() writes the look and `held` from the input, a remote keeps carrying the same controls through every predicted step, and each snapshot replaces them. The empty action list keeps remotes from firing, jumping or dashing in the prediction. Their rounds stay with the fire-event reconstructor, and jumps and dashes with snapshots.

### Carry removal

`rememberCarried`, `applyCarriedRemotes`, `CarriedRemote` and `m_carried` go: step() now writes the look from the remote's own controls. Jet bit and jet direction come out of the step instead of being forced from the snapshot. That is the truthful prediction: a remote whose predicted energy runs out stops jetting, as it would on the server.

For net-14's uncovered agents nothing extra is needed. They are restored to their pre-call state, which carries their `held`.

### Flash stamps

In `foldAuthoritativeChanges`, a snapshot-revealed remote dash sets `last_dash_at` to `present`, the tick of `state()` before the `applySnapshot` call. A revealed shield block sets `last_shield_block` to `present`, for every agent, instead of the hit tick. Both still advance only (never move back). The fold runs before the replay, so `present` is `prior.tick` in `applySnapshot`. The predicted-damage yaw rule is unchanged.

### Accuracy

This is a derivation, not a probe.
- With controls constant between snapshots, a remote's predicted path equals the server's exactly for as long as its owner keeps holding the same levels and view and takes no discrete action.
- Error appears only where the owner changed keys or view after the snapshot tick, or acted. That is the same error class as the local client's own misprediction, bounded by one snapshot interval plus the lead.
- Neutral input today errs on every held level, every tick.

### Public API sketch

`src/unbound/client/game_client.hpp`:

```cpp
// predict(): the \detail sentence "After the step, every remote agent carries its look, jet bit
// and jet direction ..." becomes:
/// \detail Every agent other than the local one is stepped with the controls its own state
///   carries: `withHeld(PlayerControls{tick: the tick produced, laser_held: look.laser_on,
///   view_yaw: look.view_yaw, view_pitch: look.view_pitch}, look.held)`, no aim target, and no
///   actions. So between snapshots a remote keeps the levels, view and laser bit of the newest
///   snapshot (or of its own newest predicted step, which writes the same back), and never fires,
///   jumps or dashes in the prediction.

// applySnapshot(): "remotes get default controls and no actions" becomes "remotes get the
//   controls their own state carries (as predict()) and no actions"; the sentence on carried
//   look, jet bit and jet direction is removed; for `complete` false, "the carried look, jet bit
//   and jet direction of uncovered remotes stay as they were" is removed (uncovered agents are
//   restored whole).

// presentation(), authoritative changes:
///   - dash: ... sets `last_dash_at = present`, where present is state().tick before the
///     applySnapshot call (the client's present, not the snapshot's tick), when that moves it
///     forward. Not for the local agent.
///   - shield block: a hit with `now.live.vitals.shield < was`'s sets `last_shield_block =
///     present` when that moves it forward. Every agent, the local one included.
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/client/game_client.hpp` | `//src/unbound/client:game_client` | 48 |

Size: 2 files, 1 module, about 50 to 70 coder turns. Existing client tests that pin the carried jet bit or jet direction are retargeted by the coder to the new rule (listed in the report).

### Derived data

| Item | Effect |
|---|---|
| Wire, snapshot version, kernel hash, replays | No change (all net-16's). |
| STATUS | "Netcode and prediction": remotes predicted with carried controls. |
| PLAYTEST | P-NET-30. |
| Issues | 26-10-17-03, 26-10-17-04 and 26-10-29-17 close (files and code links removed: `grep -rn "26-10-17-03\|26-10-17-04\|26-10-29-17" src`). 26-10-29-16 stays, its code link moving if `applyCarriedRemotes` goes: re-link it at `buildInput`. |

## Acceptance criteria

1. `buildInput` gives remotes the carried controls exactly as sketched, with an empty action list.
2. `rememberCarried`, `applyCarriedRemotes`, `CarriedRemote` and `m_carried` no longer exist (`grep -n "m_carried\|applyCarriedRemotes" src/unbound/client` is empty).
3. Dash and shield-block stamps use the pre-call `state().tick` as sketched.
4. `game_client.hpp`'s Doxygen reads as the sketch.
5. Issues 26-10-17-03, 26-10-17-04 and 26-10-29-17 are deleted with their code links; 26-10-29-16's link sits at `buildInput`.
6. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

`GameClient` on `makeFlatMap()`, local agent 1, remote 2. The server side is a plain `stepWorld` of the same world, with remote 2 holding a fixed `PlayerControls` (levels from `held`, plus view and laser) and no actions.

- **Exact while constant.** Remote 2 holds `jet_held` and `move_forward`, view yaw 90°, from tick T − 5 on. The client applies the server's snapshot at T and predicts k = 1, 5 and 10 ticks. Remote 2's body (position, velocity, jetting, jet_thrust_dir) equals the server's at T + k, and so does its look.
- **Each level carried:** ski_held on a slope, attach_held against a wall, fire_held with a chaingun current. The same equality holds for the agent fields each drives: skiing, ski_locked or `attach_work_mm_s`, `slots.spin_ns`.
- **Spin:** with fire_held carried, `presentation()` `spin_rising` for remote 2 stays true across two snapshots and the predicted ticks between them, and `slots.spin_ns` never decreases while below spin-up.
- **No actions:** with fire_held carried and the chaingun spun up, the client's prediction creates no projectile owned by remote 2.
- **Uncovered** (net-14 path, `complete` false, remote 2 absent): remote 2 keeps its pre-call state, and the next predict step uses its `held`.
- **Dash stamp:** a snapshot revealing a remote dash (overcharge up, no hit) sets `last_dash_at` to the client's tick before the call, not the snapshot tick, and a later snapshot with an earlier present does not move it back.
- **Shield-block stamp:** the same rule.

**Must not be tested:** prediction accuracy after the remote changes keys; render output.

## Playtest steps

- **P-NET-30 Remotes predicted with their held controls.**
  - Setup: machine A runs `./play --host` on `drop` with `bots = 4`; machine B joins over the LAN, then over the Internet (60 ms or more round trip).
  - On A, as each suit:
    - jet straight up for 3 s, then jet sideways along a ridge;
    - ski down a long slope and lock onto a wall;
    - attach to a structure;
    - hold the chaingun on a target for 3 s;
    - dash twice;
    - take a shield hit.
  - Watch A from B.
  - Correct: A's jet climb and ski run on B are smooth with no sag-and-snap at 20 Hz; the ski dish, lock and attach visuals show on B as on A; A's chaingun on B spins steadily up and stays spun; each dash and shield block flashes fully on B.
  - Wrong: A sags and snaps upward while jetting; A brakes between snapshots while skiing; the chaingun spin flickers; flashes are missing or cut short.
  - Over-corrected: A keeps jetting or skiing visibly past the moment A released, for more than about one round trip, then snaps back.
  - Also judge: A's head, gun and laser turning on B in 20 Hz steps on fast flicks (issue 26-10-29-16). Note whether it is acceptable.

## Sequencing

1. **`game_client.hpp/.cpp`:** remote controls in `buildInput`; remove the carry; flash stamps; Doxygen; issue files and links. Retarget the client tests pinning the old carry. Run `tools/run_tests.sh`, commit.

Needs net-16. Runs in parallel with net-15 (disjoint files).

## Open questions

None.

## Out of scope / follow-ups

- 26-10-29-16: decided in P-NET-30. If the steps are not acceptable, the options were turn-rate extrapolation or render-side smoothing (session 11-04g).
- Future-control forwarding for exact first ticks, if P-NET-30 shows over-correction on key changes.
- 26-10-29-18 (minimap heading uses view yaw) and 26-09-26-08 (remote rounds): their own small plans.

## Ready checklist (planner)

- [x] Changed Doxygen sketched; no new public functions.
- [x] Numbers sourced (150 ms flash window from 26-10-17-04; code lines read).
- [x] "Current state" cited from `game_client.cpp/.hpp`, `physics_world.cpp`, net-16's sketch.
- [x] No geometry or search premise; the exactness claim is a test relation.
- [x] P-NET-30 follows net-15's P-NET-29 (the orchestrator renumbers if order changes); issues named exist.
- [x] No new dependency edge (client already depends on state and physics).
- [x] Blast radius filled in; 2 files, 1 module.
- [x] Simulation invariants hold (`stepWorld` untouched; inputs only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
