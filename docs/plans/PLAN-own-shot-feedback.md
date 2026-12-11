# PLAN-own-shot-feedback: Own blasts, blocked hits and fire cues sound and show at the pressed tick on a joined client

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-10-netcode-16v16-audit.md (rows 7, 29) and docs/reports/2026-12-11-netcode-feels-local.md (section 1, plan `own-shot-feedback`)
Concept sources: guidance/unbound - netcode.csv rows "(user),local filter gets updated continuously with local input and as often as possible by server data" and "hit-dection,based on uncertainties; preliminary by client but ground-truth is the server's state"; guidance/unbound - core features.csv row "...competetive play,this implies priority on player-i/o including netcode". No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A joined player's own shots must feel exactly as they do in local play, at any ping. Today a joiner's own blast makes no sound at all, its flash arrives an RTT late with most of the animation gone, a shot into a buckler gives no cue, a short-lived round in a catch-up burst fires silently, and one dash tap can dash twice. After this plan every own cue the prediction can know without guessing about a remote plays at the tick the prediction produced it. The cues that depend on a remote still wait for the server, and the server now sounds them too. Developer rule: "shots fired fire exactly when and where I press them".

## Scope

- In:
  1. `GameClient::predict` reports per forward step: the own blasts it may lead (`PredictedTick::explosions`), the own FireEvents (`PredictedTick::fires`) and a local blocked hit (`PredictedTick::local_blocked_hit`). Replays inside `applySnapshot` report nothing, as today.
  2. A led own blast plays a `k_local` k_explosion sound at once and is drawn from its predicted detonation tick through `RemoteExplosionFeed::lead`. The client session leads each own round's blast at most once (`OwnBlastLeads`, 2 s retention).
  3. The server's k_explosion for a led id within `k_led_explosion_match_mm` is dropped, visual and sound. One farther away is added as a second blast and never replaces the led one.
  4. `liveNetEventSounds` stops skipping an own k_explosion, so own blasts that are not led (mines, turret rounds, agent hits, proximity-armed rounds that blew up near an agent) sound at the server's word. Own k_fire and k_melee_swing stay skipped.
  5. Own fire sounds come from each step's FireEvents through the ShotCueFilter rule, stamped at the step's offset within the pass. The SoundDiffer over rounds alive at publish goes away from the client session.
  6. A predicted local blocked hit plays `k_hit_blocked` at once.
  7. A rejected own shot ends its trail where the round was. The RoundLedger already does this: no new code, the plan pins it with a test and documents it.
  8. Input edges: the consumed input's edge intents reach only the first predict step of a pass, `LatchedInputBuffer::consume` clears the edge intents of its held latest state after copying them out (levels stay), and a pass that will run zero steps does not consume.
  9. A `session.client_reconcile` profile scope around the joined client's `applySnapshot`.
  10. Stale comments corrected: client_session.cpp:479-480, :496-501 and :1246-1247, the RemoteExplosionFeed class doc, the liveNetEventSounds doc and the runClientThread doc.
- Out (non-goals and follow-ups):
  - The visual hit marker stays confirm-only (`k_hit_confirm`); no provisional marker and no blocked marker for a joiner (NEW-F is not decided).
  - Leading blasts that depend on an agent: direct agent hits, rounds attached to an agent, proximity-armed rounds that blow up within reach of an agent, mines, turret rounds.
  - A kernel flag for "ended by proximity" or "ever touched an agent" (kernel change); the clearance test of Design 1 stands in for it.
  - Time-warping late remote blasts, hiding remote rounds on predicted contact, and the reconstructor's phantom wall blasts (plan `remote-catch-up`).
  - The predicted-round ring, the client re-judge, ending own rounds on the server's event, rejected placements (plan `own-reconcile`).
  - Ego correction blending, own rounds leaving the drawn gun (plan `correction-blending`).
  - Lead slewing and the jitter margin (plan `timing-visibility`); resend schedules (plan `net-adaptive-resend`).
  - Any new visual asset for a refused shot ("fizzle" effect), any un-play of a led blast whose shot the server later rejects.
  - Local play's simulated-ping path (`local_session.cpp`): it already sounds everything from the authoritative server.

## Current state

