# Netcode: feels local at any ping

Scope: what keeps the local player's own shots, actions and movement independent of ping, and what else the 16v16 audit (`2026-12-10-netcode-16v16-audit.md`) still leaves open on main at `1593bcd`.
Method: five readers mapped the current code, each with an adversarial verifier.
The verifiers corrected several proposals that would have broken the promise.
Raw findings, with every file:line, are kept outside the repo; the plans cite the code themselves.

The promise this work keeps: a shot fires exactly when and where it was pressed, at any ping.
External forces that arrive late may be blended toward the truth.
Remote things may be seen later, and some of them are time-warped to catch up.

## 1. What a joined player feels wrong today, and the fix

Own shots and actions:
- **Own blasts are silent on a joined client, at any ping.** The sound feed drops every event whose owner is the local player, explosions included, and the prediction emits no blast sound. The blast visual also arrives late: the predicted round vanishes at impact, nothing is drawn for RTT + 20-70 ms, then the blast appears with 40-77 % of its 350 ms animation already gone. Fix (plan `own-shot-feedback`): lead own blasts at the predicted tick, sound and visual, once per round. Only blasts that do not depend on a remote are led (a wall, the ground, a fuse); a direct hit on a player and a mine wait for the server, which also sounds them now.
- **A shot fired right after being knocked can vanish.** The client re-judges its own logged shots against the corrected body during a reconcile, deletes the ones that look implausible, and can delete ones the server accepted. Fix (plan `own-reconcile`): the server verdict is the only refusal path. The server-side half is sign-off item S1.
- **Disc and rocket jumps rubber-band at ping.** Three of four snapshots are lean (no rounds). Their replay runs without the own rounds in flight, so a self-blast in the replay window is undone for one snapshot and redone at the next. The same flicker brings back a remote the own round already killed. Fix (plan `own-reconcile`): a per-tick ring of predicted rounds seeds the replay, so a correct prediction reconciles to exactly itself.
- **A dash tap can dash twice.** A catch-up burst feeds the same input, edges included, to up to 4 steps; the input latch also hands one edge to two consumes. Fix (plan `own-shot-feedback`): edges reach exactly one step.
- **A knock over 2 m pops the camera instead of blending.** A light suit hit by a disc moves 4-7 m during the blind window at 100-200 ms. Fix (plan `correction-blending`): blend up to 12 m. The sub-tick render also saw-tooths by the correction every frame, and own rounds leave from the un-corrected muzzle; both are fixed there too.

