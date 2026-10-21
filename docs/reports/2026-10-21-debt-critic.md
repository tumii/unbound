# Debt-critic run 2026-10-21

Run on main at e049c89; first run recorded here (earlier audits: `docs/audits/2026-09-05-debt.md`, `docs/audits/2026-09-06-debt.md`).

## Clusters proposed

| Cluster | Recurring | Developer verdict |
|---|---|---|
| harden-net-session (26-07-03-01, 26-09-26-07, 26-07-19-04, 26-08-03-06, 26-08-04-01) | no | pending |
| fix-hud-scaling-and-overlaps (26-09-05-01, 26-09-05-03, 26-09-20-05, 26-10-17-17, 26-10-12-05, 26-09-26-00, 26-09-12-01, 26-09-15-11, 26-09-15-01, 26-09-13-03) | yes (09-06 polish-hud-ui-art) | pending |
| harden-scene-viewer (26-09-03-13..18, 26-09-08-02, 26-09-15-12, 26-09-16-07..09, 26-09-19-12, 26-10-19-11, 26-10-19-12, 26-10-20-02) | yes (09-06 3c) | pending |
| verify-map-editor-js (26-09-13-12, 26-09-12-02, 26-09-15-13) | no | pending |
| fix-audio-events-and-thread (26-07-09-02, 26-09-20-18, 26-07-19-05, 26-09-30-38, 26-10-03-08, 26-09-19-13, 26-07-09-03) | no | pending |

## Other findings put to the developer

- PLAYTEST: 225 steps, none confirmed since IDs were introduced.
- Decide-issues older than two weeks: 26-09-06-02, 26-09-07-18, 26-07-19-06, 26-09-19-04, 26-09-19-10, 26-09-20-21, 26-09-28-21, 26-10-01-07, 26-10-01-09, 26-10-06-01, 26-10-07-00; deviation-map-flag-distance-band unconfirmed.
- Implicit decisions: mine friendly-fire (P-WPN-02 vs code), dependency-graph check not in the merge gate, client hit-direction guess, lost knockback cap, dash energy vs CSV, spawn-height rule.
- 17 orphan issues; STATUS at 46,065 bytes.