- `PredictedTick` (src/unbound/client/game_client.hpp:27-41) carries `controls`, `actions`, `local_hit`, `bounces`, `melee_swings`. `GameClient::predict` (game_client.cpp:80-120) fills them from the step's `WorldStepEvents`. It reports no explosions, no fires and no blocked hit.
- `stepWorld` emits one `ExplosionEvent{tick, owner, projectile_id, weapon, position}` per despawning round with an explosion (src/unbound/physics/world_step.cpp:651-676, push at :658) and one per detonating mine, whose id is `deployableProjectileId(mine.spawn.id, 0)` (:709-716). A despawned round stays in the step's output world with `should_despawn` set until the next step drops it (:272-281). `ProjectileScratch::struck_agent` (unbound/state/projectile.hpp:164-174) names the agent whose capsule ended the round this tick, empty for a surface, structure, deployable, fuse, lifetime, round-round or proximity end. A proximity detonation sets no flag. The proximity radius is live when `contactRule(p, now).proximity_radius > 0` (src/unbound/physics/projectile.hpp:300-316, projectile.cpp:219-252): every bouncy fused weapon past its bounce window, i.e. the grenade launchers, the bouncy grenades and the mortar (unbound/common/weapon/fuse.hpp:49-101). Inside its bounce window such a round only bounces, so every blast of these weapons happens with the radius live: a rule "never lead a proximity-armed round" would never lead any of them. The proximity pass (projectile.cpp:917-947) runs only for a round that stepProjectile did not already end this tick (surface contact or fuse), and detonates it when its swept segment comes within `agent radius + proximity_radius` of any agent's swept capsule axis, the owner included. stepWorld runs it before the agent push-apart (world_step.cpp:587-596) and prunes agents that die in the step, so the world after the step may lack the agent that triggered it. Capsule size: `suitCapsule(suit).heightMm()` (unbound/kinematics/suit.hpp:56); every capsule point lies within half its height of its centre `body.position + (0, 0, h / 2)`. Deployable-minted round ids carry `game::k_deployable_projectile_id_flag` (unbound/game/deployable.hpp:47-58), agent-minted ids never do. A protector turret's round has the placer as owner (physics/deployable_step.cpp:75) and gets a FireEvent (world_step.cpp:498-500), so the step's FireEvents with owner == the local agent include own turret rounds; today's SoundDiffer sounds them too, as own rounds in the predicted world. Thrown rounds get FireEvents too (world_step.cpp:419-421); flag throws do not (launchFlag, :360).
- Own blast sound on a joiner. `liveNetEventSounds` skips every event whose owner is the local agent, k_explosion included (src/unbound/session/sound_feed.cpp:300, before the k_explosion case at :307). sound_feed_test.cc:433-470 pins this: the own k_explosion at tick 104 yields nothing, so the result holds 3 sounds. The predicted path passes no explosions to its SoundDiffer (client_session.cpp:1244). The reconstructor skips own fires (client/remote_projectile_reconstructor.cpp:25), so `lead_detonations` (client_session.cpp:504-520) never covers own rounds. Net effect: a joiner hears none of its own blasts, at any ping, mines included. The comment at client_session.cpp:496-501 claims the opposite.
- Own blast visual on a joiner. `render_world.explosions` is overwritten by `RemoteExplosionFeed::explosions()` (client_session.cpp:1246-1249). The feed stamps each blast at the server event tick (remote_explosion_feed.cpp:18-35) and dedups only by projectile id. Its class doc (remote_explosion_feed.hpp:14-29) says the client has "no second local source". The predicted world's own Explosion entries are never drawn.
- Sound leads. `LedExplosions` (sound_feed.hpp:159-183) holds led ids for `k_led_explosion_retention_ns` (2 s, :154). `consume` drops a server blast within `k_led_explosion_match_mm` (2000 mm, :157) and forgets the id either way. `lead` replaces an earlier lead of the same id. `ShotCueFilter` (:120-131) admits one cue per (owner, tick) for a shockwave weapon. `hitSoundEvent` (:243-248) builds a k_hit_* one-shot.
- Own fire sound. `local_sound_differ.emit(own_shots, {}, ...)` (client_session.cpp:1237-1245) sounds the own rounds alive in `client->state()` after all steps of the pass. A round spawned and despawned inside one burst pass (stepWorld drops it on the next step) never sounds. `SoundDiffer` (session/session_sounds.hpp:50-90) is declared at client_session.cpp:543 and reset at :738. Local play still uses its own SoundDiffer (local_session.cpp:262).
- Blocked hits. `blockedHitFor(events, agent)` (src/unbound/net/game_events.hpp:78-87) exists. Only the authoritative paths use it, so a joiner gets no blocked cue (docs/status/presentation.md:47). The predicted `k_hit_local` is pushed at `nowNs()` (client_session.cpp:1168-1171).
- Rejected shots. `applyVerdicts(k_rejected)` erases the action's predicted rounds from `m_world` (game_client.cpp:136-146). The session feeds `session_view.observeRounds` after every predict step and after every loop's final reconstructor step (the `observe_rounds` lambda at client_session.cpp:532-540, called at :1191 and :1264). `RoundLedger::observe` moves every tracked id absent from the observed world to `ended()` with its last observed position and tick (round_ledger.hpp:24-40, round_ledger.cpp:29-38). Renderers draw each ended round's trail from muzzle to end (render/visuals.hpp:788-801, `mergeEndedRound`). So a rejected round's trail already ends where it was last drawn. Adding it again with `addEndedRounds` would list it twice (`addEnded` adds an id already listed, round_ledger.hpp:43-49).
- Input hand-off. `LatchedInputBuffer::consume` (src/unbound/sync/latched_input_buffer.hpp:60-96) copies `m_latest` (:62), ORs in the latches and clears only the latches. `m_latest` keeps its edge intents, so two consumes between two publishes both report the same edge: about 2 of 3 frames at 60 Hz against the 100 Hz sim. The client loop consumes once per pass before checking whether any step will run (client_session.cpp:1160-1161). It feeds the same input, edges included, to up to `k_max_predict_steps_per_loop` = 4 steps (:458, :1162-1168). A pass with zero steps (after the ceiling clamp at :576-579) consumes a press and discards it. Dash has no cooldown (`dashGate`, src/unbound/physics/action_gate.cpp:198-202; agent_drive.cpp:146), so one tap can dash 2-4 times. Host and local play consume once per tick (host_session.cpp:367, local_session.cpp:553).
- Profile. The joiner's snapshot apply (client_session.cpp:561-565) runs inside `session.receive` (:602-603) with no scope of its own. Local play's simulated ping has `session.client_reconcile` (local_session.cpp:558-559). The runClientThread doc lists the scopes (client_session.hpp:141-148).
- No `docs/issues/` file covers these items; none is closed.

## Design

Modules touched: `client` (game_client, remote_explosion_feed), `session` (sound_feed, client_session), `sync` (latched_input_buffer). Edges used: session -> client, client -> net, client -> game, client -> physics, client -> kinematics (all in scripts/dependency_rules.txt, client -> kinematics at :603). One new target edge: `//src/unbound/session:sound_feed` -> `//src/unbound/client:remote_explosion_feed` (package edge session -> client already allowed). `//src/unbound/client:game_client` gains `//src/unbound/net:game_events`, `//unbound/game:deployable` and `//unbound/kinematics:suit` (suitCapsule). No new package edge, no include cycle (remote_explosion_feed depends only on net:game_events and unbound/).

Threads: everything runs on the client session thread (runClientThread). The render thread only publishes into LatchedInputBuffer, under its mutex, as today.

