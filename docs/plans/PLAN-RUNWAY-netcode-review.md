# PLAN-RUNWAY-netcode-review: smooth under loss, half the bytes, a server that fits a Pi 5, the series

Status: runway (not implementable; no coder reads this as a task)
Branch: `feature/netcode-review`, worktree `.claude/worktrees/netcode-review`
Concept rows: none (netcode; no design row is touched)
Source: `docs/reports/2026-12-22-netcode-review.md` (untracked in the main checkout, read it at `/ai/unbound/docs/reports/2026-12-22-netcode-review.md`); its probes are in `/ai/unbound/probes/netcode-review-1/`. Finding ids (F1, B1, C1, L1 ...) are that report's.
Owner: planner + developer for the goal, decisions, facts and pieces; the orchestrator keeps the state sections current (marked "orchestrator").

The branch, its worktree and this file are the whole state of the series (docs/ORCHESTRATION.md, "Feature branches").

## Goal of the series

- A lost packet no longer holds back other players' shots and explosions.
- The downlink per client falls from about 42 to about 25 KB/s at 32 players, without losing information.
- The host's snapshot tick fits a Raspberry Pi 5 with 32 players.
- A server's player and spectator numbers are checked against what the transport can carry, and a full server answers.

What must not change: the simulation and its results, what a player sees on a clean link, prediction and reconciliation (an exact prediction stays bit-identical).

## Decisions that bind

Developer, 2026-12-23, on the report's section 10:

1. No server rewind. Judging stays in the present. Only data is collected on beams that hit on the client and miss on the server.
2. No interest management in this series. Measure again after B1 and B2.
3. The entry coder is the static binary range coder, not bit-packing.
4. The small-server target is a Raspberry Pi 5. A Pi 4 is not a target.
5. Spectators beside the players are an advanced server option `max_spectators`, default 8. A sanity check makes sure `max_players` and `max_spectators` together violate no limit.

Developer, 2026-12-23, on the machine: this series uses at most a quarter of it (4 of 16 threads, about 7 GB). No build, test or probe runs before `orc-12-20` has retired; planning may.

## Measured facts

From the report (BASE `d9eb06fec`, stress harness, `ubd_drop`, 60 ms ping, 5 ms jitter, no loss unless said):

