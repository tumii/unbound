# PLAN-remote-rounds-prediction: Remote rounds the client knows enter its prediction, so knocks from them are predicted

Status: ready
Pair: high
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md (section 3, decision S7: "yes, B. A round's trajectory is fixed once its fire event spawns it, so predicting it does no repeated harm"; S4: no rewind of remotes) plus the audit docs/reports/2026-12-10-netcode-16v16-audit.md (row 30, N61). Developer rule: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth; the truth is with the server; remotes are NOT rewound and never shown in the past (no lag compensation of other players)."
Concept sources: guidance/unbound - netcode.csv rows "(user): local filter gets updated continuously with local input and as often as possible by server data", "hit-dection: based on uncertainties; preliminary by client but ground-truth is the server's state". No guidance/deviation-*.md touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On a joined client, a remote player's disc or grenade that hits you pushes you in the prediction at the tick it bursts, instead of arriving one snapshot later as a correction. Today the prediction holds only the remote rounds that were alive at the last full snapshot (one in four), so some remote knocks are predicted and most are not, and the ones that are not glide in late. After this plan every remote round the client has learned of (from its fire event) flies in the prediction from the tick the client learned of it, on the trajectory the fire event fixed, and its effect is applied once: no snapshot brings it back after the prediction ended it. The drawn round ends exactly where the prediction ended it. Deaths stay the server's: a remote round never removes a player from the prediction.

## Scope

