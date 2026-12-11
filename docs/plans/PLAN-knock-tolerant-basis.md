# PLAN-knock-tolerant-basis: Return fire right after a knock is never refused: lead-aware basis tolerance, re-based beyond it

Status: ready
Pair: high
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md (§3, developer decision S1 = A + B; scenario in §S1) plus the audit docs/reports/2026-12-10-netcode-16v16-audit.md (the "a shot fired right after being knocked can vanish" finding, audit item NEW-C parts (a) and (c); part (b) is PLAN-own-reconcile). Developer rule: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth; the truth is with the server; remotes are NOT rewound and never shown in the past (no lag compensation of other players)."
Concept sources: guidance/unbound - netcode.csv rows "filter-based approach (server): ... includes sanity check inherently (last state + dt gives reachable next state...)", "hit-dection: based on uncertainties; preliminary by client but ground-truth is the server's state". No guidance/deviation-*.md touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A joined player who is knocked by a blast they could not yet see (it reaches their client about one round trip later) and fires back at once today loses that shot: the server finds the shot's origin or velocity too far from its own body and refuses it, and the round vanishes mid-flight about one RTT later. After this plan the server credits the player for the time it could not have known (the blind window), so within that bound the shot is exactly the one they saw; beyond it the shot still fires at the pressed tick, from the server's own muzzle toward the point the player aimed at. TARGET: server-authoritative netcode with a zero-ping feel for own actions; the server stays the truth.

## Scope

- In:
  1. Lead-aware tolerance (S1 A). The server's basis judge widens its origin tolerance to `2 m + 300 mm * W`, capped at 8 m, and its shooter-velocity tolerance to `20 m/s + 30 m/s` when `W > 0`. `W` is the authoring agent's blind window in ticks (how many ticks before the action's tick the joiner's newest acked snapshot is, clamped to `[0, 40]`).
  2. `W` reaches both judgement paths: the in-time judge (`stepWorld` -> `stepAuthored` -> `judgeBasis`) and the late judge (`GameServer::queueActions` -> `checkAuthoredActions`).
  3. `W` is server-only: `GameHost` computes it when a `k_actions` message arrives, from the joiner's newest acked snapshot as of the action's tick (the current ack for an action that arrives before its tick; the ack the host held when it produced that tick for a late one), and hands it to `GameServer::queueActions`. It is never on the wire, never in `WorldState`, `WorldInput` or `AgentInput`, and never serialized or hashed.
  4. Re-base beyond the tolerance (S1 B). An authored spawn (fire, arm throw, grapple cast, placement) whose basis lies beyond the tolerance is no longer refused. It is applied with the server's own launch basis: origin and shooter velocity from the server's author state at the action's tick, and the action's own aim point, yaw and pitch. So it still spawns at the pressed tick, in time or late, toward the aim point the player pressed.
  5. `ActionRejectReason::k_implausible_origin` and `k_implausible_velocity` are removed: no path produces them any more. The remaining refusals are the gates (`k_gate_closed`), lateness (`k_too_late`), projectile ids (`k_bad_projectile_id`) and the missing body (`k_no_body`). Malformed bases never reach the judge (see Design, "Malformed bases").
  6. Local play (`LocalSession`, simulated ping) passes no `W` (0). Its tolerance stays 2 m / 20 m/s, and item 4 applies there too. The listen host's own ego is deciding (`GameHost::setLocalInput` -> `GameServer::setInput`) and is never judged.
- Out (non-goals and follow-ups):
  - The client never re-judging its own logged actions (NEW-C (b)): PLAN-own-reconcile, which lands before this plan. This plan builds on its `judge_basis` / `prejudged_agent` parameters and does not change their meaning.
  - Telling the client its shot was re-based, or blending the client's predicted round toward the re-based one: the client's own round keeps its predicted path until the next full snapshot carries the server's round (PLAN-own-reconcile's full-snapshot path).
  - Back-dating late impulses and judging late rounds against the history of player positions (S2, issue 26-10-19-13); remote rounds in the prediction (S5, S7); any rewind or lag compensation of other players (S4: no).
  - Any change to the `k_actions` or verdict wire layout, the snapshot format, `WorldState`/`WorldInput`/`AgentInput`/`PlayerState` fields, serialization, replays or `k_game_versions`.
  - A diagnostic counter of re-based actions.

## Current state

All citations are on current `main` (PLAN-net-adaptive-resend-a and -b are already merged there). PLAN-own-reconcile, PLAN-correction-blending-a and PLAN-net-adaptive-resend-c land before this plan and shift some of these lines: re-find the cited code by name.