Traffic (the resend example):
- The host resends every unacked reliable message every 50 ms whatever the RTT (3 copies at 100 ms, 5 at 200 ms). The client resends every unacked action every 10 ms (12 copies at 100 ms, 22 at 200 ms).
- Fix (plan `net-adaptive-resend`): an RTT estimator per stream (RFC 6298 in ticks, Karn's rule, backoff, one fast retransmit). The host learns each joiner's RTT from snapshot acks, about 20 samples a second, with no wire change. A clean link sends each message once.
- The client keeps a short early schedule for its own actions, at 10, 20, 30, 50, 80, 120, 160, 190 and 210 ms after the first send, then follows the RTO. A plain RTT-based timer would have turned loss bursts at 150-200 ms into refused shots. The schedule's last copy is exactly where the server's late window closes, so a shot that survives a loss burst today survives it after the change. That is 9 copies at most instead of up to 22, and on a clean link the ack stops them after RTT / 10 + 2.

Remote presentation:
- **Remote blasts** are drawn with most of their animation gone. Fix (plan `remote-catch-up`): a blast that arrives `lag` late is played from its start on a quadratic time warp that converges to real time. With `W = clamp(2·lag, 60 ms, 250 ms)` it starts at `1 + 2·lag / W` speed (2x for a small lag, about 3x at 200 ms RTT) and is in sync at W. Events more than 1 s late keep today's behaviour.
- **Remote rounds fly through their targets** for RTT + 20-70 ms (a chaingun round about 200 m at 200 ms). Fix (same plan): hide a remote round on contact with a predicted player, and keep its later wall blast from playing a phantom second explosion.
- **Remotes nudge**, and their heads, guns and lasers step at 20 Hz. Fix (plan `correction-blending`): smooth corrections under 1 m and smooth the look, render only.

## 2. Auto-go plans, in order

Each plan goes through coder → tester → reviewer in its own worktree, then merges with the full gate. One plan builds at a time (half the machine).

| Plan | What | Wire | Kernel hash |
|---|---|---|---|
| `net-adaptive-resend` | RTO estimator, Karn, backoff, fast retransmit, client early schedule, host ack flush after poll, RTT in the serve log, no client resends during an outage | no | no |
| `own-shot-feedback` | own blast sound and visual led, blocked-hit cue, per-step fire sounds, refused-shot trail, input edges once, reconcile profile scope | no | no |
| `own-reconcile` | no client re-judge of own shots, predicted-round ring for lean and partial replays, server-ended own rounds removed at once, rejected placements removed | no | no |
| `correction-blending` | ego blend up to 12 m, continuous sub-tick render, own rounds leave the drawn gun, small remote nudges and remote look smoothed | no | no |
| `remote-catch-up` | time-warped remote blasts, remote rounds hidden on predicted contact, remote wall blasts led | no | no |
| `timing-visibility` | single-rounded input lead, rttvar jitter margin, per-player late-input counters in the serve log | no | no |
| `server-hardening` | reliable spawn requests with retry and an idempotent host, no heal-teleport from a living body, Hello-only joiners time out, team-request token bucket, per-joiner exception catch, challenge only while unadmitted | no | no |
| `wire-bump` | one version bump: reliable bundles with a piggybacked ack, a connection nonce and stream epoch, a leave message, a varint part header, batched stats and summary, stable explosion and rubber-patch keys, full snapshots based on the newest acked full | yes, one bump | no |

`wire-bump` is lossless, so it falls under the auto-go rule. It is listed here so you can veto it before it starts; it runs last.

## 3. Developer decisions

- S1 (return fire after a knock): **yes, A + B.**
- S2 (late actions): **yes.** It means the user's tick: a late impulse acts as of the tick the player pressed, and a late round is judged against where players were at each tick of its catch-up.
- S3 (actions in the input datagram): **yes.**
- S4 (true-past remotes with server rewind): **no.** It would warp the other party around. The truth is the server's. Your perceived truth holds while nothing perturbs you, and even then your shot fires. Remotes stay predicted-present: small nudges are smoothed, there is no lag compensation and no rewind of other players.
- S5 (remote rounds): **go.** Fire and blast events every tick (after `wire-bump`), and remote rounds warped from the muzzle, with rounds whose path comes near the local player and fast bullets exempt.
- S6 (shedding the lead): yes, at 1 %. The client sheds excess input lead by running its simulation 1 % slow while the server-reported uplink slack allows; the slack field rides in `wire-bump`.
- S7 (remote rounds in the prediction): **yes, B.** A round's trajectory is fixed once its fire event spawns it, so predicting it does no repeated harm.
- S8 provisional hit marker: **yes, it is the original design.** A local "I should hit" sound and marker, then the server's sound and marker, so the gap between them shows the ping. The two-tone sound exists (the thump comes from prediction and the pling from `k_hit_confirm`). The marker was never built: the sound plan scoped the duo as audio-only, and the crosshair marker has always drawn on the confirm alone. It joins `own-shot-feedback`.
- S8 coasting ghost body: **no** (the leave message and the Hello-only timeout cover it).
- S8 admin password: **yes.** Ship no default password in the shipped and playtest configs; a dedicated server whose key is empty generates one at start and prints it.
- S8 unordered lane for hit cues: **postponed** until measured.
- S8 interest management: **postponed.** It is hard in a Tribes-like game, where most of the map is always visible.
- S8 above about 360 ms: **postponed.** Intercontinental play can reach 300 ms, but rarely.

## 4. For your sign-off

Each item gives the scenario first, then the mechanism, then the options. My recommendation is marked.

### S1. Return fire after a knock

You are in a light suit and an enemy disc lands next to you. You fire back at once. Your client has not seen the knock yet (it arrives one RTT later), so your shot leaves from where your body would have been without it. The server sees a 4-7 m gap between that origin and your server body, refuses the shot as implausible, and the round vanishes mid-flight about one RTT later. This happens at any ping in a light suit, and from about 180 ms in a medium suit.
The server's tolerance is fixed at 2 m and 20 m/s.

- (A) The server widens the tolerance by how long this player could not have known: about 30 m/s times the blind window, capped at about 8 m. This happens in both the in-time and the late judgement paths. It needs no wire change, but the server's judgement changes, so the kernel hash may move. Cost: a cheater can claim up to that slack.
- (B) Beyond the tolerance, the shot is not refused: it starts at the server's muzzle toward the aim point you pressed. It always fires, but it leaves a few metres from where you saw it.
- **Recommended: A + B.** Within the bound your shot is exactly yours; beyond it, it still fires.

### S2. Late actions land late

On a jittery Wi-Fi uplink an action sometimes reaches the server after its tick. A jump, dash or shockwave recoil then acts on the server a few ticks late, and you get pulled back and forward. A late round is caught up without hitting players, so a direct hit you saw can vanish.
Issue `26-10-19-13` already records the decision: back-date late impulses, and judge the catch-up of late rounds against the history of player positions.
It changes simulation outcomes, so the kernel hash is re-pinned.
- **Recommended: do it as a plan of its own after `own-reconcile`.** It is the last piece that makes a lost action copy truly ping-independent.

### S3. Actions ride the input datagram

One lost chat line, team pick or ballot holds back every later action behind it on the ordered stream. Each action also costs its own datagram.
The fix carries the unacked actions inside the per-tick input datagram, which already carries 8 redundant controls. The server dedupes by seq, and the snapshot's `actions_received` acts as the ack.
It changes how the server accepts actions (wire, plus a second delivery path that must never apply an action twice).
- **Recommended: yes, as part of or right after `wire-bump`, once `net-adaptive-resend` is measured.**

### S4. How remotes are shown: present guess or true past

At 150 ms you shoot an enemy who changed direction just before. Your screen shows a hit, but the server, which judges against where the enemy really was at your tick, says miss. Today remotes are drawn where the client guesses they are now: it extrapolates their last controls by about RTT + 20 ms.
- (A) Keep the guess. Add only the small-nudge smoothing (auto-go). Larger late reveals, such as a dash, still pop.
- (B) Draw remotes in their true past (interpolated between snapshots, about 100 ms + RTT/2 behind). The server rewinds targets to the tick you saw when it judges your shot ("favour the shooter"). What you hit is what you hit, and remotes never pop. Costs: remotes are seen later (you accepted that), and a victim can be hit "around a corner" up to the rewind bound. It is a large plan touching the wire (the view tick on each action), the kernel (history capsules, shared with S2) and the client presentation. Your own body stays predicted in the present.
- **Recommended: B, as its own plan after S2.** S2 builds the history judge it needs. It is the end state of "what I hit is what I hit". Until then, A.

### S5. Remote rounds leave the muzzle

At 200 ms an enemy disc first appears 15-28 m from its shooter.
- (A) Flush fire and blast events every tick instead of every 50 ms. That cuts 25 ms on average from every remote round and blast, with no presentation lag; it needs the reliable bundles of `wire-bump` to stay cheap.
- (B) Start each remote round at the muzzle and fast-forward it on the same quadratic warp as blasts. Rounds whose path comes near you are exempt and shown at their true position, and fast bullets are not warped. Cost: a warped round is briefly behind its true position.
- **Recommended: A after `wire-bump`, then B with the threat exemption.**

### S6. The input lead comes back down after a ping spike

One spike raises how far ahead your client runs, and the lead never comes down for the rest of the life. Every later correction is larger, and remotes are extrapolated further.
The fix sheds the excess by running your simulation 1 % slow (1 tick per second) while the measured uplink slack allows. That needs the server to report how early your inputs arrive (a small wire field, in `wire-bump`).
Cost: your own motion runs 1 % slow for a few seconds after a spike.
- **Recommended: yes, at 1 %.**

### S7. Remote rounds in your prediction

Whether your prediction knows an incoming enemy disc depends on whether a full snapshot (every 200 ms) arrived since it was fired. So the same knock is sometimes smooth and sometimes a late correction.
- (A) Never predict remote rounds. Knocks always arrive late, blended. This is cheaper.
- (B) Seed them from the remote-round reconstructor. Knocks are predicted whenever the client knows the round, at the cost of client CPU and a rare false knock for up to one RTT.
- **Recommended: B, after measuring client reconcile cost** (the new profile scope lands with `own-shot-feedback`).

### S8. Smaller calls

- Provisional hit marker: today the pling is instant and the crosshair marker comes one RTT later. Show it at once and upgrade it on the server's confirm? A misprediction then shows a false marker. **Recommended: yes.**
- A coasting body after an uplink loss is held on its last controls forever (jet held). Release the levels after 1 s? That lands a long burst as a larger correction. **Recommended: no** (the leave message and the Hello timeout cover the ghost body).
- The default `admin_password` is public. **Recommended: ship it empty** (admin login off), and have the dedicated server print a generated one when the key is empty.
- An unordered lane for hit confirms and damage cues: **recommended only if** the stress tally at 1-5 % loss shows head-of-line hitches after `wire-bump`.
- Interest management (no position leaks, less bandwidth): **later**, measured after `wire-bump`. A relevance cut must never drop a player your own rounds can reach.
- Above about 360 ms RTT the lead cap leaves no in-time margin. Keep calling that a broken link, out of scope? **Recommended: yes.**