- In:
  1. `RemoteProjectileReconstructor::newRounds()`: each tracked round the prediction can hold (`isPredictableRemoteRound`: agent-minted id, not a beam, not a hover mine) and that was never hidden is listed once, at the first `step()` that publishes it at or after its fire tick, with its truth state (what `projectiles()` holds). `relist()` makes every such round eligible again (after a Welcome rebuilds the client).
  2. The reconstructor's contact judge for listed rounds is the prediction: a round listed by `newRounds()` and never hidden takes no contact test of its own (`PLAN-remote-catch-up-a`'s sweep); it hides only on a contact the session notes with `notePredictedContact`, from `PredictedTick::fed_round_contacts`.
  3. `GameClient` gets a remote-round source: `k_snapshots` (today's behaviour, the default) or `k_feed`. In `k_feed`, remote agents' rounds (agent-minted ids not owned by the local agent) enter the prediction only through `addRemoteRounds`, never from a snapshot; they are kept in the predicted history of `PLAN-own-reconcile` and seeded from it on every snapshot apply (full, lean and incomplete); a round added at tick J is re-added at J by every replay that runs through J.
  4. `endOwnRound` becomes `endRound`; the joined session calls it for the end events of remote agents' rounds too.
  5. Kill guard (`k_feed` only): a predict or replay step in which a remote agent round's damage removes an agent is redone without the remote agent rounds that damaged a removed agent, until no remote agent round removes one.
  6. `PredictedTick::fed_round_contacts`: the remote rounds a forward step ended on (or attached to) an agent.
  7. The joined session (`client_session.cpp`) switches its client to `k_feed` at both builds and calls `relist()` after the main-loop rebuild; after every `predict` it notes the step's `fed_round_contacts` with the reconstructor before stepping it, feeds `newRounds()` to `addRemoteRounds` after every reconstructor step at the client's tick, and ends remote rounds on their `k_explosion`/`k_despawn` events.
- Out (non-goals and follow-ups):
  - Local play with simulated ping (`local_session.cpp`) keeps `k_snapshots`: it has no reconstructor and draws remote rounds from the prediction.
  - Dropping projectiles from full snapshots (audit plan B, a wire change). This plan stops reading remote rounds from them, but they still carry the rounds.
  - Leading the blast of a remote round the prediction ended on an agent (`PLAN-remote-catch-up-a` keeps hidden rounds out of `leadableDetonations()`; the server's blast arrives on the catch-up clock). Predicting a sticky round's attach from the server's `k_attach` in the prediction.
  - Predicting a remote round's effect before the client knows it (the RTT + 20-70 ms catch-up window after its fire tick). Seeding replays from the reconstructor's past truth states is not done: the replay runs through the same join tick as the forward prediction, so a correct prediction reconciles to itself.
  - Re-adding a remote round that the prediction ended. That includes one ended on a mispredicted remote that the server says missed: the prediction never applies a round's harm twice.
  - A predicted hurt sound or other new cue for remote hits on the ego. The predicted damage direction already follows from `notePredictedDamage` (game_client.cpp:317-322), whose entries keep the snapshot's fold from repeating it.
  - A cheaper replay (audit #29b). Playtest step P-NET-76 measures the cost first.
  - Any change to physics, the kernel, the wire, the snapshot format, serialization, the server or the host.

## Current state

Read on current `main` (`95f4393`). Seven plans land before this one and move these lines; the names below stay valid. Read each of them on main before starting:
- `PLAN-own-reconcile` adds the predicted history, `endOwnRound`, the ended-round removal and the replay marker (`prejudged_agent`).
- `PLAN-own-shot-feedback` adds the `PredictedTick` fields `local_blocked_hit`, `fires` and `explosions` (all filtered to the local owner) and the `session.client_reconcile` scope.
- `PLAN-correction-blending-a/-b` add the ego and remote render offsets and remote look smoothing.
- `PLAN-provisional-hit-marker` reads `PredictedTick::local_hit`.
- `PLAN-remote-catch-up-a` adds the reconstructor's hide on a predicted agent contact: per-tick contact targets from the agents passed to `step()`, `Tracked::hidden_since`/`contact_state`/`contact_published`/`ever_hidden`, the contact state output once with `should_despawn`, the un-hide after round trip + 120 ms, the contact test `firstAgentContact` (`client/round_contact.hpp`), `setRoundTrip` and `leadableDetonations()`. Its Out list says this plan must note that a hidden round is absent from `projectiles()`.
- `PLAN-remote-catch-up-b` adds `presentedProjectiles()` (the drawn rounds) and keeps `projectiles()` as the truth; its Out list says S7 reads `projectiles()`.

Code on `95f4393`:
- `src/unbound/client/game_client.hpp` / `.cpp` (`//src/unbound/client:game_client`):
  - `PredictedTick` (hpp:34-41) is filled in `predict` (cpp:80-120). The one `stepWorld` call is at cpp:88-89, `m_world = std::move(next)` at cpp:91, `notePredictedDamage` at cpp:92. Remote agents get carried controls and no actions (`buildInput`, cpp:59-78), so the prediction never spawns a remote agent's round by itself.
  - `applySnapshot` (cpp:176-294, doc hpp:114-164): `m_world = authoritative` (cpp:201) adopts every projectile of a full snapshot, the remote agents' rounds included. A lean call saves the predicted projectiles (cpp:194-200) and puts them back after the replay (cpp:285-293). After `PLAN-own-reconcile`, a lean or incomplete call with a history hit seeds the replay's rounds from the history frame at S (its Design, "Client: lean and incomplete applies", steps 1-6, is what this plan extends). A full call starts from `authoritative` as given.
  - The replay loop is at cpp:249-271. After `PLAN-own-reconcile`, every replayed step removes rounds ended by `endOwnRound` and appends the step to the history.
  - The prediction world therefore holds remote rounds only as of the last full snapshot (`k_full_snapshot_period = 4`, `server/game_host.hpp:450`). It steps them against predicted agents, where they push and damage, but they are never drawn (`client_session.cpp:1280-1286` draws the reconstructor's rounds plus own rounds). Rounds fired since the last full are absent until the next one (audit #30 / N61).
- `src/unbound/client/remote_projectile_reconstructor.hpp` / `.cpp` (`//src/unbound/client:remote_projectile_reconstructor`):
  - `ingest` seeds a tracked round from a remote `k_fire` one tick before its fire tick (cpp:24-56) and skips own fires (cpp:25). Remote turret rounds (owner the placer, `k_deployable_projectile_id_flag` ids) are tracked too.
  - `step(now_tick, ..., agents, ...)` catches every round up to `now_tick` with `stepProjectile` against map solids, deployables and rubber patches (cpp:137-170, the call at :140). On main it never tests agents (after `PLAN-remote-catch-up-a` it does, see above); `agents` is used for `owner_team` (cpp:107-112) and for carrying attached rounds (cpp:154-158).
  - The output is rebuilt at cpp:181-187, where every remaining round is marked `published`.
  - A published round is erased on its `k_despawn`/`k_explosion` (cpp:85-86). An unpublished one ends deferred (cpp:82-84, :132-134, :173-176).
  - `projectiles()` (hpp:159) is the truth set. The reconstructor's tests are in `remote_projectile_reconstructor_test.cc` (helpers `makeFireEvent`, `makeDespawnEvent`, `makeExplosionEvent`, :35-57).
- `stepWorld` (`src/unbound/physics/world_step.cpp`):
  - Drops the previous tick's `should_despawn` rounds when it carries projectiles forward (:276-283), so every round of a result with `should_despawn` ended in that step.
  - The protector pass (:486-501) predicts turret rounds (`k_deployable_projectile_id_flag` ids, `unbound/game/deployable.hpp:50`) and fires at the closest hostile large projectile. Flag rounds carry `k_flag_projectile_id_flag` ids (`unbound/game/flag.hpp:32`).
  - Steps every projectile with `stepProjectile(projectile, map, next.tick, constraint, solids, next.rubber_patches)` (:526-531), then turns a settled hover mine into a deployable minted from the predicted `next_deployable_id` (:565-578), then judges agents in `resolveProjectileCollisions` (:587-589). A round that ends on an agent's capsule gets `scratch.struck_agent` (`unbound/state/projectile.hpp:174`). A sticky round on an agent is `k_attached` with `live.attached_agent` (:119).
  - A round's blast is applied in the same step it is flagged (:641-689); every `DamageEvent` of a round's direct hit or blast carries the round's id in `projectile_id` (`unbound/state/events.hpp:115-119`; `physics/projectile.cpp:1088-1100`, `world_step.cpp:676-678`). Dead agents (`armor <= 0`) are erased from the result (:859).
- Joined session (`src/unbound/session/client_session.cpp`):
  - The client is built at :358 (handshake Welcome) and :686 (main-loop Welcome). The reconstructor is declared at :481, after the handshake, and rebuilt only on a reconnect, a first real agent id or a map change (:729-735); an ordinary respawn rebuilds the client from `mergeWelcomeWorld` (:680-687) and keeps the reconstructor.
  - `k_game_events` feeds the reconstructor, the explosion feed and sounds (:895-914). After `PLAN-own-reconcile` it also calls `endOwnRound` for own `k_explosion`/`k_despawn`.
  - The newest snapshot is applied after the receive drain (:971-986, `apply_authoritative` :555-583), so end events delivered in the same drain reach the client first.
  - The predict loop (:1161-1208) steps the reconstructor to `client->tick()` right after every `predict` with the predicted world's agents (:1181-1195, the call at :1185). When no predict step ran, the publish block steps it once (:1253-1268, the call at :1260).
  - `observe_rounds` (:535-545) and the drawn `own_shots` (:1241-1243) take only predicted rounds whose owner is the local agent, so remote rounds in `client->state()` are never drawn or observed twice.
  - A predicted ego death erases the ego from `client->state()`. `has_body` then turns false (`session_view.cpp:59-63`, `client_session.cpp:1085-1086`), and the published bodiless kind follows `worldHasAgent(render_world, ...)` (:1290-1296), which shows the bodiless view.
- Status: `docs/status/network.md`, "Netcode and prediction", bullet "Remote rounds are re-simulated from fire events" (the orchestrator updates it). No issue file covers #30: `grep -rln 'N61\|remote rounds' docs/issues/` finds none.

## Design

Modules touched: `client` (reconstructor and game_client) and `session` (wiring and doc). No new module edge (client -> game, client -> kinematics are allowed, `scripts/dependency_rules.txt:20`, :603). New target deps:
- `//src/unbound/client:remote_projectile_reconstructor` -> `//unbound/game:deployable`, `//unbound/game:flag` (for `isAgentMintedProjectileId`).
- `//src/unbound/client:game_client` -> `:remote_projectile_reconstructor` (for `isAgentMintedProjectileId` and `isPredictableRemoteRound`; no cycle: `bazel query 'deps(//src/unbound/client:remote_projectile_reconstructor) intersect //src/unbound/client:game_client'` is empty), and `//unbound/kinematics:projectile` (for `projectileBehavior` and `settledHoverMine`'s header) when not yet present.

No thread changes: everything runs on the client session's loop thread, like today's predict and reconstructor calls.

### Terms

- Agent-minted id: `isAgentMintedProjectileId(id)`: neither `k_deployable_projectile_id_flag` (bit 63) nor `k_flag_projectile_id_flag` (bit 62) is set.
- Predictable remote round: `isPredictableRemoteRound(round)`: agent-minted id, body not a beam kind (`isBeamProjectile(projectileBody(round))`, resolved within a tick), impact behaviour not `k_hover` (`projectileBehavior(round) != weapon::ImpactBehavior::k_hover`). Hover mines are excluded in flight too: a joined mine that settles in the prediction would become a phantom mine deployable minted from the predicted `next_deployable_id` (world_step.cpp:565-578), which could blow up on a predicted agent besides the server's mine.
- Remote agent round: `isRemoteAgentRound(round, local_agent_id)`: agent-minted id and `spawn.owner != local_agent_id`. Turret rounds, flag rounds and own rounds are never remote agent rounds; their handling is unchanged.
- Join: a remote agent round that `addRemoteRounds` added to `state()` at tick J (`state().tick` at the call), with its state as added. GameClient keeps a private list of join records `{J, state}`.

### Reconstructor: `newRounds()`, `relist()` and the contact judge

- `Tracked` gains `bool listed = false` and `std::optional<std::pair<TickPoint, Vec3Point<ExactLength>>> predicted_contact`.
- At the end of `step()`, after rebuilding `m_output`, `m_new` is rebuilt in `m_output` order: every round of `m_output` with `!listed`, `!ever_hidden`, `isPredictableRemoteRound`, and `spawn.spawn_timestamp <= now_tick`; each gets `listed = true`. A contact-state output of `PLAN-remote-catch-up-a` (a round hidden in this step) is never listed, because its round has `ever_hidden`. `reset()` clears `m_new`; `ingest()` does not touch it.
- So a round is listed once, at the first `step()` that publishes it at or after its fire tick. Never listed: a round removed before such a step (it ended unseen, or the server's end event arrived first), a round hidden by the reconstructor's own sweep before it was listed (it stays out of the prediction even after an un-hide), turret and flag rounds, beams and hover mines. A round published with a fire tick after `now_tick` waits until a `step()` reaches its fire tick.
- `relist()`: every tracked round gets `listed = false` and its `predicted_contact` dropped; `m_new` is unchanged. The next `step()` lists again every round the rule above admits. The session calls it after a Welcome rebuilds the client, whose new prediction holds no remote round.
- Contact judge (extends `PLAN-remote-catch-up-a`'s "Hide on predicted contact"):
  - A round with `listed && !ever_hidden` at the start of its catch-up takes no `firstAgentContact` test. When its catch-up steps it to the tick of its `predicted_contact`, it is hidden there exactly as part a hides on its own contact: `hidden_since` = that tick, `ever_hidden = true`, `contact_published = false`, `contact_state` = its stepped state at that tick with `position` = the noted point and `should_despawn = true`; that tick's bounce and detonation are not reported. The noted contact wins over a solid hit or expiry found in the same tick (the prediction's agent contact happened on the round's path that tick). Part a's output, un-hide, end and `unseenEnded()` rules then apply unchanged.
  - Every other round (never listed, or un-hidden after a hide) is contact-tested by part a's sweep as before. An un-hidden listed round is no longer in the prediction (the prediction ended it), so the reconstructor judges it again.
  - `notePredictedContact(id, tick, point)` stores the contact on the tracked round with that id when it is `listed`, not hidden, and `stepped_to < tick`; otherwise the call changes nothing. A later note for the same round replaces an earlier one. `reset()` drops every note with the rounds.
- The contract is on behaviour: `newRounds()` lists truth states (`projectiles()`), never `presentedProjectiles()`.

### GameClient: the source switch

- `enum class RemoteRoundSource : std::uint8_t { k_snapshots, k_feed };` member `m_remote_source = k_snapshots`.
- `setRemoteRoundSource(k_feed)` erases every remote agent round from `state()` and from every history frame, and clears the join records. `setRemoteRoundSource(k_snapshots)` clears the join records and changes nothing else. A repeat call with the current source changes nothing.
- With `k_snapshots` every function behaves exactly as after `PLAN-own-reconcile`, apart from the `endOwnRound` rename. This covers `addRemoteRounds` (it changes nothing), the kill guard (never runs) and `fed_round_contacts` (always empty). Every existing test and `local_session.cpp` therefore stay as they are.

### GameClient: `addRemoteRounds` (k_feed)

The session calls it with `remote_reconstructor.newRounds()` right after each `remote_reconstructor.step(client->tick(), ...)`, so each round is stepped to `state().tick`. For each round, in order, it is added unless one of these holds:
- it is not a remote agent round, or not a predictable remote round (`isPredictableRemoteRound`);
- `spawn.spawn_timestamp > state().tick`;
- `state()` already holds its id;
- `endRound` holds an entry for its id.

Added means three things:
- it is appended to `state().projectiles`;
- it is appended to the history frame whose tick is `state().tick`, when the newest history frame has that tick (after a `predict()` it has);
- a join record `{state().tick, round}` is kept.

Join records are dropped at the end of every `applySnapshot` whose `authoritative.tick >= J`, by `endRound` of their id, and by a history miss (below).

### GameClient: snapshot applies (k_feed)

This extends `PLAN-own-reconcile`'s `applySnapshot`. Let F be the history frame at S.

1. No remote agent round of `authoritative` ever enters the replay or `state()`.
2. Full and complete call with a history hit: the start world's projectiles are built in F's order. Every remote agent round of F is kept as in F. Every other round of F is taken from `authoritative` when `authoritative` holds its id, and dropped otherwise. Then every non-remote-agent round of `authoritative` that F lacks is appended, in `authoritative`'s order. Keeping F's order makes a correct prediction reconcile bit-identically, because collision resolution walks the list in order. Explosions come from `authoritative`, as today.
3. Lean or incomplete call with a history hit: `PLAN-own-reconcile`'s seed already takes `F.projectiles`, remote agent rounds included. Its flag rule (a) and re-applied-action rule (b) never match a remote agent round. Nothing changes there.
4. Every replayed step, after the kill guard (below), the ended-round removal, and before the history append: each join record with `J ==` the step's produced tick is re-added, in record order. It is re-added only when the world lacks its id and `endRound` has no entry for it with an end tick before J. This repeats exactly what `addRemoteRounds` did after the forward step that produced J. So the replay holds a joined round from J on, as the forward prediction did, and seeds it from F when `J <= S`.
5. History miss (no frame at S):
   - The replay runs with no remote agent round: none from `authoritative`, no join re-added.
   - A lean or incomplete miss already puts the pre-call projectiles back (`PLAN-own-reconcile`), remote agent rounds included.
   - A full miss appends, after the replay, the pre-call `state()`'s remote agent rounds in their pre-call order. Ids that have an `endRound` entry with an end tick before `state().tick` are left out.
   - In both cases every join record is cleared. When the pre-call `state()` held at least one remote agent round, the history is cleared too. Otherwise a full miss keeps `PLAN-own-reconcile`'s rule: the history is the replayed ticks. So a world with no remote rounds behaves as after that plan.
6. At the end: drop join records with `J <= S`. `PLAN-own-reconcile` already drops `endRound` entries with end tick `<= S`.

Equivalence: let `authoritative` equal the uninterrupted prediction's world at S in every field except its remote agent rounds, which are ignored. Let the other conditions of `PLAN-own-reconcile`'s equivalence hold. Then a call with a history hit leaves `state()` equal in every field to `state()` before the call, its remote agent rounds included.

### GameClient: `endRound` (renamed from `endOwnRound`)

- Same contract as `PLAN-own-reconcile`'s `endOwnRound`, plus: it erases every join record of that id. The name changes because it now serves remote agents' rounds as well.
- The rename is mechanical: `game_client.hpp`/`.cpp`, the session call, and the call sites in `game_client_test.cc`.
- Session (`k_game_events` case): for every delivered event with `kind == k_explosion || kind == k_despawn`, call `client->endRound(e.projectile_id, e.tick)` when `e.owner == joiner_link.local_id` (as today) or when `isAgentMintedProjectileId(e.projectile_id)` and `e.owner != joiner_link.local_id`.

### GameClient: kill guard (k_feed, every `predict()` step and every replayed step)

Let `start` be the step's input world, `next` its result and `events` its events. Let K be the set of ids `d.projectile_id` over every `DamageEvent d` of `events.damage` whose `target_agent` is an agent of `start` that `next` lacks (it died) and whose `projectile_id` is the id of a remote agent round of `start`. The guard fires when K is not empty: the step is redone from `start` with the same input (controls, actions, `prejudged_agent`), minus the rounds whose id is in K. The redo is checked the same way and redone again while its K is not empty; every redo removes at least one round, so this ends. The last attempt's result and events replace the first attempt's: state, presentation fold, `notePredictedDamage`, `PredictedTick`, history. A death the last attempt still produces (a mine, a turret round, an own round, melee, the environment) stands.

Reasons:
- Deaths are the server's (developer rule: the truth is with the server). A false predicted ego death flashes the bodiless view for an RTT. A true one would show the bodiless view an RTT before the kill event that names the cause.
- Removing only the rounds that damaged a dying agent leaves every other remote round's flight and blast untouched.
- An own round's kill (`P-NET-57`) is untouched.
- A redo costs one extra world step, on a tick on which a remote round kills only.

### GameClient: `PredictedTick::fed_round_contacts` (k_feed, forward steps only)

- Every remote agent round that the forward step ended on, or attached to, an agent, as `FedRoundContact{projectile_id, agent_id, tick, position}`, in the result's projectile order:
  - in the kept result it has `live.should_despawn` and `scratch.struck_agent` set (agent: `*struck_agent`);
  - or it is `k_attached` in the result and was not `k_attached` (or absent) in `start` (agent: `live.attached_agent`).
- `tick` is the produced tick. `position` is the round's `live.position` in that result.
- A round the kill guard removed is reported from the attempt it was removed from, by the same rule, after the kept result's entries.
- Replays inside `applySnapshot` report nothing (the `PredictedTick` convention).

### Consistency with hide-on-contact

The rule: a remote round that the prediction (forward) ends on an agent is the round the reconstructor hides there, at the same tick and point; for rounds the prediction holds, the prediction is the only judge. Mechanism, per predict step in the session: `predict` -> `notePredictedContact` for each `fed_round_contacts` entry -> `remote_reconstructor.step(client->tick(), ...)` (the noted round hides at that tick, so the same publish draws it at the contact) -> `addRemoteRounds(newRounds())`. Rounds not yet listed (the catch-up before the join) and turret, flag, beam and hover-mine rounds keep `PLAN-remote-catch-up-a`'s own sweep.

### Accepted residuals (decided; blended as external forces by the ego smoother)

1. The server may have ended a round (on another agent, a turret, a buckler) before its end event reaches the client. Until then the round can push and damage the predicted ego, for up to about one RTT plus the 50 ms event cadence. Then `endRound` removes it from every world after its end tick, and the next apply corrects. End events and snapshots travel on the same cadence and the drain feeds events before the apply, so a snapshot past the end tick normally arrives with the event.
2. A contact inside the catch-up window (between the fire tick and the join tick J, RTT + 20-70 ms) is not predicted; the snapshot brings it. A round that the server stopped on an agent in that window joins past that agent unless the reconstructor's own sweep hid it; it can push in the prediction until its end event arrives, which is residual 1.
3. A round the prediction ended on a mispredicted remote stays ended in the prediction. If the server's round flies on and later knocks the ego, that knock comes from a snapshot. The reconstructor shows it again after part a's timeout and judges it itself from then.
4. A replay that corrects an agent can end a joined round at another tick than the forward step did, or not at all. The drawn round follows the forward verdict (replays report no contacts); the prediction follows the replay.
5. Joined rounds sit at the end of the projectile list. Two rounds acting on one agent in one tick may resolve in another order than on the server, which already differs today.
6. A joined remote round acts on own rounds and turrets as on the server (round-round contact, blast push, a protector turret firing at it). Under residual 1 such a round is a phantom for up to an RTT: it can deflect or end an own round in flight, or make an own protector turret fire, until the next apply after its end event restores the own round's server path. The shot itself still left when and where it was pressed.
7. A sticky remote round the server attached to an agent the prediction missed keeps flying in the prediction until its end event (residual 1).

### Numbers

No new tuning constant. The history capacity, the input-log capacity (256, `client_session.cpp:196`) and `k_max_predict_steps_per_loop` (4, :458) are unchanged. Memory: each history frame also holds the remote rounds in flight, P = 40-80 at 32 agents (audit), each a `ProjectileState`. That is an engineering acceptance, measured with P-NET-76.

### Public API sketch

`src/unbound/client/remote_projectile_reconstructor.hpp` (as after `PLAN-remote-catch-up-a/-b`, plus):

```cpp
/// \brief True iff `projectile_id` is minted by an agent: neither k_deployable_projectile_id_flag
///   (a turret round or a mine blast) nor k_flag_projectile_id_flag (a flag round) is set. Pure.
[[nodiscard]] constexpr bool isAgentMintedProjectileId(std::uint64_t projectile_id);

/// \brief True iff a client prediction can hold `round` as a remote agent's round: its id is
///   agent-minted (isAgentMintedProjectileId), its body is not a beam kind
///   (isBeamProjectile(projectileBody(round))) and its impact behaviour is not
///   weapon::ImpactBehavior::k_hover (a hover mine, in flight or settled). Pure; the owner is not
///   tested.
/// \pre round.spawn.weapon != k_none (projectileBody's; violated: asserts in debug).
[[nodiscard]] bool isPredictableRemoteRound(ProjectileState const& round);

class RemoteProjectileReconstructor {
   public:
    /// \brief The rounds the last step() listed: every round of projectiles() after that call
    ///   that is a predictable remote round (isPredictableRemoteRound), was never hidden on an
    ///   agent contact, has `spawn.spawn_timestamp` at or before that call's `now_tick`, and was
    ///   not listed by an earlier step() since construction, reset() or its last relist(); as
    ///   projectiles() holds it (its stepped truth state at `now_tick`), in projectiles() order.
    /// \detail Between relist() calls each such round is listed by exactly one step(), or by none
    ///   when it is removed or hidden before a step() publishes it at or after its fire tick (it
    ///   ended unseen, the server's k_despawn/k_explosion came first, or step()'s own contact test
    ///   hid it; a hidden round is never listed, also after it is shown again). A round published
    ///   while its fire tick is after `now_tick` is listed by the first later step() whose
    ///   `now_tick` reaches its fire tick. Never lists a round whose output in that step() is its
    ///   contact state. Empty before the first step(), after reset(), and after a step() that lists
    ///   nothing; ingest(), relist() and notePredictedContact() do not change it.
    ///   GameClient::addRemoteRounds takes it.
    [[nodiscard]] std::vector<ProjectileState> const& newRounds() const;

    /// \brief Makes every tracked round listable again: the next step() lists (newRounds()) every
    ///   round its rule admits, also those an earlier step() listed, and drops every noted
    ///   predicted contact. Call it when the prediction that held the listed rounds is replaced
    ///   (a GameClient rebuilt by a Welcome). Changes nothing else; newRounds() keeps its content
    ///   until the next step().
    void relist();

    /// \brief Notes that the client's prediction ended round `projectile_id` on an agent (or
    ///   attached it) at `contact_tick`, at `contact_point` (PredictedTick::fed_round_contacts).
    /// \detail Kept only when a tracked round with that id is listed (newRounds(), since the last
    ///   relist() or reset()), is not hidden, and has been stepped to a tick before `contact_tick`;
    ///   otherwise ignored. A later note for the same round replaces the earlier one. The step()
    ///   whose catch-up steps that round to `contact_tick` hides it there as on its own predicted
    ///   contact (see step()), with `contact_point` as the contact point, even when that tick's
    ///   stepProjectile also ended it on a solid or by expiry; no bounce or detonation of it is
    ///   reported for that tick.
    void notePredictedContact(std::uint64_t projectile_id, TickPoint contact_tick,
                              Vec3Point<ExactLength> contact_point);

    /// (step doc, the "Hiding" paragraph of PLAN-remote-catch-up-a gains)
    /// \detail A round that newRounds() listed (since construction, reset() or the last relist())
    ///   and that was never hidden takes no contact test of its own: the client's prediction judges
    ///   it, and it hides only on a contact noted with notePredictedContact. Every other round is
    ///   tested as described above, an un-hidden listed round included.

    /// (reset doc gains) "Also empties newRounds() and forgets every listing and noted contact."
};
```

`src/unbound/client/game_client.hpp`:

```cpp
/// \brief True iff `round` is a remote agent's round: its id is agent-minted
///   (isAgentMintedProjectileId) and `round.spawn.owner != local_agent_id`. Pure.
[[nodiscard]] bool isRemoteAgentRound(ProjectileState const& round, std::uint64_t local_agent_id);

/// \brief Where a GameClient's prediction takes remote agents' rounds (isRemoteAgentRound) from.
enum class RemoteRoundSource : std::uint8_t {
    /// Snapshots: a full snapshot's rounds are adopted, a lean one keeps the predicted ones
    /// (applySnapshot). The default.
    k_snapshots,
    /// Only addRemoteRounds adds them; no snapshot ever does (applySnapshot).
    k_feed,
};

/// \brief A remote agent's round that a predicted step ended on an agent or attached to one.
struct FedRoundContact {
    std::uint64_t projectile_id = 0;
    /// The agent whose capsule ended it (`scratch.struck_agent`) or that it attached to
    /// (`live.attached_agent`).
    std::uint64_t agent_id = 0;
    /// The tick the step produced.
    TickPoint tick = tickFromNanos(0);
    /// The round's `live.position` in that step's result.
    Vec3Point<ExactLength> position;
};

/// PredictedTick gains (its struct \detail gains one sentence: "`fed_round_contacts`: see the
/// member; empty with RemoteRoundSource::k_snapshots"):
    /// \brief With RemoteRoundSource::k_feed: every remote agent round (isRemoteAgentRound) that
    ///   this predicted step ended on an agent or attached to one, in the result's projectile
    ///   order: one whose state in the result has `live.should_despawn` and `scratch.struck_agent`
    ///   set (agent_id = that agent), or one that is `k_attached` in the result and was not
    ///   `k_attached` (or was absent) before the step (agent_id = `live.attached_agent`);
    ///   `position` its `live.position` in the result, `tick` the produced tick. A round the kill
    ///   guard (class \detail) removed is reported after those, by the same rule applied to the
    ///   attempt it was removed from. Empty with k_snapshots; reconciliation replays never report.
    std::vector<FedRoundContact> fed_round_contacts;

// GameClient class \detail, new paragraph:
/// \detail Remote agents' rounds. With RemoteRoundSource::k_snapshots (the default) they come
///   from full snapshots as described at applySnapshot. With k_feed they enter only through
///   addRemoteRounds and live in state() and the predicted history like any round: predicted
///   steps move them, push and damage agents with them, and end them; a replay starts them from
///   the predicted history at the snapshot tick and re-adds each at the tick addRemoteRounds
///   added it. Kill guard (k_feed only, every predict() step and every replayed step): let K be
///   the ids named by `projectile_id` of the step's DamageEvents on agents of the step's start
///   world that its result lacks, restricted to remote agent rounds of the start world; while K
///   is not empty, the step is redone from the same start world and input without the rounds in
///   K; the last attempt's result and events are kept, with any death it still produces. So a
///   remote agent round never removes an agent from the prediction; such deaths come from
///   snapshots.

/// \brief Sets where remote agents' rounds come from (see the class \detail).
/// \detail k_feed: every remote agent round leaves state() and every tick of the predicted
///   history at once, and every join (addRemoteRounds) is forgotten. k_snapshots: every join
///   is forgotten; state() is unchanged (its remote agent rounds stay until a full snapshot
///   replaces them). A call with the current source changes nothing.
void setRemoteRoundSource(RemoteRoundSource source);

/// \brief The current RemoteRoundSource (k_snapshots after construction).
[[nodiscard]] RemoteRoundSource remoteRoundSource() const;

/// \brief Adds remote agents' rounds the client has just learned of to the prediction at
///   state().tick ("joins" them).
/// \pre Every round is stepped to state().tick: its state is that round's at the end of tick
///   state().tick (as RemoteProjectileReconstructor::newRounds() after step(state().tick, ...)).
///   Violated: it is added as given, so the prediction flies it from the wrong tick.
/// \detail With k_snapshots: changes nothing. With k_feed, each round in order is added unless
///   it is not a remote agent round (isRemoteAgentRound), it is not a predictable remote round
///   (isPredictableRemoteRound: beams and hover mines are never added), its
///   `spawn.spawn_timestamp` is after state().tick, state() already holds its id, or endRound has
///   an entry for its id. Added: appended to state().projectiles; appended to the predicted
///   history's frame of state().tick when the history's newest frame has that tick; and
///   remembered as a join at state().tick, which every later applySnapshot whose replay produces
///   that tick repeats (see there). Nothing else of state() changes.
void addRemoteRounds(std::span<ProjectileState const> rounds);

/// \brief (renamed from endOwnRound; doc as PLAN-own-reconcile's, with two changes:)
///   "the session passes only events whose owner is the local agent" becomes "the session
///   passes the k_explosion and k_despawn events of the local agent's rounds and of every other
///   agent's agent-minted id (isAgentMintedProjectileId)"; and it adds: "It also forgets every
///   join (addRemoteRounds) of that id, so no later replay re-adds the round."
void endRound(std::uint64_t projectile_id, TickPoint end_tick);

/// applySnapshot: PLAN-own-reconcile's doc stays; this paragraph is appended:
/// \detail RemoteRoundSource::k_feed changes the projectiles as follows; everything else is as
///   above. (1) No remote agent round of `authoritative` enters the replay or state(), whether
///   the call is full or not. (2) Full and complete with a history hit (the history holds S):
///   the replay's start projectiles are those of the history at S, in that order, with each
///   round that is not a remote agent round replaced by `authoritative`'s round of the same id
///   or dropped when `authoritative` lacks that id; then every round of `authoritative` that is
///   not a remote agent round and that the history at S lacks is appended in `authoritative`'s
///   order. (3) Lean or incomplete with a history hit: as above (the history's projectiles at
///   S, remote agent rounds included, with the flag and re-applied-action rules, which never
///   remove a remote agent round). (4) Every replayed step producing tick t re-adds, after its
///   endRound removal and before it enters the history, every join at t (in the order
///   addRemoteRounds added them) whose id the world lacks and that has no endRound entry with an
///   end tick before t, so the replay holds a joined round from its join tick on exactly as the
///   uninterrupted prediction did; the kill guard (class \detail) applies to every replayed
///   step. (5) History miss: the replay runs without remote agent rounds and re-adds no join;
///   afterwards state() holds the remote agent rounds state() held before the call (a lean or
///   incomplete call puts back all its pre-call projectiles anyway; a full call appends them
///   after the replayed projectiles, in their order before the call, minus ids with an endRound
///   entry whose end tick is before state().tick); every join is forgotten; and the predicted
///   history is emptied when state() before the call held a remote agent round (otherwise it is
///   as described above for that call). (6) After the call every join at a tick at or before S
///   is forgotten. Equivalence: when `authoritative` equals the uninterrupted prediction's world
///   at S in every field but its remote agent rounds (which are ignored), and the other
///   conditions of the equivalence paragraph above hold, a call with a history hit leaves
///   state() equal to state() before it in every field, its remote agent rounds included.
```

### Blast radius

`bazel query` on `95f4393`:

| Changed header | Bazel target | `rdeps(//..., target)` |
|---|---|---|
| `src/unbound/client/game_client.hpp` | `//src/unbound/client:game_client` | 33 |
| `src/unbound/client/remote_projectile_reconstructor.hpp` | `//src/unbound/client:remote_projectile_reconstructor` | 16 today; 38 once `game_client` depends on it (the union of both rdeps sets) |
| `src/unbound/session/client_session.hpp` (doc only) | `//src/unbound/session:client_session` | 9 |

No widely included header is touched; the physics and state headers stay as they are. The reconstructor header edit is its own commit (step 1), before `game_client` gains the dep.

Expected size, 2 modules (client, session), about 90-120 coder turns:
- production: `remote_projectile_reconstructor.hpp/.cpp`, `game_client.hpp/.cpp`, `src/unbound/client/BUILD.bazel`, `client_session.cpp`, `client_session.hpp`;
- `game_client_test.cc`: the `endOwnRound` rename only;
- tests by the tester: `remote_projectile_reconstructor_test.cc`, `game_client_test.cc` and one new smoke test with its BUILD entry.

### Derived data

None changes. The reviewer checks each item:
- Kernel identity: physics is untouched; `stepWorld` is only called once more on a guarded tick, on the client. The branch's diff against main under `src/unbound/physics` and `unbound/` is empty, so `k_kernel_identity_hash` and `k_ski_lock_identity_hash` (`src/unbound/physics/kernel_identity_test.cc:69`, `:587`; `0x8c43565b2cb25b1f` on `95f4393`) hold. `bazel test //src/unbound/physics:kernel_identity_test` passes with the test file unmodified. If it fails, the diff touched the kernel: fix the diff, never re-pin.
- Wire and snapshot format: the branch's diff against main under `src/unbound/net`, `src/unbound/sync` and `src/unbound/server` is empty; `k_snapshot_format_version` stays as on main (86, `src/unbound/sync/serialization.hpp:44`).
- Golden tests: none touch the client's prediction. Replay files record the render world (`client_session.cpp:1288`: reconstructor truth plus own rounds), whose remote rounds now hide at the prediction's contacts instead of part a's sweep for joined rounds; no golden records a joiner's reconstructor output.
- No baked maps, hold tables, layouts or relation-test margins are involved.

## Acceptance criteria

1. With `k_snapshots` (the default and `local_session.cpp`'s), every `GameClient` result is identical to `main` after `PLAN-own-reconcile`, apart from the `endOwnRound` -> `endRound` rename. Every existing test passes, with only the rename edited.
2. `newRounds()` lists each predictable, never-hidden tracked round exactly once between `relist()` calls: at the first `step()` that publishes it with `now_tick` at or after its fire tick. Its state equals that round's element of `projectiles()` after the same call. A round removed or hidden before such a step is never listed, also after an un-hide; turret, flag, beam and hover-mine rounds are never listed. A round published before its fire tick is listed by the step that reaches its fire tick. `reset()` empties it; `ingest()`, `relist()` and `notePredictedContact()` leave it unchanged; after `relist()` the next step lists every still-tracked, never-hidden predictable round again.
3. A listed, never-hidden round is not hidden by the reconstructor's own contact test even when its path crosses an agent of the step's targets. After `notePredictedContact(id, t, p)`, the step that reaches t outputs it once at `p` with `should_despawn`, reports no bounce or detonation of it at t, and omits it afterwards (part a's un-hide and end rules then apply). A note for an unlisted, hidden, unknown or already-passed round changes nothing. An un-hidden listed round is contact-tested by the reconstructor again.
4. With `k_feed`, a remote agent's disc added by `addRemoteRounds` that bursts at the ego's feet at tick H pushes the predicted ego at H. The ego's position and velocity after H equal those of a `GameServer` that stepped the same disc, when the disc is added at its fire tick.
5. With `k_feed`, no remote agent round of any snapshot enters `state()`:
   - after a full apply carrying a remote round never added, `state()` lacks it;
   - with `k_snapshots`, the same apply adopts it.
6. Equivalence: with `k_feed`, a correct prediction holding joined remote rounds is left equal in every field by:
   - a lean, full or incomplete apply at any S with a history hit, before or after the join tick;
   - a full snapshot whose remote rounds differ from the prediction's.
7. A joined round is re-added at its join tick J by every replay that runs through J. A replay that starts at S >= J takes it from the history. No id is ever held twice.
8. After `endRound(id, E)` for a joined remote round, no world after E holds it:
   - `state()`, every later predicted tick, every later replay (no re-add from its join);
   - a later `addRemoteRounds` offering the id again does not add it.
9. Kill guard, with `k_feed`, in predict and replay steps:
   - a remote agent round whose hit or blast would kill an agent leaves that agent present after the step, and the round is absent from `state()`;
   - another remote round in flight or bursting in the same step acts exactly as in a run without the lethal round;
   - an own round's kill and a death the last attempt still produces stand;
   - with `k_snapshots` the target dies as today.
10. `fed_round_contacts` lists, on the forward step that ends it, a remote round that strikes or attaches to an agent (including one the guard removed). It lists nothing for an own round, for a bounce, with `k_snapshots`, or on replays.
11. `addRemoteRounds` ignores, with `k_feed`:
    - own rounds, turret rounds (bit 63), flag rounds (bit 62), beam kinds and hover mines (in flight or settled);
    - rounds whose fire tick is after `state().tick`;
    - ids already held, and ids with an `endRound` entry.
    With `k_snapshots` it changes nothing.
12. History miss with `k_feed`:
    - the remote rounds held before the call are held after it;
    - joins are forgotten;
    - the history is emptied when such rounds existed;
    - with no remote rounds, a full miss rewrites the history as before.
13. The joined session:
    - sets `k_feed` right after both `client.emplace` calls (:358, :686) and calls `remote_reconstructor.relist()` after the one at :686;
    - in the predict loop, calls `notePredictedContact` for every `predicted.fed_round_contacts` entry before `remote_reconstructor.step(client->tick(), ...)`, and `client->addRemoteRounds(remote_reconstructor.newRounds())` right after that step; in the publish block, `addRemoteRounds` right after its step;
    - calls `endRound` for own events and for other agents' agent-minted ids' `k_explosion`/`k_despawn`;
    - `client_session.hpp`'s runClientThread doc says so.
14. The branch's diff against main is empty under `src/unbound/physics`, `unbound/`, `src/unbound/net`, `src/unbound/sync` and `src/unbound/server`; the kernel identity test passes unmodified. `python3 scripts/check_docs_refs.py --check`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

The tester writes these from the headers. Fixtures:
- `game_client_test.cc`: `makeFlatMap`, `twoAgents`, `threeAgents`, `roundsAt`, `droppedGrenade`, `stepLogged`, `predictStamped`, `worldSignature`, `agentWire` (from the file and `src/unbound/testing/net_test_util.hpp`); the local agent id is 0.
- `remote_projectile_reconstructor_test.cc`: `makeFireEvent`, `makeDespawnEvent`, `makeExplosionEvent`.
- Server-driven scenes as in `client/hand_slot_smoke_test.cc`.

Build remote rounds for `addRemoteRounds` either from a `RemoteProjectileReconstructor` stepped to the client's tick, or by hand with `stepProjectile` from a fire state.

- `isAgentMintedProjectileId` / `isPredictableRemoteRound` / `isRemoteAgentRound`:
  - ids with bit 63, with bit 62, with neither;
  - a disc, a rail slug (beam), a hover mine in flight and settled;
  - owner local versus remote.
- `RemoteProjectileReconstructor::newRounds()`:
  - classes: one fire event stepped once (listed once, then empty on the next step); two rounds ingested in one batch (both, in `projectiles()` order);
  - a round whose despawn arrives before its first step (never listed);
  - a round that hits a solid during its catch-up (never listed, it is in `unseenEnded()`);
  - a round hidden by the reconstructor's own contact test during its catch-up (never listed: not on the contact-state step, not after its un-hide);
  - a fire tick after `now_tick` (not listed until a step reaches it, then once);
  - a beam, a hover mine and a turret-id round (never listed);
  - `reset()` then step (empty); `ingest()` between steps does not change it;
  - `relist()`: the next step lists the still-tracked rounds again, once.
  - Assert the listed state equals the `projectiles()` element.
- Contact judge:
  - a listed disc whose path crosses an agent passed to every step and no note: not hidden, flies on;
  - the same with `notePredictedContact(id, t, p)` before the step that reaches t: output once at `p` with `should_despawn`, no detonation or bounce of it, absent afterwards; a later `k_explosion`: gone for good; no event: shown again after part a's timeout and then hidden by the reconstructor's own test on its next agent crossing;
  - notes ignored: unknown id, unlisted round, a tick the round was already stepped to, a hidden round;
  - `relist()` drops a pending note.
- `setRemoteRoundSource`:
  - `k_feed` removes remote agent rounds from `state()`, and keeps own, turret and flag rounds;
  - back to `k_snapshots`: `state()` unchanged;
  - a repeat call changes nothing.
- `addRemoteRounds`:
  - each exclusion class of criterion 11 changes nothing;
  - an added round is in `state()` and is stepped by the next `predict()`;
  - `k_snapshots` changes nothing.
- `applySnapshot` with `k_feed`, against an uninterrupted twin client (same calls, no apply), compared with `worldSignature`/`agentWire` and projectile ids:
  - lean, full and incomplete applies with S before J, S == J and S after J; the disc's push on the ego bit-identical to the twin;
  - a full snapshot carrying the same remote round and one carrying an extra never-added remote round (both ignored);
  - a full snapshot whose own rounds differ: own rounds from the snapshot, remote order from the history;
  - history miss: small `input_log_capacity`, S older than the history;
  - `k_snapshots` twin: a full snapshot's remote round adopted (today's contract).
- `endRound`:
  - ends a joined round: absent after E in `state()`, after a later lean apply with S < E (no re-add from the join) and after a full apply with S < E;
  - repeated `addRemoteRounds` with the id ignored;
  - the own-round cases of `PLAN-own-reconcile` still pass under the new name.
- Kill guard:
  - a remote agent's disc bursting on a 1-armor remote (and on a 1-armor ego): the target present after the step, the disc absent;
  - a second remote disc bursting elsewhere in the same step: its push on a third agent identical to a run without the first disc;
  - two remote discs that would each kill the same target in successive attempts: the target present, both absent;
  - an own disc killing the same 1-armor remote: the remote gone;
  - the same lethal disc in a replay (lean apply with S before the burst): the target present after the apply;
  - with `k_snapshots`: no guard, the target gone as today.
- `PredictedTick::fed_round_contacts`:
  - a remote disc striking a remote agent: one entry, with id, agent, produced tick and position;
  - a sticky remote round attaching: one entry, on the attach step only;
  - a guarded lethal disc: one entry;
  - a bounce, an own round, `k_snapshots`, and steps inside `applySnapshot`: no entries.
- Smoke (new test, for example `//src/unbound/client:remote_rounds_prediction_smoke_test`; client tests may depend on `server:game_server` as `game_client_test` does), through the entry points the session uses, in the session's order (predict, `notePredictedContact` for each `fed_round_contacts` entry, reconstructor `step(client.tick(), ...)` with the client's agents, `addRemoteRounds(newRounds())`):
  - a `GameServer` with the ego, a remote shooter A and a standing remote B; a `GameClient` built from the server's state with `setRemoteRoundSource(k_feed)`; a `RemoteProjectileReconstructor` for the ego;
  - A fires a disc at the ego's feet from 20 m, then a second disc at B's body from 20 m. Feed the server's events as `NetGameEvent`s to `ingest` when the client is 8 ticks past their tick;
  - apply the server's snapshot every 5 ticks (three lean with projectiles and explosions cleared and `full = false`, the fourth full). Feed the server's end events to `endRound` when they are ingested;
  - assert: the ego is pushed in the prediction at the first disc's burst tick, before any snapshot at or after that tick is applied; every apply from the first join on leaves the ego's position and velocity bit-identical to their values before the apply (the remotes stand still, so the prediction is exact); the second disc appears in `fed_round_contacts` on one forward step, and the reconstructor's `projectiles()` after that step holds it at that entry's position with `should_despawn`, and lacks it on every later step.
  - Schedule the client 5 ticks ahead of the server, as `NetSessionTest.CorrectionsAreNoOpsWhenPredictionIsPerfect` (`src/unbound/net/net_session_test.cc:579`) schedules its loop.
- Must not be tested: history capacity, frame memory, private join bookkeeping order beyond the documented one, internal helper names, exact push magnitudes (compare with the server or a twin, never with constants).

## Playtest steps

Ids P-NET-74 to P-NET-76 are free: the highest on `main` is P-NET-50, and the uncommitted plans use up to P-NET-73 (`PLAN-remote-catch-up-a` 68-69, `PLAN-remote-catch-up-b` 70, `PLAN-knock-tolerant-basis` 72-73); the orchestrator renumbers on a clash.

Ping: on the joiner's machine, `sudo tc qdisc add dev lo root netem delay 100ms` (200 ms RTT on one machine), removed with `sudo tc qdisc del dev lo root`. Server settings in `configs/default.server.cfg` with `game_mode = tdm`, `bots = 2`; run `./play --host` and `./play --connect 127.0.0.1`; `/force ready` to start. Two players: the host player fires, the joiner judges.

- P-NET-74 Remote disc knock at ping (joiner medium suit, 200 ms; host with a spinfusor fires discs at the ground at the joiner's feet from 30-40 m, ten times standing and ten times while the joiner runs straight):
  - Correct: the push starts the moment the blast is drawn at your feet, as one smooth shove in the direction away from the blast.
  - Wrong: the blast shows first and the shove comes a moment later, or you glide sideways after the blast.
  - Over-corrected: one disc pushes you twice; or you are shoved by a disc that visibly burst more than 5 m away; or you jump back to where you stood and are shoved again.
  - Discs fired from under 10 m reach you before your client knows of them; their push arriving as a short glide is correct. A disc that hits your body directly shoves you at once, and its blast may be drawn slightly after the shove.
- P-NET-75 No phantom harm (joiner, 200 ms with `netem delay 100ms loss 5%`; a bot stands 3-5 m in front of the joiner, between the joiner and the host; the host discs the bot directly, twenty times; joiner light suit, taking hits until the armor bar is at about a quarter):
  - Correct: the disc ends at the bot; you feel at most the splash of its blast; you never die from a disc the bot took, and the spawn screen never flashes.
  - Wrong: a disc drawn flying past the bot; a shove as if the disc flew through the bot and burst at you, then a snap back; your view drops to the spawn screen for a moment while you live on; a death you then see undone.
- P-NET-76 Prediction cost at 32 bots (`map_path = ubd_drop`, `game_mode = tdm`, `bots = 32`; joiner on the same machine at 0 ms, then at 200 ms; 60 s of open battle each, joiner alive and in the fight; F3 opens the joiner's Profile window):
  - Read the means of `session.client_reconcile` and `session.client_predict` at both pings.
  - Repeat on the merge commit's first parent, and report the four pairs of means.
  - No bound is set: the developer decides from these whether the cheaper replay (audit #29b) comes next.

Supersedes: none. P-NET-69 (`PLAN-remote-catch-up-a`, remote rounds stop at their targets) stays and now also covers joined rounds.

## Sequencing

Runs after `PLAN-own-reconcile` (history, `endOwnRound`, the replay marker), `PLAN-own-shot-feedback` (`PredictedTick` fields, `session.client_reconcile`), `PLAN-correction-blending-a/-b`, `PLAN-provisional-hit-marker` and `PLAN-remote-catch-up-a/-b` (the reconstructor's hide, `presentedProjectiles()`); all of them are on main when this plan starts. It shares `game_client.*`, `remote_projectile_reconstructor.*` and `client_session.cpp` with every netcode plan, so it runs alone (one plan builds at a time). It is parallel-safe only with plans confined to server, net, sync, render or audio.

1. Reconstructor header and source, one commit: `isAgentMintedProjectileId`, `isPredictableRemoteRound`, `Tracked::listed`/`predicted_contact`, `m_new`, `newRounds()`, `relist()`, `notePredictedContact()`, the contact-judge rule in `step()`, `reset()`; BUILD deps `//unbound/game:deployable`, `//unbound/game:flag` on `:remote_projectile_reconstructor`.
2. GameClient source switch, `isRemoteAgentRound`, `addRemoteRounds`, join records, and the k_feed rules of `applySnapshot` (items 1-6). Rename `endOwnRound` -> `endRound` (header, source, session call, `game_client_test.cc` call sites) with join forgetting. BUILD deps on `:game_client`: `:remote_projectile_reconstructor`, and `//unbound/kinematics:projectile` when not yet present.
3. Kill guard and `PredictedTick::fed_round_contacts` (`game_client.*`).
4. Session (`client_session.cpp`):
   - `client->setRemoteRoundSource(RemoteRoundSource::k_feed)` right after both `client.emplace(...)` (:358, :686), and `remote_reconstructor.relist()` right after the one at :686 (the reconstructor does not exist yet at :358);
   - in the predict loop: `remote_reconstructor.notePredictedContact(c.projectile_id, c.tick, c.position)` for each `c` of `predicted.fed_round_contacts` before `remote_reconstructor.step(client->tick(), ...)` (:1185), and `client->addRemoteRounds(remote_reconstructor.newRounds())` right after that step call; in the publish block, `addRemoteRounds` right after its step call (:1260);
   - `endRound` for own and other agents' agent-minted end events in the `k_game_events` case;
   - the comment above the predict loop's reconstructor step (:1181-1183) says the step also hides the rounds the prediction ended and feeds the newly known ones to the prediction;
   - the runClientThread doc paragraph in `client_session.hpp`: "Remote rounds in prediction: the client predicts with RemoteRoundSource::k_feed; after every predict step the rounds it ended on an agent (PredictedTick::fed_round_contacts) are noted with the reconstructor before it steps, which hides them there; after every reconstructor step at the client's tick newRounds() goes to addRemoteRounds; a rebuilt client gets every tracked round again (relist); and every k_explosion/k_despawn of its own or of another agent's agent-minted id ends that round in the prediction (endRound)."

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none: no geometric premise); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
