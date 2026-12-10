# Netcode 16v16 audit

Scope: what a 16v16 playtest (32 humans, C = 32 clients) does to the netcode, server and match flow today, and which historical debt can go now that no backwards compatibility is needed.
Method: auditors raised 101 findings (N0 to N100), a second reviewer checked each one against the code and corrected or refuted it, and four fix batches on branch `net/low-fixes` then applied the low ones.
Every open claim below was re-checked against the code at `a50f2be`; line numbers are from that commit.
Costs are the auditors' estimates unless marked as measured.
C is clients, N agents, P live projectiles, RTT the round trip.

## 1. Summary

A 16v16 on a LAN or a well-connected dedicated server will run: the server tick fits with about 10x headroom, admission now defaults to 32, nothing in the snapshot path can crash the host any more, and floods are bounded.
Over the internet, it will feel worse the higher each player's ping, and a home listen host will run out of uplink.
What will go wrong today:
- server upload of about 2.5-3 MB/s (20-26 Mbit/s) in a busy fight at about 120 ms RTT, because every reliable payload is resent every 50 ms whatever the RTT (2-4 copies) and full snapshots carry every projectile from scratch; a listen host on a home line saturates;
- a chaingun player at 100 ms RTT sends about 45 KB/s upstream, because the client resends every unacked action every 10 ms;
- remote players pop on every snapshot after they change jet or view (no correction smoothing), remote rounds fly through their targets for RTT + 20-60 ms, and explosions show with 40-70 % of their visual already gone;
- warmup never ends if 8 or more humans on one team do not ready up, until an admin types `/force ready`;
- explicit team picks can stack one side without limit;
- kick and move votes need 17 yes votes, and 16 no votes (or abstentions) kill a vote at once;
- a player who quits leaves a live ghost body for 5 s, and a reconnect into a full server in that window is refused for good;
- a client on another build sits in the connect box with no reason shown, or connects and desyncs;
- chat (16 lines) and the event log (8 lines) scroll the local player's own lines away in seconds.
Must do before a 16v16:
1. run it on a dedicated server with at least 30 Mbit/s upload, with `net.core.wmem_max`/`rmem_max` raised so the 4 MiB send buffer is granted, and change `admin_password` from the public default;
2. put every player on the same build (there is no version check);
3. re-baseline with `tests/stress` at 31 clients, `--ping 60 --jitter 10 --loss 1 --tally`, a real playtest map and real fire, and read the new `[serve] tick` log on the target host;
4. land plan A step 1 (adaptive resend interval, resend cap, client action backoff; no wire change), which removes most duplicate traffic;
5. decide the warmup ceiling, team balance and vote quorum (plan E), or brief an admin to use `/force`.
What only gets worse with more players: server upload grows as C x (N + P + events) x ceil(RTT / 50 ms) with no relevance filter (N11), the per-cadence snapshot encode grows as C x N, chat, event log and vote quorums saturate linearly in C, and the 64-client stress run already showed a 43 ms worst tick.

## 2. Fixed in this pass

Branch `net/low-fixes`, on top of `perf/low-fixes` at `67ad617`, commits `25a9a65` to `a50f2be`.
No kernel-identity, golden or wire hash was re-pinned.
The perf branch had already fixed N60/N88 (21 history worlds instead of 256), N89 (no per-joiner record copies), N94 (poll state once per tick), N96 (agent collisions no longer O(N³)) and N99 (client intake decodes each tick once) in `1dce428` and `8f25fce`.