- Tolerances: `src/unbound/physics/action_gate.hpp:32-38`: `k_action_origin_tolerance_mm = 2000 * mm`, `k_action_shooter_velocity_tolerance = 20'000 * (mm / s)`. PLAN-correction-blending-a rewrites the doc of the first to "(a tuning value; independent of the client's render-side correction smoothing)".
- The judge: `judgeBasis` (anonymous namespace, `src/unbound/physics/action_gate.cpp:61-105`) derives the server basis from the stepped author, with the view set to `action.basis.yaw/pitch` and aim at `action.basis.aim_target`. Per kind: fire `tickStartLaunchBasis(viewer, fireLaunchBasis(...))` (:71-73), grapple `grappleLaunchBasis` (:74-75), flag `tickStartLaunchBasis(flagThrowLaunchBasis)` (:76-77), placement `placementLaunchBasis` (:78-83), other throws `tickStartLaunchBasis(throwLaunchBasis)` (:84-86). It refuses `k_implausible_origin` when the origin distance is `> k_action_origin_tolerance_mm` (:87-93), and `k_implausible_velocity` when `|claimed - author.live.body.velocity| > k_action_shooter_velocity_tolerance` (:94-103). The server basis's `shooter_velocity` is `author.live.body.velocity` (`viewBasis`, :34-43; `placementLaunchBasis`, :274-283), and its `aim_target`, `yaw` and `pitch` are the action's own.
- `stepAuthored` (`action_gate.cpp:127-172`, declared `action_gate.hpp:221-250`): it steps, collects the spawning actions of `result.output.actions` (late ones first, by tick, then in-time ones), and judges in-time ones with `judgeBasis(result.state, ...)` (:149-150) and every one with `ownsFreshIds` (:152-155). A refusal drops the action and reruns `step` (:162-171). PLAN-own-reconcile adds a trailing `bool judge_basis = true`: false skips `judgeBasis`.
- `checkAuthoredActions` (`action_gate.cpp:174-196`, declared `action_gate.hpp:252-276`) runs `stepAuthored` at the actions' common tick from the history's author and maps `output.rejected` back to one `std::optional<ActionRejectReason>` per action.
- `step()` does not read a fire, throw, cast or placement basis. Every spawn reads it from `outputs[i].actions` in `stepWorld`: fire `world_step.cpp:290-321` (`spawnFromBasis`, recoil from `fire->basis`), flag `:357-360`, placement `:366-398`, thrown round `:406-414`, grapple cast `:445-452`. So replacing the basis of an action in `AgentStep::output.actions` changes what spawns and nothing else.
- `stepWorld` (`src/unbound/physics/world_state.hpp:270-272`, body `world_step.cpp`) calls `stepAuthored` for an authored agent at `world_step.cpp:218-228` (call at :224). PLAN-own-reconcile adds the trailing `std::optional<std::uint64_t> prejudged_agent = std::nullopt`. The apply-path Doxygen (`world_state.hpp:185-196`) says "every in-time spawn judged for plausibility" and "Spawns use the action's own basis".
- Server, late path: `GameServer::queueActions` (`src/unbound/server/game_server.cpp:833-917`, Doxygen `game_server.hpp:388-415`) judges an already-produced tick with `checkAuthoredActions` against the history (:899-901). It pushes each passing action unchanged into `m_late_actions` (:913), and the next `tick()` applies them late. At that point `stepAuthored` judges only their ids (a late spawn's basis is never re-judged, `action_gate.cpp:149`).
- Server, in-time path: a future tick's list waits in `m_queued_actions` (`game_server.hpp:953-954`, a map from agent to `std::map<tick_ns, std::vector<AgentAction>>`; written at `game_server.cpp:866-875`). `authoredInput` (:919-959) consumes it. `GameServer::tick` (:977-996) builds `WorldInput` in agent order and calls `stepWorld(m_world, input, m_map, timing_out, &events, debug_out)` (:996). `m_queued_actions` is also touched by `resetWorld` (:101), `dropAuthoredQueues` (:576-592) and the departed-authors sweep (:1049-1068).
- Host: `GameHost::poll` routes `k_actions` with `m_server.queueActions(*joiner->agent_id, decodeActions(datagram))` (`src/unbound/server/game_host.cpp:1519-1523`, call at :1522). `Joiner::last_acked_ns` (`game_host.hpp:1093`, `std::optional<std::int64_t>`) is the newest snapshot tick (ns) the joiner acked. It only rises: `k_snapshot_ack` (`game_host.cpp:1530-1545`) raises it for an ack of a sent snapshot. It is reset on Hello (:1334) and map change (:966, next to `resetWorld` at :953). `poll()` runs before `tick()`; `GameHost::tick` (:1961) steps the world with `m_server.tick(...)` at :1999. A late action (one tagged at or before the world tick when it arrives) is usually a resend after a loss burst: by then the joiner has acked snapshots newer than its tick, so `last_acked_ns` at arrival says nothing about what the joiner knew when it fired. `decodeActions` never returns an empty list (`net/messages.cpp:1591`, count 0 throws).
- Local play: `local_session.cpp:281` marks the ego authored, and `:606` calls `server.queueActions(k_ego_agent_id, decodeActions(datagram))`.
- Malformed input: `decodeActions` (`net/messages.cpp:1587-1630`) range-checks every coordinate (`getCheckedMm` -> `checkedWireMm`, :1540-1542), every velocity component (`getCheckedMmS`, `k_max_wire_speed_mm_s`, :1546-1552) and the pitch (:1619-1622). Every basis is integer mm and mm/s (`LaunchBasis`, `unbound/state/controls.hpp:172-178`), so a non-finite value cannot exist. The judge measures distances in double (`differenceNorm`, `action_gate.cpp:45-58`), so a far-off component cannot overflow.
- Reasons: `ActionRejectReason` (`unbound/state/controls.hpp:199-214`), `k_action_reject_reason_count = 6`. The verdict decoder refuses a reason byte `>= k_action_reject_reason_count` (`net/messages.cpp:1660`). No client, session or HUD code reads `ActionVerdict::reason` (grep). Tests are generic over the count (`net/action_messages_test.cc:240, :280`).
- Impulses and masses: disc S/M/L peak impulse 4/5/6 MN·mm/s (`unbound/common/weapon/explosion.hpp:45, :50, :55`), suit masses 100/300/700 kg (`unbound/common/suit/suits.hpp:36, :56, :76`). A near-centre disc therefore gives a light suit 40/50/60 m/s, a medium 13/17/20 m/s and a heavy 6/7/9 m/s.
- Lead cap: `k_lead_cap_ticks = 20` (`src/unbound/client/input_lead.hpp:20`). `k_action_late_window_ticks = 20` (`unbound/state/controls.hpp:278`) "equals the client's prediction lead cap" (:275-277). The tick is 10 ms (`unbound/kinematics/tuning.hpp:18`, `k_physics_tick_ns` :25).
- Status: docs/status/network.md line 6 ("Discrete actions are client-authored and accepted late within a window with back-dating, else rejected"). No `docs/issues/` file covers the refusal; none closes.
- Tests that pin today's refusal: `src/unbound/physics/authored_actions_test.cc:953-957, :986-987, :1041-1045, :1088-1089` (helper `judge`/`judgeOne` at :873-884), `src/unbound/physics/tick_start_launch_test.cc:675-685`. Other callers of `checkAuthoredActions` that read its result as `std::optional<ActionRejectReason>` and must follow the new return type: `authored_actions_test.cc:1028-1032` and `:2034-2038`. PLAN-own-reconcile adds physics tests for `stepWorld(..., prejudged_agent)` / `stepAuthored(..., judge_basis)` that expect an in-time spawn 2 m + 1 mm or 3 m off (or 20 m/s + 1 off) of a non-prejudged agent to be refused (its test contract: "refused only without the marker"; acceptance 2: "another agent's equally bad spawn in the same call is still refused"). Find them on the merged tree with `grep -rn "k_implausible_" src`.

## Design

Modules touched: `physics` (`:sim`), `server`, `state`. No new file, no new target, no new dependency edge: `server` already depends on `physics:sim` and `kinematics`, and `game_host` on `game_server` (`k_server_history_capacity` and `blindWindowTicks` come from `game_server.hpp`).

### The blind window W

`W` is the number of ticks the author could not have seen when it predicted the action: `W = (action tick - the newest snapshot tick the joiner had acked as of the action's tick) / 10 ms`, floored, clamped to `[0, k_action_blind_window_cap_ticks]`. A joiner that has acked nothing yet (fresh Hello, map change) gets the cap.

"As of the action's tick" picks the ack by when the action was due, not by when this copy arrived:
- An action that arrives before its tick (the in-time path, the normal case) uses `last_acked_ns` at arrival. The ack and the action left the client together, so that ack is the snapshot the client had when it predicted the action, and `W` is the client's real blind window (about one RTT plus the jitter margin). An on-time resend copy (its first copy lost) sees acks newer by at most its resend delay (a few ticks under the client's early resend schedule), so its `W` is short by at most that much.
- A late action (tick at or before the world tick at arrival) uses the ack the host held right before it produced that tick. A late copy is usually a resend after a loss burst; the acks that arrived with it are newer than the action's tick and would give `W = 0`, re-basing every shot fired during the burst. The ack at the action's due time is what an on-time copy would have seen. If acks were lost in the same burst it is older, so `W` errs toward more slack, never less than the on-time copy would have had.

