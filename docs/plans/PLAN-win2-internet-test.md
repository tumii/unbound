# PLAN-win2-internet-test: two-machine Internet test with a manual port forward

Status: draft (was done in most parts, needs to be re-phrased)
High pair: no
Run mode: **interactive — needs the developer and the Windows tester at two different Internet connections.** No coder is briefed. The orchestrator only records the result table. Runs after PLAN-win1 has merged; PLAN-win3 does not start before this table is filled.
Backlog source: docs/backlog/housekeeping.md ("two-machine test over the Internet did NOT work …")
Concept sources: none in `csvs/`. PLAN-ship-v0 "Players: 8 … playtested with at least three real joiners on a real link"; PLAN-packaging Phase 2 acceptance "a Windows client joins a Linux `unbound-server` and plays".
Owner of the plan: planner + developer.

## Goal

Find out whether Internet play works once the network is set up correctly, separating "NAT was never opened" (expected cause; developer 2026-09-20: no port was forwarded) from a defect in the game. The outcome decides whether PLAN-win3 (UPnP) is sufficient for the alpha or a code investigation plan must be written first.

## Scope

- In: the test matrix below, run once, results written into this file's table by the developer (or dictated to the planner/orchestrator).
- Out: any code change. If a row fails with the network proven open, stop and return to the planner with the logs; do not debug ad hoc.

## Current state

After PLAN-win1: the host prints its LAN addresses and a line per new source address; the client's connecting box shows a checklist after 5 s; Windows UDP reset handling is fixed. Default port: `net_port` in `configs/default.server.cfg` (7777 unless changed). Windows is run with `tools\windows\play.ps1` (`-HostGame`, `-Serve`, `-Connect <ip>`); Linux with `./play --host | --serve | --connect <ip>`.

## Design

Two sites, A (Linux, developer) and B (Windows, tester), on different Internet connections. Both on the same commit of `main` (matched pair; no version stamp exists).

Set-up, per hosting site, before its rows:
1. Router: forward **UDP** `<port>` to the hosting machine's LAN address (the one the host banner prints). Note the router model in the table.
2. Public address: open `https://ifconfig.me` on the hosting machine; it must be IPv4. If the router's WAN address differs from it, the ISP uses carrier-grade NAT: record "CGNAT" and skip that site's hosting rows — no port forward can work there, and UPnP will not either.
3. Windows host: allow the firewall prompt for **private and public** networks on first start. If no prompt appeared, record that; add an inbound UDP rule for the port by hand.
4. Linux host: `sudo ufw status` / `nft list ruleset`; if a firewall is active, allow UDP `<port>`.

Rows (each: host starts first, joiner connects to the host's **public** address, play 2 minutes, both fire and move):

| # | Host | Joiner | Result (connected? / ping / anything odd) |
|---|---|---|---|
| 1 | A `./play --serve` | B `play.ps1 -Connect <A public>` | |
| 2 | A `./play --host` | B connect | |
| 3 | B `play.ps1 -Serve` | A `./play --connect <B public>` | |
| 4 | B `play.ps1 -HostGame` | A connect | |
| 5 | A serve | A second machine or phone hotspot, **not** from inside A's LAN | |
| 6 | Control: A serve, A joins via A's own public address from inside the LAN | expected to fail on most routers (no NAT hairpin); record only |

For every failed row record: the host's console from start to the attempt (did a `first datagram from` line appear?), and the joiner's connecting-box text. Reading:
- No `first datagram` line on the host → packets never arrived: forward, firewall or CGNAT. Not a game defect.
- `first datagram` line appears but the joiner never connects → the reply path or the handshake is broken: **game defect**, return to the planner with both consoles.
- Connects, then drops after ~3 s (`k_server_timeout`) → record; likely a NAT mapping timeout or the admission token seeing a changed source port; return to the planner.

## Acceptance criteria

- Rows 1–4 filled. At least one row per direction is "connected and played 2 minutes", or the blocking cause is named (CGNAT, router cannot forward, defect with logs).
- Row 6's outcome recorded so the README (PLAN-win5) can state it as fact.

## Test contract

None (no code).

## Playtest steps

This plan is the playtest. The orchestrator copies the filled table to STATUS "Build & run" and closes the housekeeping finding or opens an ISSUES entry per defect.

## Sequencing

1. Tester: `build.ps1 -Update` on `main` after PLAN-win1 merged (this is also the first Windows compile of win1's arms; a compile failure goes back to the orchestrator as a win1 finding before anything else).
2. Set-up at A, rows 1, 2, 5, 6.
3. Set-up at B, rows 3, 4.
4. Fill the table; decide with the planner: proceed to PLAN-win3, or write a defect plan first.

## Open questions

(none — the results are the output)

## Ready checklist (planner)

- [x] No API, numbers or invariants involved.
- [x] Acceptance criteria cover the scope.
- [x] Open questions empty.
