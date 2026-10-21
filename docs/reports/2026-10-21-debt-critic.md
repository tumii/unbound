# Debt-critic run 2026-10-21

Run on main at e049c89; first run recorded here (earlier audits: `docs/audits/2026-09-05-debt.md`, `docs/audits/2026-09-06-debt.md`).

## Clusters proposed

| Cluster | Recurring | Developer verdict |
|---|---|---|
| harden-net-session (26-07-03-01, 26-09-26-07, 26-07-19-04, 26-08-03-06, 26-08-04-01) | no | accepted: `docs/backlog/harden-net-session.md` |
| fix-hud-scaling-and-overlaps (26-09-05-01, 26-09-05-03, 26-09-20-05, 26-10-17-17, 26-10-12-05, 26-09-26-00, 26-09-12-01, 26-09-15-11, 26-09-15-01, 26-09-13-03) | yes (09-06 polish-hud-ui-art) | accepted: `docs/backlog/fix-hud-scaling-and-overlaps.md` |
| harden-scene-viewer (26-09-03-13..18, 26-09-08-02, 26-09-15-12, 26-09-16-07..09, 26-09-19-12, 26-10-19-11, 26-10-19-12, 26-10-20-02) | yes (09-06 3c) | accepted: `docs/backlog/harden-scene-viewer.md` |
| verify-map-editor-js (26-09-13-12, 26-09-12-02, 26-09-15-13) | no | accepted: `docs/backlog/verify-map-editor-js.md` |
| fix-audio-events-and-thread (26-07-09-02, 26-09-20-18, 26-07-19-05, 26-09-30-38, 26-10-03-08, 26-09-19-13, 26-07-09-03) | no | accepted: `docs/backlog/fix-audio-events-and-thread.md` |

## Other findings put to the developer

- PLAYTEST: 225 steps, none confirmed since IDs were introduced.
- Decide-issues older than two weeks: 26-09-06-02, 26-09-07-18, 26-07-19-06, 26-09-19-04, 26-09-19-10, 26-09-20-21, 26-09-28-21, 26-10-01-07, 26-10-01-09, 26-10-06-01, 26-10-07-00; deviation-map-flag-distance-band unconfirmed.
- Implicit decisions: mine friendly-fire (P-WPN-02 vs code), dependency-graph check not in the merge gate, client hit-direction guess, lost knockback cap, dash energy vs CSV, spawn-height rule.
- 17 orphan issues; STATUS at 46,065 bytes.

## Developer verdicts

- Dependency check joins the merge gate (CLAUDE.md, ORCHESTRATION.md, the orchestrator's merge step).
- Mines: any contact detonates, teammates included; the placer can walk away from a fresh mine (26-09-07-18 (c) is now a TODO).
- Dash energy: deviation, confirmed, still under tuning (`guidance/deviation-dash-energy.md`). Mortar: confirmed, still under tuning. Flag-distance band: confirmed.
- Deviations confirmed by the developer are, unless stated otherwise, results of playtesting and balancing.
- Spawn height on multi-layer maps (highest layer by default): accepted; the height itself will be tuned later (a bit low).
- Knockback: the "66.6 % of a light disc" cap was never written in a developer-owned doc (it first appears as a quote in a code comment); dropped. The boom blaster is a unique weapon outside the normal knockback scaling.
- Armour chapter: status-quo handover in `docs/backlog/consolidate-armor-chapter.md` for one consolidating plan.

## Corrections to the audit

- crit 26-07-03-01 was already fixed by the per-address admission token in `UdpChannel` (tests `LatchedHelloWithoutTokenIsChallengedNotAdmitted`, `TokenLearnedForOneAddressDoesNotAdmitADifferentAddress`); closed.
- `render:plate_mesh` is used (`suit_mesh`, `arm_mesh`); only `render:armor_fit` is effectively unused.
