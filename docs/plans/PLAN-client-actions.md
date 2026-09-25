# PLAN-client-actions: client-authored actions, a lean ego state, one reliable channel

Status: ready
High pair: yes (cross-cutting netcode + sim refactor; the authored ≡ decided equivalence is subtle)
Backlog source: docs/backlog/NEXT--2--revisit-event-handling.md
Concept sources: csvs/unbound - netcode.csv rows "hit-dection | based on uncertainties; preliminary by client but ground-truth is the server's state", "(user) | local filter gets updated continuously with local input and as often as possible by server data", "movement | no instantanious movement (warping) possible due to approach"; docs/GUIDELINES.md Architecture "netcode: deterministic re-play, optimal zero-ping feel through user-authorative shot placement and local forward simulation"; docs/backlog/NEXT-AFTER--investigate-architectural-debt.md "events are client side dominated, server side acknowledged (most)".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The backlog draft, quoted in full:

> - shots shall be user-authorative (user states when and where the shot started, so the trajectory on server shall be pixel perfect the one from the user)
> - some more things could be events (weapon switch, dash) => those are also user-authoritive, they happen when the user has them locally => this should make the state leaner again.
> - when planning this, iterate the ego state data struct with the user and see if he detects some more design smells that crept into the current state
> - also iterate what datums are events, which ones need to be acknowledged etc. -> this planning session will be interactive.

## Precondition: runs after the architecture refactor

This plan was written on 2026-09-25 against a working tree in which another agent was still in the middle of an architecture refactor (it moves weapon/projectile catalogue types to the top-level `unbound/common/weapon/`). That refactor renames things; it changes **no** netcode or event logic. Names in this plan are those of that working tree: `weapon::WeaponType`, `weapon::ProjectileType` (was `ProjectileKind`), `weapon::PayloadType` (was `GrenadePayload`), `weapon::describe(...)` (was `weaponSpec`), `meleeOf`, `magazineRounds`. **Step 0 of Sequencing** re-reads `docs/MAP.md` and the headers named under "Current state", and maps every name in this plan onto what landed. The logic of this plan does not change with those names. If a header named here no longer exists, use the header that now holds the same declaration, and write the mapping into the first commit message.

## Goal

A player's shots, throws, weapon switches, dashes, jumps, melee swings and reloads become **facts the client authors**: stamped with their tick and, where they spawn something, with the exact geometry the client saw. The server applies them at that tick, never loses one to a late datagram, and spawns a shot from the client's own muzzle and aim, so the trajectory the server simulates is the one the player saw leave the barrel. At the same time `PlayerState` loses its per-tick outputs, its debug block and its presentation countdowns and is regrouped by role, and the two parallel reliable mechanisms become one. That gives TARGET's "optimal zero-ping feel" a sound base: movement stays server-authoritative with snapshot correction, and discrete actions stop depending on the server re-deriving them from a copy of the shooter that may be mispredicted.

## Scope

In:
- **Phase 1, ego state shape (behaviour-neutral except the wire):** the per-tick outputs leave `PlayerState` (`AgentStepOutput`); `PlayerDebugInfo` becomes a `stepWorld` side channel; `PlayerState::timestamp` is deleted (the world tick is the one clock); every field is regrouped into role sub-structs (`AgentLoadout`, `AgentBody`, `AgentVitals`, `AgentSlots`, `AgentArm`, `AgentGrapple`, `AgentMelee`, `AgentLook`); the countdowns `dash_flash_ticks` and `slot_switch_ticks` become the tick stamps `last_dash_at` and `slot_switched_at`; `grenades_ready` / `grenade_reload_remaining_ns` become `arm.items_ready` / `arm.refill_remaining_ns`; the literal `energy = 1000` / `armor = 500` member defaults go; the weapons and grenade spec leave the per-tick snapshot and travel in a reliable `k_agent_loadouts` message plus the Welcome.
- **Phase 2, client-authored actions:** `PlayerInputState` splits into `PlayerControls` (continuous, on the wire) and `PlayerIntents` (edges/levels, local only). The mapper's weapon select becomes an edge (`select_slot`). The sim either **decides** actions from intents (host ego, bots, single player, the client's first prediction) or **applies** a list of authored `AgentAction`s (a joiner's agent on the server, the client's own reconcile replay), with authored ≡ decided by construction. Every spawn (shot, throw, placement, flag throw, grapple cast) goes through a recorded `LaunchBasis`. The server checks authored actions for plausibility, applies in-time ones at their tick, applies late ones inside a 20-tick window with back-dating (and a catch-up for spawned rounds), and rejects the rest. Verdicts go only to the author, and only for late-applied or rejected actions. The client's replay uses its recorded actions and verdicts, never re-deciding. The `ego_slot_override` / `m_pending_slot_grant` / fallback-`desired_slot` workarounds are deleted.
- **Phase 3, one reliable mechanism:** fire/explosion/despawn events move onto `ReliableStream` as a batched `k_game_events` message. `net/reliable_events` (`ReliableEventSender`/`Receiver`, `k_events`, `k_event_ack`) is deleted. Actions go up the same stream (resend every tick), and verdicts and loadouts come down it.

Out (non-goals; the coder must not add them):
- Lag compensation (rewinding *other* agents for hit tests). Hits stay judged against the server's world at the tick they happen, as `hit-dection` in the netcode CSV says. Follow-up.
- Re-simulating the author's own body for a late dash/jump. A late impulse is gated at its authored tick and applied at the next produced tick (developer decision 2026-09-25).
- Anti-cheat beyond the plausibility checks named here (no rate-limit tracking, no signed input).
- The simulated-ping local path's missing event channel (ISSUES "Simulated-ping local mode lacks the reliable event channel") stays open; this plan only makes that path carry controls and actions.
- Sub-tick fire offsets, steering the lead by the late counter, animation controllers, UDP fragmentation (all stay in ISSUES).
- Renaming any message, struct or function not named in this plan.

## Current state