| Commits | Findings | What it fixes |
|---|---|---|
| `25a9a65`, `2c1adec`, `d73c900` net: 16v16 limits and crash safety | N15, N13/N25, N5, N4/N92, N6/N21/N33, N17 | `max_players` defaults to 32 in `GameConfig`, `ServeSettings` and every shipped server config, and its comment states the real admission rule. `sendSnapshotTo` no longer throws above 255 parts: a too-big full goes out lean and is recorded as lean, a too-big lean is skipped, each logged once. Each joiner's full snapshots are phased by its slot index, so a map change no longer puts every full on one tick. Game-event batches are cut by encoded size (`encodeGameEventBatches`), not every 12 events. `UdpChannel` requests 4 MiB send and 1 MiB receive buffers, reports what the OS granted, and counts every failed send (`sendFailures`). The Tab scoreboard trims its rows to the screen with a "+N more" row. |
| `a603a7b`, `627ae11` net: robustness and abuse limits | N27/P110, N29, N32/N95/N48, N40 (parts 1-2), N41, N42, N43 (limit), N47, P109, N100 | The reliable receiver has a window (1024) and a reorder byte cap (256 KiB); a full outbox refusal is counted and logged. A repeated Hello within 25 host ticks is ignored. `receive()` reads at most 1024 datagrams per call, and verified queries are answered at most 16 times per address per second. Chat ballots share the poll gate, and a failed vote gives its caller a 30 s cooldown. Roster and spawn markers go out only when their bytes change. The roster carries every uid as 0. `/admin` gets 3 attempts per 60 s. Action ticks are range-checked before any arithmetic, far-future controls are dropped, and authored actions are capped at 16 per agent per tick. Reserve-only spawn requests are limited to one per 100 ms. |
| `2071712`, `2106778` net: server tick cost and visibility | N93, N62, N63, N86, N87 | Each match event is encoded once for all joiners. The client skips the second reconstructor step per loop. Late actions are judged against the history's deployables, owned placements and rubber patches, as in-time ones. The dedicated server logs `[serve] tick avg= max= over= late= backlog= players=` every 1000 ticks, warns when it falls behind, and honours `--profile-out`/`--profile-seconds`. On Windows it holds a 1 ms timer period. |
| `63fb3b6`, `a50f2be` net: historical debt and docs | N67, N69, N79, N80, N81, N49/N70/N83 (low parts) | Status and header docs now describe lean and full snapshots, the no-ack base and the current names correctly. One `k_snapshot_period_ticks` replaces three local copies. The unread replay record `k_own_controls` and the controls codec behind it are gone. Type byte 9 is rejected along with 17, 19 and 20 through one list, `k_unassigned_message_types`. `WebSocketChannel` is documented as the future browser transport, wired to no session. |

Measured:
- a full snapshot of a world with 10,000 balls needed more than 255 parts and fell back to lean without throwing (test, 562 ms);
- in the `GameHost` event-batch test the largest batch held more than 12 events, and a cadence carried at least 2 batches, each fitting one datagram;
- Linux grants about 425984 B per socket buffer unless `net.core.wmem_max`/`rmem_max` are raised.
No timings were taken; the serve tick log is new telemetry.
Bookkeeping from the batches: playtest steps P-NET-46 to P-NET-49, P-HUD-66 and P-WIN-18, and issue 26-12-10-01 (the local row can fold into "+N more").
Before the first batch, 28 uncommitted perf review-fix files on `perf/low-fixes` were stashed, not discarded: `git stash list` shows "uncommitted perf review fixes found on perf/low-fixes at 67ad617 before net batch".

## 3. Open findings, ranked by impact

Size follows `docs/ORCHESTRATION.md`: low (a contained patch), medium (behaviour change or broad test churn), plan (wire format, kernel hash or netcode model).
"Touches" names the kernel-identity hash (K), the wire format (W) and netcode behaviour (N); "-" means none.

### Tier 1: felt in a 16v16 over the internet