So `GameHost` keeps, per joiner, the `last_acked_ns` it held at each of the last `k_server_history_capacity` produced ticks. That is every tick a late action can still be judged at: lateness `< k_action_late_window_ticks`, `game_server.hpp:48-54`. `W` is computed when the `k_actions` message arrives. The late judge runs at arrival, and the in-time judge uses the `W` stored with the queued list, so each action is judged with exactly one `W`.

The cap is `k_action_late_window_ticks + k_lead_cap_ticks = 40` ticks, written `2 * k_action_late_window_ticks` in physics because the late window equals the lead cap (`controls.hpp:275-277`) and physics may not include `client/`. Beyond 20 ticks the origin tolerance is already at its 8 m cap, so the bound only keeps `W` small and defined.

### Tolerance

- Origin: `actionOriginTolerance(W) = min(k_action_origin_tolerance_mm + k_unpredicted_speed_mm_per_tick * clamp(W, 0, 40), k_action_origin_slack_cap_mm)` = `min(2000 mm + 300 mm * W, 8000 mm)`. Values: W = 0 gives 2 m (today), W = 10 gives 5 m, W >= 20 gives 8 m.
- Velocity: `actionShooterVelocityTolerance(W)` = `k_action_shooter_velocity_tolerance` (20 m/s) for `W <= 0`, and `+ k_unpredicted_velocity_slack` (50 m/s) for `W >= 1`.
- A basis is kept when its origin offset is `<=` the origin tolerance AND its velocity offset is `<=` the velocity tolerance (inclusive, as today's `>` refusal). Otherwise it is re-based.

What it covers: an unpredicted knock `dv` at the start of the blind window moves the client's ego about `dv * W * 10 ms` from the server's. `300 mm/tick` (30 m/s) covers every medium and heavy disc knock (at most 20 m/s) at every `W`. The velocity slack covers disc S and M on a light suit (40 and 50 m/s <= 50 m/s). Worked checks, knock at the start of the window:
- Light suit, disc S (40 m/s): offset `0.4 m * W` against `2 m + 0.3 m * W`: kept for `W <= 20`.
- Light suit, disc M (50 m/s): offset `0.5 m * W`: kept for `W <= 10` (about 100 ms of blind window), re-based beyond.
- Light suit, disc L (60 m/s): over the 50 m/s velocity tolerance: always re-based.
- Medium suit, disc L (20 m/s): offset `0.2 m * W`: always kept.
A re-based shot still fires at the pressed tick, from the server's muzzle. These numbers are what the playtest steps describe; the tests do not pin them.

### Re-base (S1 B)

In `stepAuthored`, with `judge_basis` true, an in-time spawn's basis is compared with the server basis `judgeBasis` already derives. When it is beyond the tolerance for `W`, the action in `result.output.actions` gets the server basis: its `origin` and `shooter_velocity`, and the action's own `aim_target`, `yaw` and `pitch`, which the server basis already carries. The action is performed, nothing is refused for its basis, and `step()` is not rerun for it (step() does not read a spawn's basis; see Current state). `ownsFreshIds` still judges its ids, and a `k_bad_projectile_id` refusal still drops it and reruns. The rewrite happens inside the judgement loop on the result that is returned, so after an id refusal and rerun the rebased basis is derived again from the rerun's result.

Implementation shape (`action_gate.cpp`): `judgeBasis` becomes `std::optional<LaunchBasis> rebasedBasis(PlayerState const& author, AgentAction const& action, GameMap const& map, std::optional<Slice> const& clamp, std::int64_t blind_window_ticks)`. It returns nullopt when the basis is kept and the server basis when it is re-based (same per-kind derivation, :66-86). `spawning` holds `AgentAction*` into `result.output.actions` so the loop can assign `action->basis = *rebased`. Late spawns (tick < now) are never basis-judged, as today.

Late path: `checkAuthoredActions` gains `blind_window_ticks` and returns `std::vector<AuthoredJudgement>`. For each action it gives the reason (nullopt = passes) and the basis it is applied with: the output action's basis, matched by `seq`, for a performed spawning action, else the action's own. `GameServer::queueActions` stores each passing action with `basis = judged[i].basis` in `m_late_actions`. The late spawn then leaves the next tick from that basis as of the action's tick (the existing late spawn and catch-up), so a re-based late shot also fires at the pressed tick.

The client: PLAN-own-reconcile's replay passes `judge_basis = false` for the local agent. Then nothing is judged or re-based and `W` is ignored: the client keeps its own predicted round until a full snapshot carries the server's.

### Server plumbing

- `stepWorld` gains a last parameter `std::span<std::int64_t const> blind_window_ticks = {}`, parallel to `prev.agents` by index like `WorldInput::agent_inputs`. Entry `i` is passed to agent `i`'s `stepAuthored`. A missing entry counts as 0, and the entry of a deciding agent or of `prejudged_agent` is ignored. `world_state.hpp` gains `#include <span>`. It is not part of `WorldInput`, so `serializeWorldInput`, the server history, recordings and replays never see it.
- `GameServer::queueActions(agent_id, actions, std::int64_t blind_window_ticks = 0)`:
  - Late list: `checkAuthoredActions(..., blind_window_ticks)`.
  - Future list: the queued list remembers `W`. Change `m_queued_actions`' value type from `std::vector<AgentAction>` to a private `struct QueuedActions { std::vector<AgentAction> actions; std::int64_t blind_window_ticks = 0; }`, so `W` can never outlive or lose its list. A second list for the same tick keeps the larger `W`.
  - Every existing use of `m_queued_actions` follows: resetWorld :101 unchanged, dropAuthoredQueues :580-585, the queue bound :866-875, authoredInput :941-951, the departed sweep :1049-1062.
- `authoredInput` also yields the consumed list's `W` (0 when none was queued for the tick): a private out-parameter `std::int64_t* blind_window_ticks_out`. `GameServer::tick` fills a `std::vector<std::int64_t>` parallel to `input.agent_inputs` (0 for non-authored agents) and calls `stepWorld(m_world, input, m_map, timing_out, &events, debug_out, std::nullopt, blind_windows)`.
- New free function `blindWindowTicks(TickPoint action_tick, std::optional<TickPoint> acked_tick)` in `game_server.hpp` (defined in `game_server.cpp`). It computes `W` and is defined for every input: compare first, and take the difference as unsigned only when `action_tick > acked_tick`, so a hostile tick from the wire cannot overflow.
- `Joiner` (`game_host.hpp`, private nested struct, next to `last_acked_ns` at :1093) gains `std::deque<std::pair<std::int64_t, std::optional<std::int64_t>>> acked_at_produced;` with the comment "The `last_acked_ns` this joiner had right before the host produced each of the last k_server_history_capacity ticks (produced tick ns, ack), oldest first: the ack a late action is judged as of (see blindWindowTicks)." It is cleared wherever `last_acked_ns` is reset (Hello :1334, map change :966).
- `GameHost::tick`, right before `m_server.tick(...)` (:1999): for every joiner, push `{toNanos(m_server.state().tick) + k_physics_tick_ns, joiner.last_acked_ns}` and pop the front while the deque holds more than `k_server_history_capacity` entries.
- `GameHost::poll`'s `k_actions` case: decode into a local `actions`. With `T = toNanos(actions.front().tick)`, take the ack `a`:
  - `T > toNanos(m_server.state().tick)` (arrived before its tick): `joiner->last_acked_ns`.
  - Otherwise, the `acked_at_produced` entry whose first is `T`: its second (nullopt when the host held no ack then).
  - No such entry: nullopt. That happens after a Hello or map change cleared the deque, or when T is too old (queueActions then refuses `k_too_late` anyway).

  Then call `m_server.queueActions(*joiner->agent_id, std::move(actions), blindWindowTicks(tickFromNanos(T), a ? std::optional{tickFromNanos(*a)} : std::nullopt))`. A small helper in `game_host.cpp`'s anonymous namespace is fine; it is not public API.
- `LocalSession` is not changed (default `W = 0`).

### Malformed bases

Nothing changes for them: `decodeActions` throws on an out-of-range coordinate, velocity or pitch and the datagram is dropped, as today. A non-finite basis cannot be represented (integer mm). A forged far-off origin or absurd velocity that passes the decoder is re-based, so it gains nothing. So the plan needs no basis refusal, and the two reasons go (Scope item 5). `ActionRejectReason` keeps its order otherwise: `k_too_late, k_gate_closed, k_bad_projectile_id, k_no_body`, with `k_action_reject_reason_count = 4`.

### Anti-cheat cost (accepted by the developer)

A client may claim an origin up to 8 m and a velocity up to 50 m/s off its server body (by delaying acks it can always claim the cap). It cannot fire from farther, cannot fire through a wall the server's launch clearance blocks (`clearLaunchStart`, unchanged), and cannot change where it aims (the aim point was always the client's).

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_unpredicted_speed_mm_per_tick` | `300 * mm` (30 m/s * 10 ms) | S1 A ("about 30 m/s times the blind window"); audit NEW-C FIX | `physics/action_gate.hpp` |
| `k_action_origin_slack_cap_mm` | `8000 * mm`, cap of the whole origin tolerance | S1 A ("capped at about 8 m") | `physics/action_gate.hpp` |
| `k_unpredicted_velocity_slack` | `30'000 * (mm / s)` | S1 A; covers disc S/M on a light suit (40/50 m/s, explosion.hpp:45/:50 over suits.hpp:36) | `physics/action_gate.hpp` |
| `k_action_blind_window_cap_ticks` | `2 * k_action_late_window_ticks` = 40 | S1 A: late window + lead cap (`input_lead.hpp:20` = 20 = the late window, `controls.hpp:275-278`) | `physics/action_gate.hpp` |
| `k_action_origin_tolerance_mm`, `k_action_shooter_velocity_tolerance` | 2 m, 20 m/s, unchanged | today | `physics/action_gate.hpp` |

### Public API sketch

`src/unbound/physics/action_gate.hpp` (after the two existing tolerances; their Doxygen is extended by the sentence shown):

```cpp
/// \brief How far an authored spawn's `basis.origin` may lie from the origin the server derives
///   from its own stepped author state when the author has no blind window (W = 0); a tuning
///   value, independent of the client's render-side correction smoothing. See
///   actionOriginTolerance for the tolerance at a blind window W.
inline constexpr ExactLength k_action_origin_tolerance_mm = 2000 * mm;

/// \brief How far an authored spawn's `basis.shooter_velocity` may differ from the server's
///   stepped author velocity when the author has no blind window (W = 0); a tuning value. See
///   actionShooterVelocityTolerance.
inline constexpr ExactSpeed k_action_shooter_velocity_tolerance = 20'000 * (mm / s);

/// \brief The largest blind window, in ticks, the basis judge credits an author: the late window
///   plus the client's lead cap (which equals the late window). Larger W counts as this.
inline constexpr std::int64_t k_action_blind_window_cap_ticks =
    2 * static_cast<std::int64_t>(k_action_late_window_ticks);

/// \brief How much farther a spawn's origin may lie per tick of the author's blind window: the
///   distance an unpredicted 30 m/s knock moves a body in one 10 ms tick.
inline constexpr ExactLength k_unpredicted_speed_mm_per_tick = 300 * mm;

/// \brief The largest origin tolerance any blind window reaches (8 m).
inline constexpr ExactLength k_action_origin_slack_cap_mm = 8000 * mm;

/// \brief The extra shooter-velocity tolerance an author with a blind window (W > 0) gets: an
///   unpredicted knock of up to this much on top of k_action_shooter_velocity_tolerance.
inline constexpr ExactSpeed k_unpredicted_velocity_slack = 30'000 * (mm / s);

/// \brief The origin tolerance of a spawn whose author had a blind window of
///   `blind_window_ticks`: `min(k_action_origin_tolerance_mm + k_unpredicted_speed_mm_per_tick *
///   W, k_action_origin_slack_cap_mm)` with `W = clamp(blind_window_ticks, 0,
///   k_action_blind_window_cap_ticks)`.
/// \detail Defined for every int64: a negative window counts as 0 (k_action_origin_tolerance_mm),
///   one past the cap as the cap. Non-decreasing in the window; reaches the 8 m cap at W = 20.
///   Pure.
[[nodiscard]] ExactLength actionOriginTolerance(std::int64_t blind_window_ticks);

/// \brief The shooter-velocity tolerance of a spawn whose author had a blind window of
///   `blind_window_ticks`: k_action_shooter_velocity_tolerance when it is <= 0, that plus
///   k_unpredicted_velocity_slack when it is >= 1.
/// \detail Defined for every int64. Pure.
[[nodiscard]] ExactSpeed actionShooterVelocityTolerance(std::int64_t blind_window_ticks);

/// \brief checkAuthoredActions' answer about one action.
struct AuthoredJudgement {
    /// \brief nullopt: the action passes (the server applies it late); otherwise why it is refused.
    std::optional<ActionRejectReason> reason;
    /// \brief The basis the action is applied with: its own, or for a spawn re-based beyond the
    ///   tolerance the server's launch basis (see stepAuthored). The action's own when refused or
    ///   when it spawns nothing.
    LaunchBasis basis;
    /// \brief Whether `basis` is the server's launch basis instead of the action's own.
    bool rebased = false;
};
```

`stepAuthored` (signature as PLAN-own-reconcile leaves it, plus one trailing parameter; the judgement paragraph of its Doxygen is replaced by this):

```cpp
/// \brief step() of an author whose input is the action list `actions` (apply mode, see step()),
///   with every performed spawning action (`k_fire`, `k_arm_throw`, `k_grapple_cast`) also judged:
///   the late ones first, in tick order (performed order among equal ticks), then the in-time
///   ones in performed order.
/// \detail An IN-TIME spawn (tick `now`) has its basis judged and its projectile ids judged; a
///   LATE one (tick before `now`, its basis judged when it was queued) only its ids.
///   The server basis of an in-time spawn is the basis the decide path derives from the stepped
///   author with the action's `basis.aim_target`, its view taken from `basis.yaw`/`basis.pitch`,
///   derived with the plane of `constraint`: `tickStartLaunchBasis(stepped author,
///   fireLaunchBasis(...))` (with the action's `first_projectile_id`, so the barrel matches) for a
///   fire; for a throw by the arm item it holds, `tickStartLaunchBasis(stepped author,
///   flagThrowLaunchBasis(...))`, `placementLaunchBasis` (yaw `basis.yaw`, not moved) or
///   `tickStartLaunchBasis(stepped author, throwLaunchBasis(...))`; `grappleLaunchBasis` (not
///   moved) for a cast. Its `aim_target`, `yaw` and `pitch` are the action's own; its
///   `shooter_velocity` is the stepped author's velocity.
///   Basis judgement (when `judge_basis` is true): the action's basis is KEPT when
///   `basis.origin` lies within `actionOriginTolerance(blind_window_ticks)` of the server basis's
///   origin and `basis.shooter_velocity` within `actionShooterVelocityTolerance(blind_window_ticks)`
///   of the stepped velocity (both inclusive). Otherwise it is RE-BASED: the action in the
///   result's `output.actions` carries the server basis, so stepWorld spawns it from there. A
///   re-based action is performed, appears in no `output.rejected` entry, and does not rerun the
///   step. No basis is ever refused.
///   Projectile ids: `k_bad_projectile_id` when a projectile spawn's (`roundsSpawnedBy` > 0), late
///   or in time, `first_projectile_id` has a high half other than the author's `agent_id` or a low
///   half below the running spawn count (the start-of-tick `prev.live.projectiles_spawned`, then
///   `low half + rounds` of each earlier judged spawn of this tick); a late spawn whose ids a later
///   spawn already used is refused. A refused spawn is dropped from the list and the step rerun
///   without it, so it has no effect; its `RejectedAction` joins the result's `output.rejected`.
///   After a rerun the in-time spawns are judged again, re-based ones included.
///   `judge_basis` false: no in-time basis is judged or re-based (every basis is kept, whatever
///   `blind_window_ticks`); the id judgement and the rerun are unchanged. A client's replay of its
///   own logged actions passes false; the server passes true.
///   `blind_window_ticks` (W): how many ticks before `now` the author's newest acked snapshot was
///   (see blindWindowTicks in server/game_server.hpp); any int64, clamped as in
///   actionOriginTolerance. 0 (the default) is today's 2 m / 20 m/s tolerance.
///   `rubber_patches` is forwarded to every `step` it runs (physics_world.hpp), so a contact on an
///   active rubber patch resolves there exactly as in `step`; empty (the default) changes nothing.
[[nodiscard]] AgentStep stepAuthored(PlayerState const& prev, PlayerControls const& controls,
                                     std::vector<AgentAction> actions, TickPoint now,
                                     GameMap const& map, MovementConstraint const& constraint,
                                     SolidSet solids, std::uint8_t live_owned_placed_count,
                                     std::span<RubberPatch const> rubber_patches = {},
                                     bool judge_basis = true,
                                     std::int64_t blind_window_ticks = 0);
```

`checkAuthoredActions`:

```cpp
/// \brief Judges one tick's authored actions of one author, in list order, exactly as stepWorld's
///   in-time apply path would at that tick with the author's blind window `blind_window_ticks`:
///   one AuthoredJudgement per action, in list order.
/// \pre `before` is the author's state at `tick - 1 tick` where `tick` is the common tick of every
///   action in `actions`; `controls` are the author's controls for that tick; every `seq != 0` and
///   the seqs are distinct; `actions` is non-empty. `deployables` and `rubber_patches` are the
///   world's at `tick - 1 tick`, the ones stepWorld steps that tick from.
/// \detail `stepAuthored(before, controls, actions, tick, map, constraint, solids, count, patches,
///   true, blind_window_ticks)` with the inputs stepWorld gives the author that tick: `solids` the
///   map structures then `deployableSolids(deployables)`, `count` `livePlacedCountForArm(
///   deployables, ...)` of the author's arm, `patches` the `rubber_patches` still live at `tick`
///   (those with `tick - spawn_tick < k_rubber_patch_lifetime_ns`). It is the author's own step()
///   in apply mode from `before` (other agents and projectiles are not consulted), so a later
///   action sees the effect of an earlier one (a switch then a fire judges the fire against the
///   new slot) and a refused action has no effect on the following ones. `reason`:
///   `k_gate_closed` when the decide path would not perform this kind in the running state
///   (cooldown, melee lock, overcharge, spawn hold, unoccupied slot, not grounded for a jump, no
///   charge ready for a release, rounds/arm items/energy short, a second action of a kind, ...);
///   `k_bad_projectile_id` as stepAuthored judges ids; nullopt otherwise. `basis`/`rebased`: for a
///   passing spawn the basis stepAuthored applied (the server's launch basis and `rebased` true
///   when the claimed basis lay beyond actionOriginTolerance / actionShooterVelocityTolerance of
///   `blind_window_ticks`), else the action's own basis and false.
[[nodiscard]] std::vector<AuthoredJudgement> checkAuthoredActions(
    PlayerState const& before, PlayerControls const& controls, std::span<AgentAction const> actions,
    GameMap const& map, MovementConstraint const& constraint,
    std::vector<DeployableState> const& deployables, std::span<RubberPatch const> rubber_patches,
    std::int64_t blind_window_ticks = 0);
```

`src/unbound/physics/world_state.hpp` (signature as PLAN-own-reconcile leaves it, plus one trailing parameter; the apply-path sentences "every in-time spawn judged for plausibility" and "Spawns use the action's own basis" become "every in-time spawn's basis judged against the author's blind window and re-based beyond it" and "Spawns use the basis stepAuthored applied (the action's own, or the server's launch basis when re-based)"; this paragraph is appended):

```cpp
/// \detail `blind_window_ticks`: entry i is the blind window W of `prev.agents[i]` (see
///   stepAuthored), passed to that agent's stepAuthored when its input is an action list. A
///   missing entry (the span shorter than the agents, or empty, the default) counts as 0; the
///   entry of a deciding agent, and of `prejudged_agent`, has no effect. Server-only input: it is
///   not part of WorldInput, so it is never serialized, recorded or hashed. GameServer::tick
///   passes each authored agent's W of the list it applies; every other caller leaves it empty.
WorldState stepWorld(WorldState const& prev, WorldInput const& input, GameMap const& map,
                     WorldStepTiming* timing_out = nullptr, WorldStepEvents* events_out = nullptr,
                     std::vector<AgentDebugSample>* debug_out = nullptr,
                     std::optional<std::uint64_t> prejudged_agent = std::nullopt,
                     std::span<std::int64_t const> blind_window_ticks = {});
```

`src/unbound/server/game_server.hpp` (namespace scope, next to the authored-input constants):

```cpp
/// \brief The blind window W, in ticks, of an authored action tagged `action_tick` whose author's
///   newest acked snapshot as of that tick is `acked_tick` (GameHost passes the ack it held at
///   arrival for an action that arrives before its tick, else the ack it held right before it
///   produced that tick): `floor((action_tick - acked_tick) / tick)` clamped to
///   `[0, k_action_blind_window_cap_ticks]`; the cap when `acked_tick` is nullopt (nothing acked
///   yet).
/// \detail Defined for every pair of ticks (a hostile action tick from the wire included): 0 when
///   `action_tick <= acked_tick`, the difference taken without signed overflow otherwise. Pure.
[[nodiscard]] std::int64_t blindWindowTicks(TickPoint action_tick,
                                            std::optional<TickPoint> acked_tick);
```

`GameServer::queueActions` (signature and the changed Doxygen sentences; the rest of its Doxygen stays):

```cpp
    /// \brief Takes one tick's authored actions of `agent_id`, whose author had the blind window
    ///   `blind_window_ticks` (W, see blindWindowTicks) when it sent them.
    /// \pre `agent_id` was marked setAuthored; `actions` is non-empty.
    /// \detail ... (unchanged up to the late judgement) ... otherwise the list is judged together
    ///   by `checkAuthoredActions` (with W) against the history's author state, deployables and
    ///   rubber patches at `T - 1 tick`, the author's controls of the history's input at `T` and
    ///   the world's movement constraint: each action is either rejected with its reason or
    ///   scheduled, with the basis the judgement applied (its own, or the server's launch basis
    ///   at T when its claimed basis lay beyond the tolerance for W), for the next tick() ...
    ///   A future T waits for its tick with W (the larger W when several lists arrive for one
    ///   T); at T, tick() judges its spawns' bases against W (stepWorld's blind_window_ticks).
    ///   No basis is ever refused. W never leaves the server: GameHost computes it from the
    ///   joiner's newest acked snapshot as of T (for a late T, the ack it held when it produced
    ///   T); 0 (the default, local play) is the 2 m / 20 m/s tolerance.
    void queueActions(std::uint64_t agent_id, std::vector<AgentAction> actions,
                      std::int64_t blind_window_ticks = 0);
```

`unbound/state/controls.hpp`:

```cpp
/// \brief Why an authored action was refused.
/// \detail `k_too_late`: it arrived too late to be applied (lateness at or past
///   `k_action_late_window_ticks`, or the history no longer covers it). `k_gate_closed`: the sim
///   would not perform this kind in the author's running state (or, applied late, a resource ran
///   out). `k_bad_projectile_id`: a spawn's projectile id is not the author's own or reuses an
///   already spent one. `k_no_body`: the author is not in the world. A spawn's launch basis is
///   never a reason: one too far from the server's is applied from the server's own basis
///   (physics/action_gate.hpp stepAuthored).
enum class ActionRejectReason : std::uint8_t {
    k_too_late,
    k_gate_closed,
    k_bad_projectile_id,
    k_no_body,
};
inline constexpr std::size_t k_action_reject_reason_count = 4;
```

PLAN-own-reconcile's `prejudged_agent` Doxygen in `world_state.hpp` says the agent's in-time spawns are "never refused as `k_implausible_origin` or `k_implausible_velocity` and never rerun for that reason". It becomes "never basis-judged or re-based: they keep their own basis".

### Blast radius

| Header | Target | rdeps (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `src/unbound/physics/action_gate.hpp`, `src/unbound/physics/world_state.hpp` | `//src/unbound/physics:sim` | 360 |
| `src/unbound/server/game_server.hpp` | `//src/unbound/server:game_server` | 112 |
| `unbound/state/controls.hpp` | `//unbound/state:controls` | 568 |
| `src/unbound/server/game_host.hpp` (private `Joiner` field only) | `//src/unbound/server:game_host` | 61 |

`controls.hpp` is included almost everywhere: its edit (two enum values, the count, the Doxygen) is a step of its own, the last. The physics headers (defaulted trailing parameters, new constants and functions, a new struct, Doxygen) are step 1 with their sources. Expected size: 11 files changed by the coder: `action_gate.hpp`, `action_gate.cpp`, `world_state.hpp`, `world_step.cpp`, `game_server.hpp`, `game_server.cpp`, `game_host.hpp`, `game_host.cpp`, `controls.hpp`, `authored_actions_test.cc` and `tick_start_launch_test.cc` (existing expectations), plus whichever physics test file PLAN-own-reconcile put its refusal expectations in (if not `authored_actions_test.cc`). Modules: physics, server, state. About 60-90 coder turns.

### Derived data

- Kernel identity hashes (`src/unbound/physics/kernel_identity_test.cc:69` `k_kernel_identity_hash = 0x8c43565b2cb25b1f`, `:587` `k_ski_lock_identity_hash = 0xee43f59fd28bb8c6`): unchanged, no re-pin. Both scenarios feed `PlayerInputState` intents only (`scriptedInput`, :351-380; `skiLockInput`, :755-757), so `stepWorld` takes the decide branch (`world_step.cpp:218-228`) and never calls `stepAuthored`, `judgeBasis` or `checkAuthoredActions`. The developer approved kernel changes for S1, but this scenario does not exercise the judge, so the test must pass with its constants untouched. If it fails, the diff has touched the decide path: fix the diff, do not re-pin. For the record, the repo's re-pin procedure (`kernel_identity_test.cc:17-23`) is this. Only a plan that intends a simulation behaviour change, or a serialization change, edits either constant, and names the change in its commit message. The failing test prints the computed value ("computed kernel identity hash: 0x...", :579-580; ski :823-824), which replaces the constant. `k_game_versions` (`unbound/common/game_version.hpp`) is left alone between releases.
- `projectile_identity_test.cc` and the other determinism tests use the decide path or `WorldInput` without blind windows. Unchanged.
- Snapshot format, `WorldState`, `WorldInput`, `AgentInput`, serialization: unchanged. A re-based shot only changes a projectile's values.
- Wire: the `k_actions` and `k_action_verdicts` layouts are unchanged. The verdict reason byte changes value: `k_bad_projectile_id` 4 -> 2, `k_no_body` 5 -> 3, and the decoder now refuses bytes >= 4 (`net/messages.cpp:1660` reads the count). Both ends run one build (the Hello version handshake refuses another game version; playtesters get fresh copies), and no client code reads the reason. `messages.*` is not edited, and `k_game_versions` is not edited (no release).
- Recordings: `GameHost::lastAppliedInput` (`game_host.cpp:1950-1953`) records the claimed basis, as today. The recorded worlds carry the true (possibly re-based) round, and replays never re-simulate (`session_feed.cpp:315-340`). No change.
- Pinned refusal tests, rewritten by the coder to the new contract at the same boundaries: `authored_actions_test.cc:953-957` (origin at tolerance passes, beyond it is now re-based), `:986-987`, `:1041-1045` (velocity), `:1088-1089` (placement); the `judge`/`judgeOne` helpers (:873-884) read `AuthoredJudgement::reason`; the direct callers at `:1028-1032` and `:2034-2038` read `.reason` (their expectations stay); `tick_start_launch_test.cc:675-685` ("at tolerance kept, +1 mm re-based"). PLAN-own-reconcile's marker tests: "refused only without the marker" becomes "re-based (performed, server origin) without the marker, kept with it", and "another agent's equally bad spawn is still refused" becomes "is re-based". Each keeps its boundary and asserts kept vs re-based instead of nullopt vs refused.
- Relation tests: none ties the 2 m tolerance to another constant (PLAN-correction-blending-a decouples it from `k_snap_mm`).

## Acceptance criteria

1. `actionOriginTolerance(W)` equals `min(2000 mm + 300 mm * clamp(W, 0, 40), 8000 mm)` for every int64 `W`: 2000 mm for `W <= 0`, 8000 mm for every `W >= 20`, non-decreasing.
2. `actionShooterVelocityTolerance(W)` is 20 m/s for every `W <= 0` and 50 m/s for every `W >= 1`.
3. `blindWindowTicks(a, nullopt) == 40`; `blindWindowTicks(a, k) == clamp(floor((a - k) / 10 ms), 0, 40)`; it is 0 for every `a <= k`, including `a` at the int64 extremes (no UB under UBSan/ASan if those run).
4. `stepAuthored` with `judge_basis` true: an in-time spawn of any kind whose origin offset and velocity offset lie within the tolerances for `W` keeps its exact basis in `output.actions`. One beyond either tolerance is performed with the server basis (origin and `shooter_velocity` of the server derivation, the action's `aim_target`, `yaw`, `pitch`). No basis ever produces a `RejectedAction`.
5. The same spawn 3 m off is kept at `W = 10` (tolerance 5 m) and re-based at `W = 0`. One 40 m/s off in velocity is kept at `W = 1` and re-based at `W = 0`.
6. `stepAuthored` with `judge_basis` false keeps every basis whatever `W` and the offset.
7. `k_bad_projectile_id` and every gate refuse exactly as before, re-based or not. A re-based spawn with spent ids is refused `k_bad_projectile_id`.
8. `checkAuthoredActions(..., W)` returns, per action, the reason as before (minus basis reasons) and the applied basis with `rebased` set exactly when the claimed basis lay beyond the tolerance for `W`.
9. `GameServer`, late path: a late fire whose claimed origin is 5 m off the server muzzle at its tick is answered `k_applied_late` (no `k_rejected`) for every `W`. Its round spawns on the next tick as of the action tick from the claimed origin when `W >= 10` and from the server's origin when `W = 0`.
10. `GameServer`, in-time path: a future-tick fire queued with `W` spawns at its tick from the claimed origin when within `actionOriginTolerance(W)`, else from the server muzzle; no verdict is produced for it either way.
11. `GameHost` passes `blindWindowTicks(action tick, ack)` with every `k_actions` message. `ack` is the joiner's newest acked snapshot at arrival for an action arriving before its tick, and the one it held right before producing the action's tick for a late action. A joiner that never acked gets the cap, and acks that arrive with or before a late copy do not shrink its `W`.
12. `stepWorld` without `blind_window_ticks` behaves exactly like `stepWorld` with every agent's W = 0; for a decide-path input the result is bit-identical to `main` (the kernel identity test passes unmodified).
13. `ActionRejectReason` has exactly `k_too_late, k_gate_closed, k_bad_projectile_id, k_no_body`; `k_action_reject_reason_count == 4`; `grep -rn "k_implausible_" src unbound tools tests` finds nothing.
14. `git diff main -- src/unbound/net src/unbound/sync unbound/common/game_version.hpp src/unbound/session src/unbound/client` touches no non-test file (a test there that asserted a basis refusal is rewritten as in Derived data); `WorldInput`, `AgentInput`, `WorldState` are unchanged.

## Test contract

- `actionOriginTolerance`, `actionShooterVelocityTolerance` (physics, e.g. `action_gate_test.cc`):
  - Classes: negative, 0, inside (1..19), at the cap point (20), above the cap point (21..40), above the window cap (41, int64 max), int64 min.
  - Assert relations, not tuning numbers: tolerance(0) == `k_action_origin_tolerance_mm`; tolerance(any negative) == tolerance(0); non-decreasing; tolerance(large) == `k_action_origin_slack_cap_mm`; tolerance(W) - tolerance(W-1) == `k_unpredicted_speed_mm_per_tick` while below the cap.
  - Velocity: (W <= 0) == `k_action_shooter_velocity_tolerance`; (W >= 1) == that + `k_unpredicted_velocity_slack`.
- `blindWindowTicks` (server, `game_server_test.cc` or `authored_agent_test.cc`):
  - nullopt gives `k_action_blind_window_cap_ticks`; equal ticks give 0; action before ack gives 0; 1, 5, 40 and 41 ticks apart give 1, 5, 40 and 40; a non-tick-multiple difference floors.
  - Overflow probes: int64-min and int64-max action ticks against a small ack, and a hostile ack.
- `stepAuthored` / `checkAuthoredActions` (physics, `authored_actions_test.cc`; build the claimed basis from the decided one and shift it, as the existing helpers do):
  - Per kind (fire; projectile arm throw; flag throw; placement; grapple cast): an origin offset at exactly `actionOriginTolerance(W)` is kept, and one at +1 mm is re-based. Use W = 0 and one W inside the slope, e.g. 10. Velocity likewise at `actionShooterVelocityTolerance(W)` and +1 mm/s, at W = 0 and W = 1.
  - Re-based: `output.actions`' basis equals the decided (server) basis in `origin` and `shooter_velocity`, and the claimed one in `aim_target`, `yaw`, `pitch`. `output.rejected` is empty, and the step's state equals the state of the same call with the basis kept.
  - `judge_basis = false`: kept at any W and any offset.
  - Ids: a re-based spawn with a foreign high half or a spent low half is still `k_bad_projectile_id`. Two in-time spawns where the second is re-based keep their order and ids.
  - `checkAuthoredActions`: `rebased` and `basis` per action, for a mixed list (kept fire, re-based throw, gate-closed second fire), with `reason` per action as before.
- `stepWorld` with `blind_window_ticks` (physics): authored agent at index 1 with a 3 m-off fire.
  - Span {0, 10}: kept (round at the claimed origin, `FireEvent` position equal to it).
  - Span {0, 0}, a span of length 1, and the empty span: re-based (`FireEvent` at the server origin).
  - The same agent named `prejudged_agent`: kept with any span.
  - A deciding agent's result is unaffected by its span entry.
  - Place the shooter in open air, so the launch clearance leaves the origin as is.
- `GameServer` (`src/unbound/server/authored_agent_test.cc`):
  - Late path: a fire tagged 3 ticks in the past with its origin 5 m off, `queueActions(id, {fire}, W)`, then `tick()`. For W = 0 and W = 15: the verdict is `k_applied_late`, never `k_rejected`. The spawned round's `spawn.origin` (or its FireEvent position) is the server origin at W = 0 and the claimed origin at W = 15.
  - In-time path: the same with a future tick: no verdict, the round from the claimed origin (W = 15) or the server's (W = 0).
  - Two lists for one future tick with W = 0 and W = 15: the larger W applies.
  - A dropped queue (resetAgent / removeAgent) still rejects `k_no_body` as before.
- Smoke (`src/unbound/server/game_host_test.cc`, the existing `LoopbackLink` joiner helpers, `encodeActions` / `encodeSnapshotAck`): a joiner in open air fires with a claimed origin 5 m off its server muzzle.
  - It never acks: the host's world gets the round at the claimed origin (W = cap, tolerance 8 m).
  - It acks every snapshot and tags the action 1-2 ticks after its newest acked tick: the round leaves from the server muzzle.
  - Late copy after a loss burst: the joiner acks a snapshot at tick A, then sends nothing while the host ticks to A + 15. It then sends an ack of the newest snapshot and, after it in the same poll, the fire tagged A + 12. Then `W` is 12 (tolerance 5.6 m, so 5 m off is kept), not 0 from the newer ack. The round's FireEvent is at the claimed origin.
  - None of these cases produces a `k_rejected` verdict.
- Must not be tested: the values 2 m, 20 m/s, 300 mm, 8 m, 30 m/s and 40 themselves (test the relations above through the named constants); the private `QueuedActions` struct, `authoredInput`'s out-parameter and the `Joiner::acked_at_produced` deque (test it through `GameHost` only); how `rebasedBasis` is named; the light/medium/heavy knock numbers in Design (they are planning arithmetic, not a contract).

## Playtest steps

- P-NET-72 Return fire right after a knock, joiner's screen. One machine: `sudo tc qdisc add dev lo root netem delay 75ms` (150 ms round trip; remove afterwards with `sudo tc qdisc del dev lo root`). Run `./play --host` on `drop`, then a second `./play --connect 127.0.0.1`. The joiner takes the light suit with a disc launcher; the host takes a disc launcher M. Stand 15-20 m apart in the open. The host fires discs at the joiner's feet; every time the joiner is knocked, it fires one disc back at the host within a quarter second. Do this ten times, then repeat as a medium suit.
  - Correct: every disc that leaves the joiner's gun keeps flying until it hits something or flies off. The ammo count never goes back up. Some discs fired right after a hard knock (mostly light suit) jump sideways once, by up to a few metres, about a quarter second after they left, and fly on.
  - Wrong: a disc vanishes in mid-air and the ammo count goes back up.
  - Over-corrected: own discs jump sideways while the joiner is running, jetting or standing without being knocked.
  - Then repeat the light-suit round with loss: `sudo tc qdisc change dev lo root netem delay 75ms loss 10%`. Correct and Wrong are as above; the sideways jumps are no more frequent than without loss.
- P-NET-73 Return fire right after a knock, host's screen. Same setup and actions as P-NET-72; watch the joiner from the host.
  - Correct: each return disc appears at the joiner's drawn gun or up to a few metres back along the path it was just knocked along, never more than about 8 m from its body, and none of them is missing.
  - Wrong: no disc comes back from the joiner for about a quarter second after each knock, while the joiner saw itself firing.
  - Over-corrected: the joiner's discs start far from its body (more than about 8 m) or from places it never was.
- Supersedes no existing step.

## Sequencing

Starts after PLAN-own-reconcile is merged (it adds `judge_basis` and `prejudged_agent`, which this plan extends) and after PLAN-correction-blending-a's `action_gate.hpp` doc line is merged.

1. Physics, one commit: in `action_gate.hpp`, the constants, `actionOriginTolerance`, `actionShooterVelocityTolerance`, `AuthoredJudgement`, and the `stepAuthored` / `checkAuthoredActions` signatures and Doxygen; in `action_gate.cpp`, `rebasedBasis` replaces `judgeBasis`, with the re-base in the loop and the new `checkAuthoredActions`; `world_state.hpp` (`<span>`, the parameter, the Doxygen including PLAN-own-reconcile's paragraph); `world_step.cpp` (forward entry i). The one call site `game_server.cpp:899-916` is adapted in the same commit to read `.reason` and store `.basis`, so the tree builds. Rewrite the pinned expectations in `authored_actions_test.cc` and `tick_start_launch_test.cc`, adapt the `checkAuthoredActions` callers at `authored_actions_test.cc:1028-1032` and `:2034-2038` to `.reason`, and rewrite PLAN-own-reconcile's refusal expectations (Derived data); after this step `grep -rn "k_implausible_" src unbound tools tests` finds only `controls.hpp`. Build `//...`; test `//src/unbound/physics/...` (the kernel identity test must pass untouched) and `//src/unbound/server/...`.
2. Server, one commit: `game_server.hpp` (`blindWindowTicks`, `queueActions` parameter and Doxygen, private `QueuedActions`, `authoredInput` out-parameter) and `game_server.cpp` (the queue, the max rule, `tick()` passing the blind windows).
3. Host, one commit: `game_host.hpp` (`Joiner::acked_at_produced`, 61 rdeps) and `game_host.cpp` (record in `tick()`, clear on Hello and map change, the `k_actions` case computes `W`).
4. State, one commit of its own (568 rdeps): `controls.hpp` drops `k_implausible_origin` / `k_implausible_velocity`, count 4, Doxygen. After step 1 nothing references them, so this commit only touches `controls.hpp`. Build `//...`, then `tools/run_tests.sh`.

Steps run in order. Not parallel with any plan editing `action_gate.*`, `world_state.hpp` / `world_step.cpp`'s agent loop or `stepWorld`'s signature, `GameServer::queueActions` / `authoredInput` / `tick`, or `GameHost`'s `Joiner` struct, `k_actions` case or `tick()` start. PLAN-net-adaptive-resend-a and -b are already on `main`; PLAN-net-adaptive-resend-c does not edit `game_host.*`. Parallel-safe with plans confined to client, session, render, audio or net.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here. The knock speeds are table arithmetic (impulse over mass), not a simulated manoeuvre. Derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist (P-NET-72/73: PLAYTEST.md stops below them, the uncommitted sibling plans use up to P-NET-67 and PLAN-remote-catch-up-a takes P-NET-68/69; 70/71 are left for its -b part; the orchestrator renumbers on a clash); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`: W is an explicit argument; fixed-point state; affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