Read these before starting (paths as of 2026-09-25):
- `src/unbound/physics/state.hpp`: `PlayerState` (flat, about 60 fields incl. seven per-tick outputs `fire_requested_this_tick`, `fired_weapon`, `throw_requested_this_tick`, `grapple_requested_this_tick`, `melee_requested_this_tick`, `impact_hitpoints_this_tick`, `attach_refused`; `PlayerDebugInfo debug`; `timestamp` slaved to the world tick in `world_step.cpp`), `PlayerInputState` (flat: move/jet/ski/attach levels, `jump_pressed`/`dash_pressed`/`fire_pressed`/`melee_pressed`/`reload_pressed` edges, `fire_held`/`throw_held` levels, `desired_slot` level, `aim_target`, `view_yaw`/`view_pitch`).
- `src/unbound/physics/physics_world.{hpp,cpp}`: `step<Suit>()` (one function, about lines 624–1872), which decides every action: dash (`dash_triggered`, ~789), jump (`jump_rising_edge`, ~906), slot switch (~1528), melee commit (~1545), magazines (`stepMagazine`, ~1600), fire (`fire_requested`, ~1624), arm (`stepArm`, ~1687), grapple cut/launch (~1714). `stepArm`/`ArmTick`, `stepMagazine`, `heldInput`.
- `src/unbound/physics/world_step.cpp`: `stepWorld`; per-agent step loop (~150), the melee event, the fire spawn loop (ids `(agent_id << 32) | projectiles_spawned`, one `FireEvent` per pellet), the arm loop (flag throw `launchFlag`, placements `deployPlacement`/`placedDeployable`, thrown projectiles `spawnThrownProjectile`), the grapple cast loop (`grappleMuzzlePoint`, `grappleCast`).
- `src/unbound/physics/projectile.hpp`: `spawnFiredProjectile`/`spawnThrownProjectile` (muzzle from `muzzlePoint`, direction `normalize(aim_target - spawn)` with the `k_degenerate_aim_from_spawn_mm` fallback, the shooter's velocity added, pellets rotated by `k_shotgun_pattern[pellet_index]`, so every pellet is deterministic from one base direction).
- `src/unbound/physics/flag_step.hpp` (`launchFlag` reads `input.aim_target`), `deployable_step.hpp` (`deployPlacement`/`placedDeployable` read `input.aim_target`, `input.view_yaw`), `weapon_pose.hpp` (`slotSwitchProgress` reads `slot_switch_ticks`; `weaponPartPoses`), `arm_pose.hpp` (reads `previous_slot`/`slot_switch_ticks`), `jet_ground_effect.hpp` (`k_dash_flash_ticks`), `events.hpp` (`WorldStepEvents`, `FireEvent` etc.).
- `src/unbound/sync/serialization.hpp`: `k_snapshot_format_version` (38 on 2026-09-25), `SnapshotSections`, `serializeWorldState`, `serializePlayerInputs`. `sync/state_history.hpp`: `StateHistory::at(tick)`.
- `src/unbound/net/messages.hpp` (`MessageType` 1–35, `encodeInputs`), `net/reliable_events.hpp` (`NetGameEvent`, `toNetEvents`, `ReliableEventSender`/`Receiver`, `encodeEvents`, `decodeDeliveredEvents`, `encodeEventAck`), `net/reliable_stream.hpp` (`ReliableStream`, `ReliableStreamConfig{resend_interval_ticks = 20}`, one datagram per payload).
- `src/unbound/server/game_server.{hpp,cpp}`: `queueInput` (tick-tagged; an input for an already-produced tick is dropped and counted in `lateInputsDropped`), `setInput`, `tick()` (coasts on the last input; `fallback_input.desired_slot = agent.current_slot`; `m_pending_slot_grant` from `setAgentWeapons`), `m_history` (recorded, never read; ISSUES "GameServer retains an unread StateHistory").
- `src/unbound/server/game_host.{hpp,cpp}`: `Joiner` (`event_sender`, `reliable`), `k_inputs` handling (~463), event send on the snapshot cadence (~780–810).
- `src/unbound/client/game_client.{hpp,cpp}`: `predict` (stamps the input with the tick it produces, logs it), `applySnapshot` (adopt, drop log ≤ snapshot tick, replay the rest; lean keeps own projectiles), `buildInput` (remotes get a no-key input with `desired_slot = current_slot`). `client/remote_projectile_reconstructor.hpp`, `client/remote_explosion_feed.hpp` consume `NetGameEvent`.
- `src/unbound/input/keymap.{hpp,cpp}`: `KeyMapper`, `EgoContext` (`current_slot`, `weapons`), `desired_slot` defaults to `ego.current_slot` (keymap.cpp ~113).
- `src/unbound/app/session.cpp`: local path (`k_simulated_ping_ms = 60`, `LinkConditions` latency only, ~880–1260; `ego_slot_override`), client thread (lead `ceil(rtt/2) + k_lead_margin_ticks (2)`, capped at `k_lead_cap_ticks = 20`, ~1872–2250; `k_events` handling ~2255; input send ~2474; correction smoother `k_snap_mm = 2000.0` ~181). `k_history_capacity = 256` for every `GameServer`/`GameHost`. `tests/stress/stress_client.cpp`, `tools/scene_viewer/scene_runner.cpp` build inputs.
- STATUS.md "Netcode" (line ~2094); ISSUES.md "Netcode polish": "Netcode simplification pass" (the two reliable mechanisms; closed by Phase 3), "`GameServer` retains an unread `StateHistory`" (Phase 2 gives it a consumer), "Sub-tick fire offsets" (stays open), "Simulated-ping local mode lacks the reliable event channel" (stays open).

## Design

### Vocabulary (used in code names and docs)

- **Controls**: continuous per-tick commands (`PlayerControls`). On the wire every tick, applied at their tagged tick, coasted when missing. Movement stays server-authoritative.
- **Intents**: what the local keys asked for this tick (`PlayerIntents`: edges, the held levels, `select_slot`, `aim_target`). Never on the wire.
- **Actions**: discrete effects the sim *performed* (`AgentAction`), stamped with the tick they happened and, for spawns, the `LaunchBasis` they spawned from. Produced by the decide path, sent by the author, applied by the server and by the author's replay.
- **Verdict**: the server's answer to an authored action that was **not** applied exactly at its tick (`k_applied_late` with the tick it was applied at, or `k_rejected` with a reason). In-time applications get no verdict.

### Threads and ownership

Unchanged. The sim runs on the physics/net thread of each role; `GameClient`, `GameServer` and `GameHost` are owned by that thread. Nothing here crosses into render except the presentation reads of `PlayerState` (now by sub-struct) and the debug side channel, which is published through `SessionView` like the world.

### Phase 1: ego state shape

**1a. Step outputs leave the state.** `step<Suit>()` returns `AgentStep { PlayerState state; AgentStepOutput output; }`. `AgentStepOutput` holds what the seven transients held: `fire_requested`, `fired_weapon`, `throw_released` (was `throw_requested_this_tick`), `grapple_launched`, `melee_committed`, `impact_hitpoints`, `attach_refused`. `stepWorld` keeps a local `std::vector<AgentStepOutput>` parallel to `next.agents` for its spawn loops. `attach_refused` leaves the sim as `WorldStepEvents::attach_refused` (agent ids). The HUD's refusal cue (`render/hud_overlays_3d.cpp`, `hud_overlay_tuning.hpp`) reads the ego's entry through `SessionView` (the local path: from `GameServer::events()`; the client: from `GameClient`'s last predicted tick, see 2f).

**1b. Debug side channel.** `PlayerDebugInfo` stays as a type (move it to `physics/player_debug.hpp`, `:types`, data leaf). `PlayerState::debug` is deleted. `stepWorld` gets a trailing optional `std::vector<AgentDebugSample>* debug_out` (`AgentDebugSample { std::uint64_t agent_id; PlayerDebugInfo info; }`), filled in agent order when non-null. The session threads pass it on the paths that already publish debug overlays and put it in `SessionView::agent_debug`. `FrameScene` carries it, and `render/entity_effects.cpp`, `hud_overlays_3d.cpp` and `renderer.cpp` look an agent up by id. Replay, prediction replay and the server pass `nullptr`.

**1c. One clock.** `PlayerState::timestamp` is deleted. Every reader takes the world tick instead: functions that read `state.timestamp` as "now" gain a `TickPoint now` parameter (render `hurt_ring`, `shield_flash`, `overcharge_visual`, `shield_regen`, `hud`, `renderer*`, `ui/projectile_tracer`, `physics/weapon_pose.hpp`, `physics/projectile.cpp`, `physics/physics_world.cpp`, `client/game_client.cpp`, `server/game_server.cpp`, `app/tutorial_boss.hpp`, `input/keymap.cpp`). `step()` reads the produced tick from a new parameter `TickPoint now` (the tick it produces, `prev_world.tick + 1 tick`), which `stepWorld` passes.

**1d. Role sub-structs** (all in `physics/state.hpp`, data only; one Doxygen `\brief` per struct, one line per field where the name does not already say it). Field-by-field allocation. Every current field goes exactly where listed; the names on the right are the new member names:

| Sub-struct (member) | Fields |
|---|---|
| top level | `agent_id`, `team_id`, `suit_type`, `projectiles_spawned` |
| `AgentLoadout loadout` | `weapons` (array, `k_inventory_slot_count`), `grenade` (`GrenadeSpec`) |
| `AgentBody body` | `position`, `prev_position`, `velocity`, `grounded`, `structure_supported`, `wall_supported`, `attach_normal`, `edge_hold_drain_millis`, `jet_drain_millis`, `jetting`, `skiing`, `jump_cooldown_remaining`, `last_dash_at` (new, replaces `dash_flash_ticks`) |
| `AgentVitals vitals` | `energy`, `armor`, `shield`, `last_damage`, `last_damage_yaw`, `last_shield_block`, `overcharge_remaining_ns`, `spawn_hold_remaining_ns` |
| `AgentSlots slots` | `current` (was `current_slot`), `previous` (was `previous_slot`), `switched_at` (new, replaces `slot_switch_ticks`), `cooldown_remaining` (was `slot_cooldown_remaining`), `magazine_rounds`, `magazine_reload_remaining` |
| `AgentArm arm` | `item` (was `arm_item`), `stowed_item` (was `stowed_arm_item`), `charge_ns` (was `arm_charge_ns`), `cooldown_remaining` (was `arm_cooldown_remaining`), `items_ready` (was `grenades_ready`), `refill_remaining_ns` (was `grenade_reload_remaining_ns`) |
| `AgentGrapple grapple` | `target`, `target_id`, `rest_length_mm`, `anchor`, `remaining_ns`, `bends`, `bend_count`, `miss`, `cast_origin` (all were `grapple_<name>`) |
| `AgentMelee melee` | `swing_remaining_ns`, `cooldown_remaining`, `swing_yaw`, `swing_pitch` (were `melee_<name>`) |
| `AgentLook look` | `view_yaw`, `view_pitch` |

`suit_type` stays at top level and stays in every snapshot. A remote body whose loadout message has not arrived yet must still have the right capsule. This deliberately refines the developer's "loadout out of the snapshot": weapons and grenade leave, the suit stays. `energy`/`armor` get no member default (value-initialised to 0). Only the spawn factories set them (`GameServer::resetAgent`, `app/session.hpp`'s `makeSpawnState`/`makeSpawnStateOnSurface`, test builders in `testing/net_test_util.hpp`), from the suit's own maxima, as they already do. After Phase 1, every field of `PlayerState` rides the wire (loadout only under `k_loadouts`), so the per-field "Authoritative, rides the wire" prose is deleted, and `PlayerState`'s own `\detail` says it once.

**1e. Stamps instead of countdowns.** `body.last_dash_at: std::optional<TickPoint>` is set to the dash's tick (Phase 2: the action's authored tick) when a dash impulse is applied, and never decremented. `slots.switched_at: std::optional<TickPoint>` is set to the switch tick when `slots.current` changes (Phase 2: the authored tick). `slots.previous` keeps its meaning. Presentation derives ages:
- `slotSwitchProgress(PlayerState const&, TickPoint now)` (physics/weapon_pose.hpp) = `clamp((now - switched_at) / (k_slot_switch_ticks * tick), 0, 1)`, 1 when `switched_at` is empty.
- `dashFlashActive(PlayerState const&, TickPoint now)` (physics/jet_ground_effect.hpp) = `last_dash_at && now - *last_dash_at < k_dash_flash_ticks * tick`.
Every former reader of the two countdowns reads these (`weapon_pose.hpp`, `arm_pose.hpp`, `render/entity_effects.cpp`, `app/tutorial_director.cpp`). A spawn leaves both stamps empty.