- Down per client 42.5 KB/s at 32, 77 to 87 at 64. Host thread average per tick 0.72 / 1.91 ms, snapshot tick 1.9 / 6.2 ms.
- Encode snapshots 243 / 889 µs per tick; memo hits are 69 % of the encoding cycles at 64; 1.6 / 2.8 different base ticks per snapshot.
- Event batches held behind a gap: 8.6 % at 60 ms/1 % (57 ms mean), 36.5 % at 120 ms/3 % (100 ms mean).
- Messages sent per message needed: 1.07 at 60 ms/1 %, 1.29 to 1.31 at 120 ms/3 %.
- NR-1's encoder takes 24 % of the old one's time for 64 viewers on 3 bases (0.59 against 2.45 ms per pass, three runs, busy machine). The gain in the real host is measured at the branch end.
- NR-3, 12 clients on `ubd_drop`, 25 s, one busy-machine run each: payloads used ahead of a gap 10.6 % at 60 ms/5 ms/1 % and 34.6 % at 120 ms/10 ms/3 %; entries per seq 1.07 and 1.28, no refused send, no shed event. The report measured 8.6 % and 36.5 % held at these settings.
- NR-4, 12 clients on `ubd_drop`, 25 s, one run per setting (the reviewer's repeat agrees): copies received per host message 1.00 at 60/5/0, 60/5/1, 60/5/3, 120/10/1 and 120/10/3 (ping/jitter/loss), before 1.00, 1.06, 1.16, 1.11 and 1.26.
- NR-2c, 32 clients on `ubd_drop`, 30 s, 60 ms, no loss, medians of three interleaved runs on a busy machine: late controls 0.39 / 0.46 / 0.62 % at 5 / 20 / 30 ms jitter before, 0.37 / 0.46 / 0.60 % with the raise. One diagnostic run per setting: 91 to 96 % of the late datagrams fall in the first two seconds after the join, where the raise cannot act. The stress client causes them itself: it sends no ping before it plays and predicts at most two steps per loop; the real client pings from its first loop and catches up four. Raw output in `/ai/unbound/probes/net-lead-raise-1/`.
- NR-5a, 32 clients on `ubd_drop`, 30 s, 60 ms ping, 5 ms jitter, no loss, medians of three interleaved runs: rounds and explosions cost 5.60 KB/s per client before and 0.66 after; the whole downlink 43.8 before and 38.8 after.
- A public agent entry in recordings is 28.7 to 35.3 B; the range coder prototype 14.8 to 18.3 B. Probe net-entry-coder-1 with NR-6a's own contexts, trained on the other map: 35.8 to 16.24 B on `ubd_drop`, 26.9 to 12.29 B on `arx_novena_ta`.
- NR-6a: the shipped table gives 15.86 B on `ubd_drop` and 11.90 B on `arx_novena_ta` per public entry (0.443 of the old coding's 35.83 and 26.86 on both), the delay stream's form 0.385 and 0.400. Per changed entry on a busy machine 737 to 1039 ns to encode and 967 to 1198 ns to decode, limit 1200; the old coding's encode 2750 to 2863 ns in the same loop.
- NR-6b, 32 clients on `ubd_drop`, 30 s, 60 ms ping, 5 ms jitter, no loss, medians of three interleaved runs, load average 20 to 33: public agent entry 37.7 to 16.7 B, owner entry 46.7 to 18.7 B; whole downlink 38.7 to 25.2 KB/s per client; average tick 0.522 to 0.467 ms, maximum tick 9.6 and 10.1 ms (ranges overlap). A snapshot now fits one part (1.00 on average, 1.92 before). One `entry_tables report` run at load 22.7: 838 to 964 ns to encode, 1111 and 1278 ns to decode; the second is above NR-6a's limit of 1200, so the quiet run at the branch end decides.
- The same runs, one tick sampled about once a second: a snapshot tick takes 0.88 ms (median of 16; 1.24 before NR-6b), another tick 0.35. The snapshots of one tick are 19.1 KB in 32 datagrams, 4 ms on a 40 Mbit/s line. The longest tick of a run, 8 to 10 ms before and after, has no explanation yet.
- NR-7, 12 clients on `ubd_drop`, 25 s, 60 ms, 5 ms jitter, 1 % loss, medians of three interleaved runs: a message of game events 58.6 to 44.5 B. One run each at 32 clients: 124.3 to 100.1 B, about 2.3 KB/s per client.
- NR-8a, 32 clients on `ubd_drop`, 30 s, 60 ms, 5 ms jitter, no loss, medians of three interleaved runs: datagrams a client sends 194.5 to 99.5 per second, into the host 8.79 to 8.05 KB/s per client without headers, out of it 23.47 and 23.46. The gain of sending events before the snapshots is computed, not measured (8 ms at 20 Mbit/s on a snapshot tick).
- Since NR-8a, entries per seq without loss is 1.011 instead of 1.002 and empty-base parts 272 messages instead of 64: about 32 extra copies per client, all in the stress client's join, which has no round-trip estimate yet (cause read from the code). Do not compare these two with older baselines.
- NR-8b, 32 clients on `ubd_drop`, 30 s, 60 ms, 5 ms jitter, no loss, medians of six interleaved runs, load average 12 to 28: out 23.46 before and 23.60 KB/s per client after, of which the tags are 0.10; no honest datagram dropped in any run; average tick 0.487 and 0.472 ms.
- The longest tick, saved runs of 32 clients: 4.3 to 16.5 ms over 45 runs of 30 s. Of the ten printed ticks over 3 ms, seven are snapshot ticks (19 % of all printed ticks are). NR-12a makes the harness name the longest ones.
- Branch end, 32 clients on `ubd_drop`, 30 s, medians of three interleaved runs, before (92d2c3aa4, `main` as last merged in) and after (9332b5200), load average 14 to 26 without loss and 31 to 64 with it. With 60 ms, 5 ms jitter, no loss: out 45.6 to 23.6 and in 8.70 to 8.08 KB/s per client without headers, average tick 0.79 to 0.52 ms, snapshot tick 1.96 to 0.78 ms, mean largest gap between snapshots 81 to 76 ms. With 120 ms, 10 ms jitter, 3 % loss: out 51.2 to 25.0, in 10.4 to 10.0 KB/s, average tick 0.79 to 0.43 ms, entries per seq 1.32 to 1.02, snapshots applied with a part missing 2169 to 3 per run, late inputs 827 and 810 (no change).
- The longest ticks, named: in six runs with 32 clients each of the five longest passes of a run (30 in all, 2.4 to 18.6 ms) used at most 1.16 ms of CPU. The host's thread was waiting, not working; nothing in the host is slow there. The harness shares four threads and one process with its 32 clients, so a server of its own should not show this; that has not been measured.
- Branch end, light clients on `ubd_drop`, 30 s, 60 ms, 5 ms jitter, no loss, no `--tally`, medians of three runs, load average 9 to 40. 64 clients, before (92d2c3aa4 with the light client patched in) and after (3ce93a854): out 88.6 to 44.3, in 8.8 to 8.1 KB/s per client; average tick 1.28 to 0.76 ms, snapshot tick 3.75 to 1.38 ms, mean snapshot 971 bytes. 128 clients, after: all admitted, real time kept, out 87.7 KB/s per client (about 11 MB/s in all), average tick 1.92 ms, snapshot tick 3.24 ms, mean snapshot part 1079 bytes, 2.09 parts per snapshot. The old build admits 72 of 128, so it has no figure to compare. Full stress clients at 64 do not fit four threads on either build.
- NR-12b, 64 light clients: the tick with the broadcasts sends 110 to 120 KB instead of 263 to 287 KB (payload, from the lines of the longest ticks). 32 full clients, against the build without the new join: late inputs 345 to 85 per run, traffic and tick time unchanged. Late inputs from before this piece do not compare with later ones.
- `entry_tables report`, three runs on one thread: 664 to 1066 ns to encode, 989 to 1151 ns to decode, under the limit of 1200, on a machine still busy (one-minute load average 106 from the runs just before).
- NR-9's reopening rule: 32 clients, snapshot tick 0.78 ms (limit 1.4) and mean snapshot 594 bytes (limit 1500); 64 clients, snapshot tick 1.38 ms (limit 5). No condition holds: C3 is closed and its plan deleted. A real Pi 5 has not been measured.
- Probe net-key-relay-1: key changes known at once and applied from their own tick lower the 95th percentile of the remote position error 150 ms ahead by 25 % (0.222 to 0.166 m), an upper bound; applied from the present on, by 1 %.

## Branch rules

- Merges from `main`: allowed. `feature/physics-exact` reaches `main` before the first coder starts; `main` is merged in here then (snapshot version 89 comes with it).
- Kernel results: no piece may change what the simulation computes. The kernel hash moves only because the snapshot version byte is in the hashed header; a piece that moves it for any other reason is wrong.
- Snapshot format version: raised once on this branch, by NR-6b, to `main`'s value plus one: no record layout changes there, but the way entry bytes are read does. Later pieces keep that number.
- The game version is cut once, at the branch end.
- `feature/visual-fidelity-opus-5-6` has a weapon switch queue in the client only (`client_session.cpp`, the predict loop; no wire field, snapshot version 89). Whoever reaches `main` second adapts. With it merged, a switch away and back whose actions both arrive late under heavy loss can be refused (`k_gate_closed`); that is no fault of this series. A change to how `AgentLive` or its weapon state is encoded, or to `unbound/state/events.hpp`, is announced to that session. After NR-6 a new agent field needs a row in the coder's field table (text in `PLAN-net-entry-wire.md`).
- Smoke: deferred (`.smoke-deferred` on the branch) until "Branch end".
- Builds run under the worktree's `.bazelrc.local` (4 jobs, 2 test jobs). Every new worktree gets a copy of this worktree's file before its first build. Two Bazel servers never build at the same time.

## Pieces

| Id | Plan | Findings | Wire | Pair | Needs | State |
|---|---|---|---|---|---|---|
| NR-1 | `PLAN-net-encode-groups.md` | C1 | no, byte-identical | normal | - | **merged** |
| NR-2a | `PLAN-net-peer-cap.md` | L1, L3, a peer that is never released | refusal, two bytes in the server info reply | normal | NR-1 (same files) | **merged** |
| NR-2b | `PLAN-net-max-spectators.md` | decision 5 | no | normal | NR-2a | **merged** |
| NR-2c | plan deleted | ISSUE 26-07-06-00 (b) | no | normal | NR-3 (same files) | **dropped**: past the join a normal line has 0.02 to 0.06 % late datagrams, too few to act on. The decision and the reason to reopen are in the issue; the code stays on branch `nr-2c-input-lead-raise` (299bdceb7) until the developer says it can go |
| NR-3 | `PLAN-net-unordered-events.md` | F1, `PLAN-hit-cue-lane` | no new format; a chunked payload takes one more seq | high | - | **merged** |
| NR-4 | `PLAN-net-selective-acks.md` | F2 | yes | high | NR-3 | **merged** |
| NR-5a | `PLAN-net-viewer-rounds.md` | B1, end of the full/lean split | yes, no snapshot layout change | high | NR-1, NR-3 | **merged** |
| NR-5b | `PLAN-net-round-listing.md` | L2, late-join rounds | yes | high | NR-5a | **merged** |
| NR-6p | brief deleted; results in `PLAN-net-entry-coder.md` | B2 premise, training files | - | prober | - | **done**: passed |
| NR-6a | `PLAN-net-entry-coder.md`: coder, field table, model, trainer; nothing uses it yet | B2, C2 | no | high | NR-1, NR-6p | **merged** |
| NR-6b | `PLAN-net-entry-wire.md`: the switch | B2, C2 | yes, raises the snapshot version | high | NR-5a, NR-6a | **merged** |
| NR-7 | `PLAN-net-compact-events.md` | B3 | yes | normal | NR-3, NR-5b, NR-6b | **merged** |
| NR-8a | `PLAN-net-compact-datagrams.md`: the acks ride in the inputs | B4, the order of sends in a snapshot tick | yes | high | NR-4, NR-7, NR-11 | **merged** |
| NR-8b | `PLAN-net-datagram-tag.md`: proof of origin on host datagrams | L4, ISSUE 26-12-11-69, the `UdpChannel::receive` buffer (C4) | yes | high | NR-8a | **merged** |
| NR-9 | `PLAN-net-snapshot-phases.md` | C3 | no | normal | NR-1, NR-6b | **not built**: the snapshot tick takes 0.88 ms at 32 clients after NR-6b, and spreading would raise the average tick by about a fifth. Its reopening rule was applied at the branch end and does not hold; the plan is deleted |
| NR-10 | `PLAN-net-key-relay.md` | F3 | yes | high | NR-8a | **not built**: the report asks for a fall of the 95th percentile error by about a third, and a player would get at most 25 %, for a second way to step an agent in `GameClient`. The plan is complete and names when to reopen it |
| NR-11 | `PLAN-net-beam-counter.md` | beam shots that hit on the client and miss on the server (decision 1) | one new uplink message | normal | NR-5b | **merged** |
| NR-12a | `PLAN-netcode-review-cleanup.md`: everything that leaves the harness numbers alone | leftovers | no | normal | all | **merged** |
| NR-12b | `PLAN-netcode-review-cleanup-stress.md`: the two-second broadcasts spread over ticks, a stress client that joins like the game | leftovers, B5 | no | normal | NR-12a and the saved branch-end harness runs with 32 clients | **merged** |

Order: NR-1, NR-3, NR-4, NR-2a, NR-2b, NR-2c, NR-5a, NR-5b, then NR-6a, NR-6b, NR-7, NR-11, NR-8a, NR-8b. One coder at a time: nearly every piece touches `game_host.cpp` or `client_session.cpp`, and a quarter of the machine carries one build.

Not planned: `sendmmsg`/`recvmmsg` (C4), measured again after NR-8a; interest management (decision 2); rewind (decision 1); the simulated agent as delta base (report, B2).

## Branch state (orchestrator)

- Forked from `main` at 4d5fa9f97; `main` last merged in at 58af3f0dc (exact contact physics, snapshot version 89, game version 2652C).
- Open issue files the branch filed: 26-12-24-01 (team requests before the first spawn are not rate limited; older too), 26-12-24-02 (remote rounds meet the old map's walls after a reordered map change; from NR-5b, which keeps rounds that were dropped before), 26-12-24-04 (the admission token is no cryptographic hash; older), 26-12-24-05 (a parameter of `applySnapshot` that no caller needs), 26-12-24-06 (a hostile server can overflow a time in the client; older), 26-12-24-07 (two test helpers exist twice).

## In flight (orchestrator)

Pieces run on a branch `nr-<n>-<slug>` inside this worktree, not in a worktree of their own: one checkout, one Bazel server, one capped `.bazelrc.local`.

Nothing.

## Resume here (orchestrator)

Every piece is merged or decided. `main` is merged in (58af3f0dc), the harness runs are done, the plans of merged pieces are deleted (git holds them). `PLAN-net-key-relay.md` stays: it waits for the beam counter's data (P-NET-61).
Left, in this order: the full gate with smoke (`.smoke-deferred` deleted, cloud gate), the merge into `main` on the developer's word, then on `main` the docs commit (held playtest steps, runway deleted, game version cut), the perf gates, worktree and branch removal. Builds here are pinned to threads 6, 7, 14, 15, as agreed with `free-12-21`.
Branch `nr-2c-input-lead-raise` (299bdceb7) is kept until the developer says it can go.

## Leftovers for the cleanup plan (orchestrator)

None: the cleanup ran, the rest is ISSUE 26-12-24-07.

## Held playtest steps (orchestrator)

- P-NET-60 Shots of others on a lossy link. Machine or shell A: `./play --host`, config `bots = 7`, `game_mode = tdm`, map `drop`. B: `./play --connect 127.0.0.1` after `sudo tc qdisc add dev lo root netem delay 60ms 5ms loss 3%` (undo: `sudo tc qdisc del dev lo root`). Watch and fight for 5 minutes as B.
  Correct: the others' shots, trails, blasts and sounds come in a steady rhythm; now and then a single shot is late or shows only its trail; your hit sound follows each hit.
  Wrong: several blasts or hit sounds burst out together after a pause; a round flies on after its blast; a round hangs in the air or flies through the map; the same blast sounds twice; after a map change no remote shots appear.

- P-NET-58 A full team list (two machines or two instances; `./play --serve` with `game_mode = tdm`, `bots = 0`, `max_players = 1`, `max_spectators = 1`; client A joins, picks a team and spawns; then client B joins).
  1. B picks a team. Correct: B lands in the spectator view within about half a second, the chat shows "all player places are taken, you can watch", and the team panel opens again on its key. Wrong: B sits on the loadout or spawn screen with nothing happening, or is disconnected. Over-corrected: the spectator view appears before B has picked anything.
  2. A asks to spectate; B picks a team again. Correct: B gets the loadout and spawn screens and a body.

- P-NET-61 Beam count (needs people: bots do not count). Host: `stdbuf -oL ./play --serve | tee serve.log`, `game_mode = tdm`, map `ubd_drop`. Joiners take a loadout with `arm_item = weapon` and `arm_weapon = railgun` (shipped loadout 2, "MD") and shoot at moving players with it whenever it is loaded, for a whole match or more. At least one joiner has 150 ms ping or more; on Linux it can be made with `sudo tc qdisc add dev <iface> root netem delay 150ms` on that joiner's machine, `sudo tc qdisc del dev <iface> root` afterwards. Send the last line of `grep "beam shots by ping" serve.log`.
  Correct: a line starting with `[host] beam shots by ping` appears within about 20 s of the first shots, its numbers only grow, and shots of the slow joiner are in the `150-199ms` or the `>=200ms` range.
  Wrong: no such line although joiners fired the railgun; all shots in `server only` and `neither` although the thin white hit marker was seen; most shots in `refused`.

Existing steps in `PLAYTEST.md` to change at the branch end:

- P-NET-14: `max_players = 1`, `max_spectators = 0` in place of `max_players = 1`, and "Raise `max_spectators` to 1, restart, query: `online:`" in place of raising `max_players` to 2.
- P-CFG-40, "Host order": with advanced ticked `max_spectators` is the first new row, `team_count` the second.

Id P-NET-59 belonged to a dropped piece and is free.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches", plus:
- the stress harness at 32 clients (done, "Measured facts"), then after NR-12b at 32, and at 64 and 128 with `--light`; the numbers go into the merge report;
- the report asks for a run on a real Pi 5: only the developer can do that;
- a new game version, since the wire and the snapshot version change;
- the reopening rule of `PLAN-net-snapshot-phases.md` applied to those harness runs; if no condition holds, delete that plan;
- merge into `main` on the developer's word.

## Open decisions for the developer

None.
