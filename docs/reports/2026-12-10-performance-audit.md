# Performance audit

Scope: simulation, client frame, render, animation, server and sync, memory and build.
Today the game runs fine, so this audit looks for headroom: what will break first as players, projectiles and structures grow.
Method: auditors raised 112 findings (P0 to P111), and a second reviewer checked each one against the code, correcting or refuting it.
Fix batches on branch `perf/low-fixes` then applied the low findings whose results stay bit-identical.
This report lists what was fixed, what is still open (checked against the code after the fixes), and how the open work falls into plans.
Costs are the auditors' estimates unless they are marked as measured.

## 1. Summary

The bottleneck is projectiles.
In the one measured scenario (`tools/bench` skatepark_firefight), `sim.projectiles` takes about 1.6 ms of a 1.7 ms sim tick, about 93 %, even after this pass's broad phases.
Most of what the projectile pass does is still sampled: up to 64 swept samples per round per solid, a 20-step ground-crossing bisection per impact, and 250 mm marches for lasers and marks.
The real cost driver inside `sim.projectiles` has not been profiled yet, so that profile comes first.
On clients, every sim cost is multiplied 2 to 5 times, because prediction replays the full `stepWorld` for every unacked tick on each snapshot (P11).
A listen host steps 3 extra copies of the whole world every tick just to time explosion sounds (P101).
What scales worst:
- with players, the server's per-joiner snapshot work and bytes grow as O(C·(N+D)) with no relevance filter (P80, P92), the reliable stream resends too often (P73, P75), and client agent posing grows linearly with full IK for every suit at any distance (P35/P51, P61);
- with projectiles, it is the sampled sweeps and ground crossings (P5/P15, P26) times the prediction multiplier;
- with structures, it is structure drawing on the GPU, which is never culled and is redrawn into the outline G-buffer (P37), plus the minimap and bird's-eye view on huge maps like `ta_drydock` (P40, P72, P47).

The algorithmic replacements that pay most:
1. exact time of impact for swept tests (sphere vs capsule, sphere vs primitive), which also fixes rail tunnelling (high-26-09-28-14);
2. one exact `firstSolidAlong` segment query with a grid walk along the segment, replacing the laser, mark, vision, shadow, boom and pick marches;
3. a cheaper prediction replay;
4. a per-agent per-frame pose bundle with a level of detail;
5. interest management, with coalesced reliable messages, in the netcode.

## 2. Fixed in this pass

Branch `perf/low-fixes`, commits `1dce428` to `b7ebd50`.
No kernel-identity, golden or wire hash was re-pinned.
Every change is designed to give bit-identical sim results and wire bytes, and equivalence tests compare each fast path with its reference path.

