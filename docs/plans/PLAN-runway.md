# PLAN-runway: planning runway (not a plan)

Status: runway (never run: no coder, tester or reviewer works from this file)

The planner's ranking of `docs/backlog/` for the next planning sessions. It is named `PLAN-` only because that is the one path the planner may write; the planner rewrites it when a draft is planned, lands or changes.

## Run report (planning session 11-03/04, the last part unattended)

- `improve-the-flags.md` is planned with the developer as three ready plans (below). `PLAN-flag-faction-models.md` was committed in `37f07c4` before its CORE geometry fix. The fixed version is in the working tree: the two T-arms are now thinner, with a real 4 mm gap; before, they crossed at the top centre and the plan's gap test could not pass. **Commit the working tree before that plan runs.**
- `some-additional-nits.md` ("do the nits first", developer) is split by area into five plans, all **ready**. Decisions taken with the developer:
  - skatepark zones 160 x 200 m with a 40 m corner radius;
  - the classic-maps across bound dropped;
  - heavy chin parts deleted (code and tests), MERC stitches kept;
  - side arms an own plan, pair normal, "let the orchestrator do it, mark ready and brief it".
- Decided by the planner while unattended (vetoable):
  - the canyon defect's root cause and fix (probed with two scene-viewer shots);
  - the gtest flag (probed with `bazel aquery`);
  - in the side-arm plan, three readings of the draft, listed at its top. The main one: the 23 cm limit is on the gun body, so a folded wrist crossbow is 26 cm long.
- The `playtest-findings-11-02.md` UI half, held back in that session, has landed since (`4aa310c`).
- Session 11-04b (netcode, with the developer): net-3 to net-7 planned; net-2 amended before it started and merged that way; net-5 replaces "facts as events" on the developer's choice.
- Session 11-04c (netcode, after net-1 to net-7 merged): probe on `main` `66884b7`, net-8 (input batches) and net-9 (stress metrics) planned; "measure first" before the snapshot cut on the developer's choice.

## Ready, waiting to run

Net-1 to net-7 have merged. Two plans with disjoint files, which may run side by side:

- `PLAN-net-8-compact-input-batches.md` (normal; `sync` leaf plus `net/messages`): k_inputs as per-control deltas, upload about 40 → about 10 KB/s per client. P-NET-27.
- `PLAN-net-9-stress-traffic-metrics.md` (`low`, `tests/stress` only): `--ping`/`--jitter`/`--loss` actually applied, and the received traffic split by type, snapshot kind, delta section and agent entry. Its four probe runs (32, 32 with `--tally`, 64 with `--tally`, 16 lossy) are the input to the snapshot-cut plan.

## Ranked (to plan next)

1. **Netcode review** (in discussion with the developer): `LATER-revisit-event-handling.md`, `carry-remote-presentation.md` and the origin half of `fix-muzzle-and-aim-line.md`, driven by a 32-player wire budget. Probe at the start (session 11-04, 32 clients, 15 s, drop): server out about 355 KB/s per client, in about 42 KB/s per client. Probe after net-7 (session 11-04c, `main` `66884b7`): out 21,222.6 KB and in 19,307.6 KB for 32 clients in 15 s, so about 44 KB/s down and 40 KB/s up per client. 16 clients: 22.6 KB/s down, 40 KB/s up. So down per client grows linearly with players, up stays flat.
2. **`playtest-findings-11-02.md`**: the UI half (SELECT TEAM dim, key-styled loadout numbers) landed in `4aa310c`; the armour half waits for the pack-ridge backlog item named in the 11-02 polish run.
3. **`clear-arm-ready-paths.md`**: two highs (26-10-20-03, -04), animation and art; decide the clearance rule (hard assert vs. measured graze depth) first.
4. **`finish-tutorial-for-v0.md`**: blocked on one full developer run (its "Decide first").
5. **`ship-v0-and-packaging.md`**: re-derive the open rows now that the match-rules and query-token plans have landed; Linux tarball (`dist/` has only the Windows zip) and Windows verification (P-WIN-05) remain.

## Netcode review: state of the discussion (session 11-04)

