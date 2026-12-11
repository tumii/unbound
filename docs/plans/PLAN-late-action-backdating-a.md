# PLAN-late-action-backdating-a: A late action acts at the user's tick (kernel)

Status: ready
Pair: high
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md (section 3, developer decision S2: "agreed, if it means at the user tick": a late impulse acts as of the tick the player pressed, and a late round is judged against where players were at each tick of its catch-up; S4: no rewind of other players for presentation) plus the audit docs/reports/2026-12-10-netcode-16v16-audit.md (item N59 and issue 26-10-19-13, "late-round catch-up against history capsules")
Concept sources: guidance/unbound - netcode.csv rows "hit-dection: based on uncertainties; preliminary by client but ground-truth is the server's state", "movement: no instantanious movement (warping) possible due to approach". No guidance/deviation-*.md touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

This is part a of two. Part a changes only the physics kernel (`src/unbound/physics/`): back-dated impulses take effect on the server and in the client replay at once (both already run `stepWorld` on late actions), and `stepWorld` learns to judge late rounds against past worlds handed to it. Part b (`PLAN-late-action-backdating-b.md`) hands it those worlds: the server's history and the client's predicted ticks.

## Goal

A player's jump, dash, shot recoil or boom jump whose datagram reaches the server after its tick (a jitter spike of 20-40 ms is enough) lands today lag ticks later on the server, and the player's own body is pulled back and then forward by `dv * lag`. Late rounds are caught up without hitting anyone, so a predicted direct hit can pass through its target. After this plan a late action acts as of the tick the player pressed: its velocity changes on the author are back-dated (velocity and displacement, swept against solids), and a late round, given the worlds that were produced while it was late, hits what it would have hit in time, with damage and knock landing at the produced tick. This is the developer's rule for local feel ("shots fired fire exactly when and where I press them"; TARGET: deterministic prediction with a zero-ping feel for own actions). Remotes are not rewound for presentation; only the late author's own action is judged against the past.

## Scope

- In:
  1. Back-dated impulses: every velocity change a late action makes on its own author at the produced tick also moves the author by `dv * lag` ticks of travel, swept against solids, with the lag's gravity added (once per author and tick) when the changes lift a supported author off its support. Always (with or without past worlds): a late jump, a late dash, a late shot's shockwave recoil, a late shockwave part's push on its owner (the boom jump). Only when judged against a past world (item 2): a late round's direct or bouncing contact with its author in a judged catch-up step and its judged-end blast on its author. Without a frame such a contact or blast happens at the produced tick against the live author, as today, and is not back-dated.
  2. Past-world judgement: `stepWorld` takes a list of past worlds' agents (`LateJudgeFrame`). A late round's catch-up step at a tick with a frame is judged against the agents as that frame holds them (direct hits, bouncing contacts, proximity detonation, sticking); a round whose catch-up ended at such a tick blows up at the produced tick against the agents as that frame holds them; a late shockwave part's catch-up sweep tests agents at their frame capsule. Every effect lands on the live agents at the produced tick.
  3. A late round's launch clearance uses the author's body from the frame at the action's tick when given (issue 26-11-19-11's kernel half; part b closes the issue).
  4. Issue 26-10-19-13 closes (its decision, back-dating late impulses, is implemented by item 1 on both the server and the client replay).
- Out (non-goals and follow-ups):
  - Handing frames to `stepWorld` from `GameServer` and `GameClient` (part b). Until part b lands, every caller passes none and item 2 and 3 are dormant.
  - Late melee swings, speed-lance hits, placements, flag throws and grapple casts stay at the produced tick against the live agents (they are not rounds and make no impulse on their author).
  - Rewinding or delaying remotes for presentation, lag compensation of in-time actions (developer S4: no).
  - Modelling friction, drag, ski forces or contacts over the lag beyond the single swept move and the gravity term below (the "within sweep limits" of the decision).
  - The late grapple cast's flight time (issue 26-10-25-06), late-action ordering across kinds (issue 26-09-26-10).
  - Any wire, snapshot, `WorldState`, `WorldInput`, replay or serialization change.

## Current state

Read on current `main` for this plan. Line numbers move with PLAN-own-reconcile (it lands first and adds a trailing `prejudged_agent` parameter to `stepWorld`); find the code by the names given.

- `src/unbound/physics/world_step.cpp` (`//src/unbound/physics:sim`):
  - `catchUpLateRound` (:82-110, doc carries `\todo ISSUE 26-10-19-13 Late-action back-dating` at :82): steps a late round with `stepProjectile` once per tick from `action.tick` to the produced tick (exclusive), "no agent judged"; returns nullopt when it expires; stops early once it despawns or a hover mine settles; records `LateShockwaveSweep`s for a free shockwave part.
  - `applyShotRecoil` (:131-151): a shockwave weapon's recoil, returned as the velocity change applied.
  - Agent loop (:205-255): `stepAuthored` for an action list, `step` for intents; outputs kept index-parallel to `next.agents` until the death prune (comment at :198-200).
  - Fire spawn loop (:285-339): per performed `k_fire`, per pellet: `clearLaunchStart(spawnFromBasis(...), agent, map, solids)` (:315-316, `// ISSUE 26-11-19-11` at :314), recoil into `shot_recoils` (:317-322), `FireEvent` (:323-327), `catchUpLateRound` (:328-331).
  - Throw loop (:348-430): `clearLaunchStart` (:413-414), `catchUpLateRound` (:423-426). Grapple casts (:436-461). `events_out->actions` (:462-469).
  - Collisions phase: `resolveMeleeHits` (:583), `resolveSpeedLanceHits`, `resolveProjectileCollisions` (:587-589), `applyShockwavePushes` (:591-593, with `late_sweeps` and `shot_recoils`), `resolveAgentCollisions` (:595-596), `applyGrappleTethers` (:604).
  - Explosion pass (:644-698): every `should_despawn` round with an explosion gets one `applyExplosionForce` call over every agent, projectile and deployable (:672-675); the midair mark reads the struck agent from `next.agents` (:683-697). Mine chain (:700-733). `cutRopesByDamage` (:737).