| Commit | Findings | What it fixes |
|---|---|---|
| `1dce428` perf: bit-identical sim broad phases | P0, P1, P2, P4, P13, P14, P23, P89, P90 | `sweptStructureContacts` makes one candidate query per sweep (it used to make one per substep) and returns at once when nothing is in reach. `forEachSolidCandidate` leases its vector from a per-thread pool (`SolidCandidateLease`). The round-vs-agent, proximity and shockwave passes skip pairs whose swept boxes miss (`sweptCapsuleAabb`, `aabbsMeet`). `resolveAgentCollisions` builds its tick-start feet once, which removes the O(N³) term, and skips pairs whose boxes miss. |
| `a2e6170` column queries in reused buffers | P6, P7, P20 | `solidWorkIntervals` and its relatives stop allocating once warm (`solidIntervalsInto`). `classifyVolumeContact` builds its centre column once. In steady flight a round makes 2 column queries per tick instead of 5. `pinchDepth` builds its column once. |
| `0ee98f3` segment query plan boxes, stop_at | P19 (part of P8) | `blastCoverage` builds the region plan boxes once for its 9 lines, and the terrain pass returns at `stop_at`. |
| `70c5bf2` falling deployables on the grid | P22 | `blockedAt` and the floor fold use `forEachSolidCandidate` instead of scanning every structure. |
| `9c2fdfa` marker turret | P3, P21 | Candidates are tried nearest first and the search stops at the first one in sight. `laserRayReachesAgent` skips the march when a nearer capsule decides the answer, and an idle beam skips its 100 m march. |
| `c516c76` render culls and cheaper picks | P31, P32, P38, P39, P41, P42, P48; parts of P17, P27, P34 | Entity primitives and local lights are frustum-culled (`modelSphere`). Depth sorting sorts 16-byte keys. The 2D slice view rejects structures before any trig, and arc extents are exact. Tracer and projectile scratch buffers are reused. The heightfield pick stops above the map's top (`heightfieldTopMm`). `boomObstacles` uses the structure grid, and `clippedFlyMove` gathers its obstacles once. |
| `9deb773` animation poses | P44, P50, P52, P55, P56, P57, P58, P59 | `humanArmPoses` is solved once per body: once instead of 5 times in mesh mode and once instead of 2 in body mode. The buckler projector skips its solve while the buckler is down. `legPose` no longer allocates. The arm sweep caches its end depths and skips distant parts exactly. The CORE beard is culled before its strands are built. `suitThrusters` reads a constexpr table. |
| `5f956b3` client frame and audio | P63 (part), P64, P65, P66, P67, P68, P69, P70, P71, P102 (part) | The spectator list is built only while spectating. Faded feed events are skipped before formatting. `RoundLedger` drops its per-tick `std::set`, and `endedVersion` avoids the copy on ticks where nothing ended. The joined client stops copying the world for sound. A minimized or occluded window paces at 30 fps (`frameRateCap`). The match summary layout is cached. The profiler stops copying its frame window. The audio thread shares the scene instead of copying it every 5 ms. `SoundDiffer` prunes without re-cueing rounds still in flight, which was an audible correctness bug. |
| `8f25fce` server, sync and memory | P76 (part), P77, P78, P79, P81, P82, P83, P84, P86, P91, P93, P95, P96, P98, P99 | Server history is 21 worlds instead of 256 (`k_server_history_capacity`). The per-joiner deep copies of the record set are replaced by `OwnerRecordSwap`. Lean records are cut from the full set (`narrowedRecords`). Idle cadences cut no records. Memo keys share agent entries across full and lean targets. Event batches are encoded once per distinct start. Poll state is built once per tick. Replay recorders share one `TickBytes`. Client intake decodes each tick once. `GameClient` shares one map. Skybox pixels are dropped from sim-side maps (`dropSkyboxPixels`, about 6.3 MB per copy). `loadMap` reads in blocks. The terrain upload reserves once. |
| `fc0be65`, `b7ebd50` build and tests | P104, P105, P106 | `generated/`, `replays/` and `screenshots/` are in `.bazelignore`. The mesh tests cache their meshes. `map_compile` no longer links the weapon and suit tables, so a tuning edit no longer rebakes all maps. |

Measured:
- skatepark_firefight, 1001 ticks, mean per tick, two runs each, before and after `1dce428`:
  - `sim.step_world`: 1.862 / 1.896 ms -> 1.748 / 1.661 ms;
  - `sim.projectiles`: 1.674 / 1.703 ms -> 1.622 / 1.544 ms;
  - `sim.collisions`: 0.074 / 0.075 ms -> 0.008 / 0.008 ms.
- `mount_mesh_test` fell from about 165 s to 56 s, and `pack_ridge_test` from 358 s to 250 s.
- A weapon tuning edit now leaves the `map_compile` binary byte-identical, so no map rebakes; a full rebake of all 39 maps used to take about 81 s.

Everything else is unmeasured.
By construction: a free round makes 2 column queries per tick instead of 5, mesh-mode posing does 1 arm solve instead of 5, and the server holds 21 history worlds instead of 256.

## 3. Open findings, ranked by impact

Sizes: low (contained, under a day), medium (a few files, needs care), plan (needs a plan and decisions).
"Kernel" means the change moves the kernel-identity hash or sim results.
"Wire" means it changes bytes on the wire.
"Netcode" means it changes sync or prediction behaviour.
Line numbers are from the branch head.

1. **What dominates `sim.projectiles` is unknown.**
   After the broad phases, projectiles are still about 93 % of the sim tick in the firefight bench, and no profile splits that time.
   Where: `src/unbound/physics/projectile.cpp` (the `stepProjectile` / `resolveProjectileCollisions` path).
   Cost: it dominates the server tick, and through P11 every client pays it 2 to 5 times over.
   Fix: run a sampling profile (perf) of `tools/bench` skatepark_firefight, then pick from items 2, 6 and 9.
   Size: low (measurement only). Kernel: no.