Decided with the developer:
- Target: 32 players for playtests now; nothing in the design may block 64 (no fragmentation of a snapshot; agents on the wire as a roster slot index, not the u64 id).
- Every client still gets every agent (Tribes visibility; enemy knowledge stays client-local). The fix is the size of each record, not their count.
- A remote is extrapolated to the present, as close to the truth as possible (its carried controls, not neutral input).
- Whatever a client can rebuild by integer rules from reliable events and ticks stays off the wire; whatever it derives from the double physics is a prediction and needs a correction path (a snapshot field or a terminating event). This replaces "bit-identity is not required" as the working sentence.
- Armour and shield travel exactly (u16), never as a percent byte.
- Field classes: public every snapshot (field-wise delta), public by event fold, reliable on change, owner only (needed only to replay the owner's own prediction bit-exactly).
- Remote aim target leaves the live record (owner record and server recording keep it); the remote laser beam is cast locally from the carried look, and only `laser_mark` travels.
- Projectile ids already are `agent_id << 32 | projectiles_spawned` (`world_step.cpp`); on the wire they narrow to (owner slot, counter varint).

- Countdowns to deadlines in the sim: later and optional (developer: "deadlines later, wire first"). Measured cost: 17 timer fields, about 70 production and 150 test files, and `//unbound/state:agent` has 497 of 1121 targets as dependents. Net-5 takes its whole wire gain by writing countdowns as expiry ticks in serialization only, so what remains is code clarity.

Series, in this order (the planner put the codec before the event fold: it is the largest cut, and it touches neither the sim nor prediction):
1. `PLAN-net-1-record-delta-codec.md` **merged** (normal): a keyed record XOR run-length delta in `sync`, nothing on the wire.
2. `PLAN-net-2-delta-every-snapshot.md` **merged** (normal, after 1): every snapshot as a record delta against the acked baseline, with a shared host ring (closes 26-08-04-08). It fixes a defect found while planning: fulls are cached only as fulls, but clients ack mostly leans, so fulls go out raw almost always.
3. `PLAN-net-3-per-viewer-records.md` **merged** (normal, after 2): `k_per_viewer`, owner form (whole agent) and public form. The owner-only fields after reading their users: `prev_position`, the two drain accumulators, `look.aim_target`. `projectiles_spawned` stays public (every viewer's heavy ballistic tilt and two-muzzle barrel pick read it), and so does `attach_work_mm_s` (a remote's attach hum). No snapshot version bump: bytes without the bit are unchanged, so replays and the kernel hash stay.
4. `PLAN-net-4-per-viewer-snapshots.md` **merged** (normal, after 3, server only): the host sends them; the ring keeps one public set per kind plus owner records.
5. `PLAN-net-5-wire-expiry-ticks.md` **merged** (normal, after 4; sync plus one host constant): running countdowns (20 per agent, 2 per deployable, the flag return) written as their expiry tick under a new bit, so they cost nothing in a delta while running; exact on decode. Replaces "facts as events plus a client fold" (developer, session 11-04b: same bytes saved, no new events, no fold, no sim change, and spectators and the kill-cam keep exact timers).
6. `PLAN-net-6-varint.md` **merged** (`low`, sync only): the record delta's private LEB128 code becomes `//src/unbound/sync:varint` with zigzag; no behaviour change.
7. `PLAN-net-7-compact-game-events.md` **merged** (normal, after 6; net plus the replay version): `k_game_events` written with varints and only the fields each kind carries; replay format 4 → 5. Server out 49.8 → 25.0 MB in the probe (about 650 chaingun-driven events per second per client).
8. `PLAN-net-8-compact-input-batches.md` **ready** (normal): k_inputs as one full control plus per-field differences (the 8-control redundancy stays); about 394 → about 95 bytes per datagram for a real client. No version bump (k_inputs is not recorded; `serializePlayerControls` stays for `k_own_controls`).
9. `PLAN-net-9-stress-traffic-metrics.md` **ready** (`low`, `tests/stress`): link conditions and the traffic split; the measurement the next item is planned from.
10. The snapshot cut, planned from net-9's runs. Planner's estimate today, by subtraction: at 32 clients about 30 KB/s of snapshots (about 24 of it agent entries, about 37 B per agent per snapshot; 5-6 KB/s rounds in fulls) and about 14 KB/s of events. At 64, a snapshot of about 3 KB in 3 fragments breaks the "no fragmented snapshot" rule. Candidates, to be ranked by the numbers:
    - agent entries as arithmetic differences against an extrapolated base (position + velocity·dt; reproducible, so off the wire);
    - independent snapshot datagrams (26-10-26-03);
    - rounds out of snapshots (remote rounds only from fire events; a prediction-core design round with the developer).

    A full's base is the joiner's newest acked tick, usually a lean one, so a full's projectile, explosion and deployable sections have no base. That costs nothing for rounds: by Little's law, about 13 in flight at about 300 fired per second means they live about 43 ms, under one snapshot period. It does cost for deployables, which are static. On a deployable-heavy map a per-section full base is a small fix; net-9's delta-part line shows whether it matters.
11. Remote extrapolation with carried controls (absorbs `carry-remote-presentation.md`). To plan with the developer; may share the extrapolation rule with item 10's first candidate.

Dropped by the planner (vetoable): roster slot indices on the wire. After record deltas an unchanged u64 id costs nothing, and the key is a varint of the id; only raw snapshots pay the widths (item 6). Per-viewer was split into 3 and 4 because together they span four modules; split, each stays within two.

The muzzle origin stays with `fix-muzzle-and-aim-line.md`.

### Deviation draft for the developer: `guidance/deviation-netcode-exact-sim.md`

`guidance/` is human-owned; the planner drafts, the developer adds the file. It pins the doctrine row of `unbound - netcode.csv` (the info page build checks the pin). Text as of today's code; the netcode series rewrites the Code line as it lands.

```markdown
# The server runs the exact simulation, not a Bayes filter

CSV: `unbound - netcode.csv` — "updates a bayes-filter-based algorithm on the server"
Code: the server steps the same deterministic fixed-point `stepWorld` every client runs, and its state is the truth. Clients send their stamped controls every tick and their discrete actions (fire with its launch basis, slot switch, reload, melee, arm, grapple, dash, jump) as reliable, client-authored messages that the server applies at their own tick or late within `k_action_late_window_ticks`. The doctrine's sanity check ("last state + dt gives reachable next state") is the action gate: an authored origin must lie within `k_action_origin_tolerance_mm` of the server's own. Clients predict, reconcile to server snapshots (a no-op when the prediction was right) and smooth the ego's correction so nothing warps. Where: `src/unbound/physics/action_gate.hpp`, `unbound/state/controls.hpp`, `src/unbound/server/game_host.hpp`, `src/unbound/client/game_client.hpp`
Why: an exact simulation gives one answer that every machine can replay (replays, kill-cam, reconciliation), and because the sim rounds its state to the wire grid every tick, a snapshot transfers the server's state exactly; a probabilistic filter gives none of that and makes hit detection depend on tuned uncertainties. The doctrine's other rows stand: frequent small updates plus occasional correction, the client's local estimate fed by its own input and server data, and no warping.
Confirmed by the developer: 
```

## Still open from the open-decisions review

For the orchestrator, on the developer's word (not yet done on `main`):
- Delete `docs/issues/low-26-10-01-02-suit-look-taste-decisions.md` (no code link; superseded by the 11-02 armour notes).
- Delete `guidance/deviation-boom-blaster-push-only.md`; rename `guidance/deviation-dash-energy.md` to `guidance/under-playtest-dash-energy.md`.
- STATUS "Current versions" names kernel hash `0x8edffd26f269c035`; `kernel_identity_test.cc` pins `0x9742bf7e1e1533fe`.

For the developer by hand:
- `configs/tester2.server.cfg` line 17 `shockwave_damage_percent = 0` (removed key; gitignored file).
- Move the collision-tuning draft into `docs/backlog/`. It absorbs 26-10-01-09; delete that issue and its link in `physics/impact_damage.hpp` when its plan lands. The text:

  ```markdown
  # Collision tuning: player/player, player/ground, dash

  Player/player and player/ground collisions get one fine-tuning pass; the dash is handled in it too.

  ## Absorbs
  - 26-10-01-09: surface impact damage above 15 m/s costs armour on ski grabs and landings;
    a heavy dash head-on into a wall costs 13-19 % armour, and every dash overcharges
    1.6 / 2.13 / 3.2 s (light/medium/heavy), disarming the arm and dropping a carried flag.

  ## Decide first
  - One impact rule for agent-agent and agent-surface (today: `impactHitpoints` with the 15 m/s
    dead zone for crashes, a linear rule without dead zone for surface landings), or two?
  - Does a dash into a wall cost armour at all, and does the dash overcharge stay?
  ```

## Not now

- `MUCH-LATER-proximity-voice-chat.md`, `REDO-BROKEN--add-gamemode-slice-wars.md`, `ZZZ-housekeeping.md`: not asked for now.
- `watch-git-lock-and-worktrees.md`: a watch item, not work.
- `FIX-verify-map-editor-js.md`: low issues only.
- `commands-and-voting.md`: plans 3 and 8 of the series are not ready; the developer decides whether they come next.
- Fully planned and landed; the developer may delete these drafts:
  - `fix-match-rules-and-lives.md`, `open-decisions-review.md`, `playtest-findings-10-28.md`;
  - `improve-the-flags.md` and `some-additional-nits.md` once their plans merge.