- `src/unbound/physics/world_state.hpp` (`//src/unbound/physics:types`): the `stepWorld` contract. Apply path paragraph :183-209 ("A late fire or thrown round is created as at `action.tick` ... no agent is judged in the catch-up, except by a shockwave part ... Placements, flag throws, grapple casts and melee swings of a late action happen at the produced tick."), the `\pre` on action ticks :210-211, the bounce paragraph :216-219 (the catch-up emits no BounceEvent), the shockwave paragraph :232-240 (recoil and pushes change velocities at the produced tick), declaration :270-272.
- `src/unbound/physics/physics_world.hpp` (`:types`): `AgentStepOutput` (:67-76); `step()` doc :97-150, whose late-action sentence (:143-144) says "every dash and jump impulse is applied at `now`, in performed order (`applyJumps`, `applyDashes`)".
- `src/unbound/physics/physics_world.cpp`: `takeDashes` (:508-510), `takeJumps` then `applyJumps` and `applyDashes` on the whole lists (:561-566), then `flagCarryLoad` and `resolveBodyContacts` integrate the position with the new velocity (:567-574). `applyJumps`/`applyDashes` (`agent_drive.cpp:190-216`) loop over their span, each element updating the running velocity only, so a one-element call per element in the same order is bit-identical.
- `src/unbound/physics/shockwave.hpp` / `.cpp` (`:sim`): `LateShockwaveSweep` (hpp:39-50), `ShotRecoil` (:52-58), `applyShockwavePushes` (doc :60-125, signature :126-135): a late sweep at tick `τ` tests agents "moved back by `velocity * (now - τ)`" (`movedBack`, cpp:99-105; use at cpp:130-138); every push changes velocities at `now`; the owner is a target of a sweep with `bounces >= 1` (the boom jump).
- `src/unbound/physics/projectile.hpp` (`:types`): `resolveProjectileCollisions` (:520-742): resets every round's `scratch.struck_agent` first (cpp:831); a round already `should_despawn` still takes the direct-hit sweep over its `prev_position -> position` (hpp:632-641); agents are mutated in velocity and vitals only. `carryAttachedProjectiles` (:743-755).
- `src/unbound/physics/explosion.hpp` (`:types`): `applyExplosionForce` (:106-114); the agent, free-projectile and deployable parts are independent (`agents` is read only for each target's team).
- `src/unbound/physics/body_contacts.hpp` (`:sim`): `resolveBodyContacts` (:50-157) moves feet by `velocity * k_physics_tick` and resolves every surface; pure. `agent_drive.hpp:72-93`: `startSupport(prev, map, solids, volume).contact.face` is the start face `step()` passes.
- `src/unbound/physics/launch_clearance.hpp:40-62` (`:sim`): `clearLaunchStart(round, author, map, solids)` (declaration :61-62), `\pre` (:44-45) "`author` is the state step() produced this tick for `round.spawn.owner`".
- `unbound/kinematics/tuning.hpp:19-29`: `k_physics_tick` (0.01 s), `k_physics_tick_ns`, `k_gravity` (9810 mm/s²). `unbound/kinematics/suit.hpp:29`: `k_jump_impulse` 4500 mm/s (used below only to check test bounds).
- `src/unbound/physics/midair.hpp:31-40`: `isMidairHit` reads only the target's id, team and `body`.
- Tests that cover today's late behaviour (`k_lags` = {1, 20}, `authored_actions_test.cc:494`):
  - Expected to pass unchanged (they assert horizontal velocity, cooldowns, timers, parts or round state, and the back-dating runs after every pass they observe): `src/unbound/physics/authored_actions_test.cc` `LateApplyTest.ALateDashImpulsesAtTheProducedTickAndReportsTheDash` (:645, a grounded level dash: `dv.z = 0`, no gravity term), `DashGravityLossTest.ALateUpwardDashGetsTheSameUpwardImpulseAsTheDecidedOne` (:754, airborne author: no gravity term), `BoomBlasterCatchUpTest.ALateShotPushesAnAgentOnItsCaughtUpPath` (:2220, no frames: the moved-back rule, unchanged because back-dating runs after `applyShockwavePushes`), `BoomJumpTest.ALateBoomJumpIsReachedByAsManyPartsAsTheInTimeOne` (:2353, counts parts), `LateApplyTest.ALateBouncyRoundCrossingARubberPatchBouncesLikeTheInTimeRound` (:2420); `src/unbound/physics/projectile_origin_test.cc` `ALateRoundKeepsItsFireEventsPositionThroughCatchUp` (:280).
  - Whose vertical velocity the gravity term lowers on purpose, by `min(k_gravity * L * tick, dv.z)`: `LateApplyTest.ALateJumpImpulsesAtTheProducedTickWithABackDatedCooldown` (:778, asserts late `velocity.z` above the no-jump run's: still holds while the suit's jump gain exceeds `k_gravity * 20 * tick` = 1962 mm/s) and `BoomJumpTest.AShotAtTheFloorBesideTheFeetLiftsTheShooterBeyondItsRecoilInTimeAndLate` (:2336, compares the late run's peak `velocity.z` from the applied tick with the recoil alone). If either fails, the in-time path would have shed that velocity to gravity by the applied tick too: the coder rewrites only its late half to compare against the in-time run at the same absolute tick (late author `velocity.z` within `0.05 * |dv| + 10 mm/s` of the in-time author's, `dv` the in-time lift), keeping the test's intent (a late boom jump or jump lifts as the in-time one does), and lists the rewrite in the hand-off. Never loosen a bound to pass.
- Issues: `docs/issues/low-26-10-19-13-late-action-back-dating.md` (decided: back-date late impulses; closes here); `docs/issues/low-26-11-19-11-*.md` (launch cleared from the produced tick's body; kernel half here, closed by part b).
- Status: `docs/status/network.md` line 6 ("Discrete actions are client-authored and accepted late within a window with back-dating"); the orchestrator adds the impulse back-dating and the past-world judgement there.

## Design

Module touched: physics only. New files `src/unbound/physics/late_action.hpp` (data, in `:types`) and `src/unbound/physics/late_judge.hpp` / `.cpp` (pure helpers, in `:sim`). No new dependency edge (`:types` already depends on `//unbound/kinematics:tuning` and `//unbound/state:agent`; `:sim` on `:types`). No thread change: `stepWorld` stays pure in all its arguments.

### Data (`late_action.hpp`, `:types`)

- `LateJudgeFrame { TickPoint tick; std::span<PlayerState const> agents; }`: one past world's agents (the world produced at `tick`, after its whole step), non-owning.
- `LateImpulse { std::uint64_t agent_id; TickPoint tick; Vec3<Speed> velocity_delta; }`: one velocity change a late action made on its own author at the produced tick, belonging to `tick`.

### Helpers (`late_judge.hpp` / `.cpp`, `:sim`)

- `frameAgent(frames, tick, now, agent_id)`: the frame entry used to judge an agent at a past tick, with the presence rule (held at `tick` and in every given frame after it and before `now`, so an agent that died or left and came back in between is never judged against its old life).
- `judgedAt(live, framed)`: the live agent as judged at that past tick: `live` with `live.body` (the whole `AgentBody`) and `live.look.view_yaw`/`view_pitch` taken from `framed`. Its vitals, slots, buckler, melee and everything else stay live, so a hit lands on the agent's present shield and armour.
- `landJudged(live, judged, framed)`: what a judgement did lands on the live agent: every field of `judged` except `live.body` and the two look fields; `live.body.velocity += judged.body.velocity - framed.body.velocity`. Returns that velocity change.
- `backDate(impulses, now, started_supported)`: for ONE author's late impulses of this tick, the summed displacement and velocity change that make changes made at `now` act as of their own ticks (formulas in the API sketch). It takes the whole list so the lag's gravity is counted once per author, not once per impulse (a late jump and a late upward recoil of the same tick would otherwise lose twice the gravity).

### Numbers (all engineering choices derived from the kernel's own integration; no CSV row, no new tuning constant)

Per impulse `i`, with `L_i = (now - impulse_i.tick) / k_physics_tick` and `dv_i = impulse_i.velocity_delta`:
- Displacement `Σ dv_i * L_i * k_physics_tick`. Derivation: an in-time change at tick `a` acts on the position from the step after it, a late one at `now` from the step after `now` (a jump or dash: from its own step in both cases), so the late path is short of exactly `L_i` ticks of `dv_i`.
- Gravity over the lag, once per author, only when the author started the produced tick supported (`prev.live.body.grounded`, the stored end-of-previous-tick support) and at least one impulse lifts (`dv_i.z > 0`): the in-time change would have lifted it off `L` ticks earlier and gravity would have acted on it since, where `L` is the largest `L_i` among the lifting impulses (the earliest lift) and `Z` the sum of their `dv_i.z`. Velocity change z `-min(k_gravity * L * k_physics_tick, Z)`; displacement z additionally `-k_gravity * k_physics_tick² * L * (L + 1) / 2` (the semi-implicit Euler sum of those `L` ticks). With one impulse this is that impulse's own lag and `dv.z`. Example: a late grounded jump (`dv.z = 4500 mm/s`) at `L = 4`: displacement z `180 - 9.81 = 170.19 mm`, velocity z `-392.4 mm/s`; without the gravity term the server's jump would peak about 18 cm above the predicted one. A change too small to stay airborne for the lag (`k_gravity * L * tick >= dv.z`) ends with no upward velocity; the swept move stops the displacement at the ground.
- Friction, drag and other contacts over the lag are not modelled (out of scope). Drag over at most 20 ticks changes a dash-sized velocity by about 1-3 % at the speeds of play (`k_air_drag_per_relative` 1.5e-6 /mm, `suits.hpp:124-131`), hence the test bound `0.1 * |dv| * L * tick + 5 mm` below.

### Kernel changes (`world_step.cpp`, `physics_world.cpp`, `shockwave.cpp`)

1. `stepWorld` gains `std::span<LateJudgeFrame const> late_frames = {}` as its LAST parameter as `main` has it when the coder starts: after PLAN-own-reconcile's `prejudged_agent`, and after PLAN-knock-tolerant-basis's `std::span<std::int64_t const> blind_window_ticks` when that plan merged first (both plans append to the same signature and must not run in parallel; the one that merges second appends after the other's parameter and updates the sketch's declaration accordingly). Frames with a tick at or after the produced tick are ignored. Empty frames: items 4-6 below behave exactly as today.

2. `step()` (physics_world.cpp :561-566): apply the jumps one at a time (`applyJumps` with a one-element span per jump, same order) and then the dashes likewise; for each jump or dash whose `tick < now`, append `LateImpulse{prev.spawn.agent_id, action.tick, velocity after it - velocity before it}` to `AgentStepOutput::late_impulses`. Bit-identical velocities; `late_impulses` is empty in decide mode and for in-time actions. `stepAuthored` returns the output of its final run.

3. The tick's late impulses (a `std::vector<LateImpulse>` local to `stepWorld`): every agent's `outputs[i].late_impulses`; for a fire whose `tick < next.tick`, `LateImpulse{agent id, fire tick, applyShotRecoil's return}` (`ShotRecoil` stays as today); every late impulse the late judgement below records.

4. Catch-up (rewrite `catchUpLateRound`, keep it file-local). Per catch-up step at tick `τ` (from `action.tick` up to but not including the produced tick `P`), in this order:
   a. `stepProjectile` at `τ` as today.
   b. When a frame holds `τ`: a `k_attached` round is carried as `carryAttachedProjectiles` would carry it against the judged copies at `τ` (every live agent with a `frameAgent(late_frames, τ, P, id)`, `judgedAt`).
   c. Expiry (nullopt) and the shockwave sweep record, as today.
   d. When a frame holds `τ` and at least one live agent has a frame entry: `resolveProjectileCollisions(&judged, τ, &{round}, damage_out, next.rules.friendly_fire, attaches out (events_out's, else none), {}, &local_blocks)` where `judged` holds `judgedAt(live, entry)` of every live agent (in `next.agents` order) with an entry. Then `landJudged` each onto its live agent; when that agent is the round's owner and the returned velocity change is non-zero, record `LateImpulse{owner, τ, change}`. A conservative broad phase may leave out agents whose capsule-centre segment at `τ`, grown by `bucklerDomeRadius(suit)` (which exceeds half the capsule height), cannot meet the round's segment grown by its radius plus `contactRule(round, τ).proximity_radius`; the result must equal judging every agent with an entry.
   e. Stop once the round despawns or a hover mine settles (as today). A round that despawned in a step at a tick a frame holds has a "judged end" at `τ` (kept in a tick-local map, round id -> `τ`).
   The live agents are `next.agents` as they are when the spawn loops run (post-step, before the collision passes). DamageEvents, AttachEvents (stamped `τ` by `resolveProjectileCollisions`) and BucklerBlockEvents of the catch-up join the tick's lists in spawn order.

5. Rounds with a judged end take no part in the produced tick's `resolveProjectileCollisions`: remove them from `next.projectiles` before the call and put them back at their former indices after it, so their `struck_agent` survives and they are never swept again against the live agents. (Today such a round enters the tick flagged and sweeps its last catch-up segment against the live agents.)

6. Explosion pass: a round with a judged end at `τ` keeps its `DespawnEvent`, `ExplosionEvent`, rubber patch and explosion record as today (tick `P`, its position). Its blast is two calls: `applyExplosionForce` over the judged copies at `τ` (every live agent with a `frameAgent` entry at `τ`, in `next.agents` order) with an empty projectile list and no deployables, then over an empty agent list with `next.projectiles`, `next.deployables` and the deployable events; both with `&local_blocks` and `&map`. Each judged copy lands on its live agent (`landJudged`); the owner's change is recorded as `LateImpulse{owner, τ, change}`. The midair mark reads the struck agent's judged copy. A round without a judged end: today's single call.

7. Late shockwave sweeps: `applyShockwavePushes` gains trailing `std::span<LateJudgeFrame const> late_frames = {}` and `std::vector<LateImpulse>* late_owner_pushes = nullptr`. A late sweep at `τ` tests and pushes an agent with a `frameAgent(late_frames, τ, now, id)` entry at that entry's swept capsule (`body.prev_position -> body.position`) and push reference point (its capsule centre at `body.position`); every other agent by today's moved-back rule. Pushes and damage still land at `now` on the live agent. Each push a late sweep gives the part's owner is appended to `late_owner_pushes` as `{owner, τ, the push's velocity change}`. `stepWorld` passes its frames and its late-impulse list.

8. Back-dating, once per tick, after every impulse is known: right after the mine chain of the explosion pass and before `cutRopesByDamage` (today `world_step.cpp:733-737`). So every pass of the produced tick (the projectile step, `carryAttachedProjectiles`, every collision pass, `applyShockwavePushes` with its moved-back rule, the mine pass and every blast) sees the author where today's code has it, and only the end of the tick moves it. For each agent of `next.agents` (index-parallel to `prev.agents` there: nothing adds or removes an agent before the death prune) with impulses: `started_supported = prev.agents[i].live.body.grounded`; `backDate` over all its impulses at once; add the velocity change to `body.velocity` (rounded per axis to whole mm/s); when the displacement is non-zero, `body.position = toExactLengthPoint(resolveBodyContacts(toLengthVec(position), displacement / k_physics_tick, suitCapsule(suit), suit mass, startSupport(agent, map, solids, capsule).contact.face, P, map, constraint, solids, next.rubber_patches).feet)`. Only the position takes the sweep's result: velocity, `prev_position`, `grounded` and every other field keep their values (the next step reads the support at the new feet; `grounded` is read only by presentation and placement until then). Impulses of an agent not in `next.agents` are dropped. Accepted side effects of moving at the end of the tick: a round attached to the author trails it by the displacement until the next tick's `carryAttachedProjectiles`, and an overlap the displacement makes with another agent is resolved by the next tick's `resolveAgentCollisions` (only solids stop the sweep).

9. Launch clearance: both `clearLaunchStart` calls (fire, throw) pass, for an action with `tick < P` whose author has a `frameAgent(late_frames, action.tick, P, author id)` entry, that entry instead of the live author; otherwise the live author as today. Keep the `// ISSUE 26-11-19-11` line (part b closes it). `launch_clearance.hpp`'s `\pre` (:44-45) becomes: "`author` is `round.spawn.owner`'s state produced at `round.spawn.spawn_timestamp`: the state step() produced this tick, or for a late round the author's entry in a past world stepWorld was given (see stepWorld's late judgement)" (doc only, in sequencing step 1).

Settled limitation (documented in the `stepWorld` late-judgement paragraph): a frame holds the world as its producer made it, so on the server the late action's own effects on its author (its jump, dash or recoil) are not in the frames; a late round's contact with or blast on its own author, and its launch clearance, are judged against the author's body without them. That body is `dv * L * tick` from the in-time one at most (a jump of 4.5 m/s at a lag of 4 ticks: 18 cm); it matters only for a round fired at the author's own feet or launched beside a wall, and the server stays the truth.

10. Close issue 26-10-19-13: delete `docs/issues/low-26-10-19-13-late-action-back-dating.md` and the `\todo ISSUE 26-10-19-13` line on `catchUpLateRound`.

### Public API sketch

`src/unbound/physics/late_action.hpp` (new, `//src/unbound/physics:types`):

```cpp
/// \brief The agents of one world already produced at `tick` (after its whole step), against which
///   stepWorld judges what a late action did at that tick.
/// \detail Non-owning: `agents` must stay valid for the stepWorld call that receives it. A server
///   hands its recorded history, a client's replay its own predicted and replayed ticks.
struct LateJudgeFrame {
    /// The tick of the world these agents are from (that world's `WorldState::tick`).
    TickPoint tick = tickFromNanos(0);
    /// That world's agents, in its own order (`WorldState::agents`).
    std::span<PlayerState const> agents;
};

/// \brief One velocity change a late action made on its own author at the produced tick, as of
///   the tick it belongs to: agent `agent_id`'s velocity changed by `velocity_delta` (mm/s) for
///   an effect the in-time action would have had at `tick`.
struct LateImpulse {
    /// The author whose velocity changed (`spawn.agent_id`).
    std::uint64_t agent_id = 0;
    /// The tick the change belongs to (the action's tick, or the catch-up tick it happened at);
    /// before the produced tick for a late change.
    TickPoint tick = tickFromNanos(0);
    /// The velocity change itself, already applied to the author at the produced tick.
    Vec3<Speed> velocity_delta{};
};
```

`src/unbound/physics/late_judge.hpp` (new, `//src/unbound/physics:sim`):

```cpp
/// \brief The entry of agent `agent_id` that judges it at the past tick `tick`, or nullptr.
/// \detail Only frames with a tick before `now` count. Returns a pointer into the agents of the
///   first counted frame whose tick is `tick`, at the entry with that `spawn.agent_id`, when
///   every counted frame with a tick after `tick` also holds an agent with that id. nullptr when
///   no counted frame has `tick`, when that frame lacks the id, or when a counted frame with a
///   later tick lacks it (the agent died or left and came back in between: its earlier life is
///   never judged). `tick >= now`: nullptr. Pure.
[[nodiscard]] PlayerState const* frameAgent(std::span<LateJudgeFrame const> frames, TickPoint tick,
                                            TickPoint now, std::uint64_t agent_id);

/// \brief `live` as judged at a past tick: a copy of `live` whose `live.body` (the whole
///   AgentBody) and `live.look.view_yaw`/`live.look.view_pitch` are `framed`'s. Every other
///   field (spawn, vitals, slots, arm, grapple, melee, the rest of the look) is `live`'s. Pure.
[[nodiscard]] PlayerState judgedAt(PlayerState const& live, PlayerState const& framed);

/// \brief Lands on `live` what a judgement did to `judged` (made by judgedAt(live, framed) and
///   then changed): `live` takes every field of `judged` except `live.body`,
///   `live.look.view_yaw` and `live.look.view_pitch`, which stay `live`'s, and
///   `live.body.velocity` gains `judged.live.body.velocity - framed.live.body.velocity`.
/// \return That velocity change (zero when the judgement changed no velocity).
/// \pre `judged.spawn.agent_id == live.spawn.agent_id == framed.spawn.agent_id`.
Vec3<ExactSpeed> landJudged(PlayerState& live, PlayerState const& judged, PlayerState const& framed);

/// \brief What back-dating moves at the produced tick: a displacement of the author's feet and a
///   change of its velocity.
struct LateBackDate {
    /// How far the author's feet move (mm), swept against solids by the caller.
    Vec3<Length> displacement{};
    /// What is added to the author's velocity (mm/s), on top of the impulses themselves.
    Vec3<Speed> velocity_change{};
};

/// \brief The displacement and velocity change that make one author's `impulses`, all applied
///   at the produced tick `now`, act as of their own ticks.
/// \detail `t = k_physics_tick`. Only impulses with `tick < now` count; for each,
///   `L_i = (now - tick) / t` (whole ticks) and `dv_i = velocity_delta`.
///   `displacement = Σ dv_i * L_i * t` and `velocity_change = 0`, except that when
///   `started_supported` and at least one counted impulse has `dv_i.z > 0` (a lift), the lag's
///   gravity is added once: with `L` the largest `L_i` and `Z` the sum of `dv_i.z` over the
///   lifting impulses, `displacement.z -= k_gravity * t * t * L * (L + 1) / 2` and
///   `velocity_change.z = -min(k_gravity * L * t, Z)`. No counted impulse (empty, or every tick
///   at or after `now`): both zero. `started_supported` is the author's support at the start of
///   the produced tick (`prev.live.body.grounded` in stepWorld). `agent_id` is not read.
///   Pure.
/// \pre Every element of `impulses` names the same author.
[[nodiscard]] LateBackDate backDate(std::span<LateImpulse const> impulses, TickPoint now,
                                    bool started_supported);
```

`src/unbound/physics/physics_world.hpp`, `AgentStepOutput` gains (include `late_action.hpp`):

```cpp
    /// Apply mode only: one entry per performed LATE jump and dash (`tick < now`), jumps first,
    /// each kind in performed order: {the agent's id, the action's tick, the velocity that one
    /// impulse added (its own share of applyJumps/applyDashes)}. Empty in decide mode and for
    /// in-time actions. stepWorld back-dates them (world_state.hpp).
    std::vector<LateImpulse> late_impulses;
```

and the `step()` sentence at :143-144 becomes: "every dash and jump impulse is applied at `now`, in performed order (`applyJumps`, `applyDashes` in agent_drive.hpp, one impulse at a time), and each late one is reported in `AgentStepOutput::late_impulses`".

`src/unbound/physics/world_state.hpp` (includes `<span>` and `late_action.hpp`):

```cpp
/// [existing Doxygen, with these changes]
/// Apply path, replace "and then advanced one `stepProjectile` per tick ... no agent is judged in
///   the catch-up, except by a shockwave part (see the shockwave paragraph)." with:
///   and then advanced one catch-up step per tick from `action.tick` up to but not including the
///   produced tick, each with its own tick as clock and against this tick's solids, before the
///   protector pass (see "Late judgement" for what a step at a tick `late_frames` holds judges).
///   Without such a frame no agent is judged in that step, except by a shockwave part.
///   ... A late round's launch is cleared (`clearLaunchStart`) from the author's
///   `frameAgent(late_frames, action.tick, produced tick, author)` entry when there is one, else
///   from the author as stepped this tick.
/// \detail Late judgement (`late_frames`, default none): frames at or after the produced tick
///   are ignored. For a late round, a catch-up step at a tick τ that a frame holds: (a) after its
///   stepProjectile, an attached round is carried as carryAttachedProjectiles carries it against
///   the judged copies at τ; (b) the round is resolved by `resolveProjectileCollisions` at τ,
///   alone, against `judgedAt(live, entry)` of every agent of this tick (stepped, before the
///   collision passes) with an entry `frameAgent(late_frames, τ, produced tick, id)`, in agent
///   order, with this tick's friendly-fire rule and no flags; then `landJudged` lands each copy
///   on its agent: its damage, overcharge, buckler and every other change at the produced tick,
///   its velocity by the copy's change; its position never moves. The events go to this tick's
///   `damage`, `attaches` (stamped τ) and `buckler_blocks` in spawn order. A round that despawns
///   in such a step ends its catch-up there ("judged end" at τ): it takes no part in this tick's
///   `resolveProjectileCollisions` (its `struck_agent` is kept), and its blast at the produced
///   tick (DespawnEvent, ExplosionEvent, rubber patch and explosion record as for any round)
///   reaches the agents as judged copies at τ (agents with an entry; the others are not reached)
///   and the projectiles and deployables as they are; each copy lands as above; its midair mark
///   reads the struck agent's copy. A shockwave part's catch-up sweep at τ tests an agent with an
///   entry at that entry's swept capsule (see applyShockwavePushes). With no frames, or no frame
///   for a step, the result is exactly that of the same call without frames. An in-time action
///   never reads the frames.
/// \detail Back-dated late impulses: every velocity change a late action (tick before the
///   produced tick P) makes on its own author this tick is a LateImpulse at the tick it belongs
///   to: each late jump and dash (`AgentStepOutput::late_impulses`, at the action's tick), a late
///   shot's shockwave recoil (the fire's tick), a late round's contact with its author in a
///   judged catch-up step and its judged-end blast on its author (τ), a late shockwave sweep's
///   push on the part's owner (the sweep's tick). Once per tick, after the explosion pass's mine
///   chain (so every earlier pass of this tick sees the author where it was without
///   back-dating), each author with late impulses moves, in addition to the velocity changes
///   themselves, by `backDate(its impulses, P, its body.grounded in prev)` (late_judge.hpp): the
///   velocity change is added to its velocity (rounded per axis to whole mm/s), and the
///   displacement is swept from its position with `resolveBodyContacts` (its capsule, mass and
///   start face, at P, against this tick's solids and rubber patches); only the resulting feet
///   are kept (`prev_position`, `grounded` and every other field unchanged). An agent with no
///   late impulse is untouched; an in-time action makes none. Without frames, a late round's
///   contact or blast on its author happens at P against the live author and is not back-dated.
/// \detail Frames hold each world as its producer made it: on a server the late action's own
///   effects on its author are not in them, so a late round's self-contact, self-blast and launch
///   clearance are judged against the author's body without those effects (at most `dv * lag`
///   away).
/// \pre [unchanged] Every authored action has `tick <= the produced tick` and `tick >= the
///   produced tick - k_action_late_window_ticks ticks`; every authored action has `seq != 0`.
WorldState stepWorld(WorldState const& prev, WorldInput const& input, GameMap const& map,
                     WorldStepTiming* timing_out = nullptr, WorldStepEvents* events_out = nullptr,
                     std::vector<AgentDebugSample>* debug_out = nullptr,
                     std::optional<std::uint64_t> prejudged_agent = std::nullopt,
                     std::span<LateJudgeFrame const> late_frames = {});
```

The shockwave paragraph's last sentence becomes: "The recoil and the pushes both change velocities at the produced tick; for a late shot the recoil and a late sweep's push on its owner are also back-dated (see Back-dated late impulses)."

`src/unbound/physics/shockwave.hpp`, `applyShockwavePushes` (doc additions; signature gains two trailing defaulted parameters):

```cpp
/// \detail Late frames (`late_frames`, default none): a late sweep at τ tests and pushes an agent
///   for which `frameAgent(late_frames, τ, now, agent_id)` gives an entry at that entry's capsule
///   (swept from its `body.prev_position` to its `body.position`) with that entry's capsule
///   centre at `body.position` as its push reference point, instead of moving the agent back;
///   every other agent is moved back as above. Its push and damage still land at `now` on the
///   agent in `agents`. Empty `late_frames` gives exactly the result without it.
/// \detail `late_owner_pushes` (optional): receives one `LateImpulse{p.spawn.owner, τ, the
///   velocity change}` per push a late sweep at τ gives the part's own owner, in push order;
///   nullptr skips it. Never affects the result.
void applyShockwavePushes(std::vector<ProjectileState>& projectiles,
                          std::vector<PlayerState>& agents, std::span<FlagState const> flags,
                          SessionRules const& rules, TickPoint now,
                          std::span<LateShockwaveSweep const> late_sweeps,
                          std::span<ShotRecoil const> shot_recoils,
                          std::vector<DamageEvent>& damage_out,
                          std::vector<PlantedFlagPush>& planted_out,
                          std::vector<BucklerBlockEvent>* block_out = nullptr,
                          std::span<LateJudgeFrame const> late_frames = {},
                          std::vector<LateImpulse>* late_owner_pushes = nullptr);
```

### Blast radius

Measured with `bazel query 'rdeps(//..., <target>)' | wc -l` on current main:
- `//src/unbound/physics:types` (new `late_action.hpp`, `physics_world.hpp`, `world_state.hpp`): 374.
- `//src/unbound/physics:sim` (new `late_judge.hpp`, `shockwave.hpp`, the `\pre` of `launch_clearance.hpp`): 361.

`physics_world.hpp` and `world_state.hpp` are included by most of the tree. Sequencing step 1 makes every header edit (new data header, the `AgentStepOutput` field, both new defaulted parameters and their Doxygen, the `launch_clearance.hpp` `\pre`) in one commit with no behaviour, so the wide rebuild happens once; later steps touch `.cpp` files and the small new `:sim` header only.

Expected size: 11 production files (late_action.hpp, late_judge.hpp, late_judge.cpp, BUILD.bazel, physics_world.hpp, physics_world.cpp, world_state.hpp, world_step.cpp, shockwave.hpp, shockwave.cpp, launch_clearance.hpp (doc only); the BUILD edit adds the two headers and the source) plus the issue file deletion; one module; about 100-130 coder turns.

### Derived data

- Kernel identity hash (`src/unbound/physics/kernel_identity_test.cc`, `k_kernel_identity_hash` and `k_ski_lock_identity_hash`): unchanged. Both scenarios step only deciding inputs (no authored action list, checked: no `AgentAction` in the file), and every change here acts only on late authored actions or on given frames; `step()`'s one-at-a-time impulses are bit-identical. The edit rule in the test's header comment allows a behaviour plan to re-pin, but nothing here moves either hash: a moved hash means the change leaked into the in-time path and is a defect to fix, not to re-pin. `unbound/common/game_version.hpp` untouched.
- Snapshot format, wire, `WorldInput` serialization, replay format: unchanged (no state or input field changes; `LateImpulse` and frames live only inside one `stepWorld` call).
- Golden and pinned tests: no golden file. The late-apply tests listed in Current state pass no frames; those in its first list are expected to pass unchanged, and the two in its second list may need their late half rewritten as stated there (the gravity term lowers a late lift's vertical velocity on purpose).
- Hold tables, layouts, baked maps: none.

## Acceptance criteria

- `late_action.hpp` exists in `//src/unbound/physics:types` with `LateJudgeFrame` and `LateImpulse` as sketched; `late_judge.hpp`/`.cpp` exist in `//src/unbound/physics:sim` with `frameAgent`, `judgedAt`, `landJudged`, `LateBackDate`, `backDate` and their Doxygen as sketched.
- `stepWorld` and `applyShockwavePushes` have the trailing defaulted parameters as sketched; every existing caller compiles unchanged.
- `backDate` returns exactly the formulas of the sketch for every input class (checked by tests), with the lag's gravity counted once per call whatever the number of lifting impulses.
- An author with a late jump and a late upward shockwave recoil in the same produced tick (grounded at its start) loses the lag's gravity once: its vertical velocity at the produced tick lies within `0.05 * |dv| + 10 mm/s` of the in-time path's (dv the summed in-time lift).
- `step()` applies jumps and dashes one impulse at a time and fills `AgentStepOutput::late_impulses` for late ones only.
- A late jump on a flat floor, every suit, lag L in {1, 3, 10, 19} ticks, no frames: the author's position at the produced tick lies within `0.1 * |dv| * L * k_physics_tick + 5 mm` of the in-time path's author position at that tick, and its vertical velocity within `0.05 * |dv| + 10 mm/s` (dv = the in-time path's velocity gain on its jump tick: the decided step's author velocity minus that of the same step without the jump). Without back-dating the gap would be about `|dv| * L * tick - k_gravity * tick² * L(L+1)/2` (about 396 mm at L = 10 against a bound of 50 mm), so the bound discriminates.
- A late airborne dash (author in free fall high above the floor), every suit, the same lags: position within `0.1 * |dv| * L * k_physics_tick + 5 mm` of the in-time path's.
- A late dash toward a wall closer than `|dv| * L * tick`: the author ends outside the wall (capsule not overlapping it).
- A late shockwave shot whose parts never reach the shooter: the shooter's position at the produced tick within `0.1 * |dv| * L * k_physics_tick + 5 mm` of the in-time path's (dv the recoil).
- With frames: a late round whose catch-up step at τ meets an agent's frame capsule hits that agent: a `DamageEvent` from the author on it at the produced tick, its armour plus shield lower than in the same step without the shot, its position equal to that step's (only velocity and vitals change); with empty frames the same late round does not hit it (the live agent stands elsewhere).
- With frames: an exploding round whose catch-up ended on a frame agent blasts it at the produced tick although the live agent is beyond the blast's reach of the hit point.
- An agent missing from any frame after τ is not judged at τ.
- With frames that hold no agent the round meets, or with no frame for its catch-up ticks, the result is byte-identical (`serializeWorldState`) to the call without frames; an input with only in-time actions gives a byte-identical result with or without any frames.
- A late shot by an author who moved past a wall after the shot's tick, with a frame holding the author at the shot's tick: the round's state at the produced tick equals the in-time path's round (same id) at that tick.
- A late shockwave sweep tests an agent with a frame entry at that entry's capsule (pushed although the live agent is elsewhere); without frames the moved-back rule is unchanged (`BoomBlasterCatchUpTest` passes unchanged).
- `docs/issues/low-26-10-19-13-late-action-back-dating.md` and its `\todo ISSUE 26-10-19-13` line are gone; the `// ISSUE 26-11-19-11` line is still there.
- `bazel test //src/unbound/physics:kernel_identity_test` passes and `git diff main -- src/unbound/physics/kernel_identity_test.cc unbound/common/game_version.hpp` is empty.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

New test file `src/unbound/physics/late_judge_test.cc` (helpers) and new world-level cases in `src/unbound/physics/authored_actions_test.cc` or a new `src/unbound/physics/late_action_world_test.cc` (tester's choice), each with its `cc_test` in `src/unbound/physics/BUILD.bazel`.

- `backDate`: classes for one impulse: `tick >= now` (zero, zero); empty span (zero, zero); not supported (displacement `dv * L * t` per axis, zero velocity change) for dv.z positive, zero and negative; supported with `dv.z <= 0` (no gravity term); supported with `dv.z > 0` and `k_gravity * L * t < dv.z` (gravity term, velocity z `-k_gravity * L * t`); supported with `k_gravity * L * t >= dv.z` (velocity z `-dv.z`). Classes for several impulses: displacements add; two lifting impulses at different lags (gravity once, with the larger lag and the summed `dv.z`); a lifting and a non-lifting one (the non-lifting one's lag does not set `L`); one impulse at or after `now` among counted ones (ignored). Boundaries L = 1 and L = k_action_late_window_ticks. Assert the exact formulas (doubles compared within 1e-9 relative).
- `frameAgent`: no frame at `tick`; frame lacks the id; a later frame lacks the id; a frame at or after `now` lacking the id is ignored; `tick >= now`; duplicate frames at `tick` (the first wins); the found pointer addresses the entry inside the frame's span.
- `judgedAt` / `landJudged`: the five-part split (body and view from the frame, everything else live); landing keeps the live body except the velocity delta; a judgement that changes vitals (armour, shield, overcharge) lands them; the returned change equals the velocity delta.
- `stepWorld`, back-dating (no frames): late jump (grounded, every suit, L in {1, 3, 10, 19}), late airborne dash, late dash into a wall, late shockwave recoil, late jump plus late upward recoil in one tick (gravity once), each against the in-time path with the bounds of the acceptance criteria. The airborne dash class includes a straight-up dash (thrust z +1, as `DashGravityLossTest` sets up): an author that was not supported gets no gravity term, so it too stays within the bound (a wrongly applied gravity term would put it about `k_gravity * tick² * L(L+1)/2` low, 186 mm at L = 19).
- `stepWorld`, judgement (frames built by the test, the app-like way: step the world without the shot from the action's tick to the tick before the produced tick, collect each world as a frame, then step the produced tick with the late action and those frames; and the constructed way: frames whose agents the test places directly): direct hit on a frame target that the live agent has left; blast of a judged end; bouncing contact on a frame target (unarmed shell); proximity detonation near a frame target; a sticky round attached to a frame target rides the live agent at the produced tick (its position is the live agent's position plus its attach offset); the owner's own late blast (a disc at its feet, the in-time comparison within `0.1 * |dv| * L * tick + 20 mm`); the presence rule; byte equality without effective frames; byte equality of an in-time-only input with arbitrary frames; launch clearance from the frame author.
- `applyShockwavePushes`: a late sweep with a frame entry pushes that agent where the moved-back rule would miss; `late_owner_pushes` receives the owner's push of a late sweep with `bounces >= 1` and nothing for an in-time sweep.
- Smoke scenario: the app-like judgement test above, driven only through `stepWorld` with the frames the server would hold.
- Must not be tested: tuning values (jump or dash impulse sizes, damage amounts, drag), the broad phase, exact event order within one tick beyond what the contract states, any call-twice determinism.

## Playtest steps

- P-NET-77 Late own impulses under jitter. One machine: `sudo tc qdisc add dev lo root netem delay 40ms 30ms distribution normal` (remove with `sudo tc qdisc del dev lo root`). Terminal 1: `./play --host`. Terminal 2: `./play --connect 127.0.0.1`. On the joiner, medium suit, default keys, flat ground: 20 standing jumps, 20 dashes on the ground and 20 in the air (jetting), then with `boom_blaster` in the large slot 10 boom jumps (look about 85 degrees down at your feet and fire), then with a disc launcher 10 disc jumps at your feet.
  - Correct: every jump, dash, boom jump and disc jump follows one smooth arc, the same as with the `tc` rule removed; nothing tugs the body back or down a moment after the impulse.
  - Wrong: several per minute are pulled back or down within about a quarter second and then catch up (a rubber band), or a jump lands visibly short.
  - Over-corrected: a moment after the impulse the body is pushed further up or forward than the arc it was on (a lurch), or jumps peak visibly higher than with `tc` removed.

Supersedes no existing step (P-WPN-31's "Lagged" sub-step tests a steady 100-200 ms ping, not late actions, and stays).

## Amendments after review round 1

- Ground friction over the lag: `backDate` models ground friction for the ground-tangential part of the impulses of an author that started supported and stays on the ground in the model (no lifting impulse, or the gravity term consumes the whole lift). It uses the kernel's linear rate `groundFrictionCoeff(suit)` as a per-tick factor r: displacement `dv_t * t * sum(r^j)` over the lag, velocity change `-dv_t * (1 - r^L)`, the exact sum index from `step()`'s order of impulse, friction and integration. A skiing author keeps the no-decay rule; stiction is ignored. Acceptance: a late level ground dash (every suit, L in {1, 3, 10, 19}) and a late grounded level shockwave recoil meet the same bound as the airborne cases.
- A judged catch-up hit never moves `last_damage` before the produced tick: catch-up damage that lands on the live agent leaves its `last_damage` at the produced tick at the earliest.
- A judged-end round stays out of the produced tick's `carryAttachedProjectiles` as well as `resolveProjectileCollisions`, so its blast centre is where it was carried at its judged tick.
- A round has a judged end only in a catch-up step where at least one live agent has a frame entry (item 4d's rule; item 4e follows it), so frames that hold nobody give the no-frames bytes for exploding rounds too.
- For part b: the frame lookups are linear per call (`frameAgent`, `judgedAgentsAt`); part b adds an id-indexed presence check per frame or a broad phase before it hands in frames.

## Amendments after the fix round

- `backDate` for a `started_supported` author is no longer a closed form: it runs the in-time path tick by tick from the earliest counted tick to `now`, in `step()`'s order (ground friction or gravity, in-step impulses, integration with the height above the support kept in whole mm and a landing that removes the fall, after-step impulses such as recoils and pushes), and returns that path's contribution minus the late one. Each `LateImpulse` names its stage in the tick (`k_in_step` or `k_after_step`). A change into the support bounces off it as a landing does: when the unrounded height goes below the support, the normal part of the velocity is reflected at `k_impact_bounce_fraction`, which can lift the author off (a disc blast at the owner's feet). An airborne author keeps the lag-displacement-only rule. Gravity over a lift is still counted once per author. The `backDate` test classes follow `late_judge.hpp`'s Doxygen: supported vertical displacements within half a mm per modelled tick, and exact formulas elsewhere. The world-level bounds of the acceptance criteria stand unchanged.
- The back-dated author's stored `grounded` follows the back-dated pose, because the next tick's `stepWorld` reads it as `started_supported`. `backDate` reports `lifted_off` (the model ends more than `k_ground_epsilon_mm` above the support), which clears it. Otherwise an author that started grounded and was moved is re-judged by `startSupport` at its new feet, and a skiing author keeps its stored value. An airborne author's flag is unchanged. Impulse ticks of a supported author lie on `now`'s tick grid (`\pre`).

## Sequencing

1. Headers, no behaviour: `late_action.hpp` (new, added to `:types` `hdrs`), the `AgentStepOutput::late_impulses` field, the trailing parameters of `stepWorld` and `applyShockwavePushes` with their full Doxygen (the new parameters stay unused in this commit), the `launch_clearance.hpp` `\pre`. One commit; this is the wide rebuild.
2. `late_judge.hpp` and `late_judge.cpp` with `frameAgent`, `judgedAt`, `landJudged`, `LateBackDate`, `backDate` (added to `:sim` `hdrs` and `srcs`).
3. `step()`: one-at-a-time impulses and `late_impulses`.
4. `world_step.cpp`: the late-impulse list, recoil impulses, the back-dating point after the mine chain.
5. `world_step.cpp`: the judged catch-up (attach carry, judgement, judged ends), the hold-out around `resolveProjectileCollisions`, the split blast, launch clearance from the frame author.
6. `shockwave.cpp`: frame capsules for late sweeps and `late_owner_pushes`; `stepWorld` passes both.
7. Close issue 26-10-19-13 (delete the issue file and the `\todo` line).

Runs after PLAN-own-reconcile has merged (both edit `world_state.hpp` and `world_step.cpp`; this plan appends after its `prejudged_agent`). Not in parallel with PLAN-knock-tolerant-basis (it also appends a parameter to `stepWorld` and edits `world_state.hpp`'s apply-path paragraph and `world_step.cpp`); whichever merges second rebases on the other, `late_frames` staying the last parameter if this plan is second. Disjoint from PLAN-net-adaptive-resend-{a,b,c}, PLAN-correction-blending-{a,b}, PLAN-own-shot-feedback and PLAN-provisional-hit-marker (none edits `src/unbound/physics/` beyond one comment in correction-blending-a): may run in parallel with them. Part b runs after this part.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none needed: the bounds follow from the kernel's integration rule and the drag coefficient; no geometric premise).
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist (P-NET-77: PLAYTEST.md stops at P-NET-50 and the uncommitted plans use ids up to P-NET-76); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld` in all its arguments, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