2. **Sampled swept tests where an exact time of impact exists (P5, P15).**
   Where: `sweepLinear` and `chooseSweepSubstepCount`, `src/unbound/physics/collision.cpp:29`, `:440`, `:1287`, `:1310`; `sweptStructureContacts` in `src/unbound/physics/surface_contact.cpp`.
   Cost: up to 64 samples per sweep. A bullet against an agent runs about 39 samples on every miss that passes the box guard, and against a kept structure it runs the full 64. It scales with P × (agents near the round + solids in reach).
   Rail slugs step about 0.78 m and tunnel through thin solids (high-26-09-28-14). Flag rounds have nits in low-26-09-26-09.
   Fix: relative-motion ray against a capsule inflated by both radii (reuse `capsuleEntry` from `laser_ray.cpp`, plus an initial-overlap check); per-primitive exact first entry or conservative advancement for structures. A radius offset of the segment cuts is not exact for rounded Minkowski shapes.
   Size: plan. Kernel: yes (hit times and stop points move, rail stops tunnelling).
3. **Client prediction replays full `stepWorld` for every unacked tick (P11).**
   Where: `GameClient::applySnapshot`, `src/unbound/client/game_client.cpp:250-266`.
   Cost: about (100 + 20·L) world steps per second on the client, where L ≈ RTT/10 ms + 2. That is 1.8x the server on LAN, 3.4x at 100 ms and about 5x at 200 ms, plus an L-step burst in one frame every 50 ms. It multiplies every per-tick sim cost by N, P and S.
   Fix: replay only the ego and the rounds it spawned against frozen remotes, or skip the replay when the authoritative ego matches the prediction.
   Size: plan. Netcode: yes (prediction behaviour). Related: low-26-11-04-10.
4. **The listen host steps the world 3 extra times per tick to time explosion sounds (P101).**
   Where: `src/unbound/session/session_sounds.cpp:99` (loop), `:192`; `k_explosion_sound_lookahead_ticks` in `session_sounds.hpp:40`.
   Cost: 3 × `stepWorld` plus 4 `WorldState` copies per tick on the host's session thread, about 4x the kernel cost on that thread. It runs almost always, because flags and settled mines count as projectiles. The dedicated server and joined clients do not pay it.
   Fix: look ahead only the projectiles against frozen agents, as `RemoteProjectileReconstructor` already does.
   Size: medium. Kernel: no (sound timing only).
5. **Every joiner gets every record and event, and snapshot records are vectors of vectors (P80, P92, the rest of P76).**
   Where: `src/unbound/server/game_host.cpp:1845-1893` (events and cadence), `GameHost::sendSnapshotTo` `:1565`; `SnapshotRecord` in `src/unbound/sync/snapshot_records.hpp:14`; memo copy `src/unbound/sync/record_delta.cpp:457`.
   Cost: O(C·(N+D)) bytes and assembly at 20 Hz, about quadratic in player count. The estimate is 1-1.5 MB/s of host uplink at 16v16. Each memo hit still copies the encoded bytes for every joiner, and base indexes are rebuilt per joiner.
   Fix: interest tiers by distance and visibility; contiguous per-section arenas with span-based memo entries; `firstByKey` and `BaseLayouts` cached per ring entry for the cadence.
   Size: plan (relevance) and medium (arena). Wire: relevance yes, arena no.
6. **Projectile ground crossing is a 20-step bisection (P26).**
   Where: `findGroundCrossing`, `src/unbound/physics/projectile.cpp:104`.
   Cost: 21 `classifyVolumeContact` calls per airborne terrain impact, about 10-50 µs. It is paid on the server, again by each client for remote rounds, and again in catch-up. It scales with impact rate, which follows P.
   Fix: solve the segment against each lattice triangle's plane, plus a closed-form whole-mm back-off. Stopping the bisection early also moves the hash.
   Size: plan. Kernel: yes.
