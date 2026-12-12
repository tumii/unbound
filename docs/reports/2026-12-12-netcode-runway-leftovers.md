# Netcode feels-local runway: leftovers after the series

The runway file is retired; this holds only what is still open. Merged work is in `docs/status/network.md`.

## Measurements to keep

- T2 (after the rttvar jitter margin) missed its predicted gain: at jitter 30 coasted rose against T1 (160→186, 97→215, 180→232 at ping 60/100/150) and late inputs fell only at ping 150. No escalation threshold was crossed (late inputs ≤ 0.9 %, slack p50 not up). One 60 s run per cell; a rerun of the grid now that lead shedding is in would show whether it settled. T1 and T2 tables are in git history of `docs/plans/PLAN-RUNWAY-netcode-feels-local.md`.

## Still open

- Hit-cue lane: postponed until measured; split out as `docs/plans/PLAN-hit-cue-lane.md` (draft, with its measurement gate).
- Interest management: postponed (most of a Tribes map is always visible); a relevance cut must never drop a player the own rounds can reach.
- Play above about 360 ms RTT: out of scope (the lead cap leaves no in-time margin).
- ISSUE 26-07-06-00 (b): raising the lead when the host reports late input is not built; only the round-trip floor raises it.
- ISSUE 26-10-11-05: its slack premise ("events up to one batch after the kill") is outdated now that game events leave every tick; the slack may be droppable.
- Filed, not planned: ISSUE 26-12-11-85 (snapshot part 0 unbounded on join), 26-12-11-86 (message codec byte loops), 26-12-11-69 (authenticated server datagrams).
- `MessageType::k_actions` stays as a recording-only type: client recordings store own actions as `k_actions` records.
- Recordings from before the wire series are refused since the version cut; advent captures needing them must be re-recorded.
- Untracked `configs/tester.server.cfg` and `configs/tumi.server.cfg` still carry the old public admin password; edit by hand.
