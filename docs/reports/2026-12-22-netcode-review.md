# Netcode review

Scope: the wire, the reliable stream, the host's per-tick work, the client's prediction and reconcile, and the limits for 32 and 64 players plus observers.
Question: what is wrong or wasteful, does the game keep its "feels like zero ping" promise, and does the server fit its guardrails.
This extends `2026-12-10-netcode-16v16-audit.md` and `2026-12-11-netcode-feels-local.md`. Issues that are already filed are linked, not repeated.
No repo code was changed. Experiments ran in scratch clones; line numbers are from `d9eb06fec`.

Labels: **Measured** = reproduced or timed with a throwaway probe. **Read** = from reading the code; confirm before planning. **Estimate** = derived from measured numbers.
Size: low, medium, plan (as in `docs/ORCHESTRATION.md`). "Wire" = needs a version cut.

## 1. Summary

1. **The promise holds on a clean link up to about 100 ms ping.** Own movement and shots are immediate. In recorded playtests, a remote player as shown at 50 ms ping is within 5 to 13 cm of the truth 95 % of the time, and at 100 ms ping within 14 to 33 cm.
2. **Packet loss breaks it for everybody else's shots** (F1). The event stream is strictly ordered, so one lost packet holds back every later shot and explosion. At 60 ms ping and 1 % loss, 8.6 % of event batches wait, 57 ms on average. At 120 ms and 3 % it is 36.5 %, 100 ms on average.
3. **Bandwidth: 32 players need about 12 Mbit/s up, 64 about 40 to 47.** Fine for a hosted server. 32 players are too much for a home line with 10 Mbit/s up. Lossless changes should bring this down by about 40 % (B1 to B3).
4. **Compute: the average is fine, the snapshot tick is not.** At 64 clients one tick in five costs about 6 ms on the dev machine, so a Pi would overrun its 10 ms budget. About two thirds of the snapshot encoding is avoidable bookkeeping (C1).
5. **Do first:** C1, B1, F1. All three are contained, and C1 changes nothing on the wire.

| Order | Finding | Gain | Size | Wire |
|---|---|---|---|---|
| 1 | C1 encode once per group of joiners | about -27 % host CPU at 64 (estimate) | low/medium | no |
| 2 | B1 drop rounds and blasts the client throws away | about -12 % downlink | low/medium | yes |
| 3 | F1 deliver events out of order | removes the stalls above | medium | no |
| 4 | F2 selective acks | duplicates under loss from 7-31 % towards the loss rate | medium | yes |
| 5 | B2 entropy-code the agent entries | about -25 % downlink | plan | yes |
| 6 | B3 shorter events | about -8 % downlink | medium | yes |
| 7 | B4 one uplink datagram per tick | about half the packets into the server | medium | yes |
| 8 | C3 spread snapshots over the five ticks | removes a 10 to 30 ms queue on a home uplink | medium, after C1 and C2 | no |
| 9 | F3 relay held-key changes at once | remote predictions about 25 ms fresher on average | plan | yes |

## 2. Does it feel like zero ping?

| Part of the promise | Verdict | Evidence |
|---|---|---|
| Own movement, shots, blasts, sounds | Yes, at any ping up to the caps | Predicted in the tick of the press. The server judges each action at its own tick. No refused actions in any harness run |
| Inputs reach the server in time | Yes | 60 ms ping, 5 ms jitter: 0.4 % of inputs late, slack p50 30 ms, 55 coasted ticks in 30 s over 32 clients |
| Where a remote player is | Yes to about 100 ms ping; small errors above | Table below |
| Remote shots and explosions | Yes without loss, **no with loss** | F1 |
| Confirmed hits, damage, deaths | One round trip late, by design | The predicted thump covers the hit. `PLAN-hit-cue-lane` covers the confirm |

Error of a remote player predicted on its held keys, against the recorded truth (**measured**, 3 playtest recordings of 120 s with 4 or 5 agents, 3D):

| Predicted ahead | Exact | p90 | p95 | p99 | Within 0.5 m |
|---|---|---|---|---|---|
| 50 ms | 74-79 % | 0.3-0.5 cm | 0.6-2 cm | 3-7 cm | 100 % |
| 100 ms | 54-64 % | 2-5 cm | 5-13 cm | 11-28 cm | 100 % |
| 150 ms | 40-55 % | 7-16 cm | 14-33 cm | 28-56 cm | 98-100 % |
| 200 ms | 32-49 % | 17-35 cm | 28-59 cm | 55-92 cm | 93-99 % |