7. **Reliable stream resend policy (P73, P75).**
   Where: the host's resend interval is the snapshot period (5 ticks, 50 ms), `src/unbound/server/game_host.cpp:1164`; the client resends every tick, `src/unbound/session/client_session.cpp:456`; `drainOutgoing`, `src/unbound/net/reliable_stream.cpp:58`.
   Cost: the reliable downstream is sent about 1 + RTT/50 ms times. The upstream sends RTT/10 ms copies of every action, about 20-25 KB/s extra per firing client at 100 ms. A stalled joiner has its whole outbox resent at 20 Hz.
   Fix: smoothed RTT per stream (Karn's rule), resend at max(50 ms, 1.5 × SRTT), exponential backoff, and a cap on resends per drain. Keep resends on WebSocket, because it drops frames on would-block.
   Size: medium. Wire: timing only, not the format. Netcode: yes.
8. **Agent posing on the client: no pose cache, off-screen resolves, hand-follow substeps, no level of detail (P35, P51, P36, P54, P53, P61).**
   Where: `src/unbound/render/renderer3d_impl.cpp:605-607` (resolves run for every agent before the cull at `:1912`); the `addSuitBody` family in `src/unbound/render/entity_effects.cpp`; the substep walk in `src/unbound/animation/hand_follow.cpp:224` with `k_hand_follow_substep_ns` = 1 ms (`hand_follow.hpp:40`).
   Cost: after this pass, `torsoSkeletonPose` and `humanArmPoses` are still re-solved several times per drawn suit by the hand, tube, weapon box and thruster paths (see low-26-09-27-00 (b)). Each culled agent still pays an arm and hand resolve per frame. A suit within 600 ms of a weapon switch costs about frame_ms extra `humanArmPoses` solves, and a frame hitch costs up to about 1000.
   All of this is linear in N, with an estimated 1-5 ms per frame at 16v16.
   Fix: cap the hand-follow catch-up and make its substep adaptive; skip the arm and hand resolves for agents outside the draw reach and snap them on re-entry; a per-agent per-frame `AgentPoseFrame`; a pose LOD by projected size.
   Size: medium (cap, cull) and plan (bundle, LOD). Kernel: no. The changes are visual only (a snap on re-entry, less detail far away).
9. **Long sampled marches where an exact segment query would serve (P16, P28, P29, P43, the rest of P17/P34 and P27) and a grid walk over the whole segment box (P18).**
   Where: `castLaserRay` and `laserRayAgent`, `src/unbound/physics/laser_ray.cpp:120`, `:140`; vision, `src/unbound/visibility/knowledge.cpp:131`; contact shadow, `src/unbound/render/contact_shadow.cpp:25-35`; thruster backfire, `src/unbound/render/entity_effects.cpp:703`; heightfield pick, `src/unbound/render/heightfield_pick.cpp`; boom, `src/unbound/render/camera_arm.cpp`; `structureGridCandidates`, `src/unbound/world/structure_grid.cpp:126`.
   Cost: a sky beam samples 4000 points (about 50-100 µs). The overlays worker does one per shown laser per tick. Thin walls are missed (low-26-09-28-20, low-26-12-08-12). Vision misses solids thinner than 500 mm. A pick below the terrain top still marches up to 6000 samples. A long diagonal ray visits up to about 25k grid cells.
   Fix: `structureGridCandidatesAlong` (a supercover DDA, same filtered ascending list); `firstSolidAlong(map, a, b)` in `world/segment_solid` that stops at the first solid piece; client callers move first, sim callers in one go. `segmentSolidLength` builds all intervals before its first check, so it is not an early exit as it stands.
   Size: medium (grid walk, no behaviour change) and plan (`firstSolidAlong`). Kernel: sim callers yes, client callers no (visual or knowledge only). Related: low-26-07-31-00, low-26-12-06-06.
10. **Structures and region walls are never culled, and the outline G-buffer is 28 B/px (P37).**
    Where: `StructureRenderer::render`, `src/unbound/render/structure_renderer.cpp:558`; outline surfaces, `src/unbound/render/renderer3d_impl.cpp:2202`.
    Cost: three GPU passes (shadow, outline, main) over every structure vertex every frame. It scales with S, not with what is on screen.
    Fix: batch structures per spatial chunk with bounds, cull those batches and the walls; shrink the outline target (R32F depth plus an RG16F octahedral normal).
    Size: plan. Kernel: no.
11. **Minimap and bird's-eye view redraw everything every frame (P40, P72, P47).**
    Where: `drawMinimapTerrain`, `src/unbound/render/hud.cpp:1309`, with the allocating `clipConvexPolygon` (`render/minimap_layout.cpp:137`) at `hud.cpp:1364`, `:1588`; the structure symbols at `hud.cpp:1583`; `drawBirdsEyeView`, `src/unbound/render/renderer.cpp:2196` (2304 cell rects plus every footprint, `:2271`).
    Cost: on `ta_drydock`, about 300-400k ImGui vertices per frame for the minimap and about 24k footprints in the bird's-eye view, an estimated several ms. Other maps pay little.
    Fix: low parts first: reject cells outside the circle before clipping, a non-allocating clip, and the bird's-eye terrain as one 48x48 texture. Then cache the minimap terrain and structures per map and zoom.
    Size: low (rejects, texture) and medium (cache). Kernel: no. Related: low-26-09-05-02.
12. **Ballistic aim solve (P9, P25).**
    Where: `ballisticLaunchDirection`, `src/unbound/physics/ballistic_aim.cpp:125`, called twice at `:220` and `:229`; constants in `ballistic_aim.hpp:21-26`.
    Cost: up to about 178k flight steps (about 3 ms) per out-of-reach ballistic fire on the server. On the client overlays worker, the same cost per moving laser-warm heavy every tick.
    Fix: seed from the drag-free closed form, verify the bracket with real flights and fall back to the scan; cap a flight at the round's lifetime; let the second solve reuse the first.
    Size: plan. Kernel: yes. Issue: low-26-09-30-32.
13. **Grapple rope leg sweeps (P10, P30).**
    Where: `sweepLeg`, `src/unbound/physics/grapple_step.cpp:52`, `:176-184`.
    Cost: 65 narrow tests per 500 mm piece of leg inside a candidate's bounding sphere, about 0.1-0.8 ms per sweep near large structures, times grapplers and pivots.
    Fix: exact first entry of the segment into the primitive grown by the rope radius, written per primitive; add a bench rope scenario first.
    Size: plan. Kernel: yes (pivot points). Issue: low-26-10-25-07.
14. **Shared immutable map (P94), terrain normals (P97), unbounded live replay buffer (P100), replay byte deltas (P85).**
    Where: `src/unbound/app/main.cpp:758` (`GameMap map`), copied at `:1019` and `:1596`; by-value `GameMap m_map` in `src/unbound/server/game_server.hpp:916`; `normals_xyz_m` in `src/unbound/world/map_data.hpp:52`; the live buffer appends in `src/unbound/replay/recording_session.cpp:177` and is on by default (`configs/default.recording.cfg`: `spectator_rewind_buffer = true`); `encodeByteDelta` in `src/unbound/replay/recorder.cpp:83`.
    Cost: about 55 MB per map copy (the client share went with P95, but the app and server still copy). Normals are about 53 % of the largest map files. The live buffer grows by an estimated 40-100 KB/s at 16v16 until the map changes.
    Fix: one `shared_ptr<GameMap const>` passed everywhere; octahedral normals or normals recomputed at load (map format bump); cap the live buffer by span; keyed record deltas for replays.
    Size: medium (sharing) and plan (normals, buffer cap, replay format). Kernel: normals yes. Formats: map and replay.
15. **Server robustness under overload or a hostile client (P108, P109, P12, P110).**
    Where: catch-up loops `src/unbound/session/dedicated_server.cpp:176`, `src/unbound/session/host_session.cpp:507`, which never rebase `next_tick`; unbounded `slot.insert`, `src/unbound/server/game_server.cpp:844`; the refusal re-step, `src/unbound/physics/action_gate.cpp:132`; the reorder buffer takes any future seq, `src/unbound/net/reliable_stream.cpp:22-24`; a full outbox silently refuses new messages (`reliable_stream.cpp:14`), and the header comment at `reliable_stream.hpp:24-26` wrongly says the oldest is dropped.
    Cost: none in friendly play. A stall bursts T/10 ms back-to-back ticks. One client can flood actions that each cost an agent step, or seqs that each cost about 1.2 KB of memory. The UDP receive buffer is the OS default.
    Fix, low parts: a tick-budget warning and a catch-up clamp; `SO_RCVBUF` of about 4 MB; at most one `k_actions` message per (agent, tick); ignore seqs beyond `delivered + max_outbox`; a dropped-sends counter; fix the comment. Medium parts: load `/map` off the tick thread; release a joiner whose outbox overflows.
    Size: low and medium. Kernel: no. Wire: no.
16. **Reliable messages are one datagram each, and the snapshot part header is 32 bytes (P74, P88).**
    Where: `drainOutgoing`, `src/unbound/net/reliable_stream.cpp:58`; `k_snapshot_part_header_bytes`, `src/unbound/net/messages.hpp:376`.
    Cost: about 45 bytes of overhead per reliable message, and about 2,000-4,000 extra datagrams/s from the host at 16v16. A compact snapshot header would save about 20 B per part, 2-4 % of snapshot bandwidth.
    Fix: pack due messages into one envelope with a short or varint seq; a varint tick header.
    Size: plan. Wire: yes.
17. **All joiners' snapshots go out on the same tick (P87).**
    Where: the cadence branch, `src/unbound/server/game_host.cpp:1853`.
    Cost: a CPU and packet burst every 5th tick. On a listen host it lands in one render frame.
    Fix: measure `session.server_tick` on cadence ticks with 16-32 stress clients first (`tests/stress/stress_harness`). Making per-joiner work cheap (item 5) comes before staggering.
    Size: plan. Wire: no (staggering shifts snapshot ticks).
18. **The world is deep-copied twice per render frame (P62).**
    Where: `src/unbound/shell/frame_assembly.cpp:430`, `:435`; `buildFrameScene(FrameSceneInput const&)`, `src/unbound/shell/frame_scene.cpp:38`.
    Cost: about 10-30 µs per frame at 32 agents and 300 rounds. It scales with N, P and fps.
    Fix: take the input by rvalue and move it; later, shared pointers to the view's buffers.
    Size: low (the move) and medium (shared buffers). Kernel: no.
19. **Smaller render items (P33, P45, P46, P49, P60).**
    Where: jet trails, `src/unbound/render/jet_trail.cpp:59` (a linear scan for an open trail per pod); skinned tubes, one draw and a 1232 B uniform push each, `src/unbound/render/entity_renderer.cpp:1133-1134`; skybox drawn first, `src/unbound/render/renderer3d_impl.cpp:2177`; grapple aim preview, per frame on the main thread, `src/unbound/preview/grapple_aim.cpp:29`; per-frame vectors in `entity_effects.cpp` and `animation/tube_switch.cpp`.
    Cost: each is small today. Jet trails grow to an estimated 2-4k translucent records per frame at 16v16, the largest of these.
    Fix: index open trails by (agent, pod), which is low, then trails as one strip each; instanced tubes; skybox last, at the far plane; a per-tick memo for the grapple preview; fixed-capacity buffers.
    Size: low to plan. Kernel: no.
20. **Ledge and step bisections run far past double precision (P24).**
    Where: `k_top_bisection_steps` = 60 and `k_clearance_bisection_steps` = 30, `src/unbound/physics/step_up.cpp:24-26`, loops at `:66`, `:120`, `:159`.
    Cost: about 2-3 µs per tilted contact, about 4 per agent per tick, so about 0.3 ms per tick at N = 32 on ramps. Each 30-step loop issues grid queries.
    Fix: stop when the midpoint equals a bracket, which is bit-identical; query the candidates once for the whole lift range, also identical. Exact tops are a plan.
    Size: low (identical parts). Kernel: no for those parts.
21. **Blast cover shares nothing across its 9 lines (rest of P8).**
    Where: `src/unbound/physics/explosion_cover.cpp`.
    Cost: 9 segment queries per target in radius, an estimated 1.5-3.5 ms in one mortar or mine-chain tick on a 16-agent cluster.
    Fix: one candidate list over the union box. Storing the plan boxes on `GameMap` risks a stale cache when an editor changes regions.
    Size: medium. Kernel: no.
22. **Live-buffer highlight start bisects with full world decodes (P111).**
    Where: `recordingTimeOfTick`, `src/unbound/session/session_feed.cpp:460-489`.
    Cost: about 1000 world deserializations on a 20-minute buffer, run on the session tick thread between rounds.
    Fix: a `peekWorldTick` helper on key records, then decode one segment.
    Size: low. Kernel: no. Issue: low-26-09-30-37.
23. **`StructurePrimitive` mixes hot and cold data, and queries recompute trig (P103).**
    Where: `unbound/structure/structure_primitive.hpp`.
    Cost: small (about 20-40 µs per tick at P = 50). It scales with candidates × substeps.
    Fix: a hot record per structure built at load. It must be bit-identical, or the hash moves.
    Size: medium for little gain. Revisit after item 2.
24. **Very large test translation units (P107).**
    Where: `src/unbound/config/game_config_test.cc` (55.6 s to compile), `src/unbound/physics/physics_world_test.cc` (19 s), `src/unbound/world/map_compile_test.cc` (13.6 s).
    Cost: build time only, paid on every incremental gate.
    Fix: find out first why `game_config_test` is slow (`-ftime-trace`), then split `physics_world_test` along its suites.
    Size: medium. Kernel: no.

## 4. Plan candidates

**A. Swept collision v2 (exact time of impact).**
Goal: replace sampled sweeps with exact first contact.
Scope: projectile vs agent, projectile vs structure, the ground crossing, and the dome tie-break.
Absorbs: P5, P15, P26, P103 (if hot records help), high-26-09-28-14, and the flag nits in low-26-09-26-09 where they apply.
Risks: one kernel-hash bump with regenerated pinned tests; feel changes for near misses; per-primitive code for boxes, wedges, frusta, arcs and bends.
Decisions: whether hits may move by up to one old sample; whether to fix tunnelling only for fast rounds first; whether the agent-agent pass, which is cheap today, stays sampled.
Do item 1's profile first, so the plan targets what dominates.

**B. Exact segment queries.**
Goal: one exact `firstSolidAlong` and a grid walk along the segment, used by every line test.
Scope: `structureGridCandidatesAlong`; `firstSolidAlong`; then the client callers (overlays, vision, contact shadow, backfire, pick, boom), then the sim callers (lasers, marks, `ballisticMark`, flag and melee lines, the rail slug structure test).
Absorbs: P16, P17/P34 (DDA part), P18, P27 (exact boom), P28, P29, P43, low-26-12-08-12, low-26-09-28-20, low-26-07-31-00, low-26-12-06-06.
Risks: exact queries can cost more than envelope-skipped samples on short lines, so each caller needs a bench; sim callers bump the kernel hash.
Decisions: client callers first (no hash), or all at once; whether vision's ray budget changes.

**C. Cheaper client prediction.**
Goal: cut the 2-5x client sim multiplier.
Scope: the replay in `GameClient::applySnapshot`, `buildInput`, and the presentation fold.
Absorbs: P11, and it touches low-26-11-04-10.
Risks: prediction errors for interactions between the ego and remotes (collisions, rounds fired at the ego); the replay tests.
Decisions: how much remote motion to freeze; whether to skip the replay when the ego matches.

**D. Client pose pipeline.**
Goal: pose each visible suit once per frame, and less when it is far away.
Scope: cap the hand-follow catch-up and make it adaptive; resolve only agents within the draw reach; `AgentPoseFrame`; pose LOD; fixed-capacity draw buffers.
Absorbs: P35, P36, P51, P53, P54, P60, P61, low-26-09-27-00 (b).
Risks: the documented "X equals f(humanArmPoses(...))" equalities must stay bit-identical; follower entries must snap cleanly across culling and LOD.
Decisions: the LOD thresholds (an art-critic call), and whether a snap on re-entry is acceptable.

**E. Netcode scaling.**
Goal: host cost and bandwidth that grow less than O(C·N).
Scope: an RTT-based resend with backoff on both ends; coalesced reliable envelopes; a compact part header; record arenas and span memo entries; interest tiers; a snapshot stagger only if the profile asks for it.
Absorbs: P73, P74, P75, P76 (rest), P80, P87, P88, P92.
Risks: a wire-format change for coalescing and the header; how culled agents vanish or freeze on the client; reconstruction of absent remotes.
Decisions: the relevance rules (team-mates always, global events), and whether to measure with `tests/stress/stress_harness` at 16-32 clients first (recommended).

**F. Server hardening.**
Goal: bounded cost under stalls and hostile clients.
Scope: the tick-budget warning and catch-up clamp; socket buffers; an action cap per (agent, tick); the seq window and dropped-sends counter; an async `/map` load; releasing a joiner on outbox overflow.
Absorbs: P12, P108, P109, P110.
Risks: low; releasing on overflow changes what a stalled client sees.
Decisions: whether to release or re-Welcome on overflow; the catch-up threshold.
Most of it is low and could go to a sweep batch rather than a plan.

**G. Memory and formats.**
Goal: one map per process, smaller maps, a bounded replay memory.
Scope: a shared immutable map through the app, sessions and servers; octahedral or recomputed normals; a live buffer capped by span (or spilled to the file); keyed record deltas for replays; the highlight seek without decoding.
Absorbs: P85, P94, P97, P100, P111, low-26-09-30-37.
Risks: map and replay format bumps; a kernel-hash bump if the normals change.
Decisions: the rewind span the UI offers; whether normals are quantised or recomputed.

**H. Render scaling with structures.**
Goal: GPU and HUD cost that follow what is visible.
Scope: chunked structure batches with culling; a smaller outline G-buffer; skybox last; cached minimap and bird's-eye geometry or textures; jet trails as strips; instanced tubes.
Absorbs: P33, P37, P40, P45, P46, P47, P72, low-26-09-05-02.
Risks: outline precision; translucent ordering; screenshot checks with the art-critic.
Decisions: the trail look after the strip rewrite, and the order of work (`ta_drydock` first).

Single items that fit no group: P101 (listen-host sound look-ahead, medium), P9/P25 (ballistic solve, plan, low-26-09-30-32), P10/P30 (grapple, plan, low-26-10-25-07), P62 (frame copies), P24 and P8 (identical sim tidy-ups), P107 (test TUs).

## 5. Refuted or non-issues worth knowing

The second reviewer refuted about 25 findings, mostly because the cost is too small to matter:
- The wrist-laser mark march is gated by a capsule test and bounded by the first occluder; `segmentSolidLength` would not be faster as it stands.
- `clearanceAlong` already has a broad phase (grid spans once per march, clear-air envelope skips), so its samples cost a few ns each.
- The projectile-pair pass already has a sweep-and-prune broad phase (`sweptAabbOverlapPairs`), and the agent-agent sweep takes 1-2 samples.
- Recomputing a bounding sphere per candidate, sampling 9 points for the rounded arc edge, the 51-row steady-pitch scan, the Bezier arc-length table and the spawn ring search all cost microseconds or less.
- Death debris copies, preview overlay copies, the ski-lock face per frame, the HUD hot-reload compare, `SessionView` by-value members and per-frame menu values are negligible.
- Match events encoded per joiner, per-tick rule bookkeeping, the replay ring rescan, the O(N²) `foldWorldPresentation` and the inline `ShockwaveHits` copies are negligible at 16v16.
- The remote projectile reconstructor's linear event scan is cheap, and the suggested id map would go stale inside `ingest()`.
- Host cost at 16-32 clients is not unmeasurable: `tests/stress/stress_harness` drives many clients; it is simply not in the default run.
- Redundant terrain and structure uniform pushes and the per-vertex camera position in `entity.vert` cost nothing measurable.

## 6. Deferred from the fix batches

- P19, optional part: one shared structure-candidate list for `blastCoverage`'s 9 lines. Storing region plan boxes on `GameMap` could go stale under the editor (now item 21).
- P6, bisection: ending `findGroundCrossing` early would move the kernel hash (item 6).
- P27, fewer boom samples or an exact swept-sphere boom: either would move the camera's resting position (item 9, plan B).
- P17/P34, DDA or region-aware pick: rays below the map's top still march; this needs an exact DDA and belongs with low-26-07-31-00 (item 9).
- P63, rest: two extra target-list copies while spectating with mouselook. Removing them needs signature changes to `ui::followedAgent` and `SpectatorCamera::step`.
- P65, render-side copies: under steady fire the ended list still changes almost every tick, so `publish` copies it. This needs an incremental ended list (low-26-09-27-00 (a)).
- P70, chunk buffers: `renderChunk` allocates its output and scratch per chunk. Fixing it changes the `renderChunk` API, `CaptureAudio` and the mixer tests.
- Review nit left open: `SnapshotBaselines::decode` takes a span of raw non-null pointers; it is documented with a `\pre` and left for a later API cleanup.