| # | What | Where | Cost or risk, scaling | Suggested fix | Size | Touches |
|---|---|---|---|---|---|---|
| 1 | N1/N16/N58: host resends every unacked reliable payload every 50 ms whatever the RTT; the host keeps no RTT at all (it only echoes pings). | `server/game_host.cpp:1245`, `net/reliable_stream.cpp:71-85`, `game_host.cpp:1433` | Measured 2.10x envelopes per message at 60 ms ping and 0 % loss; about 3x at 120 ms, 4-5x at 200 ms. Adds 12-24 KB/s per client at stress fire rates, 0.4-0.8 MB/s at C = 32. Scales as C x event rate x ceil(RTT / 50 ms). | Per-joiner RTT from cumulative acks of payloads sent once (or from snapshot acks); first resend at max(50 ms, srtt + margin), opt-in for host streams only. | medium | N |
| 2 | N0/N77/N14: full snapshots encode every projectile and explosion against empty, because the acked base is almost always a lean snapshot. | `game_host.cpp:1705`, `sync/record_delta.cpp:390-391` | About 90 B per live round x 5 Hz per client; measured about 1 KB per full at 32 bots, 2.3 KB at 64; about 30 KB/s per client and 0.9 MB/s server at P = 60. Scales as C x P. | (a) host-only: mark acked sent snapshots and base a full on the newest acked full; or drop projectiles from fulls (see plan B). | medium (a) / plan | N, W for (b)-(d) |
| 3 | N3/N57: the client resends every unacked action envelope every 10 ms as its own datagram. | `session/client_session.cpp:456` | About RTT / 10 + 2 copies per action: a chaingun_l player at 100 ms sends about 300 datagrams/s, 45 KB/s up. Scales with fire rate x RTT per client; the host then acks every tick. | Resend at +1, +2, +4 ticks then every max(4, srtt) ticks; later piggyback unacked actions in `k_inputs`. | medium / plan | N, W for piggyback |
| 4 | N2/N91: no cap or backoff on resends per drain. | `net/reliable_stream.cpp:71-85` | A stalled or congested joiner gets up to 2000-5000 datagrams/s for the 5 s timeout. | Cap resends per drain (oldest first, first sends never starved), optional per-payload backoff. | medium | N |
| 5 | N52: remotes are dead-reckoned RTT + 2-8 ticks ahead with no correction smoothing and no server lag compensation. | `client/game_client.cpp:48-69`, `session/correction_smoother.hpp` | Every remote that changes jet or view pops on the next snapshot; at 100-200 ms many do. Per client, visual. | Short term: per-remote `CorrectionSmoother` (render only). Long term: decide predicted-present vs interpolated-past remotes with server rewind. | medium / plan | - / K, N |
| 6 | N53: remote rounds start RTT + 0-70 ms into flight, ignore agents on the client and fly through targets until the server event arrives. | `client/remote_projectile_reconstructor.cpp:94-185` | Every direct hit on screen: a chaingun round travels about 200 m past its target at 200 ms RTT. | Sweep reconstructed rounds against predicted capsules and hide on contact (visual only). | medium | - |
| 7 | N54: remote explosions are stamped at the server's event tick. | `client/remote_explosion_feed.cpp:31` | RTT + 20-70 ms of the 350 ms visual is lost: about 145 ms at 100 ms RTT, 245 ms at 200 ms; the sound leads the visual by about RTT; debris misses the 150 ms blast window. | Stamp at the led detonation tick (as `LedExplosions`), else at the client's present tick. | medium | - |
| 8 | N20: readiness needs a strict majority on every team and warmup never times out. | `rules/match.hpp:235-238`, `rules/match.cpp:783`, `:1260` | 8 non-readying humans on one team hold all 32 in warmup; only an admin `/force ready` (or a spec/kick vote per AFK) frees it. | Warmup ceiling: go live at max(warmup_s, ready_timeout_s); or a per-team quorum setting. | medium | - (match flow) |
| 9 | N19: no team-size balance on an explicit team pick. | `game_host.cpp:1469-1515` (k_team_request) | 32 humans can stack 20v12; only `/force` or a move vote fixes it; a refused pick is silent. | `teamPickAllowed` checked only at the explicit-pick sites, refusal through `moveRefusedLine`. | medium | - (rules) |
| 10 | N24 (+ N40 part 3): a vote passes on a majority of all humans, spectators included; every ballot restarts the 30 s idle timer. | `server/vote.hpp:34`, `server/vote.cpp:37`, `unbound/game/poll_state.hpp:16` | At C = 32 a kick needs 17 yes, and 16 no or absent votes fail it at once; one player re-casting every second keeps a vote open forever. | Quorum of voters (yes > no and yes >= max(3, 30 %)), team-only electorate for moves; absolute vote deadline. | medium | - (vote rules) |
| 11 | N98: there is no leave message. | `net/messages.hpp:47-101`, `game_host.cpp:1857` | A quitter's body stays shootable for 5 s (a flag carrier keeps the flag), and a reconnect into a full server in that window is refused for good. Once per quit, so linear in C. | New client-to-server leave type sent 2-3 times; refused reconnects retry slowly for the timeout. | plan (small) | W, N |
| 12 | N73: the Hello carries no protocol or build version. | `net/messages.cpp:56` | A mixed-build client waits in the connect box forever, or connects and misreads data; the likeliest "cannot connect" report. | Game version, snapshot format and kernel identity in the Hello; `k_version_mismatch` refusal shown in the connect box and server browser. | plan (small) | W |
| 13 | N55: the input lead only ratchets up after a ping spike, to at most 30 ticks. | `client_session.cpp:437`, `:559` | Up to 24 ticks (240 ms) more latency than the link needs, for the rest of the session. | Downward slew by skipping predict steps once over the margin for 1 s; ceiling stamp + 8. | medium | N |
| 14 | N36/N56: fixed 2-tick jitter margin, late controls coast silently, the late counter is global and unused. | `client/input_lead.hpp:16`, `server/game_server.cpp:934-938` | Sporadic corrections on jittery uplinks; nobody can see which client is late. Per client. | Per-agent late counters logged on the host, then an rttvar margin; feed the counter back later (issue 26-07-06-00 (b)). | medium / plan | N, W for feedback |
| 15 | N22/N23: chat keeps 16 lines with no scrollback; the event log shows 8 lines for 12 s. | `world/chat.hpp:27`, `ui/event_log.hpp:92` | At 16v16, voice calls, spots and server lines push typed lines out within seconds; a burst of kills or 16 joins (2 lines each) hides the local player's own line in 1-2 s. Linear in C. | Client chat ring of 64-100 (keep 16 for the Hello replay); pin lines that involve the local player. | medium | - |
| 16 | N37: spawn requests and their Welcome go unreliable and nothing retries. | `client_session.cpp:1049`, `:1062` | At 5 % loss about 10 % of spawn clicks do nothing; a lost first-spawn Welcome leaves an inputless body on the server. | Spawn request on the reliable stream, a reliable "spawned" confirm, dedup by request seq. | medium | N, W for the confirm |

