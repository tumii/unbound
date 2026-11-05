# Unified simulation buffer and future positioning (design note)

Area: netcode
Where: client/game_client.*, sync/state_history.*, session/*_session.*, serve/*

Promote the client's separate `StateHistory` rollback + look-ahead into one sliding buffer `[now-n ... now ... now+m]` behind a generalized `state@T = latest keyframe + roll forward` engine, reused by live remote reconstruction (`RemoteProjectileReconstructor` is a slice of it), replay/preview scrolling, and a future sparse/scoped-ghost netcode. Add a speculative window `[now+1 ... now+m]` forward-simulating held local input for effect scheduling and render priming. Rules: the server stays authoritative for damage and death; a speculative window never mutates authoritative state and positions are never sourced from it; `stepWorld` events are produced once per tick on authoritative paths, the idempotent `SoundDiffer` stays on predicted paths. History depth must cover max network delay (`StateHistory`'s 256 ticks is ample). Far backlog; must not displace ship-v0 work.