No config keys, no bindings, no wire or map format change. No kernel change: physics/ and unbound/ are untouched.

### 1. GameClient reports (client)

In `predict`, after the step, from `events`, the stepped world `next` and the world before the step (`m_world` before it is replaced; classify before `m_world = std::move(next)` or keep a reference to the pre-step agents):
- `fires`: every `FireEvent` with `owner == m_local_agent_id`, in event order (own turret rounds included, as today's SoundDiffer sounds them).
- `local_blocked_hit = blockedHitFor(events, m_local_agent_id).has_value()`. It is never true together with `local_hit` (blockedHitFor is empty when hitConfirmFor is set, and hitConfirmFor uses local_hit's rule).
- `explosions`: every `ExplosionEvent e` with
  1. `e.owner == m_local_agent_id`,
  2. `(e.projectile_id & game::k_deployable_projectile_id_flag) == 0` (agent-minted: never a mine or turret round),
  3. a projectile `p` in the stepped world's projectiles with `p.spawn.id == e.projectile_id`, and for that `p`:
     - `!p.scratch.struck_agent.has_value()` (it did not end on an agent's capsule),
     - `p.live.motion != ProjectileMotion::k_attached` (it does not ride an agent),
     - proximity clearance: when `r = contactRule(p, e.tick).proximity_radius > 0`, every agent `a` of the PRE-step world satisfies `|p.live.position - c_a| > r + h_a / 2 + |p.live.position - p.live.prev_position| + k_proximity_lead_clearance_mm`, with `h_a = suitCapsule(a.spawn.suit_type).heightMm()` and `c_a = a.live.body.position + (0, 0, h_a / 2)`. When `r == 0` there is no proximity test.

  Events failing any test are simply not reported. In event order.

  Why the clearance test. The kernel sets no flag for a proximity end, but a proximity trigger needs the round's swept segment within `r` of an agent's swept capsule during the step. Every capsule point lies within `h / 2` of its centre, the segment lies within its length of its end point, and an agent's centre during the collision pass lies within one step's travel of its pre-step centre; `k_proximity_lead_clearance_mm` (2000 mm, engineering choice) covers that travel up to 200 m/s plus the later push-apart. So a round clear by the test cannot have been ended by proximity in the prediction: it ended on a surface, a structure, a deployable, another round or its fuse. The PRE-step agents are used because an agent the blast kills is pruned from the stepped world. The test is conservative: a grenade that hits the floor next to anyone (the shooter included) is not led and sounds at the server's word. If the bound were ever exceeded, the only cost is the one rule 3 of Design 2 already handles (a second blast when the server's lands elsewhere); no blast is lost, because an unled own server blast always sounds and shows.

  Accepted residuals, all costing at most a second blast at the server's place (never a lost one): a mispredicted remote (its position, its buckler, a deployable it placed after the last snapshot, one of its rounds fired after the last full snapshot) changes where the server's round ends; a round that bounced off or rode an agent earlier in its flight and blows up free later is led (the kernel keeps no record of earlier agent contact); a led blast whose shot the server rejects is not undone.

### 2. RemoteExplosionFeed lead (client)

`k_led_explosion_match_mm` moves from sound_feed.hpp to remote_explosion_feed.hpp (value 2000.0 mm unchanged, engineering choice already on main). sound_feed.hpp includes the feed header for it. `Tracked` gains a source marker (led or ingested). The rules in the API sketch below decide the result; the representation is the coder's choice.

### 3. Own cues and the once-per-id set (session/sound_feed)

- `OwnBlastLeads`: a projectile id to first-held-time map. `tryLead` / `hold` / `prune` / `clear` / `size`. Retention `k_led_explosion_retention_ns` (2 s, existing, equals the feed's retention).
- `ownStepCues(...)`: the sounds of one forward step plus the explosions it newly leads. It is pure apart from the `OwnBlastLeads` it updates.
- `liveNetEventSounds`: the `owner == local_agent` skip applies to k_fire and k_melee_swing only. An own k_explosion goes through `led->consume` like any other.

### 4. Client session wiring (session/client_session.cpp)

- Predict pass (:1157-1209). First `target_ns += k_tick_ns`. Then, only when `toNanos(client->tick()) < target_ns`: `consumed = input_buffer->consume()`, `pass_now_ns = nowNs()`, and the step loop. Step `steps` (0-based) predicts with `consumed` when `steps == 0`, else with `withoutEdges(consumed)`. Its cues use `step_play_at_ns = pass_now_ns + steps * k_tick_ns`: the existing k_hit_local and melee swing cues, and the new ones. A pass whose target is not ahead consumes nothing, so the latches carry to the next pass.
- Per step, after `client->predict`: `OwnStepCues const cues = ownStepCues(predicted.fires, predicted.explosions, predicted.local_blocked_hit, client->state().agents, step_play_at_ns, spool.live_epoch_ns, &own_blast_leads)`. Push `cues.sounds` to `spool.liveSounds()`. For each `e` of `cues.led`, call `led_explosions.lead(e.projectile_id, toSoundVec3(e.position), step_play_at_ns)` and `remote_explosions.lead(e.projectile_id, Explosion{e.position, e.weapon, e.tick})`.
- k_game_events handler (:893-911). After the existing calls, for each delivered event with `kind == k_explosion` and `owner == joiner_link.local_id`, call `own_blast_leads.hold(projectile_id, nowNs())`. A round the server already blew up is then never led later by a re-adopted prediction.
- Publish (:1237-1249). Delete the `local_sound_differ.emit` call, the `local_sound_differ` declaration (:543) and its reset (:738). `own_shots` stays for rendering. Prune: `own_blast_leads.prune(nowNs())` beside `led_explosions.prune` (:1266). Clear: `own_blast_leads.clear()` beside `led_explosions.clear()` (:729).
- Reconcile scope: wrap the `client->applySnapshot(...)` call (:565) alone in `profile::Scope const reconcile_scope("session.client_reconcile");` (a block). It nests inside `session.receive`.
- Comments: rewrite :479-480 and :1246-1247 to say the feed is the source of every drawn explosion, the server's plus own blasts led at their predicted tick. Rewrite :496-501 to say own fires and own non-agent blasts are led locally, while other own blasts, remote shots and remote blasts come from the event stream. No history wording.

### 5. Input edges (sync)

- `consume()` clears `m_latest.intents.{jump,dash,fire,melee,reload}_pressed` after copying `m_latest` out. This also changes host and local play (host_session.cpp:367, local_session.cpp:553 consume through the same buffer): a press published once now reaches one tick there too, which removes the same double dash. `m_latest.intents.select_slot` needs nothing: consume already reports the latch, not `m_latest`'s value. Levels, `throw_held`, controls, view and aim stay latest-wins.
- New free function `withoutEdges(PlayerInputState)` in the same header.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_led_explosion_match_mm` | 2000.0 mm | existing engineering choice (unchanged) | moves to client/remote_explosion_feed.hpp |
| `k_led_explosion_retention_ns` | 2 s | existing, equals RemoteExplosionFeed's `k_retention` | stays in session/sound_feed.hpp |
| `k_proximity_lead_clearance_mm` | 2000.0 mm | engineering choice: one step's agent travel up to 200 m/s plus push-apart (Design 1) | client/game_client.hpp |
| step offset | `k_tick_ns` (10 ms) per step | one predicted tick per step | client_session.cpp |
| `k_max_predict_steps_per_loop` | 4 | existing, unchanged | client_session.cpp:458 |

### Public API sketch

src/unbound/client/game_client.hpp:

```cpp
/// \brief The distance (mm) beyond the proximity reach that every agent must keep, before the
///   step, from a proximity-armed own round for its blast to count as one that no agent caused
///   (PredictedTick::explosions). Covers an agent's travel during one step and the step's later
///   position changes.
inline constexpr double k_proximity_lead_clearance_mm = 2'000.0;

/// \brief What one predicted tick produced, for the caller to send: the local agent's controls
///   stamped with the produced tick and its performed actions with their seqs assigned; plus what
///   the step's events say for the local sounds and the led own blasts.
/// \detail `local_hit`: true iff this predicted step produced a DamageEvent with source_owner ==
///   the local agent, target_agent != the local agent and amount > 0. `local_blocked_hit`: true
///   iff `blockedHitFor(step events, local agent)` is set (net/game_events.hpp): a raised buckler
///   of another agent absorbed a hit of the local agent's on a step with no `local_hit`; never true
///   together with `local_hit`. `bounces`: the BounceEvents of this predicted step whose owner is
///   the local agent, in event order. `fires`: the step's FireEvents whose owner is the local
///   agent, in event order (one per round, so a shotgun shot gives one per pellet and a shockwave
///   shot one per part; thrown rounds and the local agent's protector-turret rounds included,
///   since the turret's placer owns them). `explosions`: see the member. Reconciliation replays
///   never report.
struct PredictedTick {
    PlayerControls controls;
    std::vector<AgentAction> actions;
    bool local_hit = false;
    bool local_blocked_hit = false;
    std::vector<BounceEvent> bounces;
    /// The predicted step's MeleeSwingEvents whose owner is the local agent, in event order.
    std::vector<MeleeSwingEvent> melee_swings;
    std::vector<FireEvent> fires;
    /// \brief The predicted step's own blasts a joined client may show and sound before the
    ///   server's event, in event order: every ExplosionEvent `e` of the step with owner == the
    ///   local agent and an agent-minted projectile_id (`projectile_id &
    ///   game::k_deployable_projectile_id_flag` is 0, so never a mine's or a turret round's
    ///   blast) whose round `p` (the element of state() after the step with spawn.id ==
    ///   e.projectile_id; it stays there, despawning, until the next step) has no
    ///   `scratch.struck_agent`, has `live.motion != k_attached`, and, when `r =
    ///   contactRule(p, e.tick).proximity_radius` is > 0, is clear of every agent `a` of state()
    ///   as it was BEFORE the step: `|p.live.position - c| > r + h / 2 + |p.live.position -
    ///   p.live.prev_position| + k_proximity_lead_clearance_mm`, with `h =
    ///   suitCapsule(a.spawn.suit_type).heightMm()` and `c = a.live.body.position + (0, 0, h / 2)`.
    /// \detail So a round that ends on a surface, a structure, a deployable, another round, or by
    ///   its own fuse or countdown while stuck to a surface is reported, and so is a
    ///   proximity-armed round (a grenade launcher's, a bouncy grenade, a mortar shell past its
    ///   bounce window) that blows up clear of every agent. A round that ends on an agent's
    ///   capsule, rides an agent, or blows up with a live proximity fuse within that reach of any
    ///   agent (the local agent included; whatever ended it) is not. An event whose round state()
    ///   lacks is not reported. Each forward step reports its own blasts only, but a round that a
    ///   snapshot re-adopted alive after an earlier predict() reported its blast can be reported
    ///   again by a later predict(): callers dedupe by projectile_id (OwnBlastLeads,
    ///   session/sound_feed.hpp).
    std::vector<ExplosionEvent> explosions;
};
```

`GameClient::predict`'s doc gains one sentence: "`fires`, `explosions` and `local_blocked_hit` as PredictedTick documents; reconciliation replays inside applySnapshot report none." `GameClient::applyVerdicts`'s doc gains: "The erased rounds leave state() at once, so a caller that observes state() each tick (RoundLedger) ends their trails at their last observed position. A blast the caller already led for such a round is not undone."

src/unbound/client/remote_explosion_feed.hpp:

```cpp
/// \brief The distance (mm) within which a server explosion of an already led projectile id is
///   that led blast; farther away it is a different outcome. Shared by the explosion feed
///   (RemoteExplosionFeed::ingest) and the sound lead (LedExplosions, session/sound_feed.hpp).
inline constexpr double k_led_explosion_match_mm = 2'000.0;

/// \brief Every explosion a joined client draws: the server's k_explosion events at full rate,
///   plus the client's own blasts led at their predicted detonation tick (lead()).
/// \detail Each server event becomes at most one Explosion stamped with the event's own tick
///   (server and client ticks share one clock), never touched again until it prunes out.
///   A led blast keeps its predicted stamp and position. When the server's event for it lands
///   within k_led_explosion_match_mm it adds nothing; farther away it adds a second blast. The
///   client session overwrites render_world.explosions with explosions(), so the predicted
///   world's own Explosion entries are never drawn and nothing doubles.
class RemoteExplosionFeed {
   public:
    /// \brief Adds the server's explosions of `events`.
    /// \detail Only k_explosion events whose weapon has a `weapon::Explosion` count; every other
    ///   event, and a k_explosion whose weapon has none (only a malformed peer sends one), is
    ///   ignored. Per counted event, by its projectile_id:
    ///   - already ingested by an earlier event (a retransmit or duplicate): nothing.
    ///   - held only from lead(): when the distance from the led explosion's position to the
    ///     event's position is <= k_led_explosion_match_mm, nothing is added; otherwise one
    ///     Explosion at the event's position, weapon (`source_weapon`) and tick
    ///     (`spawn_timestamp`) is added after the led one, which stays unchanged. Either way the
    ///     id now counts as ingested.
    ///   - not held: one Explosion at the event's position, weapon and tick.
    void ingest(std::vector<NetGameEvent> const& events);

    /// \brief Adds `predicted` as the blast of `projectile_id` before the server's event (a
    ///   joined client's own blast, stamped at its predicted detonation tick).
    /// \detail Ignored when the feed already holds `projectile_id` (led or ingested) or when
    ///   `predicted.source_weapon` has no `weapon::Explosion`. Otherwise appended to explosions()
    ///   exactly as given. prune() and reset() treat it like an ingested entry.
    void lead(std::uint64_t projectile_id, Explosion const& predicted);

    /// (unchanged) prune, explosions, reset
};
```

src/unbound/session/sound_feed.hpp (`k_led_explosion_match_mm` removed here, now included from the feed header; LedExplosions unchanged):

```cpp
/// \brief The own round blasts a joined client has led (shown and sounded ahead of the server),
///   or whose server event already arrived, so each is led at most once.
/// \detail Holds projectile ids with the time each was first held. A fresh set holds nothing.
class OwnBlastLeads {
   public:
    /// \brief True iff `projectile_id` is not held; holds it from `now_ns` either way (a held id
    ///   keeps its first time).
    [[nodiscard]] bool tryLead(std::uint64_t projectile_id, std::int64_t now_ns);
    /// \brief Holds `projectile_id` from `now_ns` unless it is already held (then nothing
    ///   changes): a delivered server blast of the client's own round.
    void hold(std::uint64_t projectile_id, std::int64_t now_ns);
    /// \brief Forgets every id with now_ns - its first time > k_led_explosion_retention_ns (one
    ///   held exactly that long stays).
    void prune(std::int64_t now_ns);
    /// \brief Forgets every id.
    void clear();
    /// \brief How many ids are held.
    [[nodiscard]] std::size_t size() const;
};

/// \brief The local cues of one forward predicted step of a joined client, and the blasts it
///   newly leads.
struct OwnStepCues {
    std::vector<SoundEvent> sounds;
    /// The elements of the call's `explosions` this call led, in their order.
    std::vector<ExplosionEvent> led;
};

/// \brief A joined client's cues of one forward predicted step: its own shots, its own led
///   blasts and its blocked hit, all origin k_local, play_at `play_at_ns`, epoch `epoch_ns`.
/// \pre leads is non-null.
/// \detail `sounds`, in order:
///   - one k_fire per element of `fires` that a ShotCueFilter fresh for this call admits (weapon,
///     owner, tick), so a shockwave weapon's parts of one tick are one cue: weapon the event's,
///     source_id its owner, source_position toSoundVec3(its position), source_velocity
///     ownerVelocity(agents, owner);
///   - one k_explosion per element `e` of `explosions` for which leads->tryLead(e.projectile_id,
///     play_at_ns) is true: weapon e.weapon, source_id e.owner, source_position
///     toSoundVec3(e.position), zero velocity; `e` is appended to `led`. An element whose id is
///     already held yields nothing and is not in `led`;
///   - hitSoundEvent(k_hit_blocked, play_at_ns, epoch_ns) when `blocked_hit`.
///   No owner filter: the caller passes PredictedTick's own lists. Empty in, empty out.
[[nodiscard]] OwnStepCues ownStepCues(std::vector<FireEvent> const& fires,
                                      std::vector<ExplosionEvent> const& explosions,
                                      bool blocked_hit, std::vector<PlayerState> const& agents,
                                      std::int64_t play_at_ns, std::int64_t epoch_ns,
                                      OwnBlastLeads* leads);

/// \brief A joined client's one-shots of one delivered k_game_events batch, origin k_remote.
/// \detail k_fire (one per (owner, tick) for a shockwave weapon, `ShotCueFilter`) and
///   k_melee_swing whose owner != local_agent, and k_explosion of any owner, the local agent
///   included (its own blasts that were not led: mines, turret rounds, hits on agents,
///   proximity-armed rounds that blew up near an agent, and a blast the prediction never
///   produced). A k_explosion for which
///   led->consume(projectile_id, position) is true yields nothing (its blast was led, see
///   k_led_explosion_match_mm). Every other kind (k_attach, k_despawn, a k_bounce from a
///   malformed peer) yields nothing. play_at = now_ns + min(tick - the earliest tick of any event
///   in `events`, k_max_remote_spread_ns). Source rules as authoritativeEventSounds (k_melee_swing
///   as meleeSwingSounds); epoch `epoch_ns`. Empty in, empty out.
/// \pre led is non-null.
[[nodiscard]] std::vector<SoundEvent> liveNetEventSounds(/* unchanged signature */);
```

src/unbound/sync/latched_input_buffer.hpp:

```cpp
/// Sim thread's side: returns the latest sample with latched buttons OR'd in, then clears the
/// latches and the latest sample's edge intents (jump, dash, fire, melee, reload pressed), so
/// each published edge reaches exactly one consume; levels (held buttons, moves, throw_held),
/// controls, view and aim stay as published.
/// @pre called at most once per sim tick -- calling it more often splits a latched press across
/// reads.
PlayerInputState consume();

/// \brief `input` with every edge intent cleared: jump_pressed, dash_pressed, fire_pressed,
///   melee_pressed and reload_pressed false, select_slot empty. Every other field (controls
///   levels, view, aim target, tick, throw_held) is kept. Pure.
/// \detail For the later steps of a catch-up pass that predicts several ticks from one consumed
///   input: the first step gets the input, the rest its levels only.
[[nodiscard]] PlayerInputState withoutEdges(PlayerInputState input);
```

src/unbound/session/client_session.hpp, runClientThread doc. The `profile` sentence lists `session.client_reconcile` (each snapshot's reconcile, inside `session.receive`). A new paragraph says: "Own cues: each forward predict step pushes ownStepCues of its PredictedTick at the pass's start time plus the step's offset (10 ms per step), leads each newly led blast in the sound lead and in RemoteExplosionFeed::lead stamped at its predicted tick, and plays k_hit_local on PredictedTick::local_hit. A delivered own k_explosion is held in the client's OwnBlastLeads. The consumed input's edges reach the first step of a pass only, and a pass with no step due consumes nothing."

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l` on main:

| Header | Target | rdeps |
|---|---|---|
| src/unbound/session/sound_feed.hpp | //src/unbound/session:sound_feed | 55 |
| src/unbound/client/game_client.hpp | //src/unbound/client:game_client | 33 |
| src/unbound/sync/latched_input_buffer.hpp | //src/unbound/sync:latched_input_buffer | 15 |
| src/unbound/client/remote_explosion_feed.hpp | //src/unbound/client:remote_explosion_feed | 11 |
| src/unbound/session/client_session.hpp (doc only) | //src/unbound/session:client_session | 9 |

None of these is included tree-wide. sound_feed.hpp (55) and latched_input_buffer.hpp (header-only, 15) each get a step of their own (steps 1 and 3); step 2 only moves the one constant out of sound_feed.hpp, in the same commit as its new home, so every commit builds.
Expected size: 11 production files (game_client.hpp/.cpp, client/BUILD.bazel, remote_explosion_feed.hpp/.cpp, sound_feed.hpp/.cpp, session/BUILD.bazel, client_session.cpp/.hpp, latched_input_buffer.hpp) plus the one pinned test case in sound_feed_test.cc. Three modules. About 70-100 coder turns.

### Derived data

- Kernel identity hash: unchanged. Nothing under src/unbound/physics or unbound/ changes. Check: `bazel test //src/unbound/physics:kernel_identity_test` passes untouched (the reviewer confirms no diff under physics/ or unbound/).
- Wire: unchanged. No change to net/messages.hpp, net/game_events.* or the game version. Snapshot format: unchanged (no sync/serialization change).
- Recordings: format unchanged. A joiner's own recording stores the presented world (`replay.clientWorld(render_world, ...)`), which now holds led own blasts at their predicted tick: what the player saw. No reader changes.
- Golden or pinned tests: sound_feed_test.cc:433-470 (`RemoteFiresAndExplosionsSpreadByTickAndCapped`) pins the own k_explosion skip. The coder updates it to the new rule (the own k_explosion at tick 104 now yields a k_remote explosion: 4 sounds) and lists it under "Tests I rewrote". latched_input_buffer_test.cc's six cases stay valid (they publish between consumes or test levels). No relation test margins are involved.
- Scene captures and the tutorial: the advent captures (tools/capture/advent) and the tutorial player drive the real app through key bindings, so their presses pass through LatchedInputBuffer. A press published once now reaches one tick; before, at a 60 Hz render rate it often reached two. A capture choreography that relied on a double dash would dash once; captures are not in the test gate and none is re-shot by this plan. Bots and the tutorial director set inputs directly and are unaffected. `tools/run_tests.sh` (including //:smoke) must pass unchanged.
- Maps, hold tables, layouts: none.

## Acceptance criteria

1. `PredictedTick` has `local_blocked_hit`, `fires` and `explosions` with the Doxygen above. `predict` fills them exactly by those rules, and `applySnapshot` steps fill nothing.
2. An own round ending on a surface, structure or deployable, by round-round contact, or by its own fuse or countdown while stuck to a surface is in `explosions` on the step that detonates it; so is a proximity-armed own round that blows up clear of every pre-step agent by the clearance rule. An own round ending on an agent's capsule, attached to an agent, or with a live proximity fuse within that reach of any pre-step agent is not. Neither is any blast with an id carrying `k_deployable_projectile_id_flag`, nor any blast whose owner is not the local agent. `k_proximity_lead_clearance_mm` is defined once, in game_client.hpp.
3. `RemoteExplosionFeed::lead` and `ingest` behave per their docs: a led id plus a server event within 2000 mm gives one explosion with the led stamp; at more than 2000 mm two explosions, the led one unchanged; a second lead of a held id changes nothing.
4. `k_led_explosion_match_mm` is defined once, in remote_explosion_feed.hpp; sound_feed.hpp no longer defines it.
5. `liveNetEventSounds` sounds an own k_explosion unless `led->consume` matches it. Own k_fire and own k_melee_swing still yield nothing.
6. `OwnBlastLeads` and `ownStepCues` exist with the documented behaviour. In client_session.cpp every forward step calls `ownStepCues` and leads each element of `cues.led` in both `led_explosions` and `remote_explosions`. Every delivered own k_explosion is `hold`-ed. `own_blast_leads` is pruned with `led_explosions` and cleared with it.
7. client_session.cpp no longer has a SoundDiffer. Own k_fire cues come only from `ownStepCues`.
8. Per-step cues (k_fire, led k_explosion, k_hit_blocked, k_hit_local, melee swing) of step `n` of a pass carry `play_at_ns = pass_now_ns + n * k_tick_ns`.
9. `LatchedInputBuffer::consume` clears the held latest sample's five pressed edges. `withoutEdges` exists. The client pass gives the consumed input to step 0 only and `withoutEdges(consumed)` to every later step. It calls `consume()` only when `toNanos(client->tick()) < target_ns` after the `target_ns += k_tick_ns`.
10. `client->applySnapshot` in client_session.cpp runs inside a `session.client_reconcile` scope, and the runClientThread doc lists that scope.
11. The comments at client_session.cpp (feed source, sounds split by origin, publish overwrite) and the RemoteExplosionFeed class doc describe the new behaviour and contain no history wording. `python3 scripts/check_docs_refs.py --check` passes.
12. No file under src/unbound/physics, src/unbound/net, src/unbound/sync/serialization.* or unbound/ changes; kernel_identity_test passes.
13. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

The tester writes these from the headers. Use the existing fixtures in client/game_client_test.cc (`twoAgents`, `roundsAt`, `droppedGrenade`, `makeFlatMap`; the local agent id is 0 there).

- `GameClient::predict` / `PredictedTick`:
  - explosions, reported class: an own impact round with an explosion (for example a disc) placed falling onto the flat floor far from every agent. Exactly one predict() over the run reports one ExplosionEvent: owner 0, that round's id, `tick == predicted.controls.tick`.
  - explosions, proximity-armed and clear: an own bouncy grenade (`droppedGrenade(0, id, x)`, which sits 40 m from both `twoAgents` agents) predicted until it blows up past its bounce window (floor contact or hard fuse, within about 2 s). Exactly one predict() reports it, on the step whose state() gains its Explosion.
  - explosions, not reported: the same rounds owned by the remote (agent 1); an own exploding round fired into the remote's capsule (direct hit: `struck_agent` set); an own bouncy grenade past its bounce window placed to fall onto the floor within 1 m of the remote's capsule (whatever ends it, it is within the proximity reach of an agent before the step); the same beside the local agent itself; an own sticky round attached to the remote, if a fixture allows it. None is reported on any step, while the blast does happen in state() (an Explosion is added).
  - Replay class: predict until an own disc on the floor is reported, then `applySnapshot` with a world from a tick before its detonation (the round alive), then predict on. `applySnapshot` itself reports nothing (it returns void), and every later report of that blast comes from one predict() step with the same projectile_id. The test does not assert whether it is reported again: that depends on whether the replay already detonated the round.
  - fires: a point-blank own shot whose round despawns on the next step is in `fires` of its spawn step (one FireEvent per round, owner 0, `tick == controls.tick`). Remote-owned rounds never appear. A step with no shot has empty `fires`.
  - local_blocked_hit: an own round into the remote's raised buckler (see session/buckler_block_sounds_smoke_test.cc for the raise sequence) sets `local_blocked_hit` and not `local_hit` on that step. An own round that lands sets `local_hit` and not `local_blocked_hit`.
  - applyVerdicts plus RoundLedger (a new test in src/unbound/session, since client tests cannot depend on session; the session -> client edge is allowed): fire an own round, observe `state()` into a RoundLedger after each predict, apply a `k_rejected` verdict for its action, predict and observe again. `ended()` holds the round once, with `end_position` equal to its last observed position and `end_tick` the tick of that observation.
- `RemoteExplosionFeed`:
  - lead of a fresh id adds one explosion equal to the given one; a second lead of the same id, or a lead after ingesting that id, changes nothing; a lead whose weapon has no explosion is ignored.
  - ingest after lead: within `k_led_explosion_match_mm` (including exactly at it) gives one explosion, the led one. Beyond it gives two, the led one unchanged and the server one at the event's position and tick. A third delivery of the same id adds nothing in both cases.
  - ingest without lead: unchanged behaviour (the existing tests stay green).
  - prune drops a led entry by its own stamp like any other; reset clears led entries.
- `liveNetEventSounds`: an unled own k_explosion gives one k_remote k_explosion. One led (via `LedExplosions::lead`) at the same position gives none. One led more than `k_led_explosion_match_mm` away gives one. Own k_fire and own k_melee_swing give none.
- `OwnBlastLeads`: tryLead true then false for the same id; hold then tryLead false; hold of a held id keeps its first time (pruned by the first time); prune keeps an id held exactly `k_led_explosion_retention_ns` and forgets it 1 ns later; clear empties; size counts.
- `ownStepCues`: order fires, explosions, blocked. A shockwave weapon's parts at one tick give one k_fire; two shots at different ticks give two. An explosion with a held id yields no sound and is absent from `led`. Every sound has origin k_local, the given play_at and epoch. Empty in gives empty out and leaves `leads` unchanged. Precondition violation (null `leads`) is not tested.
- `LatchedInputBuffer`: publish one sample with each of the five pressed edges set, then consume twice with no publish in between: the first has the edges, the second has none. A held level (fire_held, a move) published once is still set on the second consume. `select_slot` published once is reported once.
- `withoutEdges`: clears the five edges and `select_slot`, and keeps every other field (compare to the input with those fields reset).
- Smoke (new test in src/unbound/session/, through the entry points the client session uses): a GameServer and a GameClient on the flat map from the same initial world (the pattern of client/hand_slot_smoke_test.cc: `server.addAgent`, a GameClient from `server.state()`, then per tick the same PlayerInputState to `client.predict` and `server.setInput` before `server.tick()`), the local agent firing one disc into the floor far from the remote. Each tick, step the server and predict the client. Pass each PredictedTick to `ownStepCues` with one `OwnBlastLeads`, lead its `led` into a `RemoteExplosionFeed` and a `LedExplosions`. Pass the server's `toNetEvents(events)` for that tick to `RemoteExplosionFeed::ingest` and `liveNetEventSounds`. Assert over the whole run: exactly one k_explosion sound, the feed holds exactly one explosion, and its `spawn_timestamp` is the client's predicted detonation tick.
- Must not be tested: the values 2000 mm (both constants) and 2 s (use the constants; test the clearance only with geometry far inside or far outside it), the play_at offset beyond the documented `play_at_ns` parameter, sound timbre, the profile scope (instrumentation only), runClientThread internals, and which weapons have a proximity fuse (use the classes above, not a weapon list).

## Playtest steps

Joined-client setup for all steps: `./play --host` and, from a second instance, `./play --connect 127.0.0.1`; map `testbed`, tdm, bots off, opposite teams, 3D first person, headphones. Delay on loopback (each direction): `sudo tc qdisc add dev lo root netem delay 50ms` (100 ms RTT), then `sudo tc qdisc change dev lo root netem delay 100ms` (200 ms RTT), and `sudo tc qdisc del dev lo root` afterwards. The HUD ping confirms the RTT.

- P-NET-61 Own blasts lead on a joiner. At 0, 100 and 200 ms RTT the joiner fires a disc launcher into a wall 10-20 m away, does disc jumps off the floor, fires an impact grenade at the ground, and fires a grenade launcher and a mortar at open ground 15-25 m away with nobody near the impact point (the grenade bounces for about a second, then blows up).
  - Correct: every blast sounds and flashes the instant the round visibly blows up, with the full flash, exactly once, at every RTT.
  - Wrong: silence, a blast an RTT after impact, or a half-faded flash.
  - Over-corrected: two sounds or two flashes for one round, or a blast where no round hit.
  - Then the host walks into a mine the joiner placed, the joiner shoots a disc straight into the host's body, and the joiner lands a grenade-launcher grenade at the host's feet. Correct: all three blasts are heard and seen by the joiner, at the server's word (an RTT late at 200 ms); a direct hit never gives a blast before the hit lands, and no blast plays twice.
- P-NET-62 Blocked-hit cue on a joiner. The host raises a buckler (melee Buckler) and faces the joiner, who fires discs and a pistol at it at 0 and 200 ms RTT. Correct: each blocked hit plays the dull clack the instant the round meets the buckler, never together with the hit pling for the same hit. A hit from behind or the side that reaches the body plays the pling. Wrong: silence on a blocked hit. Over-corrected: a clack on a hit that went through.
- P-NET-63 One press, one action; fire cues in bursts (joiner, 100 ms RTT, vsync on at 60 Hz). Tap dash 20 times with energy to spare, including right after spawning (the post-Welcome catch-up). Correct: one dash per tap, the energy bar drops once per tap. Wrong: a tap that dashes twice. Then fire a chaingun and a disc launcher point-blank into a wall while the ping is changed between 50 and 100 ms: every disc shot has its fire sound, chaingun rounds sound as an even stream without clumps, no click is lost (one round per click with a semi-automatic weapon). A shot the server refuses (light suit, fire back right after a host disc knocks you, 200 ms RTT) stops mid-flight with its trail ending where it was. Accepted: no extra fizzle effect.

## Sequencing

1. sync: `LatchedInputBuffer::consume` clears the held edges, and `withoutEdges` is added (latched_input_buffer.hpp only; header-only, 15 rdeps). Own commit.
2. client: `RemoteExplosionFeed::lead`, the new ingest rule, the class doc, and `k_led_explosion_match_mm` added to remote_explosion_feed.hpp. In the same commit remove it from sound_feed.hpp, include the feed header there, and add the `//src/unbound/client:remote_explosion_feed` dep to `:sound_feed` (and to `:sound_feed_test`, which uses the constant), so the tree builds at every commit.
3. session: sound_feed.hpp/.cpp gain `OwnBlastLeads`, `OwnStepCues`, `ownStepCues`, and the new liveNetEventSounds owner rule with its doc. Update the pinned case in sound_feed_test.cc:433-470. Own commit (55 rdeps).
4. client: `k_proximity_lead_clearance_mm`, the `PredictedTick` fields and their fill in `GameClient::predict`, the predict/applyVerdicts docs, and the BUILD deps (`//src/unbound/net:game_events`, `//unbound/game:deployable`, `//unbound/kinematics:suit`).
5. session: client_session.cpp wiring (pass, per-step cues, leads, holds, prune/clear, SoundDiffer removal, reconcile scope, comments) and the client_session.hpp doc.
6. Full gate: `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check`.

Steps 1 and 2 are independent; 3 needs 2; 4 is independent of 1-3; 5 needs all. One plan builds at a time. This plan shares files with the other netcode plans and must not run in parallel with any of them: `own-reconcile` (game_client.*), `remote-catch-up` (remote_explosion_feed.*, sound_feed.*, client_session.cpp), `correction-blending`, `net-adaptive-resend` and `timing-visibility` (client_session.cpp). Planned order: after `net-adaptive-resend`, before `own-reconcile` and `remote-catch-up`, which rebase on this feed and sound API.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed. The proximity clearance is a triangle-inequality bound over kernel geometry (Design 1), not a measured premise, and an error in it costs at most a second blast, never a lost one.
- [x] Playtest and issue IDs are free or exist (highest used in PLAYTEST.md is P-NET-50; the sibling netcode plans hold 51-52 (net-adaptive-resend), 56-59 (own-reconcile) and 64-67 (correction-blending), so this plan uses P-NET-61 to -63); scene shot times: none; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no kernel change; GameClient only reads its step's events and state).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
