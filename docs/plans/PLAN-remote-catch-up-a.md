# PLAN-remote-catch-up-a: remote blasts catch up by time warp, and remote rounds stop at their targets

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md (section 1 "Remote presentation", section 2 plan `remote-catch-up`, section 3 S5) plus the audit docs/reports/2026-12-10-netcode-16v16-audit.md (rows 6 and 7). Developer rule: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth; the truth is with the server; remotes are NOT rewound and never shown in the past (no lag compensation of other players)."
Concept sources: guidance/unbound - netcode.csv rows "hit-dection,based on uncertainties; preliminary by client but ground-truth is the server's state" and "movement,no instantanious movement (warping) possible due to approach". No guidance/deviation-*.md touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This is part a of two. Part b (`PLAN-remote-catch-up-b.md`: remote rounds leave the muzzle on the same warp) builds on the clock header, the contact test and the hide rule this part adds, and starts after this part is merged.

## Goal

On a joined client every remote blast pops in with 40-77 % of its 350 ms animation already gone, and every remote round that hits a player flies on through the target for RTT + 20-70 ms (a chaingun round about 200 m at 200 ms RTT), then often plays a phantom second blast at the wall behind. After this plan a late blast plays from its first frame on a quadratic time warp that is in sync with real time within at most 250 ms, a remote round vanishes where it meets a player as the client predicts that player, and a round hidden that way never leads a phantom blast. Everything is presentation: the server's truth, the kernel and the wire are untouched, and recordings keep the true stamps.

## Scope