### Tier 2: robustness and abuse (matters on a public server)

| # | What | Where | Cost or risk, scaling | Suggested fix | Size | Touches |
|---|---|---|---|---|---|---|
| 17 | N38: a spawn request from a living body heals and teleports it. | `game_host.cpp:1409-1412` | A modified client gets an unlimited instant heal and teleport; one cheater decides a match. | Treat a non-reserve request for a live, unheld body as reserve-only. | medium | N |
| 18 | N35: the server coasts on the last controls with no limit, and a Hello-only joiner never times out. | `game_server.cpp:934-938`, `game_host.cpp:1615` | Every drop leaves a body jetting or firing for 5 s; a downlink-only outage coasts forever and costs a Welcome per second. | Neutral levels after about 50 coasted ticks (keep view); a Hello from an admitted joiner does not reset its timeout. | medium | N |
| 19 | N39: team requests have no rate limit; each change is a reliable event to every joiner. | `game_host.cpp:1469` | A modified client can spam kill-feed lines and fill outboxes. | Ignore team requests within about 1 s of the last accepted one. | medium (small) | N |
| 20 | N45: no per-address peer cap. | `net/udp_channel.cpp:431` | One machine can take every slot from distinct ports. | Cap admitted peers per public IPv4 address (e.g. 4), exempt loopback and private ranges. | medium | N |
| 21 | N46 (rest): any exception other than the snapshot `length_error` still escapes `GameHost::tick` and ends `runDedicatedServer`. | `session/dedicated_server.cpp:185` | Latent, fatal; nothing known throws there today. | Catch per joiner in the send path and log; decide whether the loop itself should survive a throw. | low | - |
| 22 | N44: server-to-client datagrams are unauthenticated. | `net/udp_channel.cpp`, `client_session.cpp` | One spoofed challenge drops 8 s of input; one spoofed `k_join_refused` ends the session (needs a forged source IP). | Low step: accept a challenge only while unadmitted or connection-lost. Full fix: a per-peer token or truncated MAC on every server datagram. | low / plan | W for the full fix |
| 23 | N28: the reliable stream has no epoch, so a Hello reset lets stale envelopes take the place of new ones. | `game_host.cpp` onHello `reliable.reset()`, `session/joiner_link.cpp` | After a 3 s outage or a map-wait re-Hello, 1-5 stale payloads silently replace new ones much later. | Client nonce per Hello, echoed in the Welcome, carried in `k_reliable` and its ack (closes issue 26-11-04-15 (b)). | plan | W |
| 24 | P110 follow-up: a joiner whose outbox overflows is only counted and logged. | `net/reliable_stream.cpp` `send` | Unreachable at honest 16v16 rates (refuted section), reachable by a stalled or abusive client. | Release the joiner or force a re-Welcome; interacts with issue 26-11-04-15. | medium | N |
| 25 | N43 (rest): the default `admin_password` is public. | `configs/*.server.cfg:30` | Anyone who read the repo is admin on an unchanged server; now limited to 3 tries per minute. | Ship an empty default (admin login off) or generate one at first start. | low (decision) | - |

### Tier 3: headroom and cost (grows with C, N, P)