**1f. Loadout off the snapshot.** `SnapshotSections` gains `k_loadouts = 0b1000`. `k_full` keeps its value (`0b0111`, no loadouts). `serializeWorldState` writes each agent's `AgentLoadout` only when `k_loadouts` is set. A decoded world without the bit leaves every `loadout` value-initialised (all `k_none`, default grenade). Senders:
- `encodeWelcome` serializes with `k_full | k_loadouts`.
- `GameServer` records every loadout change (`addAgent`, `resetAgent`, `setAgentWeapons`, and any other writer of `loadout`) into `loadoutChanges()` (rebuilt every `tick()`, plus changes made between ticks, which are flushed into the next `tick()`'s list).
- `GameHost::tick()` broadcasts them to every joiner through its `ReliableStream` as one `k_agent_loadouts` message (rows `{agent_id, AgentLoadout}`, at most 255 per message).
- On connect/Welcome the host needs nothing else (the Welcome carries all loadouts).

Receiver: `GameClient::setAgentLoadout(agent_id, loadout)` stores it in a per-id table and writes it into the matching agent now. `applySnapshot` writes the table's loadout into every agent it adopts, for both full and lean snapshots, since neither carries loadouts. An agent with no table entry keeps the value-initialised loadout. `GameClient` forgets a table entry when an agent id is absent from a full snapshot.

**Wire:** Phase 1 bumps `k_snapshot_format_version` by one in the first step that changes the layout (1d/1e/1f), not per step. The version-history `\detail` gets one sentence. New `MessageType`: `k_agent_loadouts` = the next free value (36 on 2026-09-25).

### Phase 2: client-authored actions

**2a. Input split** (`physics/agent_input.hpp`, `:types`, data leaf; `state.hpp` includes it):
- `PlayerControls { TickPoint tick; move_left, move_right, move_forward, move_back, jet_held; std::int8_t thrust_z; ski_held, attach_held; std::uint16_t view_yaw; std::int16_t view_pitch; }` (`tick` was `PlayerInputState::timestamp`).
- `PlayerIntents { jump_pressed, dash_pressed, fire_held, fire_pressed, melee_pressed, reload_pressed, throw_held; std::optional<std::uint8_t> select_slot; Vec3Point<ExactLength> aim_target; }`.
- `PlayerInputState { PlayerControls controls; PlayerIntents intents; }` is what `KeyMapper`, the tutorial boss/director, the scene runner and the stress client produce.
- `desired_slot` (a level) becomes `select_slot`, an **edge**: set only on the tick a slot key or cycle key resolves, empty otherwise. `KeyMapper` resolves cycles against `EgoContext::current_slot` as today (keymap.cpp ~113–146) but emits nothing when no slot key fired. `step()` switches when `select_slot` names an occupied slot other than the current one.
- Consequences, all deleted in 2g: `GameServer::m_pending_slot_grant` and its override in `tick()`, `fallback_input.desired_slot = agent.current_slot` (server and `GameClient::buildInput`), `ego_slot_override` and `TutorialDirectorInterface::takeFreshEgoSlot()` (session.cpp, tutorial). A server-side loadout grant now just writes `slots.current`; no client input can undo it, because no input carries a slot level any more.

**2b. Actions** (`physics/agent_action.hpp`, `:types`, data leaf):
```cpp
enum class ActionKind : std::uint8_t {
    k_slot_switch, k_reload, k_fire, k_melee_swing, k_arm_commit, k_arm_release,
    k_arm_throw, k_grapple_cast, k_grapple_cut, k_dash, k_jump,
};
inline constexpr std::size_t k_action_kind_count = 11;
struct LaunchBasis {
    Vec3Point<ExactLength> origin;          // muzzle / throw origin / placement centre / grapple muzzle
    Vec3Point<ExactLength> aim_target;
    Vec3<ExactSpeed> shooter_velocity;      // the author's velocity at spawn (inherited by the round)
    std::uint16_t yaw = 0;                  // the author's view at spawn (placement yaw, melee wedge)
    std::int16_t pitch = 0;
};
struct AgentAction {
    ActionKind kind = ActionKind::k_fire;
    TickPoint tick;                          // the tick the author performed it
    std::uint64_t seq = 0;                   // author-minted, 0 = sim-decided (never authored)
    std::uint8_t slot = 0;                   // k_slot_switch target, k_reload / k_fire slot
    std::uint64_t first_projectile_id = 0;   // k_fire, k_arm_throw (projectile outcome)
    LaunchBasis basis;                       // k_fire, k_arm_throw, k_grapple_cast, k_melee_swing
    std::array<std::int8_t, 3> thrust{};     // k_dash, k_jump: (move_x, move_f, thrust_z), each in {-1,0,1}
};
enum class ActionRejectReason : std::uint8_t {
    k_too_late, k_gate_closed, k_implausible_origin, k_implausible_velocity,
    k_bad_projectile_id, k_no_body,
};
enum class VerdictKind : std::uint8_t { k_applied_late, k_rejected };
struct ActionVerdict {
    std::uint64_t seq = 0;
    VerdictKind kind = VerdictKind::k_rejected;
    TickPoint applied_at;                    // k_applied_late only
    ActionRejectReason reason = ActionRejectReason::k_gate_closed;  // k_rejected only
};
struct AgentInput {
    PlayerControls controls;
    std::variant<PlayerIntents, std::vector<AgentAction>> decisions;  // default: PlayerIntents{}
};
inline constexpr int k_action_late_window_ticks = 20;
inline constexpr std::size_t k_max_actions_per_message = 16;
```
Each kind, when it is produced and what fills it:

| Kind | Decide path produces it when | Payload |
|---|---|---|
| `k_slot_switch` | `slots.current` changes this tick | `slot` = new slot |
| `k_reload` | a manual reload starts (`stepMagazine`'s `manual_partial`) | `slot` |
| `k_fire` | `fire_requested` (one action per volley, not per pellet) | `slot`, `basis`, `first_projectile_id` |
| `k_melee_swing` | `melee_commits` | `basis.yaw`/`pitch` (the wedge), `basis.origin` = author position |
| `k_arm_commit` | `stepArm` commits a charge | none |
| `k_arm_release` | `stepArm` returns `launch` for a throw item | none |
| `k_arm_throw` | `throw_released` (the swing reaches release): thrown projectile, placement or flag throw | `basis` (placement: `origin` = centre, `yaw`), `first_projectile_id` (projectile only) |
| `k_grapple_cast` | `grapple_launched` | `basis` (`origin` = `grappleMuzzlePoint`) |
| `k_grapple_cut` | `grapple_cut` | none |
| `k_dash` | `dash_triggered` | `thrust` |
| `k_jump` | `jump_rising_edge` fires | `thrust` |

Order within one tick is the order above (the order `step()` evaluates them). An authored list is applied in its given order, which is the author's decide order.

**2c. Decide vs apply in the sim.** `step<Suit>(prev, AgentInput const& input, now, …)` and `stepWorld(prev, WorldInput{std::vector<AgentInput>}, …)`.
- **Decide** (`decisions` holds `PlayerIntents`): today's logic, unchanged in effect. Every action it performs is appended to `AgentStepOutput::actions` with `seq = 0`. `stepWorld` then computes the `LaunchBasis` of each spawning action from the post-step state and the intents (the exact derivations in today's `spawnFiredProjectile`/`spawnThrownProjectile`/`deployPlacement`/`launchFlag`/grapple loop), stores it in the action, and **spawns from the stored basis**. `first_projectile_id` = `(agent_id << 32) | projectiles_spawned` before the spawn. The completed actions go to `WorldStepEvents::actions` (`AgentActionRecord { std::uint64_t agent_id; AgentAction action; }`).
- **Apply** (`decisions` holds a vector): intents are absent. For each authored action with `action.tick == now` (**in time**): gate it with the same predicate the decide path uses (below). Passing → perform it exactly as the decide path would have, taking every value the decide path would have derived from intents (slot, thrust, yaw/pitch, basis, projectile id) from the action. Failing → skip it and emit `WorldStepEvents::rejected_actions` (`RejectedAction { agent_id, seq, reason }`). Spawns use the action's basis and projectile ids (after the plausibility check, 2d). For each action with `action.tick < now` (**late**, only ever passed by `GameServer` after its own history check or by `GameClient` replaying a `k_applied_late` verdict): skip the situational gate and apply **back-dated** by `lag = now - action.tick` (2e). An action with `action.tick > now` is a precondition violation.
- **Implementation rule:** the gate conditions in `step()` are extracted into named predicates in `physics/action_gate.hpp` (`:sim`), and **both** paths call them, so decide and apply cannot drift. Each predicate takes the pre-step state (`prev`) plus what the decide path already computed earlier in the same tick (e.g. the decayed cooldown, whether a melee swing locks weapons). The apply path computes those intermediate values in the same order.
- `projectiles_spawned` after an authored spawn = `low32(first_projectile_id) + rounds spawned`.

**2d. Plausibility.** For a spawning action, the origin is compared with the one the server would have used. The server computes it from its own post-step state of the author at the action's tick (`muzzlePoint`, `throwOrigin`, `deployPlacement` centre or `grappleMuzzlePoint`, with the action's `basis.aim_target` and `basis.yaw`), exactly as the decide path computes a basis.
- Reject `k_implausible_origin` when `|origin − server origin| > k_action_origin_tolerance_mm` (2000 mm).
- Reject `k_implausible_velocity` when `|shooter_velocity − server author velocity| > k_action_shooter_velocity_tolerance` (20 m/s).
- For `k_fire`/`k_arm_throw` with a projectile outcome, reject `k_bad_projectile_id` unless `first_projectile_id >> 32 == agent_id` and `low32(first_projectile_id) >= projectiles_spawned` (the running value).
- Every kind: `k_gate_closed` when its gate predicate fails; `k_no_body` (GameServer only) when the author is not in the world.
- One tick's actions are always judged **together, in list order, against the running state**. A switch followed by a fire in the same tick judges the fire against the new slot. In time, `stepWorld` does this inline. For a late tick, `GameServer` calls `checkAuthoredActions` (`physics/action_gate.hpp`, pure). It runs the author's own `step()` in apply mode from the history state before that tick, with that tick's history controls and the whole list, and applies the plausibility checks to the result. Actions of one tick always arrive together, because the client sends one `k_actions` message per predicted tick.