- In:
  1. `client/catch_up_clock.hpp` (new, header-only): `catchUpWindow(lag)` = clamp(2·lag, 60 ms, 250 ms) and `presentedAge(lag, since_first_shown)`, the quadratic ease, identity for lag ≤ 0, passthrough (`since + lag`) for lag above 1 s.
  2. `RemoteExplosionFeed::presented(now)`: copies of the held explosions whose `spawn_timestamp` follows the warp from the first `presented()` call that showed each. `explosions()`, `prune()` and the recording keep the true stamps.
  3. The client session publishes `presented(client->tick())` as the drawn explosions, set after `replay.clientWorld` and before `session_view.setWorld`.
  4. `client/round_contact.hpp` (new): `contactTargetOf` and `firstAgentContact`, a read-only mirror of the agent gates of `resolveProjectileCollisions` (direct hit that ends or sticks the round, proximity detonation, buckler dome, the owner's 100 ms grace; no friendly-fire skip, because the kernel stops a round on a teammate too).
  5. `RemoteProjectileReconstructor` hides a round on its first predicted agent contact: it records the contact targets of each `step` tick for the last 64 ticks, tests every catch-up tick that has targets, publishes the round once at the contact point with `should_despawn` set, then drops it from `projectiles()` while it keeps stepping it unseen (a round whose contact would attach it, a sticky hit, is held at its contact tick instead, so the server's `k_attach` can still put it on the agent). A hidden round reports no detonations and no bounces. A `k_despawn`/`k_explosion` ends it for good; a `k_attach` un-hides it riding the agent; with no such event by contact tick + round trip + 120 ms it un-hides at its stepped state and reports again from then. A round is hidden at most once. `setRoundTrip` feeds the round trip.
  6. A round that ends while hidden and was never published is listed in `unseenEnded()` ending at its contact point and tick.
  7. `leadableDetonations()`: the subset of `detonations()` whose round was never hidden. The session leads exactly those as visuals (`RemoteExplosionFeed::lead`, stamped at the detonation tick, so a catch-up detonation warps from there). The sound lead of `detonations()` stays as it is (played now).
  8. The session feeds `setRoundTrip` from its smoothed RTT.
  9. Comments and the runClientThread doc describe the new behaviour.
- Out (non-goals and follow-ups):
  - Remote rounds leaving the muzzle on the warp, the threat exemption, explosions following their round's clock: part b.
  - Flushing fire and blast events every tick (S5 A): lands with plan `wire-bump`.
  - Predicting bounces of remote rounds off agents (bouncing contacts and unarmed rounds keep flying through, as today), predicting a sticky round's attach before the server's `k_attach`.
  - Moving the contact test to the drawn (render-offset) remote positions of `correction-blending-b`: the test uses the predicted agents that own shots are judged against; the drawn remote is at most 1 m from them.
  - Remote rounds in the prediction (S7, `PLAN-remote-rounds-prediction`): not here. That plan's "Consistency with hide-on-contact" section and its Sequencing step 5 decide the interplay: whichever of the two lands second wires the prediction's `fed_round_contacts` into this hide (if that plan is on main when this one starts, the orchestrator copies its rule into this plan first). For that plan's `newRounds()`: a hidden round leaves `projectiles()`, and the one-time contact copy (`should_despawn` set) is not a live round.
  - Local play's simulated ping (issue 26-08-04-07: it has no event channel, so no reconstructor and no feed).
  - The wire ingest rule "a same-id server blast farther than `k_led_explosion_match_mm` is a second blast": `PLAN-own-shot-feedback` lands it in `RemoteExplosionFeed::ingest`; this plan only uses it.

## Current state

Read on main at 95f4393. Line numbers shift with the plans that land first (`net-adaptive-resend-c`, `own-shot-feedback`, `own-reconcile`, `correction-blending-a/b`, `provisional-hit-marker`); anchor on the names.

- Clock frame. A joiner predicts `stampTicksAfterSnapshot` (RTT/10 ms + 2 ticks) past the newest snapshot (client/input_lead.hpp; the lead resync in `apply_authoritative`, client_session.cpp:578-582), so its present is about RTT/2 + 20 ms ahead of the server. Game events leave the host on the 20 Hz snapshot cadence, so an event of server tick T reaches the client when its present is T + RTT + 20 ms + 0-50 ms.
- Explosions. `RemoteExplosionFeed::ingest` stamps each blast at the event tick (src/unbound/client/remote_explosion_feed.cpp:31) and dedups by projectile id (:23-26); `prune` drops by true age over 2 s (:38-44, `k_retention` :15). After `own-shot-feedback` the feed also has `lead(projectile_id, Explosion)` (ignored for a held id), and `ingest` adds a same-id server blast as a second blast when it lands more than `k_led_explosion_match_mm` (2000 mm, moved by that plan from session/sound_feed.hpp:157 into remote_explosion_feed.hpp) from the led one, and drops it otherwise. The session overwrites `render_world.explosions` with `explosions()` after `prune(client->tick())` (client_session.cpp:1251-1252), records `render_world` with `replay.clientWorld` (:1288) and publishes it with `session_view.setWorld` (:1290-1296); after `correction-blending-a` the record call stays before `setWorld`, and `render_world` then feeds `observeAgentPositions` and `collectSoundScene` (:1315-1318), which read agents and projectiles only (session/sound_feed.cpp:63-120), never explosions.
- Every explosion reader computes `age = world tick - spawn_timestamp`: render/renderer.cpp:2119, render/renderer3d_impl.cpp:2650 (`snapshot_ns` = the published `world_tick`), overview/overview.cpp:100, render/debris.cpp:251 (death debris within `k_debris_blast_window_ns` = 150 ms). The visual lifetime is `k_explosion_visual_lifetime_ns` = 350 ms (render/visuals.hpp:117).
- Remote rounds. `RemoteProjectileReconstructor::ingest` seeds a round one tick before its fire tick (remote_projectile_reconstructor.cpp:24-56). `step` catches every round up to `now_tick` tick by tick (:128-179) with `stepProjectile` against map solids, deployables and rubber patches only (:140); `agents` is used for the owner team (:107-112) and `carryAttachedProjectiles` (:154-158). It reports one `BounceEvent` per bounced tick (:141-145) and one `ExplosionEvent` per tick a round with an explosion despawns (:146-153). A published non-beam round is erased the moment its `k_despawn`/`k_explosion` arrives (:85-86); an unpublished one is stepped to min(event tick, now) and listed in `unseenEnded()` (:82-84, :114-126, :173-177). The output is rebuilt from every tracked round and marks them published (:181-187).
- Session use (client_session.cpp): the reconstructor is stepped after each predict step with the predicted world's agents (:1181-1195) and once more in the publish block when no predict step ran (:1253-1268); each step is followed by `lead_detonations` (:508-523: one `k_remote` k_explosion sound per `detonations()` entry at `nowNs()`, held in `LedExplosions`), `add_unseen_rounds` (:524-534) and `observe_rounds` (:535-545, the round ledger sees the reconstructor's rounds plus own predicted rounds). The session rebuilds the reconstructor and resets the feed on a reconnect, a first real agent id or a map change (:729-735). The smoothed RTT is `rtt_ewma_ns` (:461), updated in the `k_pong` case (:880-893, the update at :889), -1 until the first sample.
- The phantom. Because the reconstructor ignores agents, a remote disc the server stops on a player flies on, hits the wall behind and is reported as a detonation there: `lead_detonations` plays its sound at the wall, and the server's blast at the player (more than 2 m away) plays a second time (sound_feed.cpp:300-330 with `LedExplosions::consume`).
- Agent contact in the kernel: `resolveProjectileCollisions` (src/unbound/physics/projectile.hpp:540-740 doc, projectile.cpp:818-1127). Rounds with `k_landing` behaviour or a `k_shockwave` body never touch agents (:905-906); a round with `left_map_at` set is skipped unless it left on this tick (:907-909); only `k_free` rounds and rounds that stuck to a surface on this very tick (`k_stuck` with `scratch.stuck_this_tick`) are tested (:910-912). Proximity (:925-947): a round not already despawning, not freshly stuck, not leaving the map this tick, with `contactRule(p, now).proximity_radius > 0`, despawns when its swept centre (radius 0) meets any agent's swept capsule grown by that radius, owner included, no grace; its position is not moved. A sticky round with `armed_remaining_ns > 0` that came loose passes agents (:949-951). Direct (:953-1006): the nearest touch over every agent's swept capsule (`sweptSphereCapsuleOverlap`, physics/collision.hpp:104, axis from `capsuleAxisEndpoints` at `body.prev_position` and `body.position` lifted by half the capsule height) and, when `bucklerBlocking(agent, now)` (kinematics/buckler.hpp:38), its dome (`sweptSphereDomeEntry`, physics/buckler_dome_hit.hpp:32, radius `bucklerDomeRadius(suit)`, pole `aimDirFromViewAngles(agent)`), a dome winning a tie, lower index winning other ties; the owner is skipped while the round's age is below `k_owner_collision_grace` (100 ms, projectile.hpp:86) unless the body is `k_ball`. The round stops at `prev + (pos - prev) · hit_t` (:1015). It bounces and keeps flying when `alwaysBouncesOffAgents(weapon)` (unbound/game/direct_hit.hpp:74, the `k_ball` body) or `!contactRule(p, now).armed` (:1019); otherwise it despawns (:1107-1111: `!rule.sticks` or a weapon without `weapon::Fuse::fuse_after_impact > 0`), or attaches to the agent (:1112-1126, reported as an `AttachEvent`, on the wire a `k_attach`). Friendly fire gates damage only: a round still despawns on a teammate (:1041 and the doc at projectile.hpp:604-606). Dead agents are erased from the world at the end of each step (world_step.cpp:859), so every agent of a world is a target, spawn-held ones included.
- STATUS: docs/status/network.md:6 and :10 describe the reconstructor and the feed (the orchestrator updates them at landing).
- No `docs/issues/` file covers these items; none is closed.

## Design

Modules: `client` (new catch_up_clock, new round_contact, remote_explosion_feed, remote_projectile_reconstructor), `session` (client_session.cpp, client_session.hpp doc). Edges used: session -> client (allowed), client -> physics, client -> kinematics, client -> game, client -> state (scripts/dependency_rules.txt:20-23, :603-604). No new package edge. New target edges: `//src/unbound/client:remote_explosion_feed` -> `:catch_up_clock`; `:remote_projectile_reconstructor` -> `:round_contact`; `:round_contact` -> `//src/unbound/physics:types` (collision.hpp, projectile.hpp: `contactRule`, `k_owner_collision_grace`), `//src/unbound/physics:sim` (buckler_dome_hit.hpp; `contactRule`'s definition), `//unbound/kinematics:suit`, `:buckler`, `:buckler_dome`, `:weapon_pose`, `//unbound/game:direct_hit`, `//unbound/state:agent`, `:projectile`, `//unbound/common:units`, `:weapon`, `:extension` (`weapon::Fuse` for `attaches`). No include cycle: round_contact depends on nothing in client.

Data/algorithm split: catch_up_clock.hpp is a pure leaf; round_contact.hpp holds one data type (`ContactTarget`, `RoundContact`) and two pure functions; the feed and the reconstructor own state.

Threads: everything runs on the client session thread (runClientThread). Nothing is shared with the render thread except the published view, as today.

No config key, binding, wire, map, snapshot or kernel change.

### 1. The catch-up clock (client/catch_up_clock.hpp)

`lag` is how late something is first shown (first shown tick minus its true tick), `since` the time since it was first shown. `W = catchUpWindow(lag)`. With `x = since / W`:

presentedAge(lag, since) = since + lag · (1 - (1 - x)²) for 0 ≤ since < W and 0 < lag ≤ 1 s, else since + lag.

So the presented age is 0 when first shown, runs at speed 1 + 2·lag / W at the start and at speed 1 from W on, is monotone, never exceeds the true age `since + lag`, and equals it from W on. The double result is rounded to the nearest ns; the branch `since ≥ W` returns `since + lag` exactly. Start speeds: lag 25 ms (W 60 ms) 1.83x; lag 30-125 ms (W = 2·lag) 2x; lag 145 ms (100 ms RTT, mid cadence) 2.16x; lag 245 ms (200 ms RTT) 2.96x.

### 2. Presented explosions (client/remote_explosion_feed)

`Tracked` gains `std::optional<TickPoint> first_shown`. `presented(now)` walks the held explosions in `explosions()` order; each one without `first_shown` gets `first_shown = now`; each copy gets `spawn_timestamp = now - presentedAge(first_shown - true stamp, now - first_shown)`. The method is non-const (it sets `first_shown`) and returns a new vector. `explosions()`, `ingest`, `lead`, `prune` and `reset` keep their meaning; `prune` still drops by the true stamp. Since the presented age never exceeds the true age, a blast still visible by its presented age is never pruned (2 s retention against a 350 ms lifetime).

Session publish block, in this order: build `render_world` and its explosions from `explosions()` (true stamps) as today; `replay.clientWorld(render_world, ...)`; then `render_world.explosions = remote_explosions.presented(client->tick());`; then `session_view.setWorld(...)`. Recordings and the kill-cam keep the true stamps. The drawn blast plays from its first frame; death debris (debris.cpp:251) now meets most blasts inside its 150 ms window: intended.

An own blast led by `own-shot-feedback` is stamped at its predicted tick, normally `client->tick()`, so its lag is 0 and it is shown unwarped.

### 3. The contact test (client/round_contact)

`contactTargetOf(agent, tick)` precomputes one agent's swept capsule, radius and dome at one tick, exactly as `resolveProjectileCollisions` does for its agents (capsule from `suitCapsule(suit)`, centre lifted by half `heightMm()`, `bucklerBlocking(agent, tick)`, `bucklerDomeRadius(suit)`, `aimDirFromViewAngles(agent)`). `firstAgentContact(round, tick, targets)` takes the round's state right after its `stepProjectile` at `tick` and answers the kernel's question "does an agent end or stick this round on this tick", without changing anything. The API sketch lists every rule. A swept-box prefilter (`aabbsMeet`, as the kernel) is allowed and must not change any result.

### 4. Hide on predicted contact (client/remote_projectile_reconstructor)

- Contact targets: at the start of every `step(now_tick, ..., agents, ...)` the reconstructor stores `contactTargetOf(a, now_tick)` for every `a` of `agents` as the targets of `now_tick`, replacing a previous call's for that tick, and forgets targets of ticks outside `(now_tick - k_contact_history_ticks · tick, now_tick]`. The session steps the reconstructor at every predicted tick with the predicted world after that tick, so a catch-up tick in the last 640 ms is tested against the agents the client had predicted (and drew) at that tick. A tick without stored targets (older than the history, or never stepped) is not tested.
- `Tracked` gains: `std::optional<TickPoint> hidden_since`, `ProjectileState contact_state`, `bool contact_published`, `bool ever_hidden`.
- In the catch-up loop, after `stepProjectile` at `next` and before the bounce and detonation reports: when the round was never hidden (`ever_hidden == false`) and `next` has targets, `firstAgentContact(t.state, next, targets)`. On a contact: `hidden_since = next`, `ever_hidden = true`, `contact_published = false`, `contact_state` = the stepped state with `position` = the contact point and `should_despawn = true`. A hidden round adds nothing to `bounces()`, `detonations()` or `leadableDetonations()`. A round is hidden at most once: after it is shown again it takes no contact test, so a round still overlapping the agent it was hidden on does not flicker. Attached-round carrying, settling and the end tests run as today.
- Held sticky rounds: when the contact `attaches` (a sticky hit that the kernel turns into an attach, `RoundContact::attaches`), the round stops at `next`: `stepped_to` stays `next` and the round is not stepped while hidden. The server's `k_attach` (or the un-hide timeout) then lets the next `step()` catch it up from `next` as any round behind `now_tick`, so an attached round rides its agent from the contact on instead of having flown on unseen into a wall and been removed before its `k_attach` arrived. Every other hidden round keeps being stepped unseen.
- Beams: a beam-kind round (`isBeamProjectile`, the rail slug) is never hidden. On a contact it finishes at that tick at its contact state (`finished_at = next`, frozen for `k_remote_beam_linger` exactly as after a solid hit, `should_despawn` false in the frozen copy), so its drawn beam ends at the target; no detonation is reported for that tick.
- Un-hide: at the start of a step, before its catch-up, a hidden round with `now_tick - hidden_since >= round trip + k_hidden_round_grace` is un-hidden (its later ticks report again; no further contact test); so is a hidden round that `ingest` attaches (`k_attach`). `ever_hidden` stays true.
- End: a hidden round whose stepped state ends (solid, lifetime, settled-mine linger) is removed without reports. If its contact was never published it is listed in `unseenEnded()` with `end_position` = the contact point and `end_tick` = `hidden_since`; the same holds for a deferred round (end event before first publication) that hid during its deferred stepping. A `k_despawn`/`k_explosion` for a round whose contact was published erases it at once (it counts as published); a held sticky round is erased the same way.
- Output: a hidden round with `contact_published == false` is output once as `contact_state` (then `contact_published = true`, `published = true`); a hidden round with its contact published is not output; every other round as today.
- `setRoundTrip(rtt)` stores the round trip; until called it is `k_default_round_trip`. `reset()` keeps it and clears the contact targets.
- `leadableDetonations()`: the `detonations()` entries of the last step whose round has `ever_hidden == false`, same order.

Why the grace is 120 ms: the server's end event for a contact at client tick C arrives at C + RTT + 20 ms (the lead) + 0-50 ms (the cadence flush); 120 ms leaves 50 ms for jitter. A lost event (reliable resend) can un-hide a round briefly before its event removes it: accepted.

### 5. Session wiring (session/client_session.cpp)

- `lead_detonations`: unchanged for `detonations()` (sound now, `LedExplosions::lead`). Then for each `d` of `leadableDetonations()`: `remote_explosions.lead(d.projectile_id, Explosion{.position = d.position, .source_weapon = d.weapon, .spawn_timestamp = d.tick})`. A matching server blast within `k_led_explosion_match_mm` then adds nothing; a farther one adds a second blast (the feed's ingest rule from `own-shot-feedback`). A detonation during catch-up has `d.tick` in the past, so its blast warps from there. Accepted residual: when the server stops a round on an agent that the client predicted elsewhere (no predicted contact), the client leads the blast where the reconstructor's round meets a wall, and the server's blast at the agent, more than 2 m away, is then added as a second blast; today the same case already plays two blast sounds.
- `k_pong`: after `rtt_ewma_ns` is updated, `remote_reconstructor.setRoundTrip(fromNanos(std::llround(rtt_ewma_ns)))` (unbound/common/units.hpp:129). After the reconstructor is rebuilt at a Welcome (:729-735), the same call when `rtt_ewma_ns >= 0`.
- Publish block: as Design 2.
- Comments: the reconstructor comment block at :464-469, the feed comment at :482-483, the `lead_detonations` comment at :508-509 and the publish comments at :1228-1239 and :1249-1250 say what the code now does (blasts drawn on the catch-up clock, recorded at true stamps; rounds hidden on predicted contact; visuals led only for never-hidden rounds). No history wording.
- client_session.hpp runClientThread doc: the recording sentence (:93-95) says the explosion feed's true stamps are recorded and the published view gets `RemoteExplosionFeed::presented`; one sentence says remote rounds hide on predicted contact and never-hidden detonations are led as visuals.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_catch_up_min_window` | 60 ms | engineering: six ticks, so a small lag never starts above 2x speed | client/catch_up_clock.hpp |
| `k_catch_up_max_window` | 250 ms | engineering: in sync before the 350 ms blast fades; about 3x start at 200 ms RTT (report section 1) | client/catch_up_clock.hpp |
| `k_catch_up_max_lag` | 1 s | developer (report section 1: "Events more than 1 s late keep today's behaviour") | client/catch_up_clock.hpp |
| window | clamp(2·lag, min, max) | report section 1 | `catchUpWindow` |
| `k_contact_history_ticks` | 64 (640 ms) | engineering: a fire event arrives RTT + 20-70 ms late; covers RTT up to the 360 ms the netcode supports (report S8) plus 200 ms | client/remote_projectile_reconstructor.hpp |
| `k_hidden_round_grace` | 120 ms | engineering: 20 ms lead + 50 ms cadence + 50 ms jitter (Design 4) | client/remote_projectile_reconstructor.hpp |
| `k_default_round_trip` | 200 ms | engineering: the top of the usual range until the first RTT sample (hidden 320 ms) | client/remote_projectile_reconstructor.hpp |
| `k_owner_collision_grace` | 100 ms | existing kernel constant, read, not copied | physics/projectile.hpp:86 |
| `k_led_explosion_match_mm` | 2000 mm | existing (moved by own-shot-feedback) | client/remote_explosion_feed.hpp |

### Public API sketch

src/unbound/client/catch_up_clock.hpp (new, `//src/unbound/client:catch_up_clock`, header-only, deps `//unbound/common:units`):

```cpp
/// \brief The shortest catch-up window: a lag up to half of it plays at most 2x at the start.
inline constexpr NanosecondI64 k_catch_up_min_window = 60'000'000 * ns;
/// \brief The longest catch-up window: a late event is in sync with real time at most this long
///   after it is first shown.
inline constexpr NanosecondI64 k_catch_up_max_window = 250'000'000 * ns;
/// \brief The largest lag that is caught up; a later event is shown at its true age at once.
inline constexpr NanosecondI64 k_catch_up_max_lag = 1'000'000'000 * ns;

/// \brief The time over which an event first shown `lag` late catches up with real time:
///   clamp(2 * lag, k_catch_up_min_window, k_catch_up_max_window).
/// \detail Any lag, negative included (then k_catch_up_min_window). Pure.
[[nodiscard]] NanosecondI64 catchUpWindow(NanosecondI64 lag);

/// \brief The age at which an event that happened `lag` before it was first shown is presented
///   `since` after it was first shown.
/// \detail With W = catchUpWindow(lag): for 0 < lag <= k_catch_up_max_lag and 0 <= since < W,
///   since + lag * (1 - (1 - since / W)^2), rounded to the nearest ns; in every other case
///   (lag <= 0, lag > k_catch_up_max_lag, since < 0, since >= W) exactly since + lag. So: 0 at
///   since == 0 for a caught-up lag; never below since and never above since + lag; non-decreasing
///   in since; equal to since + lag from W on; an event shown on time (lag 0) or too late to
///   catch up is presented at its true age. Pure.
[[nodiscard]] NanosecondI64 presentedAge(NanosecondI64 lag, NanosecondI64 since);
```

src/unbound/client/round_contact.hpp (new, `//src/unbound/client:round_contact`, with round_contact.cpp):

```cpp
/// \brief One agent as a target of round contacts at one tick: what resolveProjectileCollisions
///   (physics/projectile.hpp) precomputes per agent. Build with contactTargetOf.
struct ContactTarget {
    std::uint64_t agent_id = 0;
    /// Capsule axis end points at tick start (from body.prev_position) and end (body.position),
    /// each centre lifted by half suitCapsule(suit).heightMm(), as capsuleAxisEndpoints gives.
    Vec3<Length> bottom_prev, top_prev, bottom_now, top_now;
    Length radius;
    /// bucklerBlocking(agent, tick); the dome fields below are meaningful only when set.
    bool dome_up = false;
    Vec3<Length> dome_centre_prev, dome_centre_now;
    Length dome_radius;
    Vec3<double> dome_pole;
};

/// \brief `agent` as a contact target at `tick`: its suit's capsule swept from
///   body.prev_position to body.position, and its buckler dome when bucklerBlocking(agent, tick)
///   (radius bucklerDomeRadius(suit), pole aimDirFromViewAngles(agent), centres the capsule
///   centres). Pure.
/// \pre `agent.spawn.suit_type` is a valid suit (suitCapsule's own); not checked.
[[nodiscard]] ContactTarget contactTargetOf(PlayerState const& agent, TickPoint tick);

/// \brief How a round met an agent.
enum class RoundContactKind : std::uint8_t {
    k_hit,        ///< it touched the capsule or dome and despawns or sticks there
    k_proximity,  ///< its live proximity fuse triggered on the agent
};

/// \brief Where and on whom a round ended or stuck on an agent.
struct RoundContact {
    std::uint64_t agent_id = 0;
    /// k_hit: the first touch, prev_position + (position - prev_position) * t rounded to whole mm;
    /// k_proximity: the round's position (the kernel does not move a proximity-triggered round).
    Vec3Point<ExactLength> point;
    RoundContactKind kind = RoundContactKind::k_hit;
    /// k_hit only: the kernel attaches the round to the agent instead of ending it
    /// (contactRule(round, tick).sticks and its weapon's weapon::Fuse::fuse_after_impact > 0).
    /// Always false for k_proximity.
    bool attaches = false;
};

/// \brief Whether the kernel would end or stick `round` on an agent of `targets` at `tick`,
///   without changing anything: the agent rules of resolveProjectileCollisions for one round.
/// \pre `round` is the round's state right after its stepProjectile at `tick` (its
///   prev_position -> position is that tick's path); `round.spawn.weapon != k_none`;
///   `tick >= round.spawn.spawn_timestamp` (contactRule's own). Not checked; a violation gives an
///   unspecified result.
/// \detail Never a contact (nullopt): a `k_shockwave` body or `k_landing` behaviour; a round with
///   `left_map_at` set to another tick than `tick`; a round whose motion is not `k_free` unless
///   it is `k_stuck` with `scratch.stuck_this_tick`; empty `targets`.
/// \detail Proximity first: when the round is not `should_despawn`, not freshly stuck, did not
///   leave the map at `tick`, and `r = contactRule(round, tick).proximity_radius > 0`, the first
///   target in order whose swept capsule, grown by `r`, meets the round's swept centre (radius 0)
///   gives {that agent, round.live.position, k_proximity}. The owner counts, with no grace.
/// \detail Then a sticky round that came loose (`contactRule(...).sticks`, not freshly stuck,
///   `armed_remaining_ns > 0`) has no contact. Otherwise the earliest touch along the round's path
///   of its sphere (radius `weapon::describe(projectileBody(round)).radius`) with any target's swept
///   capsule or, when `dome_up`, its dome's front cap (sweptSphereDomeEntry) wins; a dome wins a
///   tie with a capsule, a lower index any other tie. The target whose agent_id is
///   `round.spawn.owner` is skipped while `tick - spawn_timestamp < k_owner_collision_grace`,
///   unless the body is `k_ball`. When the winning touch is a bouncing contact
///   (`alwaysBouncesOffAgents(weapon)` or `!contactRule(round, tick).armed`) the result is nullopt
///   (the round keeps flying); otherwise {that agent, touch point, k_hit, attaches as documented
///   on RoundContact}. No team or friendly-fire
///   test: the kernel stops a round on a teammate too. Pure.
[[nodiscard]] std::optional<RoundContact> firstAgentContact(ProjectileState const& round,
                                                            TickPoint tick,
                                                            std::span<ContactTarget const> targets);
```

src/unbound/client/remote_explosion_feed.hpp (as after `own-shot-feedback`, plus):

```cpp
    /// \brief The held explosions as they are drawn at `now`: one copy per explosions() entry, in
    ///   its order, each `spawn_timestamp` set to `now - presentedAge(lag, now - first_shown)`
    ///   (client/catch_up_clock.hpp), where `first_shown` is `now` of the first presented() call
    ///   that returned this explosion and `lag = first_shown - its true spawn_timestamp`.
    /// \detail So a blast first returned with a true age of `lag` is returned at age 0 and catches
    ///   up to its true age within catchUpWindow(lag); one returned on time, or more than
    ///   k_catch_up_max_lag late, keeps its true stamp. position and source_weapon are unchanged.
    ///   explosions() keeps the true stamps, and prune() goes by them. Calls with a `now` earlier
    ///   than a previous call's are not supported (the client tick only advances between
    ///   resets). Empty feed: empty result.
    [[nodiscard]] std::vector<Explosion> presented(TickPoint now);
```

The class doc gains: "The client draws presented(now) and records explosions(): a late blast is drawn from its first frame on the catch-up clock, the recording keeps the server's (or the predicted) stamp."

src/unbound/client/remote_projectile_reconstructor.hpp (additions and changed docs):

```cpp
/// \brief How many ticks of contact targets the reconstructor keeps (step()): a catch-up tick
///   older than that is not tested for agent contact.
inline constexpr int k_contact_history_ticks = 64;
/// \brief How long past the round trip a round hidden on a predicted agent contact waits for the
///   server's end event before it is shown again.
inline constexpr NanosecondI64 k_hidden_round_grace = 120'000'000 * ns;
/// \brief The round trip the reconstructor assumes until setRoundTrip is called.
inline constexpr NanosecondI64 k_default_round_trip = 200'000'000 * ns;

class RemoteProjectileReconstructor {
   public:
    /// \brief Sets the round trip used to un-hide a round (step()). Kept by reset().
    /// \detail A negative `round_trip` counts as 0.
    void setRoundTrip(NanosecondI64 round_trip);

    /// (ingest doc gains) A `k_attach` that attaches a hidden round also shows it again (it then
    ///   rides the agent as every attached round). A `k_despawn`/`k_explosion` for a hidden round
    ///   that a step already output at its contact removes it at once, as a published round.

    /// (step doc gains)
    /// \detail Contact targets: the call first stores contactTargetOf(a, now_tick) of every `a` in
    ///   `agents` as the targets of `now_tick` (replacing an earlier call's for that tick) and
    ///   forgets every stored tick t with t <= now_tick - k_contact_history_ticks ticks or
    ///   t > now_tick.
    /// \detail Hiding: after each catch-up stepProjectile at tick `next`, a round that was never
    ///   hidden and for which targets of `next` are stored is tested with firstAgentContact. On a
    ///   contact the round is hidden from `next`: that tick's bounce and detonation are not
    ///   reported, and the round keeps being stepped (catch-up, carry, settle, end tests) without
    ///   reports or contact tests while hidden. The first step() output after the contact lists it
    ///   once at its contact state (its stepped state at `next` with position = the contact point
    ///   and should_despawn true); later outputs omit it. A beam-kind round (isBeamProjectile) is
    ///   never hidden: a contact finishes it at that tick at its contact state, frozen for
    ///   k_remote_beam_linger as after a solid hit, with no detonation reported.
    /// \detail A round whose contact `attaches` (RoundContact::attaches) is held: it is not
    ///   stepped while hidden (it stays at its state of tick `next`), and once a k_attach or the
    ///   timeout below shows it again, the next call catches it up from `next` like any round
    ///   stepped behind `now_tick` (riding its agent after a k_attach).
    /// \detail Showing again: at the start of a call, before any catch-up, a hidden round with
    ///   now_tick - its contact tick >= the round trip (setRoundTrip) + k_hidden_round_grace is
    ///   no longer hidden: it is output at its stepped state and reports again from its next
    ///   catch-up tick. A round is hidden at most once: once shown again it is never
    ///   contact-tested.
    /// \detail A hidden round whose stepped state ends (solid, lifetime, settled-mine linger) is
    ///   removed without a report; if no output ever listed it, unseenEnded() lists it with
    ///   end_position = its contact point and end_tick = its contact tick.
    void step(/* unchanged signature */);

    /// (bounces() and detonations() docs gain) "Ticks at which the round was hidden (step())
    ///   are not reported."

    /// \brief The entries of detonations(), in order, whose round was never hidden on an agent
    ///   contact (step()): the detonations the client may show before the server's event.
    ///   Replaced by every step(); empty before the first step() and after reset().
    [[nodiscard]] std::vector<ExplosionEvent> const& leadableDetonations() const;

    /// (reset doc gains) "Also forgets every stored contact target and hidden round; the round
    ///   trip stays."
};
```

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l` on main at 95f4393:

| Header | Target | rdeps |
|---|---|---|
| src/unbound/client/remote_projectile_reconstructor.hpp | //src/unbound/client:remote_projectile_reconstructor | 16 |
| src/unbound/client/remote_explosion_feed.hpp | //src/unbound/client:remote_explosion_feed | 11 (55 after `own-shot-feedback` makes `session:sound_feed`, itself at 55 rdeps, include it) |
| src/unbound/session/client_session.hpp (doc only) | //src/unbound/session:client_session | 9 |
| src/unbound/client/catch_up_clock.hpp, round_contact.hpp | new | 0 |

No header the whole tree includes. The feed header edit is a commit of its own (step 3), so the sound_feed dependents rebuild once.
Expected size: 10 production files (catch_up_clock.hpp, round_contact.hpp/.cpp, remote_explosion_feed.hpp/.cpp, remote_projectile_reconstructor.hpp/.cpp, client/BUILD.bazel, client_session.cpp, client_session.hpp). Two modules. About 70-90 coder turns.

### Derived data

- Kernel identity hash: unchanged. Nothing under src/unbound/physics/ or unbound/ changes; `//src/unbound/physics:kernel_identity_test` passes untouched.
- Wire, game version, snapshot format: unchanged (no change in net/, sync/ or unbound/common/game_version.hpp).
- Recordings: format unchanged. A joiner's recording keeps true explosion stamps (as today). Its remote rounds now leave the recorded world at a predicted agent contact instead of flying on: that is the recorded truth of what the reconstructor holds. Replay goldens: none record a joiner's reconstructor output; unchanged.
- Relation tests and tuning tables: none touched.

## Acceptance criteria

1. `catchUpWindow(l)` is 60 ms for l ≤ 30 ms, 2·l for 30 ms ≤ l ≤ 125 ms and 250 ms for l ≥ 125 ms.
2. For 0 < lag ≤ 1 s: `presentedAge(lag, 0) == 0`, `presentedAge(lag, W) == W + lag`, `presentedAge(lag, s) == s + lag` for every s ≥ W, values non-decreasing in s, and within [s, s + lag].
3. `presentedAge(lag, s) == s + lag` for lag ≤ 0, for lag > 1 s and for s < 0.
4. `RemoteExplosionFeed::presented(now)` returns one copy per `explosions()` entry in the same order with position and weapon unchanged; on its first `presented` call an explosion with true age `lag` in (0, 1 s] has presented age 0, from `first_shown + catchUpWindow(lag)` on its true age; `explosions()` still carries the true stamps after any number of `presented` calls.
5. In client_session.cpp, `replay.clientWorld` receives the feed's true stamps and `session_view.setWorld` the `presented(client->tick())` copies.
6. `firstAgentContact` follows every rule of its doc: never for shockwave, landing, non-free (other than freshly stuck), loose sticky or off-map rounds; proximity before direct; owner skipped only inside `k_owner_collision_grace` (and never for proximity); a teammate of the owner is a contact; a bouncing contact is no contact; a dome wins a tie; `attaches` is true exactly for a sticky round whose weapon has `fuse_after_impact > 0`.
7. A remote round whose path crosses an agent of the step's targets is output once at the contact point with `should_despawn` and absent from `projectiles()` on the following steps; no bounce or detonation of it is reported while it is hidden. A round shown again is never hidden a second time.
8. A rail slug whose path crosses an agent stays listed frozen at the contact point for `k_remote_beam_linger` and is never hidden.
9. A hidden round reappears at its stepped state on the first step with now_tick - contact tick ≥ round trip + 120 ms when no end event came; a `k_despawn`/`k_explosion` before that removes it for good; a `k_attach` shows it attached. A hidden sticky round whose contact `attaches` is not removed by a wall behind the agent before its `k_attach`: after the `k_attach` it is listed riding the agent.
10. A round hidden before it was ever output and ending while hidden is listed in `unseenEnded()` ending at the contact point and tick.
11. `leadableDetonations()` lists exactly the `detonations()` entries of rounds never hidden; the session leads exactly those into `RemoteExplosionFeed::lead` stamped at the detonation tick, and still leads the sound of every `detonations()` entry at once.
12. The session calls `setRoundTrip` after every RTT update and after each reconstructor rebuild when an RTT is known.
13. No file under src/unbound/physics/, unbound/, src/unbound/net/ or src/unbound/sync/ changes; existing reconstructor, feed and session tests pass unchanged.
14. Comments and the runClientThread doc describe the behaviour without history wording; `python3 scripts/check_docs_refs.py --check`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`catchUpWindow` / `presentedAge` (catch_up_clock_test.cc): classes lag ≤ 0, small lag (below half the min window), mid lag (window 2·lag), large lag (max window), lag exactly `k_catch_up_max_lag` (warped) and just above (passthrough), since < 0, since 0, inside the window, exactly W, beyond W. Assert the properties of criteria 1-3 with the constants named, monotonicity over a fine sweep of `since`, and the start speed bound (presentedAge(lag, 1 ms) ≤ 1 ms · (1 + 2·lag / W) + 1 ns). Do not pin intermediate values of the curve.

`RemoteExplosionFeed::presented`: empty feed; one ingested blast first presented `lag` after its tick (age 0), then at W (true age) and later (true age); a blast presented first on its own tick (unchanged stamp); a blast first presented 1.5 s late (true stamp); two blasts first presented at different ticks each on their own clock; `explosions()` and `prune()` unaffected by presented (a blast prunes by its true age); a led blast (lead with the current tick) presented unwarped; after `reset()` a re-ingested id starts a fresh clock.

`contactTargetOf` / `firstAgentContact` (round_contact_test.cc), with rounds stepped by `stepProjectile` on the flat map and agents built as in the reconstructor tests: a disc crossing an agent's capsule (k_hit, point on the segment, inside the capsule radius plus round radius of the axis); the same disc missing by 1 m (nullopt); the owner within and after the grace; a teammate (contact); a sticky grenade hitting an agent (k_hit, `attaches` true) and a disc (`attaches` false); a `k_ball` weapon round (no contact); an unarmed mortar shell before its arm delay (no contact); a grenade launcher shell past its bounce window passing within its proximity radius (k_proximity at its position, owner included); a shockwave part, a stuck round of an earlier tick and a round left off the map on an earlier tick (no contact); two agents on the path (the nearer one); a buckler-blocking agent facing the round (contact on the dome, point outside the capsule). Precondition violations are not tested.

`RemoteProjectileReconstructor` (remote_projectile_reconstructor_test.cc): a round fired at an agent that is passed to every step: output once at the contact point with `should_despawn`, then absent; no detonation and no bounce reported for it, even when it later reaches a wall; `leadableDetonations()` empty for it. A `k_explosion` after the contact output: gone for good. No event: reappears on the first step at contact tick + round trip + 120 ms (with `setRoundTrip` given and with the default), and from then reports its wall detonation in `detonations()` but not in `leadableDetonations()`. A sticky round hidden on contact with a wall 3 m behind the agent, then `k_attach` arriving 30 ticks later: output attached, riding the agent (not removed at the wall). A round shown again by the timeout whose path still crosses the agent: not hidden again. A rail slug crossing an agent: frozen at the contact point for the linger, then removed, never hidden, no detonation. A round whose fire and explosion arrive in one batch and which hits an agent during the deferred stepping: listed in `unseenEnded()` ending at the contact. Agents passed only at the last step (no stored targets for earlier catch-up ticks): no contact tested on those ticks. A round that never meets an agent: unchanged behaviour (existing tests). `reset()` keeps the round trip.

Smoke (new test in src/unbound/client/, the pattern of `client/hand_slot_smoke_test.cc` with a `GameServer` on the flat map): a remote shooter and a target agent 15 m in front of it, a disc fired at the target with a wall far behind. Each server tick, collect `toNetEvents(server.events())`; feed them to a `RemoteProjectileReconstructor` and a `RemoteExplosionFeed` 12 ticks late (a 120 ms delay); step the reconstructor every tick with `server.state().agents` as the predicted agents. Assert over the run: the reconstructor output lists the disc at most once with `should_despawn` near the target, never past it; `detonations()` stays empty; the feed holds exactly one explosion, its true stamp is the server's explosion tick, and its first `presented()` age is 0.

Must not be tested: the window and grace constant values themselves, curve values between 0 and W, the history length, the session's exact call order beyond criteria 5, 11 and 12.

## Playtest steps

Setup for each: machine A `./play --host` on a flat map with a wall (host config `bots = 2`, `game_mode = tdm`); machine B `./play --connect <A's IP>`; on B add delay with `sudo tc qdisc add dev <iface> root netem delay 50ms` (100 ms round trip) or `delay 100ms` (200 ms), removed with `sudo tc qdisc del dev <iface> root`.

- P-NET-74 Remote blasts play from their start (B at 0, 100 and 200 ms RTT; A fires discs, grenade launcher shells and a mortar at walls and at the ground 20-40 m from B, with B watching from the side). Correct: every blast B sees starts small and grows through its whole animation, a little faster than normal for its first quarter second, and its sound comes with or before the first frame. Wrong: a blast that appears already large or half faded; a blast that plays twice. Over-corrected: blasts that visibly run in slow motion or keep playing after the smoke and debris of the same blast are gone.
- P-NET-75 Remote rounds stop at their targets (B at 100 and 200 ms RTT; A or a bot fires the chaingun and the disc launcher at B and at the other bot, both standing and strafing 10-30 m in front of a wall; then A, with a sticky grenade arm, throws sticky grenades at the other bot from 10 m). Correct: a round that hits a player ends at that player; a disc that hits a player blows up once, at the player; nothing explodes on the wall behind; a sticky grenade that hits the bot vanishes at the bot for at most a moment, then shows stuck on the bot until it blows. Wrong: rounds flying on past the player for a moment; a second blast or blast sound at the wall behind a hit player; a stuck grenade that is invisible until its blast. Over-corrected: rounds that vanish next to a player they clearly missed and stay gone (a round that vanishes and reappears a moment later, flying on, is accepted when the target dodged sideways at that instant).

Supersedes no existing step. P-NET-35's "an A round flying on ... past B on B's view only" stays as written; it now also covers this plan. Amends P-NET-35's rewind sentence: on rewind a blast plays from its recorded stamp (partly faded when it arrived late), unlike the live view.

## Sequencing

1. `catch_up_clock.hpp` and its `cc_library` (header-only).
2. `round_contact.hpp/.cpp` and its `cc_library`.
3. `RemoteExplosionFeed::presented`, `first_shown`, the class doc and the `:catch_up_clock` dep (its own commit: the feed header has about 55 dependents after `own-shot-feedback`).
4. Reconstructor: constants, `setRoundTrip`, contact targets, hide and un-hide, the unseen rule, `leadableDetonations`, the `:round_contact` dep.
5. client_session.cpp wiring (`lead_detonations`, `k_pong`, the Welcome rebuild, the publish block) and the comment and doc updates in client_session.cpp/.hpp.

Steps 1 and 2 are independent; 3 needs 1; 4 needs 2; 5 needs 3 and 4. This plan must land after `net-adaptive-resend-a..c`, `own-shot-feedback` (the feed's `lead` and ingest rule), `own-reconcile`, `correction-blending-a/b` and `provisional-hit-marker`, which all edit client_session.cpp; it runs alone (one plan builds at a time). Part b starts after this part is merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed (the contact test mirrors kernel code cited line by line; no geometry is assumed); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist (PLAYTEST.md ends at P-NET-50; the uncommitted plans hold 51-54 and 56-73, among them 68 in `late-action-backdating-a` and `server-hardening-b`, 70-72 in `remote-rounds-prediction`, 72-73 in `knock-tolerant-basis`; this part takes 74-75 and part b 76; the orchestrator renumbers on a clash); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the feed header edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no change to `stepWorld`, fixed-point state or time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