| # | What | Where | Cost or risk, scaling | Suggested fix | Size | Touches |
|---|---|---|---|---|---|---|
| 26 | N11: no interest management. | `game_host.cpp` public cut and event fan-out | Every client gets every agent at 20 Hz and every event: bytes C x N and C x events; also leaks out-of-sight positions. | Relevance tiers by distance and visibility; cull events of rounds that cannot reach the viewer. | plan | W, N |
| 27 | N10/N30/N91: each reliable payload is its own datagram (45 B overhead for a 10 B hit confirm); acks are cumulative only. | `net/reliable_stream.cpp:71-85` | 150-400 reliable datagrams/s per engaged client at 100-150 ms RTT, 5-12k `sendto`/s at C = 31 (1-3 % of a core). | Pack due payloads into one envelope up to the datagram size; optional selective ack. | plan | W |
| 28 | N31: hit confirms, damage taken, chat and events share one ordered stream. | `game_host.cpp` reliable producers | At 1 % loss a 50-100 ms hitch of every cue every 1-3 s per client. | Fold hit confirm and damage taken into a per-cadence summary or latest-value unreliable; an unordered lane needs the reconstructor to tolerate reordering first. | plan | W |
| 29 | N50: every snapshot resimulates the whole world for about RTT + 2 ticks. | `game_client.cpp:203-260` | Client sim cost 1.8x-5.4x the server's (RTT 0-200 ms), as one burst per snapshot; overruns once a step costs more than 10 ms / stamp. | Low now: a `session.client_reconcile` scope in `client_session.cpp` (local play has one) and measure at 32 bots. Plan: skip the ego replay on an exact match, cheaper remote extrapolation. | low / plan | - |
| 30 | N61: the prediction world steps the remote rounds of the last full snapshot, which are never drawn. | `game_client.cpp:195-291` | About 5-15 % of a client core at N = 32, P = 40-80; predicted incoming damage is inconsistent. | Strip non-own rounds from prediction (then fulls need not carry them, plan B) or seed from the reconstructor. | medium | N |
| 31 | N51: a lean-snapshot replay runs without the rounds in flight at S. | `game_client.cpp:195-291` | One rubber-band per own explosive round whose blast lands in the replay window; most rounds of 5+ ticks at ping. | Ring of predicted projectile lists per tick; seed the replay with tick S's list. | medium | N |
| 32 | N64: a partial tick replays uncovered agents from prediction; the own agent may be in a lost part (issue 26-11-04-10). | `game_client.cpp:243`, `client_session.cpp:960` | About one partial or skipped snapshot every 1.5-2.5 s per client at 2 % loss; grows with part count, so with N. | Own record always in part 0; seed uncovered agents from the ring of N51. | medium | N |
| 33 | N7/N46: part 0 holds every deployable, flag and rubber-patch entry unsplit and is fragmented by `UdpChannel` when larger. | `sync/record_delta.cpp:529-533` | Only on a no-base snapshot (join, reconnect): about 3 KB with 40 deployables, 86 % arrival at 5 % loss. Scales with deployables and loss. | Spill frame entries into further parts with a frame-incomplete flag, or give frame sections their own part kind. | plan | W, N |
| 34 | N90: the full/lean phase is per joiner, so each cadence tick builds both record sets and splits the delta memo. | `game_host.cpp:953`, `:1243`, `:1689` | 3-4x more agent-entry encodes on the cadence tick: 0.15-0.7 ms extra at C = N = 32. C x N. | Global full cadence (all joiners full on the same cadence index), which undoes the per-slot stagger N5 just added; measure both. | medium | N |
| 35 | N8/N74: fixed 32-byte part header; fixed u64 fields in `k_stats`, match state, match events and the reliable seq. | `net/messages.hpp:376`, `net/messages.cpp:460` | About 2-6 % of snapshot bytes (25-38 KB/s at C = 32); the rest under 1 KB/s each. | Varint header (about 10-12 B) and varint fields, in one wire bump. | plan | W |
| 36 | N9/N18: `k_stats`, `k_roster` and the match summary are single messages that fragment at 32 players; `k_stats` says "one datagram" (issue 26-10-26-05). | `messages.cpp:354`, `:460-462`, `:605` | `k_stats` is 2.4-3.5 KB in 3 fragments every 2 s, lost with about 3p probability; the summary is about 41 KB at 64 rows. | Batches of rows that each fit one datagram, merged by agent id on the client, changed rows only. | plan | W |
| 37 | N34: map loads run synchronously on the tick thread. | `session/host_commands.cpp:70` | A few hundred ms warm, about 1 s cold, once per map change; then a back-to-back catch-up burst. | Load on a worker and switch when ready. Do not re-anchor the tick schedule: the catch-up keeps the server aligned with the clients' clocks (refuted section). | medium | N |
| 38 | N97: replay serialization and file I/O run on the tick thread. | `dedicated_server.cpp:189`, `replay/recorder.cpp` | Normally microseconds; under dirty-page pressure up to about 200 ms stalls with no metric (now visible as `serve.record`). | A FIFO writer thread owning the file; not the latest-wins `BackgroundWorker`. | medium | - |
| 39 | N85: the 32-client host cost was last measured at 0.87 ms average (64 clients: 3.48 ms average, 43.2 ms max), before many host changes. | `dedicated_server.cpp`, `tests/stress` | Holds on a desktop core; a VPS 2-4x slower may spike past 10 ms on cadence ticks, joins and map changes. | Re-run the stress harness at 32 clients on the target host class and read the tick log. | low (measurement) | - |
| 40 | N12: upstream input is 130-155 B x 100/s per client (8-deep controls batch). | `client_session.cpp:467` | 13-15 KB/s up per client, 0.4-0.5 MB/s into the server; not a blocker. | Only in a planned wire revision: send entries after the newest applied tick, aim relative to a base. | plan | W |