How far ahead a client predicts is ping + 20 to 60 ms margin + the snapshot's age (0 to 50 ms).
So 100 ms ahead is a player with about 50 ms ping, and 200 ms ahead one with about 130 to 150 ms.
The harness bots circle, so only the recordings are used for this table.
It covers movement only. It does not include a remote player's shot that has not arrived yet.

Where the promise ends by construction:
- the stamp lead is capped at 400 ms round trip (`client/input_lead.hpp`);
- an action more than 19 ticks late is refused (`k_action_late_window_ticks`);
- the lead does not rise when the host reports late input: ISSUE 26-07-06-00 (b). Low, worth doing.

### Server rewind

**Recommendation: not now, and not for rounds.**
Both sides already work in the present, and at normal pings the error above is far smaller than a body.
Rewind would replace a rare miss of centimetres with being hit behind cover, and it would put the shooter's targets and their simulated rounds on two different clocks.
A narrow use remains: judge **beams only**, for shooters above about 150 ms ping, against where their client showed the target, with a tight cap.
Before planning that, count beam shots that hit on the client and miss on the server in a playtest.

### Interest management

**Recommendation: later, as a lower rate for far agents, not as hiding.**
- Distances between players (**measured**): on `arx_novena_ta` half of all pairs are over 538 m apart; on `ubd_drop` 90 % are under 235 m. So it helps on one map and does close to nothing on the other.
- The client simulates remote rounds against remote bodies. A missing body means wrong round ends.
- Sending agents beyond a set distance at 10 Hz instead of 20 would save up to about a quarter of the agent bytes on `arx_novena_ta` (**estimate**). B1 and B2 save more, on every map, at no loss.
- The stronger reason to hide agents is cheating, not bytes: ISSUE 26-12-22-30.

## 3. Guardrails

Stress harness, `ubd_drop`, 60 ms ping, 5 ms jitter, no loss. Bytes are UDP payload; headers add about 4 KB/s per client.

| | 32 clients | 64 clients |
|---|---|---|
| Down per client | 42.5 KB/s | 77 to 87 KB/s |
| Server upload with headers | about 12 Mbit/s | about 40 to 47 Mbit/s |
| Server download | about 270 KB/s | about 750 KB/s |
| Host thread, average per tick | 0.72 ms | 1.91 ms |
| Host thread, snapshot tick (estimate) | 1.9 ms | 6.2 ms |
| Burst per snapshot tick | 56 datagrams, 47 KB | 152 datagrams, 144 KB |

Host times are the thread's own CPU time including the kernel, on a Ryzen 7 7800X3D that was busy with other work, so treat them as upper values.
The 64-client bandwidth is approximate, because the client threads were short of CPU.
An observer costs the server about as much as a player in bandwidth and encoding.

