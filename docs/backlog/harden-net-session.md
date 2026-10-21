# Harden the net session for Internet play

Draft from the bookkeeping audit (docs/reports/2026-10-21-debt-critic.md); the developer takes it over and plans it with the planner.

## Absorbs

- [26-07-03-01](../issues/crit-26-07-03-01-udp-forged-hello-hijack.md)
- [26-09-26-07](../issues/high-26-09-26-07-attach-offset-position-unchecked.md)
- [26-07-19-04](../issues/low-26-07-19-04-datagram-size-limits.md)
- [26-08-03-06](../issues/low-26-08-03-06-chat-mute-rate-limit.md)
- [26-08-04-01](../issues/low-26-08-04-01-join-refusal-console-only.md)

Also: PLAN-ship-v0 gating row 10 (MTU); PLAYTEST P-NET-01, P-NET-10.

## Goal

A stranger on the Internet cannot take over or crash a session, and no message silently outgrows a datagram at 8-16 players.

## Decide first

Does v0 ship to the open Internet (then a per-session token in every datagram and MTU splitting gate the ship and bump the wire format), or only to trusted LAN/friends (then this waits until after v0)?