### Tier 4: historical debt (no compatibility needed)

| # | What | Where | Cost or risk | Suggested fix | Size | Touches |
|---|---|---|---|---|---|---|
| 41 | N65: local play runs an older whole-world `k_snapshot` protocol with no viewer tagging, delta, reliable stream or reconstructor (issue 26-08-04-07). | `session/local_session.cpp:632`, `net/messages.hpp` | Local playtests never exercise the real wire paths. | Run local play through `GameHost` over a `LoopbackLink` with latency, then delete `k_snapshot` and its codecs. | plan | W, N |
| 42 | N66/N76: `SessionRules` travel over four channels (`k_sim_rules` among them) and are patched back with sticky client overrides; `k_sim_rules`'s phase byte is unread. | `net/messages.hpp:73`, `game_client.hpp` overrides | A mode change without a phase flip leaves a stale `friendly_fire` in prediction for up to 2 s; each new rule needs about six patch sites. | Serialize the rules in the snapshot head; delete `k_sim_rules` and the override APIs. | plan | K, W, snapshot format |
| 43 | N78: the receiver exists twice, in `client_session` and `StressClient` (issue 26-11-04-15). | `client_session.cpp`, `tests/stress/stress_client.cpp` | The 32-client stress run drives a copy missing the reconnect and map-change paths. | Extract a headless client core (Welcome adoption, intake, loadout cache, rules). | plan | - |
| 44 | N82: the listen host's ego is a separate non-`Joiner` path (about 36 special cases). | `game_host.cpp` | Maintenance only. | Ego as an in-process joiner; changes the host's own view unless it keeps a special case. | plan | N |
| 45 | N71: `GameServer::snapshot()`, `serializePlayerInput` and about 20 `net_session_test` tests use a protocol the game does not have. | `server/game_server.hpp`, `net/net_session_test.cc:101-1405` | Tests cannot catch per-viewer, part or baseline faults. | Move the tests onto `GameHost` parts and `TestSnapshotReceiver`, then delete the legacy functions. | medium | - |
| 46 | N72: two agent-entry codings in `record_delta`; production uses only `k_fields`, the default is `k_bytes`. | `sync/record_delta.hpp:30-38` | A new caller silently gets the wrong coding. | Make `k_fields` the only coding (about 100 test call sites). | medium | - |
| 47 | N75: `messages.cpp` hand-rolls little-endian loops about 36 times; every truncation says "truncated stats". | `net/messages.cpp:422`, `:487-510` | Diagnostics and drift only. | Low: give the getters a message name. Medium: one `ByteWriter`/`ByteReader`, same bytes. | low / medium | - |
| 48 | N70: retired type numbers stay as holes. | `net/messages.hpp:100` | Maintenance; every retirement adds a case. | Dense renumber in the next wire bump, behind the Hello version of #12. | plan | W |
| 49 | N49/N83: `WebSocketChannel` has no production user. | `net/websocket_channel.*` | About 550 lines and two network tests. | Keep: docs/TARGET.md asks for it; only the developer can drop it. | decision | - |