**Hosted server, 64 plus observers:** passes. 80 viewers would need about 60 Mbit/s of a 1 Gbit/s port, but the transport stops at 72 peers (L1).
I found no official per-player figure from a comparable game. One [vendor's modelled estimate](https://inflect.com/blog/bare-metal-hosting-for-multiplayer-games-performance-and-scaling-guide) is about 200 kbit/s per player at 64 players and 128 ticks; unbound uses about 650.

**Raspberry Pi, 32 players (estimate, nothing ran on a Pi):**
The Pi 5 scores [about 770 and the Pi 4 340](https://www.raspberrypi.com/news/benchmarking-raspberry-pi-5/) in Geekbench 6 single-core. I assume about 2700 for the dev machine, so factors of 3.5 and 8.

| | Average tick | Snapshot tick |
|---|---|---|
| Pi 5, 32 clients | 2.5 ms | 6.7 ms: fits, with little room |
| Pi 4, 32 clients | 5.7 ms | about 15 ms: overruns every fifth tick |
| Pi 5, 64 clients | 6.7 ms | about 22 ms: overruns |

After C1 and C2 the 32-player snapshot tick should fit a Pi 5 easily and a Pi 4 barely.
The simulation has its own spikes: one grapple rope can cost up to 7 ms on the dev machine (`2026-12-22-physics-review.md`, R1). That one breaks a Pi whatever the netcode does.

**Home line, 32 players:** 12 Mbit/s up works on 40 Mbit/s, is tight on 20 and fails on 10.
The snapshot burst also queues in the router: 47 KB takes 10 ms at 40 Mbit/s and 19 ms at 20, so the last joiner in the loop always gets its snapshot that much later (C3).

Where the bytes go, 32 clients:

| Part | KB/s per client | Share |
|---|---|---|
| Agent entries | 22.3 | 53 % |
| Game events | 11.7 | 27 % |
| Rounds in full snapshots | 4.9 | 11 % |
| Reliable framing | 1.1 | 3 % |
| Explosions in full snapshots | 0.5 | 1 % |
| Stats, roster, markers, session | 0.9 | 2 % |
| Snapshot headers and the rest | 1.1 | 3 % |

With B1 to B3 this falls from 42.5 to about 25 KB/s per client (**estimate**), so 32 players need about 7 Mbit/s with headers.

## 4. Feel

### F1. One lost packet stalls every later event

Where: `ReliableStream::onBundle` (`net/reliable_stream.cpp:64`). Measured. Medium. No wire change.

Game events leave every tick, but the receiver hands them out strictly in order.
After a loss, everything behind the gap waits for the resend, which takes at least a round trip.

| Link | Batches held | Mean hold | p95 of all batches |
|---|---|---|---|
| 60 ms, 1 % loss | 8.6 % | 57 ms | 50 ms |
| 60 ms, 3 % | 22.1 % | 66 ms | 90 ms |
| 120 ms, 1 % | 14.4 % | 87 ms | 110 ms |
| 120 ms, 3 % | 36.5 % | 100 ms | 160 ms |

The player sees remote shots appear late and in clumps, with the round already part of the way to them.

Suggestion:
- Hand out a complete `k_game_events` payload on arrival and mark its seq as delivered. Keep everything else ordered. Events carry their own tick and round id.
- The client must accept an attach, bounce, despawn or explosion before its fire event. Keep a small table of ended ids for about 1 s, so a late fire does not bring back an ended round. `GameClient::endRound` already does this for the prediction; `RemoteProjectileReconstructor::ingest` needs the same.
- Put `k_hit_confirm` and `k_damage_taken` in the same unordered class. That covers `PLAN-hit-cue-lane` without a second lane, and these numbers answer its gate question about the event stream. Confirms themselves were not timed.
- The lost batch itself still waits for its resend. Optional second step: while a joiner's measured loss is above about 0.5 %, repeat the previous tick's batch in each bundle. That costs bytes only on bad links.

### F2. Loss causes many needless resends

Where: `ReliableStream::applyAck`, `drainOutgoing`. Measured. Medium. Wire.

The ack is one cumulative number, so after a loss the host cannot tell that later messages arrived, and it resends them too.
Messages sent per message needed: 1.07 at 60 ms and 1 % loss, 1.29 to 1.31 at 120 ms and 3 %.

Suggestion: add a 32-bit mask of received seqs after the cumulative ack.
Retire masked entries at once. Treat an entry as lost when three later ones are acked, and resend it then instead of waiting for the timer.
This also shortens the wait of the lost batch in F1. Do it in the same series.

### F3. Key changes wait for the next snapshot

Where: `GameClient::buildInput` (`client/game_client.cpp:119`), 20 Hz snapshots. Read; gain estimated. Plan. Wire.

Remote prediction is exact until the remote changes keys or view. That change waits up to 50 ms, 25 on average, for a snapshot.
Agents change held keys about 3.4 times a second (**measured** at 50 ms steps, so a lower bound).

Suggestion: send held-key changes in the per-tick bundle: agent index, tick offset, held bits, view, about 6 bytes.
At 32 players that is about 0.6 KB/s per client. The client applies them from the present tick on and lets the next snapshot correct the rest.
Probe first: replay the recordings with key changes known 5 ticks earlier and compare with the table in section 2. Drop the idea if p95 at 150 ms does not fall by about a third.

## 5. Bandwidth, all lossless

### B1. Full snapshots carry rounds the client throws away

Where: `GameClient::applySnapshot` (`client/game_client.cpp`, `if (remote(fresh)) continue;` and `if (feed) std::erase_if(m_world.projectiles, remote);`); sent from `GameHost::sendSnapshotTo`. Read; bytes measured. Low/medium. Wire.

A joined client builds other agents' rounds from events and drops the ones in the snapshot on every path, including after a respawn and on a history miss.
Of N players' rounds a client uses about 1/N. How many rounds come from turrets, mines and flags instead was not counted; those must stay.
A round costs 49 to 53 bytes per full snapshot, more than an agent.
The explosion section is also unused: the drawn blasts come from `RemoteExplosionFeed`, and the only reader in the kernel looks at blasts of the current tick (`physics/grapple_step.cpp:860`).

Suggestion:
- Send a viewer only its own rounds and the rounds no agent made (turrets, flags). Leave explosions out for joined clients.
- Keep `isRemoteAgentRound` as the one rule and use it on both sides.
- The projectile section then differs per viewer. Swap it in like `OwnerRecordSwap` does for the owner record.
- With so few rounds left, consider sending them in every snapshot and deleting the full/lean split, the rounds base and `RoundSectionsSwap`. That removes a good deal of logic; price it in the plan.
- Check for a late joiner: rounds already in flight when it joins are invisible to it today and stay so. Listing the live rounds once as fire events at join would fix that.

### B2. Half of every agent entry is packaging

Where: `putTokens`, `putAgentEntry` (`sync/record_delta.cpp`). Measured. Plan. Wire.

A public entry averages 28.7 to 35.3 bytes in the recordings, and 14.4 to 16.5 of them are run tokens, key and marker.
Changes are scattered over about 90 fields, so nearly each one pays for its own token.

| Coding of the same residuals | `ubd_drop` | `arx_novena_ta` |
|---|---|---|
| Today | 35.3 B | 28.7 B |
| Bit-packed: changed bits per group, bit length, value | 26.4 B | 21.9 B |
| Range coder with fixed tables, rounded up to bytes per entry | 18.3 B | 14.8 B |

The range coder's tables were built on one recording and tested on the other map's, so the gain does not depend on the match.

Suggestion: a static binary range coder.
- Model the bit length of each residual per field, with grounded, jetting and skiing plus the group's previous length as context. Send the bits below the top one raw.
- Code countdowns in ticks, with an escape for values that are not whole ticks. Current code sends them in ns.
- End each entry on a byte, so entries can still be shared between joiners and cut into parts.
- Generate the tables with a script from recordings, commit them, and tie them to the snapshot version.
- Integer arithmetic only, with a decoder fuzz test.
- Bit-packing is the fallback: about half the gain for much less code.

Largest fields today, in bytes per entry: velocity 4.3 to 4.9, position 2.5, view 2.2 to 2.7, jet direction, ski normal and ski heading 2.4 to 4.4 together, energy 0.8 to 1.1.
A second step could derive `ski_heading` from the velocity while skiing: they agree within 2 % in only 40 to 48 % of the skiing samples, so it needs a better rule first.

**Looked at and not recommended now:** using the simulated agent as the delta base. It cuts an entry from 32.6 to 21.4 bytes and from 27.0 to 15.6 with today's coding.
But the server would step every agent about 10 to 15 ticks for each base, at 3 to 8 µs a step. That is roughly another 0.75 ms per tick at 32 players, which doubles the host's cost.

### B3. Events repeat what both sides know

Where: `putGameEvent`, `putGameEventsHeader` (`net/game_events.cpp:241-280`). Measured sizes; gain estimated. Medium. Wire.

A batch averages 119 bytes for 6.3 events at 32 clients: 3.1 fires, 3.1 despawns, and an explosion now and then.

Suggestion, in order of gain:
- **Despawn position** (about 9 bytes each). The client flies the same round from its fire event. Send one flag when the round ended where its undisturbed path is at that tick, else the difference from it. The host must fly the same path; it can keep it beside the live round.
- **Tick.** The first event writes absolute ns, 6 to 7 bytes. Write whole ticks relative to a tick in the header: 1 byte. The map generation takes 4 bytes; a varint takes 1.
- **Explosion and despawn of one round.** Every explosion comes with a despawn of the same round, tick and place. Send one event with an "exploded" bit.
- **Owner and id.** The owner is written beside an id that already contains it. Send the owner index and the shot counter, relative to that owner's last fire.

### B4. The client sends three datagrams where one would do

Where: `session/client_session.cpp:1312` (snapshot ack), `:1595` (inputs), `:1600` (reliable). Read; packet rate derived from the harness message counts. Medium. Wire.

Per second a client sends 100 inputs, nearly 100 bare reliable acks and 20 snapshot acks. Each has an 8-byte token and 28 bytes of IP and UDP header.
At 32 clients the server handles about 6,700 packets a second.

Suggestion: put the reliable ack, its mask from F2 and the newest snapshot ack into `k_inputs`, and send a bare ack only on a loop without inputs.
That is about 100 packets instead of 210, and about 5 KB/s less per client on the wire.
Do the same downwards: let snapshot part 0 and the tick's bundle share a datagram when they fit in 1200 bytes. This saves 20 of about 137 packets a second per client.
Then `poll()`'s separate ack flush (`game_host.cpp:2375`) can go, because the tick's bundle carries the ack a moment later.

### B5. Slow broadcasts

Where: `GameHost::tick`, `game_host.cpp:2955-3018`. Measured. Low.

Stats, roster, markers and session info go out whole every 2 s, about 2 % of the downlink.
Send changed rows, plus a rotating quarter of the table for healing. Not urgent.

## 6. Host CPU

Host thread, µs per tick on average (**measured**):

| Phase | 32 clients | 64 clients |
|---|---|---|
| Receive and handle | 116 | 204 |
| `GameServer::tick` | 179 | 406 |
| Encode snapshots | 243 | 889 |
| Cut the records | 16 | 30 |
| Send snapshots | 43 | 145 |
| Reliable streams | 91 | 191 |
| Everything else | 27 | 45 |

Encoding is the largest item and grows with the square of the player count. It all lands on every fifth tick.

### C1. Shared entries are looked up again for every joiner

Where: `RecordDeltaMemo::encodeEntries` (`sync/record_delta.cpp:414`). Measured. Low/medium. No wire change.

The memo avoids encoding an entry twice, but each joiner still builds a hash map per section, hashes every key, compares whole records and copies the result.
At 64 clients 94 % of lookups are hits, and those hits are 69 % of the encoding cycles.
The joiners share only 1.6 (32 clients) to 2.8 (64) different base ticks per snapshot.

Suggestion: group the joiners by base tick, base kind, rounds base and target kind.
Encode the public entries once per group into one buffer with offsets, and replace only the viewer's own entry for each joiner.
Estimated saving at 64: about 0.5 ms per tick on average, 2.5 ms on the snapshot tick. The output must stay byte-identical, so the existing encoder is the test oracle.

### C2. One entry costs tens of thousands of cycles

Where: `putAgentEntry`, `residualImage`, `agentRecordLayout`. Measured. Medium. No wire change alone; best done with B2.

A miss costs 31,000 (32 clients) to 57,000 cycles (64) for about 36 bytes.
It parses the whole record to find its layout, for base and target, and builds two encodings to keep the shorter one, with several allocations.

Suggestion: encode from the typed `PlayerState` pair with a fixed field table, without heap use. B2 needs that table anyway. Under 5,000 cycles is a reasonable goal.

### C3. All snapshots leave in one burst

Where: `GameHost::tick`, `game_host.cpp:2909-2953`. Read; burst measured. Medium. No wire change.

Suggestion: give each joiner a phase from 0 to 4 and serve a fifth of them each tick.
The burst drops to a fifth, and so does the snapshot tick's peak.
The price is less sharing: up to five times as many records to cut and up to five times the misses. So this comes after C1 and C2.
Each client still gets 20 snapshots a second at even spacing.

### C4. Smaller items

- **System calls.** One `sendto` or `recvfrom` per datagram. `sendmmsg` and `recvmmsg` on Linux behind the platform layer help a Pi most. Measure after B4, which halves the inbound count.
- **`UdpChannel::receive`** clears a 64 KiB buffer on each call (`udp_channel.cpp:366`). Keep it as a member. Low.
- **Spectator list** is rebuilt and encoded every tick to find changes (`game_host.cpp:2970`). All broadcasts together cost 8 to 17 µs, so leave it.
- **Profile scopes for the host.** `PLAN-stress-host-profile` is parked. The table above gives its answer; the plan can be dropped unless the numbers are wanted continuously.

### Client

Each snapshot replays every tick since: about 10 at 60 ms ping and 25 or more at 200 ms, 20 times a second (**read**).
At 200 ms that is over 500 extra world steps a second, on top of the normal 100.
Skipping the replay after an exact prediction does not help in a large match, because with dozens of remotes some agent has always changed.
If weak clients suffer at high ping, measure `session.client_reconcile` first. The cheap lever is the cost of one step (physics review).

## 7. Limits and robustness

| # | What | Where | Suggestion | Size |
|---|---|---|---|---|
| L1 | The config accepts 128 players, the transport stops at 72 peers and drops the 73rd without an answer, so its client just hangs. 64 players leave 8 observer places | `net/udp_channel.hpp:79`, `udp_channel.cpp:474`, `k_max_players_limit` | Derive the peer cap from max players + observers + a few spare, and answer a full server with `k_join_refused` | low |
| L2 | When a joiner's outbox is nearly full, the tick's events are dropped for good. A lost despawn leaves a round flying | `game_host.cpp:2897` | Rare; no shedding in any run. Mark such a joiner and restate the live rounds once it recovers, with the same code as B1's late join | low |
| L3 | `k_ping` is echoed without a limit per peer | `game_host.cpp:2167` | A token bucket like the other requests | low |
| L4 | Server datagrams carry no token, so someone who can forge the server's address can inject snapshots into a running session | `UdpChannel::wireDatagrams` | A per-session tag on host datagrams; 4 bytes with B4's shared header. Related: 26-12-11-69 | medium, wire |

Already filed and still valid: 26-12-22-08, -09 and -36 (rate limits), 26-12-22-30 (hidden enemies), 26-12-22-25 (join can hang), 26-12-11-85 and 26-12-12-05 (unsplit part 0 and Welcome), 26-12-11-66 (late frame after host edits), 26-10-26-04 (loopback has no MTU).

## 8. Checked and fine

- **Late-action frames.** The host hands them to the simulation as views each tick, not as copies.
- **Late window and lead.** No refused action at 60 ms/1 % or 120 ms/3 %.
- **Snapshot loss.** Deltas are cut against acked ticks and parts apply on their own. At 120 ms and 3 % loss the longest gap was 160 ms.
- **Position prediction in the delta.** Position costs only 2.5 bytes per entry, so there is little left to gain there.
- **Delay ring** without a delayed viewer costs under 1 µs per tick. With one it was not measured.

## 9. Proposed plans

1. **net-encode-groups**: C1. Alone, first; byte-identical.
2. **net-unordered-events**: F1, then F2. Resolves `PLAN-hit-cue-lane`.
3. **net-viewer-rounds**: B1, L2 and the late-join rounds; decide on the full/lean split.
4. **net-entry-coder**: B2 with C2.
5. **net-compact-datagrams**: B3, B4, L4. One version cut together with 3 and 4 if they run as a series.
6. **net-snapshot-phases**: C3, then `sendmmsg` if a Pi still needs it.
7. **net-peer-cap**: L1, L3 and ISSUE 26-07-06-00 (b). Small, any time.

Run the stress harness on a real Pi before and after plan 1. Every Pi number here is scaled from a desktop.

## 10. Decisions for the developer

1. **Rewind:** stay with present-time judging, and only collect data on beams? Recommended.
2. **Interest management:** wait until B1 and B2 have landed and measure again? Recommended.
3. **Entry coder:** the range coder (about -48 % per entry, more code) or bit-packing (about -25 %)? Recommended: the range coder.
4. **Pi target:** Pi 5 or Pi 4? With a Pi 4 the grapple fix from the physics review becomes a precondition.
5. **Observers:** how many beside 64 players? This sets L1.

## 11. Method

Probe sources, patches and raw output: `probes/netcode-review-1/` (not in git).

- **Harness:** `tests/stress`, map `ubd_drop`, runs of 12 to 30 s. Tallies at 32 and 64 clients; 24 clients for 120 ms with 3 % loss; 12 clients for the hold times in F1.
- **Bots:** they circle and fire a lot, mostly weapons without blasts, so the event share is likely higher than in a real match and the explosion share lower. Their entries cost 36.5 bytes against 28.7 to 35.3 in recordings.
- **Host CPU:** thread CPU clock around the phases of `GameHost::tick` and `poll`, 20 s each. Cycle counts in C1 and C2 come from the time-stamp counter in separate 12 s runs, so they include interruptions by other processes.
- **Recordings:** playtests of 2026-12-15, read with the build of that day (snapshot version 86; the measured entry coding is the current one). Entries were cut against a base 150 ms old.
- **Not measured:** real Internet links, a real Pi, a real 32-player match, the client's reconcile time, the cost of server recording and of a delayed viewer.