**2e. Late application** (`GameServer::queueActions`, then `stepWorld`'s apply path):
- On arrival, an action whose tick T the server already produced (`T <= state().tick`) is late, with **lateness** `L = state().tick − T` (in ticks, `L >= 0`).
- If `L >= k_action_late_window_ticks` (20) or `m_history` lacks the entries at `T − 1 tick` and `T` → verdict `k_rejected`/`k_too_late`.
- Otherwise the **situational** gate and plausibility are judged by `checkAuthoredActions`, over the whole list of that tick, against the history's author state at `T − 1 tick` and the history's controls for T. A failing action → `k_rejected` with that reason. A passing one → queued for the next produced tick N = `state().tick + 1 tick`, with verdict `k_applied_late` and `applied_at = N`. So `lag = N − T = L + 1` lies in `[1, k_action_late_window_ticks]`.

In `stepWorld` at N (`lag = N - action.tick`):
- **Resources are re-checked at N:** magazine rounds, `arm.items_ready`, energy for a dash or a melee energy cost. If short → `rejected_actions` with `k_gate_closed`. `GameServer` turns it into a verdict that replaces the earlier `k_applied_late`: both go out, and the client applies them in order.
- **Timers are back-dated:** each cooldown/timer the action sets is set to `max(0, full − lag)`. That covers `slots.cooldown_remaining`, magazine reload, `melee.swing_remaining_ns`/`cooldown_remaining`, `arm.cooldown_remaining`, `body.jump_cooldown_remaining`, and `vitals.overcharge_remaining_ns` from a dash. `arm.charge_ns` after a late commit = `lag`. Stamps (`switched_at`, `last_dash_at`) = `action.tick`.
- **Impulses are not back-dated:** the dash and jump impulses are applied at N from `action.thrust` and the author's `look` at N.
- **Spawns** (fire/throw projectile) are created from the basis as at `action.tick`, then advanced `lag` times with `stepProjectile` against this tick's solids before this tick's own projectile step. Agent hits during the catch-up are not judged; the round meets agents only from this tick's collision pass on. The `FireEvent` carries `tick = action.tick` and the basis-derived position/velocity, so every remote reconstructor re-simulates the identical flight.
- **Placements, flag throws and grapple casts** happen at N from the basis.
- **A melee swing** resolves its hits at N with the basis yaw/pitch.

**2f. The client.** `GameClient::predict(PlayerInputState)` returns `PredictedTick { PlayerControls controls; std::vector<AgentAction> actions; std::vector<std::uint64_t> attach_refused; }`:
- It stamps `controls.tick` with the produced tick and steps in decide mode with an events sink.
- It takes the local agent's `WorldStepEvents::actions` and gives each a `seq` from its own counter, starting at the constructor's `first_action_seq` and incrementing by 1 (the session carries `nextActionSeq()` into a rebuilt client, so seqs never repeat within a session).
- It logs `(controls, actions)` and returns them for sending.

The log keeps controls as today (pruned at ≤ snapshot tick) and keeps each action with its verdict state:
- `applyVerdicts(std::vector<ActionVerdict>)`:
  - `k_rejected` removes the action from the log and removes its predicted projectiles (ids `first_projectile_id` … `+ rounds − 1`) from the predicted world now.
  - `k_applied_late` records `applied_at`.
  - A verdict for an unknown seq is ignored.
- `applySnapshot(S)` replays ticks S+1 … now in **apply** mode for the local agent. Each replayed tick's actions are:
  - the logged actions with no verdict and `tick` equal to the replayed tick;
  - plus the logged actions with a `k_applied_late` verdict whose `applied_at` equals the replayed tick (passed with their original `tick`, i.e. late).
- Pruning:
  - an action with no verdict leaves the log once `S >= tick + k_action_late_window_ticks`;
  - one with `k_applied_late` leaves once `S >= applied_at`.
- A no-verdict action with `tick <= S` is not replayed; it is assumed to be in the snapshot. If a late verdict arrives afterwards, it is replayed at its `applied_at` by the next `applySnapshot`.
- Remote agents on the client get `AgentInput{default controls, std::vector<AgentAction>{}}`, so a remote never fires, switches or dashes in prediction. That is today's effect, with no slot seeding.

**2g. The server.**
- `GameServer::setAuthored(agent_id)` marks an agent as client-driven (`GameHost` calls it when a joiner's agent is first added; the local simulated-ping path calls it for the ego). `removeAgent` clears the mark; `resetAgent` keeps it.
- For an authored agent, `tick()` builds `AgentInput{controls, actions}`:
  - `controls` are the ones tagged for the produced tick, else the last applied controls (coasting, as today);
  - `actions` are the ones queued for the produced tick in arrival order, then the accepted late ones in arrival order.
- A non-authored agent gets `AgentInput{input.controls, input.intents}` from `setInput(agent_id, PlayerInputState)` (host ego, bots, tutorial boss), coasting on the last one as today.
- `queueInput` is renamed `queueControls(agent_id, PlayerControls)` with today's rule (a late control is dropped and counted in `lateControlsDropped()`, renamed from `lateInputsDropped()`).
- `queueActions(agent_id, std::vector<AgentAction>)`: an action for a future tick waits in a per-agent map keyed by tick (at most 64 ticks buffered, oldest dropped, as the controls). An action for an already-produced tick goes through 2e.
- `takeActionVerdicts()` drains `{agent_id, ActionVerdict}` pairs. These cover every late verdict from `queueActions` and every `rejected_actions` entry of an authored action from the last `tick()`.
- Counters: `lateActionsApplied()`, `actionsRejected()`.
- `setAgentWeapons` writes `slots.current` directly; the pending-grant table goes.

**2h. Wire and session.**
- `k_inputs` carries `std::vector<PlayerControls>` (the redundant batch, `k_input_redundancy` unchanged).
- New `k_actions` (client → server): one message per predicted tick that performed ≥ 1 action (≤ `k_max_actions_per_message`), sent through the client's `ReliableStream` configured with `resend_interval_ticks = 1`.
- New `k_action_verdicts` (server → one client): the verdicts for that joiner, drained every tick and sent through `Joiner::reliable` when non-empty.
- The host routes a verdict to the joiner whose `agent_id` matches; a verdict for the host's own ego is dropped (the ego is not authored).
- The joining client thread:
  - sends `encodeActions(tick.actions)` through `reliable.send` after each `predict`;
  - feeds `k_action_verdicts` to `client->applyVerdicts`;
  - passes `client->nextActionSeq()` into every rebuilt `GameClient`;
  - publishes the ego's `attach_refused` from the last `PredictedTick`.
- The local simulated-ping path:
  - sends controls as today and `encodeActions` datagrams directly over its `LoopbackLink` (its `LinkConditions` set latency only, no drop, so no reliable wrapper is needed there);
  - feeds `server.takeActionVerdicts()` entries for `k_ego_agent_id` straight into `client->applyVerdicts` (no simulated delay on verdicts; they are rare).
- `tests/stress/stress_client.cpp` sends controls and actions like the client thread.
- `k_snapshot_format_version` bumps by one in Phase 2 (the input/action layouts are part of this module's magic-and-version family).
- New `MessageType`s: `k_actions`, `k_action_verdicts` = the next two free values.

### Phase 3: one reliable mechanism

- New `net/game_events.hpp` (+ `.cpp`, `:net`) takes `NetEventKind`, `NetGameEvent`, `toNetEvents` from `reliable_events.hpp` unchanged, and adds `encodeGameEvents(std::vector<NetGameEvent> const&)` / `decodeGameEvents(datagram)`: a complete tagged `k_game_events` datagram, at most 255 events, the same per-event layout `encodeEvents` writes today minus the seq.
- `GameHost` accumulates each tick's `toNetEvents(m_server.events())` in a per-joiner pending vector (fed for every joiner, spawned or not, as today). On the snapshot cadence, if non-empty, it sends one `k_game_events` through `Joiner::reliable` per 255 events and clears the vector.
- `Joiner::reliable` is constructed with `ReliableStreamConfig{.resend_interval_ticks = m_snapshot_period_ticks}`; the client's stream uses `resend_interval_ticks = 1` (2h).
- The client thread and the stress client handle `k_game_events` exactly where they handle `k_events` today (reconstructor, explosion feed, remote sounds), without sending any ack of their own. `ReliableStream` acks it.
- Deleted: `net/reliable_events.{hpp,cpp}` and `reliable_events_test`, `ReliableEventSender`, `ReliableEventReceiver`, `encodeEvents`, `decodeEvents`, `decodeDeliveredEvents`, `encodeEventAck`, `decodeEventAck`, `Joiner::event_sender`, the client's `event_receiver`.
- `MessageType::k_events` (19) and `k_event_ack` (20) are retired: comment "retired, never renumber", like 17. New `k_game_events` = the next free value.
- A reconnect/Welcome/map change already resets `Joiner::reliable` and the client's stream; the event backlog therefore resets with it (today's `event_sender.reset()` semantics).

### Dependency direction

No new package edge. `physics:types` gains the two data leaves (`agent_input.hpp`, `agent_action.hpp`) and `player_debug.hpp`. `physics:sim` gains `action_gate.hpp`. `sync` encodes the new structs (already depends on `physics:types`). `net`, `server`, `client` and `app` already depend on `sync`/`physics`. `server` already depends on `sync:state_history`. `scripts/dependency-graph.sh --check` stays green; tighten `scripts/dependency_rules.txt` if Phase 3 removes a target edge.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_action_late_window_ticks` | 20 | = the client's `k_lead_cap_ticks` (session.cpp, 200 ms one-way cap); ≤ `k_history_capacity` 256 | `physics/agent_action.hpp` |
| `k_action_origin_tolerance_mm` | 2000 mm | = the client correction smoother's teleport threshold `k_snap_mm` (session.cpp): beyond it the client itself treats a move as a teleport | `physics/action_gate.hpp` |
| `k_action_shooter_velocity_tolerance` | 20 m/s | engineering choice: covers a mispredicted splash knock; tunable, not a contract of its value | `physics/action_gate.hpp` |
| `k_max_actions_per_message` | 16 | engineering: 11 kinds, at most one of each per tick, plus headroom | `physics/agent_action.hpp` |
| client stream resend | 1 tick | engineering: a lost action costs 10 ms, not an RTT, so it still arrives before its tick | session.cpp, stress_client.cpp |
| per-joiner stream resend | `snapshot_period_ticks` (5) | today's event batch cadence (`k_snapshot_hz = 20`) | game_host.cpp |
| game-events cap | 255 per message | the wire's u8 count, like every row list | `net/game_events.cpp` |

### Public API sketch

Phase 1, `physics/state.hpp` / `physics_world.hpp` / `world_state.hpp`:

```cpp
/// \brief The per-life inventory the loadout screen chose: weapons per slot and the arm's grenade.
/// \detail Fixed for a life except for a server grant (`GameServer::setAgentWeapons`). Rides a
///   snapshot only under `SnapshotSections::k_loadouts` (the Welcome); otherwise it reaches a
///   client through `k_agent_loadouts`.
struct AgentLoadout {
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_all_melee_weapons;
    GrenadeSpec grenade;
};
// AgentBody, AgentVitals, AgentSlots, AgentArm, AgentGrapple, AgentMelee, AgentLook: see the
// allocation table; each with a one-line \brief naming its role.

/// \brief One agent's state across ticks, grouped by role. Every member rides the wire; the
///   loadout only under `SnapshotSections::k_loadouts`.
struct PlayerState { /* agent_id, team_id, suit_type, projectiles_spawned, loadout, body,
                        vitals, slots, arm, grapple, melee, look */ };

/// \brief What one agent's step decided this tick besides its next state; never serialized.
/// \detail `actions` lists every action performed this tick in evaluation order (Phase 2).
///   `impact_hitpoints` is the armor demand of this tick's surface impacts (0 when none).
///   `attach_refused` is true when a ski grab was refused as too hard to hold.
struct AgentStepOutput {
    bool fire_requested = false;
    weapon::WeaponType fired_weapon = weapon::WeaponType::k_none;
    bool throw_released = false;
    bool grapple_launched = false;
    bool melee_committed = false;
    std::int32_t impact_hitpoints = 0;
    bool attach_refused = false;
    std::vector<AgentAction> actions;   // Phase 2
};
struct AgentStep { PlayerState state; AgentStepOutput output; };

/// \brief Advances one agent by one tick. (Existing contract unchanged, except:)
/// \pre `now` is the tick being produced: the previous world tick plus one tick.
/// \detail Returns the next state and this tick's outputs; the state no longer carries per-tick
///   outputs, a timestamp or debug info.
template <SuitEntityType Suit>
AgentStep step(PlayerState const& prev, AgentInput const& input, TickPoint now, GameMap const& map,
               Suit const& suit, MovementConstraint const& constraint = MovementConstraint{});

/// \brief `stepWorld` as before, plus `debug_out`: when non-null it receives one sample per agent
///   of the returned world, in agent order; nullptr skips collecting it. Never affects the result.
WorldState stepWorld(WorldState const& prev, WorldInput const& input, GameMap const& map,
                     WorldStepTiming* timing_out = nullptr, WorldStepEvents* events_out = nullptr,
                     std::vector<AgentDebugSample>* debug_out = nullptr);

/// \brief Fraction of the weapon-swap animation elapsed at `now`: 0 on the switch tick, rising
///   linearly to 1 after `k_slot_switch_ticks` ticks, 1 when `state.slots.switched_at` is empty.
/// \pre `now >= *state.slots.switched_at` when it is set.
[[nodiscard]] double slotSwitchProgress(PlayerState const& state, TickPoint now);

/// \brief Whether the dash flame shows at `now`: `last_dash_at` is set and fewer than
///   `k_dash_flash_ticks` ticks have passed since it.
[[nodiscard]] bool dashFlashActive(PlayerState const& state, TickPoint now);
```

`WorldStepEvents` gains `std::vector<std::uint64_t> attach_refused;` (Phase 1), `std::vector<AgentActionRecord> actions;` and `std::vector<RejectedAction> rejected_actions;` (Phase 2), each with a `\brief` saying who fills it (above).

`sync/serialization.hpp`:
```cpp
/// \brief Section bits. `k_loadouts`: each agent's `AgentLoadout` follows its state. Without it,
///   decoded agents carry a value-initialised loadout. `k_full` is projectiles | explosions |
///   deployables and does NOT include `k_loadouts`.
enum class SnapshotSections : std::uint8_t { k_agents_only = 0, k_projectiles = 0b0001,
    k_explosions = 0b0010, k_deployables = 0b0100, k_full = 0b0111, k_loadouts = 0b1000 };
```

`net/messages.hpp`:
```cpp
/// \brief One k_agent_loadouts row.
struct AgentLoadoutEntryData { std::uint64_t agent_id = 0; AgentLoadout loadout; };
/// \brief Encodes a k_agent_loadouts datagram: `u8 count` then per row `u64 agent_id`,
///   `k_inventory_slot_count x u8 weapon`, the grenade spec's bytes as `serializeWorldState` writes them.
/// \pre `entries.size() <= 255`.
std::vector<std::byte> encodeAgentLoadouts(std::vector<AgentLoadoutEntryData> const& entries);
/// \brief Decodes k_agent_loadouts. Throws std::runtime_error on a wrong tag, truncation, a weapon
///   byte at/past `k_weapon_type_count`, or an out-of-range grenade chassis/payload byte.
std::vector<AgentLoadoutEntryData> decodeAgentLoadouts(std::vector<std::byte> const& datagram);
```

`server/game_server.hpp`:
```cpp
/// \brief Every loadout change since the previous tick() and during it (addAgent, resetAgent,
///   setAgentWeapons), one row per agent holding its latest loadout; rebuilt each tick().
[[nodiscard]] std::vector<AgentLoadoutEntryData> const& loadoutChanges() const;
```

`client/game_client.hpp` (Phase 1):
```cpp
/// \brief Remembers `loadout` for `agent_id` and writes it into that agent now, if present.
/// \detail Every later applySnapshot (full or lean) writes the remembered loadout into the agent
///   with that id. A full snapshot without that id forgets it.
void setAgentLoadout(std::uint64_t agent_id, AgentLoadout const& loadout);
```

Phase 2, `physics/action_gate.hpp` (`:sim`):
```cpp
/// \brief Judges one tick's authored actions of one author, in list order, exactly as stepWorld's
///   in-time apply path would at that tick: one entry per action, nullopt = passes.
/// \pre `before` is the author's state at `tick - 1 tick` where `tick` is the common tick of every
///   action in `actions`; `controls` are the author's controls for that tick; every `seq != 0`;
///   `actions` is non-empty.
/// \detail Runs the author's own step() in apply mode from `before` (other agents, projectiles and
///   deployables are not consulted), so a later action sees the effect of an earlier one (a switch
///   then a fire judges the fire against the new slot); a refused action has no effect on the
///   following ones. Reasons:
///   k_gate_closed when the decide path would not perform this kind in the running state
///   (cooldown, lock, overcharge, spawn hold, unoccupied slot, not grounded for a jump, no charge
///   ready for a release, rounds/arm items/energy short, ...);
///   k_implausible_origin when a spawning kind's `basis.origin` is farther than
///   `k_action_origin_tolerance_mm` from the origin the author's stepped state yields for the same
///   `basis.aim_target`/`basis.yaw`;
///   k_implausible_velocity when `basis.shooter_velocity` differs from the author's stepped velocity
///   by more than `k_action_shooter_velocity_tolerance`;
///   k_bad_projectile_id when a projectile-spawning kind's id has a high half other than the
///   author's agent_id or a low half below the running `projectiles_spawned`.
[[nodiscard]] std::vector<std::optional<ActionRejectReason>> checkAuthoredActions(
    PlayerState const& before, PlayerControls const& controls,
    std::span<AgentAction const> actions, GameMap const& map, MovementConstraint const& constraint);

/// \brief The projectile a spawning action produces for pellet `pellet_index`: position =
///   `basis.origin`, velocity = launch speed of the slot's weapon (or the arm throw) along
///   normalize(basis.aim_target - basis.origin), rotated by the pellet pattern, plus
///   `basis.shooter_velocity`; the degenerate-aim fallback as today. Id = first_projectile_id +
///   pellet_index.
/// \pre action.kind is k_fire or a projectile k_arm_throw; pellet_index < the weapon's pellets.
[[nodiscard]] ProjectileState spawnFromBasis(PlayerState const& author, AgentAction const& action,
                                             std::size_t pellet_index);
```

`stepWorld`'s `\detail` gains (tester-facing, the contract of both paths):
```
/// \detail Decide vs apply: an agent whose AgentInput holds PlayerIntents decides its actions
///   (unchanged behaviour); each performed action appears in events_out->actions with seq 0 and,
///   for spawns, the LaunchBasis and projectile id it spawned from. An agent whose AgentInput holds
///   an action list performs exactly those, in list order: an action with tick == the produced
///   tick is gated against the running state exactly as checkAuthoredActions judges it and, if
///   refused, reported in events_out->rejected_actions and skipped; an action with tick < the
///   produced tick is applied late without the situational
///   gate: resources re-checked (refused -> rejected_actions, k_gate_closed), timers set to
///   max(0, full - lag), stamps = action.tick, impulses applied now, a spawned round created as at
///   action.tick and advanced lag ticks against this tick's solids before its own step, its
///   FireEvent stamped action.tick. Equivalence: for any prev and intents, running the decide
///   path, then running the apply path from the same prev with the recorded actions (seq set) and
///   the same controls, yields the identical WorldState.
/// \pre every authored action has tick <= the produced tick and
///   tick >= produced - k_action_late_window_ticks ticks (lag in [1, k_action_late_window_ticks]
///   for a late one); every authored action has seq != 0.
```

`server/game_server.hpp` (Phase 2):
```cpp
/// \brief Marks `agent_id` as client-driven: from the next tick() its input is its queued
///   controls plus its authored actions, never intents. resetAgent keeps the mark; removeAgent
///   clears it.
void setAuthored(std::uint64_t agent_id);
/// \brief Buffers controls tagged for a future tick (applied at exactly that tick; the last
///   applied controls coast otherwise). Controls for an already-produced tick are dropped and
///   counted in lateControlsDropped().
void queueControls(std::uint64_t agent_id, PlayerControls controls);
/// \brief Takes authored actions. Future-tick actions wait for their tick (arrival order kept).
///   Actions for an already-produced tick T are late (lateness L = state().tick - T): all rejected
///   k_too_late when L >= k_action_late_window_ticks or history lacks T-1 or T; otherwise judged
///   together by checkAuthoredActions against the history's author state at T-1 and controls at T,
///   each either rejected with its reason or scheduled for the next tick() with a k_applied_late
///   verdict (applied_at = that tick). An author absent from the world gets k_no_body.
/// \pre agent_id was marked setAuthored; `actions` is one tick's list (all share one tick), in
///   author order, as one k_actions message carries it.
void queueActions(std::uint64_t agent_id, std::vector<AgentAction> actions);
/// \brief Drains every verdict produced since the last call: late verdicts from queueActions, then
///   a k_rejected for each authored action tick() refused (including a late one whose resources ran
///   out at application, which follows its own k_applied_late).
[[nodiscard]] std::vector<std::pair<std::uint64_t, ActionVerdict>> takeActionVerdicts();
[[nodiscard]] std::int64_t lateControlsDropped() const;
[[nodiscard]] std::int64_t lateActionsApplied() const;
[[nodiscard]] std::int64_t actionsRejected() const;
```

`client/game_client.hpp` (Phase 2):
```cpp
/// \brief What one predicted tick produced, for the caller to send.
struct PredictedTick {
    PlayerControls controls;               // stamped with the produced tick
    std::vector<AgentAction> actions;      // the local agent's performed actions, seq assigned
    bool attach_refused = false;           // the local agent's refusal cue this tick
};
/// \brief Constructs from the server's state; authored actions get seqs from `first_action_seq` on.
/// \pre first_action_seq > 0.
GameClient(GameMap map, std::uint64_t local_agent_id, WorldState initial,
           std::size_t input_log_capacity, std::uint64_t first_action_seq = 1);
/// \brief Predicts one tick in decide mode for the local agent (remotes get empty action lists) and
///   logs the stamped controls and the performed actions. Actions get consecutive seqs starting at
///   nextActionSeq().
[[nodiscard]] PredictedTick predict(PlayerInputState local_input);
/// \brief The seq the next authored action gets; pass it to a rebuilt client.
[[nodiscard]] std::uint64_t nextActionSeq() const;
/// \brief k_rejected: drops the action from the log and removes its predicted projectiles
///   (ids first_projectile_id .. + rounds - 1) from state() now. k_applied_late: the action is
///   replayed at applied_at (late) instead of its own tick. Unknown seqs are ignored.
void applyVerdicts(std::vector<ActionVerdict> const& verdicts);
/// \brief (Changed) Replays ticks after the snapshot in apply mode for the local agent: the logged
///   controls of each tick; the logged actions with no verdict whose tick is that tick; the logged
///   actions with a k_applied_late verdict whose applied_at is that tick. A no-verdict action at or
///   before the snapshot tick is not replayed; it stays in the log until the snapshot tick reaches
///   tick + k_action_late_window_ticks. A correct prediction still reconciles as a bit-identical no-op.
void applySnapshot(WorldState const& authoritative, bool full = true);
```

`sync/serialization.hpp` + `net/messages.hpp` (Phase 2):
```cpp
/// \brief Encodes a redundant controls batch (oldest first) for k_inputs; replaces serializePlayerInputs.
std::vector<std::byte> serializePlayerControls(std::vector<PlayerControls> const& controls);
/// \throws std::runtime_error on bad magic/version, truncation, an implausible count, thrust_z
///   outside {-1,0,1}, or view_pitch outside [-k_pitch_quarter_turn_units, +k_pitch_quarter_turn_units].
std::vector<PlayerControls> deserializePlayerControls(std::vector<std::byte> const& bytes);
/// \brief A complete k_actions datagram: `u8 count`, then per action `u8 kind, i64 tick_ns,
///   u64 seq, u8 slot, u64 first_projectile_id, basis (3 x i32 origin mm, 3 x i32 aim mm,
///   3 x i32 shooter velocity mm/s, u16 yaw, i16 pitch), 3 x i8 thrust`.
/// \pre 1 <= actions.size() <= k_max_actions_per_message.
std::vector<std::byte> encodeActions(std::vector<AgentAction> const& actions);
/// \brief Throws std::runtime_error on a wrong tag, truncation, count 0 or above
///   k_max_actions_per_message, kind >= k_action_kind_count, slot >= k_inventory_slot_count,
///   a thrust component outside {-1,0,1}, or a pitch outside the view-pitch range.
std::vector<AgentAction> decodeActions(std::vector<std::byte> const& datagram);
/// \brief A complete k_action_verdicts datagram: `u8 count`, per verdict `u64 seq, u8 kind,
///   i64 applied_at_ns, u8 reason`. \pre verdicts.size() <= 255.
std::vector<std::byte> encodeActionVerdicts(std::vector<ActionVerdict> const& verdicts);
/// \brief Throws on a wrong tag, truncation, or a kind/reason byte naming no enumerator.
std::vector<ActionVerdict> decodeActionVerdicts(std::vector<std::byte> const& datagram);
```

`input/keymap.hpp` (Phase 2):
```cpp
/// \detail (Changed) `intents.select_slot` is set only on the tick a slot-select key, the arm
///   weapon-select or a cycle key resolves (cycles against `EgoContext::current_slot`, skipping
///   unoccupied slots); empty on every other tick, including while such a key stays held.
```

Phase 3, `net/game_events.hpp`:
```cpp
/// \brief (Moved unchanged from reliable_events.hpp) NetEventKind, NetGameEvent, toNetEvents.
/// \brief A complete k_game_events datagram: `u8 count`, then per event the layout encodeEvents
///   used minus the seq (`u8 kind, i64 tick_ns, u64 owner, u64 projectile_id, u8 weapon,
///   3 x i32 position mm, 3 x i32 velocity mm/s, u8 payload`). \pre events.size() <= 255.
std::vector<std::byte> encodeGameEvents(std::vector<NetGameEvent> const& events);
/// \brief Throws std::runtime_error on a wrong tag, truncation, or a kind/weapon/payload byte
///   naming no enumerator (the same range checks decodeEvents applied).
std::vector<NetGameEvent> decodeGameEvents(std::vector<std::byte> const& datagram);
```

## Acceptance criteria

Phase 1
1. `PlayerState` has exactly the members of the allocation table; none of the seven per-tick outputs, `timestamp`, `debug`, `dash_flash_ticks`, `slot_switch_ticks`, `grenades_ready`, `grenade_reload_remaining_ns` exists anywhere in `src/`, `tools/`, `tests/` (grep is empty).
2. `step()` returns `AgentStep`; `stepWorld` accepts `debug_out`; passing `nullptr` or a vector yields byte-identical worlds (`serializeWorldState`) for the same inputs.
3. `replay_test` and every existing test pass after being mechanically adapted; no test is deleted except ones that pinned a removed field's countdown value, and those are replaced by stamp-based tests.
4. Swap animation and dash flame look identical to before in both backends, for every suit (scene_viewer screenshots before/after, see Playtest).
5. No snapshot but the Welcome carries loadout bytes: decoding any lean or full snapshot yields `AgentLoadout{}` for every agent, while the client's predicted agents keep their real loadouts through `setAgentLoadout`.
6. A client that joins mid-match sees every remote agent's weapons (held box) correctly within one round trip, for each suit.
7. No `energy`/`armor` member default literal remains; a spawn from each suit's factory has that suit's maxima.

Phase 2
8. For every suit and every weapon row (every `weapon::WeaponType` that is fireable, each pellet count), for the arm's throw, a placement item, a flag throw and the grapple: the server's spawned rounds (position, velocity, id) and `FireEvent`s equal the client's predicted ones bit-for-bit, **also when the client's own body was mispredicted** (a splash the client did not predict displaced it within tolerance).
9. Authored ≡ decided: for every action kind, in every suit, the apply path fed the decide path's recorded actions reproduces the decide path's `WorldState` byte-identically.
10. A shot arriving with lateness 0 … `k_action_late_window_ticks − 1` (the server already produced its tick) is spawned; its trajectory from the authored tick equals the client's; the client receives `k_applied_late`. With lateness `k_action_late_window_ticks` or more it is rejected `k_too_late`, and the client's predicted round disappears on the verdict.
11. A late switch/reload/melee/arm commit ends with timers equal to what an in-time application would have at the same later tick (back-dating), for every suit.
12. A late dash/jump whose gate held at its authored tick is applied (never refused because the author has since left the ground or regenerated differently), except when its resource is short at application.
13. The joiner's weapon select never snaps back after a respawn or a tutorial grant; `ego_slot_override`, `takeFreshEgoSlot`, `m_pending_slot_grant` and the fallback `desired_slot` seeding no longer exist.
14. With a correct prediction, `applySnapshot` is still a bit-identical no-op (`CorrectionsAreNoOpsWhenPredictionIsPerfect` kept green, extended with actions).
15. A 30 % loss link (`LinkConditions.drop_probability = 0.3`) with 3-tick jitter delivers every authored action exactly once; the server applies each at its tick or late, never twice.
16. `GameServer::m_history` has a reader (the late path); the ISSUES entry "retains an unread StateHistory" can close.

Phase 3
17. `net/reliable_events.*`, `k_events`, `k_event_ack` and every symbol listed as deleted are gone; `MessageType` keeps 19/20 as retired comments.
18. Remote projectiles, remote explosions and remote fire/explosion sounds behave as before over UDP and WebSocket sessions (existing `net_session_test`, `ws_session_test`, `udp_session_test` scenarios adapted, green).
19. A reconnect or map change starts the event backlog empty (no pre-join events delivered).

All phases
20. `bazel test //...` green after every sequencing step; `scripts/dependency-graph.sh --check` green; `k_snapshot_format_version` bumped once per phase that changed a layout.

## Test contract

Rules for the tester: test relations, not catalogue values. "The magazine equals the weapon row's `magazineRounds`", never a literal round count. The only numbers a test may name are the documented contract constants by name (`k_action_late_window_ticks`, `k_action_origin_tolerance_mm`, `k_action_shooter_velocity_tolerance`, `k_max_actions_per_message`, `k_slot_switch_ticks`, `k_dash_flash_ticks`) and the wire caps (255). Do not test: tuning values, internal buffers (`m_queued`, the log's container), the exact resend cadence, private helpers, the gate predicates' internal names. Parameterise over all suits wherever a criterion quantifies over suits, and over every fireable weapon row wherever it quantifies over weapons.

**Phase 1**
- `step` / `stepWorld`: every existing physics test adapted; plus `debug_out` null vs non-null gives identical `serializeWorldState`; `debug_out` has one entry per surviving agent in agent order. `WorldStepEvents::attach_refused` contains the agent exactly when a refused grab scenario (existing attach-refusal test fixture) happens.
- `slotSwitchProgress`: empty stamp → 1; `now == switched_at` → 0; `k_slot_switch_ticks` ticks later → 1; halfway → 0.5; monotone in between. Precondition violation (`now < switched_at`) is undefined, not tested.
- `dashFlashActive`: empty → false; `now == last_dash_at` → true; `k_dash_flash_ticks − 1` ticks later → true; `k_dash_flash_ticks` ticks later → false.
- Stamps via `stepWorld`: a switch sets `switched_at` to the produced tick and `previous` to the old slot; a dash sets `last_dash_at`; a fresh spawn has both empty.
- Serialization: round-trip identity with and without `k_loadouts`; without it every decoded loadout equals `AgentLoadout{}`; `k_full` does not include `k_loadouts`.
- `encodeAgentLoadouts`/`decodeAgentLoadouts`: round trip for 0, 1 and 255 rows; throws on wrong tag, truncation at every byte boundary of a one-row message, a weapon byte ≥ `k_weapon_type_count`.
- `GameServer::loadoutChanges`: contains an agent after `addAgent`, `resetAgent`, `setAgentWeapons` (each separately), exactly once per agent per tick with the latest loadout; empty on a tick with no change.
- `GameClient::setAgentLoadout`: the agent's loadout is set now; survives a later full and a later lean `applySnapshot`; forgotten after a full snapshot lacking the id (a re-added agent with that id then has `AgentLoadout{}` until set again).
- Spawn defaults: for each suit the spawn factory's state has `vitals.energy`/`armor` equal to that suit's own maxima (read from the suit, not literals).

**Phase 2**
- `checkAuthoredActions`, one-element lists per kind: pass class (a state in which the decide path performs the kind); `k_gate_closed` class (one representative closed gate per kind: cooldown running for fire, not grounded for jump, energy short for dash, melee swing out for fire, overcharged for arm commit, spawn hold for fire, unoccupied slot for switch). Spawning kinds: origin exactly at tolerance → pass, tolerance + 1 mm → `k_implausible_origin`; shooter velocity off by exactly the tolerance → pass, beyond → `k_implausible_velocity`; id with a foreign high half → `k_bad_projectile_id`, low half below `projectiles_spawned` → `k_bad_projectile_id`, equal → pass. Multi-element lists: switch-then-fire where the fire alone would be refused on the old slot → both pass; a refused first action does not change the verdict of the second; the result has one entry per action. `k_no_body` is `GameServer`-level (below).
- `spawnFromBasis`: position equals `basis.origin`; for pellet 0 velocity equals the decide path's for the same basis; pellets differ from pellet 0 only by the pattern rotation (same speed relative to shooter velocity); id = first + pellet index; degenerate aim (aim_target within `k_degenerate_aim_from_spawn_mm` of origin) takes the fallback direction like the decide path.
- `stepWorld` equivalence (the core property): for every suit × every action kind (fire for every fireable weapon row), build a prev state where the decide path performs it, run decide, collect `events.actions`, assign seqs, run apply from the same prev with those actions and the same controls: identical `serializeWorldState(k_full | k_loadouts)` and identical `FireEvent`s.
- `stepWorld` apply, in time: an action whose gate is closed is absent from the result and present in `rejected_actions` with `k_gate_closed`; later actions of the same list still apply.
- `stepWorld` apply, late with lag L (1 and `k_action_late_window_ticks`): fire, whose round's position/velocity at the produced tick equal the in-time round's after L steps in an empty-solids map; and the `FireEvent` tick equals `action.tick`; switch/reload/melee/arm commit, whose timers equal the in-time run's timers at the same produced tick; dash/jump, where the impulse is applied at the produced tick and `last_dash_at == action.tick`; resource short at application → `rejected_actions` `k_gate_closed`.
- `GameServer::queueActions` + `tick` + `takeActionVerdicts`: future action applied at its tick, no verdict; lateness 0 and `k_action_late_window_ticks − 1` → `k_applied_late` with `applied_at` = next tick and applied; lateness `k_action_late_window_ticks` → `k_rejected`/`k_too_late`; late with a gate closed at T but open now → rejected with that reason; late with gate open at T but closed now (e.g. left the ground) → applied (situational gate judged at T); action for an agent not in the world → `k_no_body`. Counters move accordingly. A non-authored agent ignores `queueActions` (precondition violation; not tested).
- `GameServer` weapon grant: after `setAgentWeapons`, `slots.current` is the granted slot on the next tick and stays there with the client's next controls (no pending-grant override needed).
- `GameClient::predict`: returns controls stamped with the produced tick; actions with consecutive seqs starting at `first_action_seq`; `nextActionSeq()` advances by the number returned; remotes never act in prediction.
- `GameClient::applyVerdicts`: rejected shot → its predicted projectiles gone from `state()` now and not replayed; applied-late → replayed at `applied_at` on the next `applySnapshot` whose tick is before it; unknown seq → no change.
- `GameClient::applySnapshot`: perfect prediction with actions → bit-identical no-op; a snapshot older than an action's tick replays it at its tick; a no-verdict action at or before the snapshot tick is not replayed.
- `KeyMapper`: `select_slot` set on the press tick only, empty while the key stays held, cycles skip unoccupied slots, the arm weapon-select sets the arm slot when the arm item is a weapon.
- Codecs: `serializePlayerControls`/`deserializePlayerControls`, `encodeActions`/`decodeActions` (round trip for 1 and `k_max_actions_per_message` actions, every kind; throws for count 0, count above the cap, each out-of-range byte named in the Doxygen, truncation), `encodeActionVerdicts`/`decodeActionVerdicts` (round trip 0, 1, 255; throws on bad kind/reason bytes).
- Smoke (`net_session_test`, real `GameHost` + client over `LoopbackLink` with `latency_ticks = 3`, `jitter_ticks = 3`, `drop_probability = 0.3`, for each suit): the joiner switches to a projectile weapon, fires a volley, is hit by a host-fired splash it did not predict, fires again, dashes, jumps, throws a grenade, casts the grapple, then its lead is forced below the one-way latency for ten ticks while it fires. Assert: every server `FireEvent` for the joiner's rounds equals its predicted spawn (position, velocity, id) bit-for-bit; the forced-late shots arrive as `k_applied_late` and their rounds at any later tick equal the client's; no action is applied twice (count projectile ids); after the traffic settles, a snapshot reconcile is a no-op.

**Phase 3**
- `encodeGameEvents`/`decodeGameEvents`: round trip 0, 1, 255 events of each kind and every payload; throws on wrong tag, truncation, an out-of-range kind/weapon/payload byte.
- `GameHost`: events of consecutive ticks reach a joiner in order exactly once over a 30 % loss link (the existing reliable-events scenarios, ported); a spectator joiner without a body still receives them; after `changeMap` or a reconnect no pre-reset event is delivered.
- Smoke: the existing remote-reconstruction smoke test (`remote_projectile_reconstructor_smoke_test`) and `net_session_test` event scenarios run over `k_game_events` unchanged in their assertions.

## Playtest steps

Run from the repo root after the phase lands. Every step in both the 2D and the 3D backend unless it says otherwise, at 1080p and 720p (`graphics` domain, windowed).

Phase 1:
1. `./play`, local, each suit in turn: switch weapons with the number keys and the cycle keys. Correct: the swap animation plays as before (old weapon lowers, new one rises, same duration). Wrong: no animation, or the weapon pops. Over-corrected: animation replays on every snapshot.
2. Double-tap jet to dash, each suit. Correct: the brighter dash flame shows for the same short time as before. Wrong: never shows, or stays on.
3. `./play --host` on one machine, `./play --connect <ip>` on another, joiner picks a heavy loadout with a disc launcher in slot 1. The host sees the joiner's held weapon correctly within a moment of the spawn; the joiner sees the host's. Wrong: remote players hold the melee blade or nothing until the next life.

Phase 2 (host + joiner as in 3; also `./play` local, which runs the 60 ms simulated-ping client path):
4. Joiner with a disc launcher: stand on a slope, fire discs at a wall mark while the host shoots discs at the joiner's feet (splash pushes the joiner). Correct: every disc leaves from exactly where the joiner saw it leave, on the host's screen too (the host sees the same impact marks); no disc visibly jumps after leaving the barrel. Wrong: discs start from a slightly different place on the host, or a disc vanishes.
5. Joiner: die, respawn, immediately press a different slot key. Correct: the selection sticks. Wrong: the weapon flips back to the spawn default or to the old slot.
6. Joiner on Wi-Fi (or with the host under load): spam jump + dash on uneven ground for 30 s. Correct: no dash or jump the joiner saw is undone; at most an occasional tiny position nudge. Wrong: a visible dash "rubber-bands" back.
7. Chaingun (automatic): hold fire for 5 s while strafing. Correct: the host sees the same stream of rounds, same count, no gaps. Wrong: gaps or doubled rounds.

Phase 3:
8. Host + joiner, 2 minutes of mixed combat. Remote projectiles, explosions and their sounds on the joiner behave exactly as before. Wrong: missing remote rounds or explosions, or sounds that play twice.

## Sequencing

Every step builds and passes `bazel test //...` on its own; each is one or more small commits. Steps within one phase are strictly sequential (they touch the same files). This plan must not run in parallel with any plan touching `physics/state.hpp`, `physics/physics_world.*`, `physics/world_step.cpp`, `sync/serialization.*`, `net/*`, `server/*`, `client/*`, `app/session.*` or `input/keymap.*`.

0. **Adapt names.** Re-read `docs/MAP.md`, `physics/state.hpp`, `physics/events.hpp`, `physics/projectile.hpp`, `net/reliable_events.hpp`, `sync/serialization.hpp` as landed after the architecture refactor; map every name this plan uses (see "Precondition"). No code change; write the mapping into the first commit message of step 1.1.

Phase 1:
1.1 `AgentStepOutput`/`AgentStep`; `step()` returns it; `stepWorld` uses a local outputs vector; `WorldStepEvents::attach_refused`; HUD cue re-routed through `SessionView`. The seven transient fields deleted.
1.2 `physics/player_debug.hpp`, `debug_out`, `SessionView::agent_debug`, `FrameScene`, the three render readers; `PlayerState::debug` deleted.
1.3 `step()` takes `now`; every `state.timestamp` reader takes `now`; `PlayerState::timestamp` deleted.
1.4 Sub-structs, one group per commit, each green: `look`, `melee`, `grapple`, `arm` (with the renames), `slots` (with `switched_at`, `slotSwitchProgress(state, now)`, wire bump here), `vitals` (spawn-default literals removed), `body` (with `last_dash_at`, `dashFlashActive`), `loadout`. Serialization `putPlayer`/`getPlayer` split into one put/get per sub-struct as each lands.
1.5 `SnapshotSections::k_loadouts`; loadouts out of snapshots; Welcome with loadouts; `GameServer::loadoutChanges`; `k_agent_loadouts` messages; `GameHost` broadcast; `GameClient::setAgentLoadout`; client thread and stress client handle the message.

Phase 2:
2.1 `physics/agent_input.hpp`; `PlayerInputState {controls, intents}`; every producer/reader adapted mechanically; `select_slot` edge in `KeyMapper` and `step()`; delete `ego_slot_override`, `takeFreshEgoSlot`, `m_pending_slot_grant`, the fallback slot seeding (grants write `slots.current`).
2.2 `physics/agent_action.hpp`; `AgentInput` + `WorldInput` of `AgentInput`; gate predicates extracted into `physics/action_gate.hpp`; decide path records actions and spawns via `spawnFromBasis` from a computed `LaunchBasis`; `WorldStepEvents::actions`. Behaviour-neutral: all existing tests and `replay_test` green.
2.3 Apply path (in time and late), `checkAuthoredActions`, `rejected_actions`; equivalence and late tests.
2.4 Codecs only (additive, no caller switches yet): `serializePlayerControls`, `encodeActions`/`decodeActions`, `encodeActionVerdicts`/`decodeActionVerdicts`, the two `MessageType`s, wire bump.
2.5 `GameServer` (additive): `setAuthored`, `queueControls`, `queueActions`, late path via `m_history`, verdicts, counters. The old `queueInput` path stays in use; nobody calls `setAuthored` yet.
2.6 `GameClient`: `PredictedTick`, seqs, action log, verdicts, replay rule. Callers keep today's wire: they rebuild the full stamped `PlayerInputState` (the input they passed, with `controls.tick` from the returned `PredictedTick`) for `encodeInputs`, and drop the returned actions.
2.7 **Atomic switch-over** (one step; it cannot be split without a red tree): `k_inputs` carries controls; `GameHost` marks joiners authored and routes `k_actions` and verdicts through `Joiner::reliable`; the client thread (reliable stream at resend 1, actions, verdicts, seq carry-over, attach cue), the local simulated-ping path, the stress client and the scene runner switch; `queueInput`/`serializePlayerInputs` are deleted; smoke test.

Phase 3:
3.1 `net/game_events.{hpp,cpp}` with the moved types and `k_game_events`; host sends through `Joiner::reliable` (resend = snapshot period); client thread and stress client consume it; both mechanisms briefly coexist (host stops feeding `k_events`).
3.2 Delete `net/reliable_events.*` and every listed symbol; retire 19/20; tighten `scripts/dependency_rules.txt` if a target edge disappeared.

Docs (orchestrator, on landing): MAP.md (physics headers, net headers), STATUS.md "Netcode", ISSUES.md (close "Netcode simplification pass" and "unread StateHistory"; move the out-of-scope follow-ups there), KEYS.md unchanged (no binding changes).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
