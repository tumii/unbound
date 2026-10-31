# Carry remote presentation on joined clients

Draft from the bookkeeping audit (docs/reports/2026-10-31-debt-critic.md); the developer takes it over and plans it with the planner.

## Absorbs

- [26-10-17-03](../issues/low-26-10-17-03-remote-spin-rising-flicker.md): Remote spin direction flickers on a joined client
- [26-10-17-04](../issues/low-26-10-17-04-remote-dash-flash-lost-at-high-lead.md): Remote dash flash lost at a high render lead
- [26-10-29-16](../issues/low-26-10-29-16-remote-look-smoothing.md): Remote look steps at the snapshot rate on a joined client
- [26-10-29-17](../issues/low-26-10-29-17-remote-ski-attach-visuals.md): Remote ski dish, ski lock and attach visuals on a joined client
- [26-10-29-18](../issues/nit-26-10-29-18-followed-remote-minimap-heading.md): Minimap heading of a followed remote uses its velocity
- [26-09-26-08](../issues/low-26-09-26-08-remote-round-reconstruction.md): Remote thrown flag, trail timing and short-lived remote rounds

Also: PLAYTEST P-NET-11, -18, -19, P-REP-14.

## Goal

A joiner sees another player's look, ski, attach, dash and spin as the host does.

## Decide first

Keep neutral-input prediction of remotes and patch each visual, or carry each remote's authoritative presentation between snapshots as one rule, with the wire cost that implies?