## 4. Plan candidates

### A. Reliable stream that scales with RTT
Goal: one copy of each reliable payload on a clean link at any ping, bounded resends on a bad one, fewer datagrams per payload.
Scope: step 1, no wire change: per-joiner RTT estimate and adaptive first resend on host streams (#1), resend cap per drain (#4), client action backoff after 2-3 fast resends (#3), and the overflow policy (#24). Step 2, wire: envelope packing and optional selective ack (#27), stream epoch (#23), hit confirm and damage taken folded per cadence (#28), unacked actions piggybacked in `k_inputs` (#3).
Absorbs: N1, N2, N3, N10, N16, N28, N30, N31, N57, N58, N91, P110 follow-up; issue 26-11-04-15 (b).
Risks: slower loss recovery of fire and explosion events when the RTO exceeds 50 ms; reordering breaks the remote round reconstructor, so no unordered lane without fixing it.
Decisions: the RTO formula and floor (keep 50 ms as a floor?); whether the client keeps 1-tick recovery for the first resends; whether a stalled joiner is released or re-Welcomed.
Acceptance: envelope-to-message ratio about 1.0 at 60, 100 and 150 ms with 0 % loss, and bounded event latency at 5 % loss, in `tests/stress --tally`.

### B. Snapshot bandwidth and layout
Goal: snapshot bytes per client that grow with what changed, not with P from scratch.
Scope: full-snapshot base on the newest acked full (#2a) or one tier for every cadence (N77 a); remote rounds out of prediction (#30), and then out of full snapshots (N77 b, N0 d); own record in part 0 and frame entries spilled across parts (#32, #33); global versus staggered full cadence (#34); interest management as its own later phase (#26).
Absorbs: N0, N7, N11, N14, N46 (layout), N61, N64, N77, N90; issue 26-11-04-10.
Risks: removing rounds from fulls removes the client's correction substrate for remote rounds; the base choice trades agent bytes against projectile bytes; interest management changes what each client predicts and stops position leaks.
Decisions: whether remote rounds reach the client only by events; drop lean/full tiering or keep it; stagger fulls (flat send load) or align them (shared encodes).

### C. One wire bump: version, compact fields, small messages
Goal: refuse mismatched builds with a reason, and change every remaining fixed-width or monolithic message once.
Scope: build and format version in the Hello with `k_version_mismatch` (#12) first; dense type renumber (#48); varint part header and fields (#35); row-batched `k_stats`, roster and summary (#36); leave message (#11); `ByteWriter`/`ByteReader` (#47); optional upstream trims (#40); server-datagram token (#22 full).
Absorbs: N8, N9, N12, N18, N44, N49 (renumber), N70, N73, N74, N75, N98; issue 26-10-26-05.
Risks: every type byte and header changes, so replays and clients of other builds stop working (accepted); the version check must land before the renumber.
Decisions: what the Hello compares (game version text, snapshot format, kernel identity); whether a quitter's body vanishes at once or drops to the ground.

### D. Remote presentation and prediction at ping
Goal: remotes, their rounds and their explosions look right at 100-200 ms.
Scope: per-remote correction smoothing (#5 short term), rounds hidden on predicted contact (#6), led explosion stamps (#7), lean replay with the rounds in flight (#31), the reconcile profile scope and a cheaper replay (#29).
Absorbs: N50, N51, N52 (smoother), N53, N54; touches issue 26-10-29-16.
Risks: visual-only parts are safe; the replay changes need equivalence tests against the full replay.
Decisions: none for the visual parts; whether to go on to interpolated remotes with server rewind (see F).

### E. Match flow at 32 players
Goal: a 16v16 starts, stays balanced and can be moderated without an admin on hand.
Scope: warmup ceiling (#8), team-pick balance (#9), vote quorum, team electorate and absolute vote deadline (#10), larger client chat ring and pinned own event-log lines (#15), the scoreboard's own row (issue 26-12-10-01).
Absorbs: N19, N20, N22, N23, N24, N40 part 3, N17 follow-up.
Risks: match rules and UX only; no wire or kernel change.
Decisions: the warmup ceiling; the balance slack (1 or 2); the quorum rule and electorate; whether bots auto-balance.

### F. Input timing and lag compensation
Goal: the lead tracks the link down as well as up, late input is visible, and late shots can hit.
Scope: downward lead slew (#13), rttvar margin and per-agent late counters (#14), later fed back over the wire; late-round catch-up against history capsules (N59, issue 26-10-19-13); the remote model decision of #5.
Absorbs: N36, N52 (lag comp), N55, N56, N59; issues 26-07-06-00 (b), 26-10-19-13.
Risks: N59 changes sim outcomes and the kernel hash; lead changes shift everyone's latency.
Decisions: predicted-present versus interpolated-past remotes; how far back the server rewinds.

### G. Server hardening and local-play unification
Goal: one code path for every player, and a dedicated server that survives bad clients and slow disks.
Scope: spawn-request liveness rule (#17), coast limit and Hello-only timeout (#18), team-request rate limit (#19), per-address cap (#20), catch in the tick (#21), reliable spawn confirm (#16), async map load (#37), replay writer thread (#38); then local play through `GameHost` (#41), the shared client core (#43), the ego as joiner (#44), and the legacy test protocol and coding removal (#45, #46).
Absorbs: N34, N35, N37, N38, N39, N45, N46 (catch), N65, N71, N72, N78, N82, N97; issues 26-08-04-07, 26-11-04-15 (a).
Risks: local play over `GameHost` changes what local playtests feel like (it gains snapshot latency); the ego as joiner changes the host's view.
Decisions: the coast timeout; the per-address cap; whether local play keeps a zero-latency ego path.
Separately: `SessionRules` in the snapshot head (#42) is a kernel-hash and snapshot-format plan of its own.

## 5. Refuted or non-issues worth knowing

- A full reliable outbox cannot fill at honest 16v16 rates: the 5 s client timeout and the Hello reset empty it long before 1024 payloads (refusals are now counted anyway).
- A snapshot gap does not let the client predict past its lead or its input log; capping `target_ns` between snapshots would turn a harmless gap into lost input.
- The fixed-step catch-up after a stall is what keeps the server tick aligned with the clients' clocks; re-anchoring the schedule after a stall would break that, so N34's re-anchor suggestion is withdrawn.
- `UdpChannel::receive`'s 64 KiB buffer and copies cost about 0.03 % of a core; only the syscall count (1-3 % of a core) is real.
- Per-tick allocations in `stepWorld` and `GameServer::tick` cost 5-15 µs per tick.
- The listen host's per-tick roster, scores and world copy cost far below the claimed 0.1-0.3 ms.
- A shockwave part's 16-agent cap fills nearest first along its flight, not by agent id.
- Checked and fine at 32 humans plus 32 bots (N26): peer, bot, fragment and intake bounds; the 64-row match summary is about 41 KB and fits.

## 6. Deferred from the fix batches, and why

- N17 follow-up: keeping the local player's own scoreboard row visible needs a local flag on `ScoreRow` and a new `fitScoreboardBlocks` contract; filed as issue 26-12-10-01.
- N40 part 3: every ballot, re-casts included, restarts the 30 s vote idle timer, so one player can keep a vote open; an absolute deadline changes vote behaviour and `vote_test`, so it is a developer call (plan E). No issue file yet.
- P110 follow-up: releasing or re-Welcoming a joiner whose outbox overflows changes behaviour for stalled clients and interacts with issue 26-11-04-15 (plan A). No issue file yet.
- N48 overview cache: building the overview reply once per tick is optional now that queries are rate limited per address. No issue file yet.
- N83/N49 `WebSocketChannel` deletion: docs/TARGET.md asks for a WebSocket transport, and the info page tells players it exists; only the developer can drop it.
- N70/N49 dense `MessageType` renumber: a wire change; fold it into plan C behind the Hello version.
- N71: moving about 20 legacy `net_session_test` tests and 85 call sites is medium work.
- N72: about 100 `record_delta_test` call sites rely on the `k_bytes` default, and flipping it silently breaks hand-built deltas.
- Review notes left open: `k_snapshot_format_version` was not bumped for the `RecordKind` renumber, because that would change wire bytes and hashes; replays from other game versions are already rejected by the `k_game_version` check, so only same-build dev files are affected, and a replay-only format byte is the better route.
- Review note left open: no verdict test can cover `checkAuthoredActions`' rubber-patch and placement-count inputs, because no in-time verdict reads them; they only keep its step identical to `stepWorld`'s.
- Status fix with this report: docs/status/network.md said every snapshot part is unfragmented; part 0 is not bounded and is fragmented by `UdpChannel` when larger (#33).
