# PLAN-net-snapshot-phases: snapshots stay on one tick, unless a measurement asks for spreading them

Status: draft (decided: not built; no coder reads this as a task. "When to reopen" names the measurement that would change that)
Branch: feature/netcode-review
Pair: normal, if it is ever built
Backlog source: none. Runway `docs/plans/PLAN-RUNWAY-netcode-review.md`, piece NR-9; finding C3 of `/ai/unbound/docs/reports/2026-12-22-netcode-review.md`.
Concept sources: none (netcode; no design row is touched).
Owner of the plan: planner + developer.

## Decision

**NR-9 is not built.** The host keeps sending every joiner its snapshot on the same tick, every fifth one.

The finding proposed a phase from 0 to 4 per joiner, so that each tick serves a fifth of them. It had two reasons, a CPU peak and a network burst. Both have shrunk to less than half since the report:

| 32 clients, `ubd_drop`, 60 ms ping, 5 ms jitter, no loss | Report | Now | With phases (estimate) |
|---|---|---|---|
| Snapshot tick, dev machine | 1.9 ms (estimate) | 0.88 ms | about 0.6 ms |
| Snapshot tick, Raspberry Pi 5 (times 3.5, estimate) | 6.7 ms | 3.1 ms of 10 | about 2.0 ms |
| Average tick, dev machine | 0.72 ms | 0.46 ms | about 0.56 ms |
| Snapshot datagrams in one burst | 56 | 32 | 7 |
| Their size, payload | 47 KB | 19.1 KB | 4.2 KB |
| Time that burst takes at 40 / 20 Mbit/s | 10 / 19 ms | 4.0 / 8.0 ms | 0.9 / 1.8 ms |

- **CPU.** The series' goal is that the snapshot tick fits a Pi 5 with 32 players. By the estimate it does, with two thirds of the tick free. Phases would lower a peak that already fits. They would raise the average by a fifth to a quarter, because the records are cut five times per period instead of once and fewer joiners share an encoded entry.
- **Network.** The last joiner in the loop would get its snapshot at most 3.1 ms earlier at 40 Mbit/s, the average joiner half of that. The loop order is stable, so the wait adds ping rather than jitter. The report's remote prediction error is taken 150 ms ahead; 3 ms is 2 % of that.
- **Price.** The delta ring holds five times the entries, and the contract of `GameHost` on cadence ticks changes.

What this does not explain: the longest tick of a run is 8 to 10 ms, before and after NR-6b alike. The sampled snapshot ticks after NR-6b end at 1.12 ms, so snapshots are not the likely cause; nothing has been measured about it.

NR-10 does not need this piece. A key change is known equally early with and without phases, and its client sorts changes by tick either way.

## Where the numbers come from

- **Runs.** Three 30 s runs of the stress harness on NR-6b's build, load average 20 to 33: the "after" runs behind the NR-6b row of the runway's "Measured facts".
- **Snapshot tick.** The harness prints the wall time of one tick about once a second (`tests/stress/stress_harness.cpp`, `t=` and `tick=`). `t` counts from 0 and the host sends when its own count, `t + 1`, is a multiple of 5. So the lines with `t % 5 == 4` are snapshot ticks. After `t` = 300, when all have joined: 16 snapshot ticks, median 0.88 ms, 0.60 to 1.12; 64 others, median 0.35 ms, 0.24 to 0.60. The same split on the build before NR-6b gives a median of 1.24 ms over 14 snapshot ticks.
- **Cross-check.** 0.35 + (0.88 - 0.35) / 5 = 0.46 ms; the harness reports averages of 0.44 to 0.47 ms.
- **Burst.** 32 snapshots of 597 bytes on average, one datagram each. The times count 28 more bytes per datagram for IP and UDP: 32 x 625 = 20,000 bytes. The report's times are on the payload alone.
- **With phases.** A snapshot tick costs 0.53 ms more than another. Cutting the records is about 0.08 ms of it (report: 16 us per tick on average, all on one tick in five) and is paid again in every tick. The shared entries cost about 0.03 ms per base tick (32 entries at 0.84 to 0.96 us). The rest falls to about a fifth. That is 0.20 to 0.23 ms in every tick.
- **Pi 5.** The factor 3.5 is the report's, from public single-core scores. Nothing has run on a Pi.

## When to reopen

The harness runs at the branch end (runway, "Branch end") decide it, on a quiet slot, three runs per setting. For each setting, over the output files of its runs:

```sh
awk '/ t=[0-9]+ .*tick=/ { t = substr($2, 3) + 0; v = $0; sub(".*tick=", "", v); sub(" ms.*", "", v); if (299 < t && t % 5 == 4) print v }' run1.txt run2.txt run3.txt | sort -n
```

The middle value is the snapshot tick. With fewer than 10 values, add runs. The snapshot size is `mean` in the line `Snapshots part_delta`.

Reopen the piece when one of these holds:

| Condition | Reason |
|---|---|
| 32 clients: the snapshot tick is over 1.4 ms on the dev machine, or over 5 ms on a real Pi 5 | 1.4 ms is 5 ms on a Pi 5, half its tick. The other half is for the simulation's own spikes |
| 64 clients: the snapshot tick is over 5 ms on the dev machine | Half a tick on a hosted server about as fast. The report estimated 6.2 ms; nobody has measured it since |
| 32 clients: the mean snapshot is over 1500 bytes | The burst then takes a whole tick, 10 ms, at 40 Mbit/s |

Otherwise C3 is closed with the merge of the branch.

## If it is reopened

A planner turns this into a full plan against the code of that day. Settled from the code after NR-6b, all in `src/unbound/server/game_host.{hpp,cpp}`:

- **Phase.** Each `Joiner` gets a phase from 0 to `snapshot_period_ticks` - 1 when it is admitted: the one with the fewest joiners, the lowest on a tie. It keeps it until it is released, across Hellos, respawns, map changes and delay switches. Nothing is rebalanced when others leave; the worst case is today's burst. A joiner is due when `m_ticks_since_start % period == phase`, so a single joiner is served on the same ticks as today.
- **Never hold a snapshot back.** Cutting once and sending over five ticks would make snapshots up to 40 ms older, far worse than the queue it removes. A tick with a due joiner that is not delayed cuts its own world, with only the due joiners' agents as `viewers`; other ticks cut nothing.
- **The ring goes by age, not by count.** `m_snapshot_ring` drops entries that are 64 x period ticks old or older. Keeping the limit of 64 entries would shrink the delta window from 3.2 s to 0.64 s, and slow links would fall back to snapshots without a base. `Joiner::sent` stays at 64 entries, and so does the client's `SnapshotBaselines::k_capacity`. The window in ticks does not change, so `k_spawn_key_period_ticks` (`sync/record_keys.hpp`) holds.
- **Contract text in `game_host.hpp`:** "Snapshots", "Delta rule", "Game events", "Send failures", the delay switch's "a snapshot at every cadence tick", and `tick()`. Each says or implies one cadence for all.
- **Tests:** cases with several joiners are checked for the assumption that all are served on one tick.
- **Not touched:** the wire, the client, `local_session.cpp` (its own loop with one client), and `k_killcam_round_end_slack_ns`, which is tied to the period, not to the tick.
- **Acceptance.** The snapshot tick and the average tick are measured as above, before and after. The piece is dropped again when the average rises by more than the snapshot tick falls.

## Open questions

None.
