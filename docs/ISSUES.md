# Known issues & smaller TODOs

Open, self-contained items — safe to hand to a cheap agent or pick off between
larger work. Closed items are not kept here (see git history). "Next big thing"
lives in [TARGET.md](TARGET.md)'s feature horizon, not here.

Organized by theme and, within each theme, by priority (real defects first,
nice-to-haves and backlog last) — not by the date an item was added.

## Correctness / robustness

- **Developer findings 2026-09-07, second round** — CLOSED 2026-09-08: phase 1 (protector tests as relations, π/4 cone + 3-shot burst, capsule shell, side-view aim from the mouse; format 21) and phase 2 (railgun beam, muzzle-seeded trails, persistent capped mines, 400 mm arm keyframes, chaingun barrels; format 23) both landed. Left open on purpose: a remote client watching a side-view player still sees the frozen slice yaw (`view_yaw` is written by main.cpp — write the mouse aim's angles into the input in side view if wanted), and the turret's round leaves along the lead solution while the barrel shows the current yaw (cosmetic). Was tracked in `docs/plans/PLAN-protector-arm-mines-findings.md` (phase 1 live with PLAN-arm-alternatives; phase 2 after): protector tests pinned turn-rate numbers (red on main after the developer's tuning), protector fires only when converged and idles after a kill (fire within π/4, 3-shot burst at the last hittable point), protector shield not the suit's capsule, mines expire and regenerate while placed (persist; cap = carry count with crossed-out pips; detonate on a loadout switch away from mines), arm segments too long (0.4 m each, exact keyframes), chaingun barrels too thin for their rounds, 3D side view aim still frozen.

- **Deployables playtest findings** — CLOSED 2026-09-07 (findings merge after `d99c4ee`): (a) mines trigger on teammates and on the placer; decision: mines belong to the placer's team and never trigger on friendlies (friend-or-foe like the turret); (b) the protector's rounds are invisible even on the host — must draw like a player's chaingun rounds (`stepProtector` spawns k_chaingun_round with a deployable owner; suspect the projectile draw/tracer path keys on an agent owner or a fire event that the turret never emits); (c) the protector's shield shell is a box — make it hug tower+dome; (d) add a maximum turn rate and turn acceleration to the turret so one player's volleys from one side are all tracked but a siege from several directions overwhelms it; (e) arm: root between the shoulder thrusters with a stand-off sphere at the root, idle first segment down / second up, windup first segment up-right then the second swings down and half-circles over the right shoulder to release at the top. Root causes: (b) `updateTrails` seeded a new trail with the post-step position only, so a round that dies on its spawn tick never had the two points `buildTracerStreak` needs — the first entry is now the round's `prev_position`; (e) the first root attempt was the 3D midpoint of the shoulder thrusters, inside the capsule (caught in the orchestrator's re-shoot) — the root is now that midpoint pushed onto the back surface plus the joint sphere. Wire format 19 (`aim_yaw_rate`). Leftovers: the active swing's lateral envelope is 2.05 × suit radius (geometry: `throwOrigin` is far from the new root) — developer to judge from `/tmp/unbound_sv/findings2/arm_back/600.png`; inline comment blocks in `armPose`, `updateTrails` and the shield-shell branch; `wrappedAngleDelta`/`stepYawTowardTarget` and the two `angle.hpp` rate conversions lack `\brief`.

- **Spawn still comes up with melee on current main** — CLOSED 2026-09-07 (findings merge): root cause was the tutorial director's own `resetAgent` spawns bypassing the `RespawnRequest` guard; `TutorialDirectorInterface::takeFreshEgoSlot()` now arms `ego_slot_override` after every director spawn. Every other `resetAgent` site was audited and already guarded. PLAYTEST 276 re-test.
- **Investigate shotgun tracer visibility in the 2D view** (developer 2026-09-09, moved out of PLAN-tutorial-key-setup): "boss still does not shoot his shotgun. The behavior changes (he throws the grenades), even takes out the shotgun, but never fires?" Facts: `k_boss_volley_slots = {4, 3, 2, 1}` fires the shotgun as the **last** of four shots, ≈ 4 s after the boss lands and after a 3 s jet climb each cycle; the shotgun row is 6 `k_chaingun_round` pellets at 833 m/s with a 900 ms cooldown — in the slice view a handful of near-invisible dots. The entry below proves the branch fires; suspect presentation (tracer draw in the 2D backend, `render`), not the boss script.
- **Tutorial boss never fires the shotgun at a player behind it** (developer 2026-09-07): NO CODE DEFECT FOUND — `bossLoadout()` carries the shotgun in the sidearm slot and a real-`stepWorld` test now proves the behind-target branch fires a six-pellet volley. Next suspects if it persists in play: arena line of sight / the boss's aim target vs. the player's actual position under the roof, or the sidearm's slot switch (15 ticks) never completing because the alternation flips back too early. PLAYTEST 281 re-test with the player clearly behind and level.
- **3D side view: the ego model does not follow the aim** — CLOSED 2026-09-07 (findings merge): the ego's parts/arm aimed from `look_heading_yaw`/`look_view_pitch`, which main.cpp freezes at the slice direction in the side view; now aimed from `PlayerState::view_yaw/view_pitch` like remotes. No viewer seam (the viewer has no `ViewMode::k_side`); PLAYTEST 294.

- **Agent-clock slaving is pinned** (closed 2026-09-03): `physics_world_test.cc`
  has `AgentTimestampIsSlavedToTheWorldTick` (stale past, from `addf492`) and
  `FutureAgentTimestampIsSlavedToTheWorldTick` (`70fa0f2`). Doxygen gap left:
  neither `PlayerState::timestamp` nor `stepWorld`'s header says the sim
  re-stamps every agent's timestamp to the world tick — only `world_step.cpp`
  does; add a sentence when `physics/loadout.hpp`'s sweep or the next physics
  touch happens.

- **The spawn countdown/preview races the view switch** — CLOSED 2026-09-05 (`2fb12bc`, PLAN-spawn-funnel): the client-side preview/countdown state is gone; the body exists in the sim from confirm on, held by `spawn_hold_remaining_ns`.
- **Spawn separation is mitigation, not a cure** — CLOSED 2026-09-05 (`2fb12bc`): spawn protection is the held, invulnerable body; enemy-aware selection was dropped in favour of same-side reservations (enemies cannot hurt a held body, and the held player looks around before the shell pops). Revisit only if a camper waiting at the shell proves a problem in a real match.
- **Simulated-ping local mode lacks the reliable event channel.**
  `runPhysicsThread` with `k_simulated_ping_ms > 0` doesn't carry `k_events`
  (`LoopbackLink` needs a `ReliableEventSender` on the in-process host side),
  so remote-projectile reconstruction + event-derived sounds are real-play
  only; that mode still samples remote projectiles from snapshots (the old
  round-density display artifact persists there, and only there).

## Physics / movement feel

- **Tutorial: stuck on melee at the fire phase, grenade bar shown** — CLOSED 2026-09-06 (`7dcaef6`): root cause was not the spawn fallback but the grant itself — `setAgentWeapons` wrote `current_slot`, and the client's next input still mirrored the old slot, which `stepWorld` read as an explicit switch back; `GameServer` now arms a one-tick slot-grant override that `tick()` spends (recorded in the replayed input, per agent, swept with dead agents). The arm/grenade row is hidden in the tutorial via `armVisibleForPhase`/`hide_arm_slot` (no phase grants a throwable). Pinned in tutorial_director_test, game_server_test, tutorial_course_test. PLAYTEST 262.
- **Tutorial leftovers** — CLOSED 2026-09-06 (tutorial pass 2): `valley_roof` and `shore_wall` are gone; the far shore is now a 50 m wall with a 4 m ledge the jet cannot reach from the valley floor (`tutorial_course_test` (c)).
- **Tutorial leftovers (pass 2 + findings pass)** — mostly CLOSED 2026-09-06 night (hygiene merge): the k_name line now waits for non-empty key names; `k_spawn_height_above_ground_mm` is exported from `session.hpp`; direct `//src/unbound/world` dep on `tutorial_course_test`; `TutorialDirector` no longer takes a map (REVERSED 2026-09-12 `b4bbcc3`: the parcours spawns resolve from the map surface, so the director takes the map pointer again, by plan); `m_pistol_hit_landed` counts only during `k_shielded`. Still open: (a) no `session_test` pins the BOSS_2D `PlayerTag`; (b) `zoneStartPhase`/`zoneEndPhase` compare `sectionSpawnXmm` doubles with `==` (exact literals, documented `\pre`); (c) the zone display lags the active phase after the gap until x 58 m (by spec; revisit if it confuses); (d) CLOSED (night hygiene merge).
- **Deployables leftovers** (reviewer 2026-09-05, `78f14a6`): all CLOSED — (a),(c),(d) `8e6a171`, (b) 3D draw order `94ffd43`. Placement path landed 2026-09-07 (PLAN-deployables).
- **Jet energy gate is boolean, so an empty tank still sustains thrust** — CLOSED 2026-09-05 (`89c9345`): drain remainder + 200 ms initiation rule, see STATUS. New: `//tests/stress:stress_test` `EnergyCyclesJetSkiJet` is FLAKY on main since (3/4 passes) — fixed at the test layer in `de77c0f` (milestones now: refilled = energy re-crossing the initiation threshold, second drain = back to 0; 40/40 under contention). Not a netcode bug: `GameServer` coasts on the last matched input by design, and a coasted `jet_held` legitimately re-burns 200 ms once the threshold is re-crossed — a human tapping jet at ~200 energy sees the same (expected).
- **Agent shield regen latent truncation** — CLOSED 2026-09-05 (`8e6a171`): gate-open time grows with `now` (byte-identical today; contract in `step()`'s Doxygen; pinned by tests, merged dbde9c7).
- **Jet blast knockback on others** (developer decision 2026-09-03, deferred
  by PLAN-jetpack-blast): the exhaust that now has a clearance cast
  (`world/jet_clearance`) could push other players/objects it hits. Needs its
  own plan (force, range, energy accounting, netcode).
- **Hover branch ignores forward input** — CLOSED 2026-09-06 (`7126c1c`): hover is now keyed on the effective `walk_direction` being zero (and no vertical key), so free-heading jet + W thrust-vectors while clamped jet + W (where W is not a direction) still hovers; pinned both ways in `jet_ground_effect_test`. PLAYTEST 263.
- **Jetpack ground-effect boost** (user 2026-09-03, feature, small). "Boost
  the force of the jetpack when there is ground in the direction of firing
  the thrusters. Start with quadratic gain: double strength at zero metres,
  zero gain at 3 m from ground." Sketch: in `step()`'s jet branch, cast along
  the thrust direction (−thrust vector) against terrain and structure faces
  (`nearestStructureSurface` / the heightfield query the attach indicator
  uses) up to `k_jet_ground_effect_range` = 3 m; `gain = 1 + (1 − d/range)²`
  for `d < range`, else 1; multiply the jet acceleration, not the energy
  cost. Pure, deterministic, fixed point; two constants with the developer's
  numbers as sources, "loose seed, hand-tuned by playtest". Needs a short
  plan (test contract: gain 2 at contact, 1 at ≥ 3 m, monotone between;
  terrain skiing byte-unchanged when not jetting).

- **Attach hum and "attachable" arrow show while standing on a walkable
  surface** — CLOSED 2026-09-04 (`2fd4882`): both gate on `physics/attach_grip.hpp` `attachGripLoaded` (the sim's grip-load test reduced to `normal.z < k_attach_grip_taper/k_gravity`, cross-linked from `physics_world.cpp`); a sub-vertical face still hums/shows, a walkable one does not. PLAYTEST §AG 179.
- **Fresh-grab refusal is too harsh at high speed with an almost aligned
  approach** (user 2026-09-02). "Refusal sometimes seems too harsh (with
  'almost' aligned but high speeds); this should be tuned to be more forgiving
  — angle dependent: below 45° it should often work, the tighter the fit, the
  less refusal, even at higher speeds." Today `judgeFreshGrab`
  (surface_contact.hpp) caps only the normal speed at
  `k_attach_grab_max_normal_speed` (12 m/s), independent of the tangential
  speed. Candidate: cap on the approach *angle* and normal speed jointly, e.g.
  allow up to the cap × f(angle) where a glancing approach (normal/tangential
  small) raises the allowed normal speed. Tune after the input mapper lands.
- **Skiing down ramps/structure faces feels slow** (user 2026-09-02). "Sliding
  down ramps feels a bit slow (almost no speed uptake, e.g. on the large NW
  rolling-hills ramp) — are there still some effects when skiing down on a
  surface more than on ground?" Investigate: compare `skiOmnidirectionalAccel`
  on terrain against the attached-ride path in `step()` for a sub-vertical
  structure face (the ride line / edge filter / `rotateVelocityOntoFace` may
  bleed tangential speed each tick even with the grip at zero load); also check
  whether the 60° `k_walk_support_cos` boundary (`normal.z = 0.5`, `>=` makes it
  walkable) puts the big ramps on the walking path instead of the ski path.
- **Attach retune follow-ups**: revisit `k_attach_grip_taper`,
  `k_attach_grip_cost_factor`, `k_attach_grip_drag_coeff` after the input
  mapper and the two items above; unconfirmed playtest steps for the grip are
  in PLAYTEST.md §P. Round 2 of the plan (taper, funding, position correction)
  was verified by the contract tests and the developer's playtest only — no
  reviewer pass on that diff.

- **Wall-ride steering — deferred edges.** The surface-relative attach ride
  (physics_world.cpp `step()`, gated on an attached steep structure face,
  unclamped only) is horizontal/vertical-face tuned. Open follow-ups: (a)
  `move_forward`/`move_back` now engage the ride line exactly like left/right
  do (any of W/A/S/D commits to `wall_line` and turns on the edge filter +
  carve; W/S alone sit at the unrotated roll-corrected baseline, A/D rotate
  ±45° from it) — but W/S still never *drive or climb* the body the way
  left/right's ±45° rotation does; only a genuine "reverse" affordance (if one
  is ever wanted) remains unimplemented, not the line-engage itself; (b) the
  45° line rotation (`k_wall_steer_cos`/`k_wall_steer_sin`) is a loose seed
  pending playtest.

- **Directional ski filter differs between terrain and an attached ride
  (deliberate).** Terrain skiing (`skiDirectionalAccel`, movement.cpp) filters
  only ski friction onto the held axis; an attached wall/pipe ride's edge
  (`filterOffLineAccel`, physics_world.cpp, Phase 3 of the former omni-ski
  plan) filters the *whole* tangential acceleration, gravity included. Decided
  rather than unified: applying the wider filter to terrain would change
  long-proven feel, a separate call from the attached-ride rework. Revisit at
  playtest if the inconsistency itself reads as a problem.

- **Adhesion budget is a one-tick measurement.** `requiredAttachPull`
  (physics_world.cpp) reads the face rotation between the tick's start and end
  normals, so a curve tight enough to turn substantially *within* one 10 ms tick
  is under-measured — the sweep's substep count, not one end-of-tick delta,
  would be the honest sampling. Only matters at very high speed on very tight
  geometry; revisit if a real map hits it. Related: a body the budget drops
  while still inside the fresh-attach band can re-grab and be dropped again for
  a few ticks while it separates (harmless flicker of `structure_supported`, no
  position effect) — give it a one-shot suppression if it ever shows.

- **Surface-following redundancy.** The attached ride has three things keeping a
  body on a face: the push-out (hard constraint), the gap-tracking spring
  (`k_attach_track_spring`), and the per-tick speed-preserving rotation
  (`rotateVelocityOntoFace`). On a face curving *into* the body the push-out
  fires every tick and does most of the work, so the rotation only really earns
  its keep on faces curving away. Measured: with the rotation the ride velocity
  stays within ~1% of the tangent plane, without it ~4%, with neither it ~23%.
  If the push-out's `resolveImpactVelocity` per-tick tax ever shows in playtest,
  the fix is to let a continuing ride skip the contact's *velocity* resolution
  (position push-out only) — tried and reverted here, it moved the measured
  energy audit by ~0.1% and was not worth the risk.

## Weapons / gunplay

- **Melee throws a grenade — CLOSED**: code half 2026-09-03 (`2f36e21`),
  visualization half 2026-09-04 (`d5ae478`: blade + fading trail). `stepArm`
  takes `release_locked` and never launches during a swing with `throw_held`
  false (pinned in `physics_world_test`). The "no visualization of the swing"
  half is the developer's weapon-models backlog (swing animation with trail).
- **Melee and grenade as equip *or* direct-use** (user 2026-09-03, design).
  "Both melee and grenade slots shall be usable as equipment slots (press that
  slot button, weapon is on hand, fire triggers attack) or direct-use (press
  button means attack without unequipping the current main) — differentiate
  via button." Today: slot 0 + fire swings; E swings directly; F throws
  directly; the arm is never equippable. Needs a plan: an equippable arm slot
  (`current_slot` may name the arm), direct-use keys E/F unchanged; the
  developer drafts the backlog note (which buttons, HUD reading).
- **Weapon HUD: melee and grenade look different from the guns** (user
  2026-09-03). Ask the developer for specifics once PLAN-hud-layout has
  landed; until then the arm row is a plain extra row.
- **Blast radii +50% — CLOSED 2026-09-03 (`2f36e21`)**: every explosion radius in
  `physics/projectile.hpp`'s entity classes and `projectile_properties.hpp`
  ×1.5 (disc ~4.5 m, mortar ~9 m). PLAYTEST §AB 148.
- **Damage balance pass — first cut CLOSED 2026-09-03 (`2f36e21`)**: bullets got
  `WeaponSpec::flat_hit_damage` (pistol ~16, chaingun S ~35 per hit), the
  thumper row landed, radii ×1.5. **Follow-up**: recompute the TTK table that
  used to live here from the new `weapon_table.hpp` numbers once PLAYTEST §AB
  147 says the feel is right; the old table (derived at `30c58bf`) was
  dropped with this closure.
- **Melee leftovers** (PLAN-melee-slot, merged 2026-09-03): (a) a joined
  client hears no sound for another player's swing — needs a `NetGameEvent`
  kind for `MeleeSwingEvent`, same bucket as the "Kill/death sounds"
  follow-up; (b) no HUD cooldown indicator for melee (PLAN-hud-layout is the
  place); (c) `session.cpp`'s melee `SoundEvent` passes
  `ProjectileKind::k_test_ball` as inert filler because `ProjectileKind` has
  no "none" — add one when the wire is next bumped.
- **Arm slot leftovers**: the HUD row and the above-eye throw origin landed
  2026-09-03 (STATUS "The arm slot"; PLAYTEST §S 104–105 confirm them). Still
  open: the lob mix (PLAYTEST §S step 97); flag/ball `ArmItem`s (post-v0; the FLAG half CLOSED 2026-09-13 `ba2ba9a`, PLAN-flag — `ArmItem::k_flag`; the ball stays open);
  the arm row's bar-fill fraction lives inline in `render/hud.cpp` (closed `2f36e21`: `drawGrenadeRow` + pure `grenadePipFills`)
  (`drawWeaponHud`) and has no unit test — extract it into a pure helper when
  the HUD is next touched (PLAN-hud-layout).

- **Weapons-balance follow-ups** (PLAN-weapons-balance, landed `2f36e21`,
  design in the plan's git history): (a) flag drop on death CLOSED 2026-09-13 `ba2ba9a` (PLAN-flag; the FLAG arm row shows one pip while carrying) / BALL as a HUD bar still open; (b) `emp` and `rubber` grenade payloads; (c) CLOSED 2026-09-07 — the protector turret and ground mine (PLAN-deployables); a sensor chassis is still open; (d) CLOSED 2026-09-07 `9a70d34` (PLAN-arm-alternatives: the arm as a weapon slot, `bind_weapon_slot_arm` selects it); (e) CLOSED 2026-09-07 (mines detonate on damage);
  (f) the browser panel re-reading loadouts live. (g) Sidearm weapons now fit
  every non-melee slot (one capacity ladder) — a medium may carry three
  pistols; if that is not wanted after PLAYTEST §AB 150 the ladder is one
  table in `physics/loadout.hpp` `weaponCategoryFitsInventoryCategory`.
  (h) The grenade refill timer starts once when the pouch first goes short,
  not per throw (header-documented; a rapid triple throw refills ~10 s after
  the first, not the last).

## Netcode polish (deferred, non-blocking)

- **Unified simulation buffer + future positioning** (design note, low
  priority, far backlog; former PLAN-prediction-buffer Phase 1.3, plan closed
  2026-09-02 without building it). Promote the client's separate
  `StateHistory` rollback + look-ahead into one sliding buffer
  `[now-n … now … now+m]` behind a generalized `state@T = latest keyframe +
  roll forward` engine, reused by live remote reconstruction
  (`RemoteProjectileReconstructor` is a slice of it), replay/preview scrolling
  (browser map preview), and a future sparse/scoped-ghost netcode. Fold in a
  speculative window `[now+1 … now+m]` forward-simulating held local input for
  effect scheduling and render priming. Binding rules: the server stays
  authoritative for damage and death; a speculative window never mutates
  authoritative state and positions are never sourced from it; `stepWorld`
  events are produced once per tick on authoritative paths, the idempotent
  `SoundDiffer` stays on predicted paths. History depth must cover max network
  delay (`StateHistory`'s 256 ticks is ample). Anticipated files:
  `client/game_client.*`, `sync/state_history.*`, `app/session.*`, a new
  buffer module, `serve/*`. Not scheduled; must not displace ship-v0 work.

- **A spectator's spawn request is answered by a Welcome that looks like
  success** (2026-08-09, with the duel spawn-on-promotion fix). `game_host.cpp`'s
  `k_spawn_request` handler sends `encodeWelcome(...)` unconditionally after the
  branch, so a request that `resetAgent` no-ops (the sender is still on
  `k_spectator_team`) is answered exactly like one that built a body — the
  client cannot tell "refused" from "accepted", only infer it from the absence
  of a body in the world the Welcome carries. No longer load-bearing now that a
  ladder promotion spawns the entrant server-side, so this is a wire-protocol
  tidiness gap rather than a stuck state: worth a typed refusal when the message
  set is next touched (see the netcode simplification item below).
- **A join refusal is console-only.** `k_join_refused` (server full) is printed
  by the client's net thread and ends the connect attempt; no UI surface tells
  the player, and the server browser cannot grey out a full server from it.
  Fold into the Play tab / a connect-failure screen when that UI is touched.
- **Per-client snapshot baselines are cached per joiner** (64 full snapshots
  each). Fine at prototype player counts; if a server ever holds
  `k_max_peers` clients, the cache is the first thing to bound or share.

- **UDP snapshot fragmentation/chunking.** `UdpChannel` assumes one message
  fits one datagram (≤64 KiB, realistically path MTU). A serialized snapshot
  that outgrows this is silently undeliverable — add chunking/fragmentation
  (or bound snapshot size) when worlds grow.
- **Sub-tick fire offsets** for hit-registration: carry a sub-tick time offset
  inside the fire input. Needs a wire-layout change; do when hit-reg matters
  competitively. (Also closes the residue where several click cycles inside one
  tick collapse to one.)
- **Steer the client lead by the server's late-input counter** in addition to
  measured RTT.
- **Spectator camera is 3D-backend only.** Follow-cam + free-fly are landed
  (STATUS.md "Teams in the sim"), but on the **2D backend** there is neither a
  fly nor a follow camera, so a spectator there gets the side camera parked at
  the last live ego position — pick a team to play, or run the 3D backend to
  spectate. The duel spectator strip (queue place + who is up next) is landed;
  the spectating CSV's "hotkeys for players/places/flags + mini stats" tool bar
  is still unbuilt.
- **A dead firer's splash ignores friendly fire** — CLOSED 2026-09-06 (`f99dfd9`): `ProjectileState::owner_team` is stamped at spawn (wire format 16) and `applyExplosionForce` takes `source_team`; pinned with a pruned-firer test. Doxygen gap: `spawnFiredProjectile`/`stepWorld` don't state the stamping at function level.
- **Duel client half — what it deliberately does NOT do yet.** The client half
  is landed (STATUS.md "Duel: the client half"); these edges were left out.
  (a) **A promotion replays your last pick** (2026-08-09: through `selectSpawn`,
  so a team's zones bound it — the old "lands at the map origin" is gone). An
  entrant with NO pick on record is deliberately left bodiless rather than
  spawned somewhere it never chose, so a duelist must still pick a spawn once
  during warmup to enter the round; making the funnel itself guarantee that pick
  is the join-funnel redesign's job. (b) **The banner is
  one line of text, centre screen** — no animation, no per-kind sound. (c) The
  spectator strip shows queue place + who is up next only; the spectating
  CSV's "hotkeys for players/places/flags + mini stats" bar is still unbuilt
  (see the spectator-camera item above).
- **The chat overlay's fade compares two different clocks.** — CLOSED 2026-09-04 (`091e211`): chat lines age against `frame_start`'s epoch like the hit marker; 12 s hold + 3 s fade unchanged. PLAYTEST §AF 176.
- **Chat has no mute**, and a joiner that Hellos before it has an id receives
  the all-scope backlog only (its team is unknown at that moment). (The old
  "host-ego + one joiner only" caveat here is **stale**: `GameHost` keeps a
  `Joiner` record per peer and fans every served message out over
  `m_joiners`, chat included, so team chat generalizes as written.)
- **Chat rate limit — escalating cooldown** (user, 2026-08-03, low priority).
  Sender-side, doubling on repeat: after a line is sent the sender is silent for
  a cooldown `C` (starting at **1 s**); once `C` expires a window of the same
  length `C` opens — send again inside that window and `C` **doubles** (2 s
  silence, then a 2 s window, and so on); let the window pass without sending
  and `C` **resets to 1 s**. So ordinary conversation never trips it and a
  spammer backs off geometrically.
  Note when building it: a sender-side-only limit is bypassable by a modified
  client, so the same rule belongs on the **server** as the authority (the
  client copy is then just the UI affordance that greys the input and shows the
  remaining cooldown). Put the cooldown state machine in a pure, unit-testable
  function — it is all timing logic and trivially testable without a session.
- **`GameServer` retains an unread `StateHistory`** (`history()`): recorded
  every tick, never consumed — no lag-compensated hit-rewind exists yet.
  Build that consumer or stop retaining the history.
- **Netcode simplification pass — FAR BACK IN THE BACKLOG, functionality
  first** (user 2026-08-08). The message set, its ordering guarantees and the
  reliability layers have grown one feature at a time and want a review for
  simplification: `net/messages.hpp`'s message zoo, what is broadcast vs sent
  per joiner vs cadence-rebroadcast for self-healing, and above all the **two
  parallel reliable mechanisms** (`net/reliable_events` and
  `net/reliable_stream`) whose seq/ack/dedup semantics already match — the
  merge is described in the asymmetric-reset item above. Explicitly NOT
  scheduled: nothing here is a defect, and it must not displace ship-v0 work.

## Game modes (the plan is landed; these are its leftovers)

- **Slice-wars leftovers** (art critic + tester + reviewer 2026-09-13, PLAN-slice-wars `475eccc`, pictures `/tmp/unbound_sv/slice_wars3/`): (a) the duel sight line across the valley (spawn to spawn, 80 m) is a featureless olive plane with a straight horizon — nothing to range-find by; a landmark in view from the middle slice or contour lines that survive the grazing angle; (b) at 1280×768 the centred "CHOOSE YOUR TEAM" prompt covers the east spawn circle of slice 1 (`slice_wars2/ms_768/100.png`) — same prompt-placement item as "Minimap-again leftovers" (c); (c) the map screen draws no objective markers, so neither hill reads as a base (pre-existing; first map whose mode is "the stand on the hill"); (d) the in-play minimap letterboxes the 2:5 map into a square — two thirds black bars; (e) the layer's authored grid (alpha 0.25 over a 0.5 olive fill) is the darkest, lowest-contrast surface in the set and the grid is the only depth cue; (f) the world ends in straight silhouettes 60 m from every spawn (no `play_bounds`); (g) `k_zone_closed` (255) is a literal in `net/messages.cpp` because `net:messages` has no `world` dep — a leaf home for the constant; (h) the plan's test-contract line `teamScores()[1] == 1` at the capture is 2 on a 3-zone map (an earlier elimination already banked a round) — the tester asserted the Design section's value; (i) the slice-wars test fixture is duplicated in three test files (the tester may not write `testing/map_fixtures.hpp`); (j) the third-person chase camera collapses to ~1 m against an upslope behind the agent (`slice_wars2/hill_nw/14200.png`) — pre-existing. Plan's Out list: team slice wars, bots in the ladder, uneven-team enforcement, time limit/overtime, an indestructible turret, a per-slice HUD ribbon, minimap slice footprints.

- **Nothing enforces even teams.** The join funnel lets any number of players
  pick any team, so a tdm can run 5v1. Irrelevant for `roam` (teamless) and
  `duel` (the ladder seats exactly two), which is why it never blocked the
  plan — but it needs an answer before tdm/ctf are played seriously. Options
  range from a soft "teams are uneven" nag to refusing a join that worsens the
  balance; a refusal has to be server-authoritative like every other team rule.
- **The modes past `roam`/`duel` are declared but unimplemented** —
  `shootout`, `arena`, `tdm`, `control`, `ctf`, `roughball` all have presets in
  `world/game_mode.hpp` and no logic of their own. By construction each is a
  scoring rule plus map-side objects, not a rework: `tdm` is already playable
  today (2 teams + kills scoring, both existing), and `ctf` needs the
  `objective` list (baked and validated, currently empty on every map) plus
  flag carry/capture rules.

## Stats / scoreboard (mostly done)

- **Team top speed must aggregate as MAX, not sum** — CLOSED 2026-09-04 (`091e211`): `ui/scoreboard_layout.hpp` `ScoreboardAggregate`/`ScoreboardColumn`/`k_scoreboard_columns` drive the totals pass; `top_speed_mm_s` is the block's max, pinned in `scoreboard_layout_test`. PLAYTEST §AF 177.
- **Per-mode scoreboard columns and total score** (user, playtest 2026-08-09; PARTLY CLOSED `77cd644` PLAN-ctf-hud: `captures`/`returns` columns exist unconditionally with sums; the mode-dependent column *set* and the weighted total stay open;
  backlog, post-v0). The column set and the total are mode-dependent (`ctf`:
  flags grabbed / returned / captured; each mode weights its counters
  differently, possibly per role). Findings from building the layout:
  `ScoreRow` (`render_api/view_state.hpp`) is a fixed six-field struct, so
  per-mode counters need a wire/shape change; the default is server-side
  authoritative score like `m_stats`. Blocked on a backlog draft from the
  developer answering: column set per mode; how the total is computed (weights
  vs. structure); wire shape. Plan it together with the first mode that needs
  it (`ctf`).
- **Auto-join leftovers** (PLAN-auto-join-team, merged 2026-09-02): the
  watching prompt still promises only "F1-F4 whenever you want" although F5
  auto-joins there too (`app/join_prompt.hpp`, `k_watching`); `publishWorld`
  (`app/session.hpp`) carries a defaulted trailing `server_team` for the one
  pre-connect call site — make it explicit when that function is next touched.
  Note: `MatchStateData::team_scores` is now `k_max_teams + 1` slots (index 0
  is the FFA bucket), so the match-state datagram grew by one `int64`.

- **Server-browser stats summary** — the last unbuilt piece: fold a
  top-players / summary line into `k_server_info` so the Play tab shows more
  than the player count. (Accumulation, `k_stats` broadcast, and the Tab
  scoreboard overlay are done.)
- **`GameServer::m_stats` (and now `m_uid_archive`) are never pruned** — kept
  for all agent ids ever seen, plus one archived row per uid-bearing player
  that has disconnected (see "Stable per-player id from config" in STATUS.md).
  The uid archive changed *what* grows unboundedly (a reconnect with the same
  uid now reuses one continuously-updated row instead of minting a new one
  every time), not *whether* it does: a long-lived dedicated server with many
  distinct players (or many players who never got a stable uid) still
  accumulates entries forever. Bound both maps if that matters.
- Bots appear on the scoreboard (they have ids and take/deal damage); filter
  them out if that's unwanted.
- **Dead bots show as "agent N" on the scoreboard.** — CLOSED 2026-09-04 (`091e211`): `main.cpp` keeps a `bot_suit_memory` (agent id → suit, never erased; ids are never recycled) so a pruned bot's row still reads `bot_<suit>`. PLAYTEST §AF 178.
- **Attach hum still does not sound continuous, and its pitch input is a
  heuristic** (user 2026-07-31, high). Two coupled defects:
  (a) the loop audibly breaks up instead of holding a steady low hum for as
  long as the ride lasts — the replace-set/`LoopVoice` attack-release path
  (`audio/sound.cpp`, `sound_player.cpp`) still lets a ride drop out, so the
  `structure_supported` latch flickering or a frame-rate hiccup is audible;
  (b) the hum's pitch input, `LoopSource::carve_work`, is **derived app-side
  from consecutive velocities** (`app/session.cpp` `carveWork` — speed
  dissipation + turn rate over a reference constant). That is a guess at what
  the sim already knows, and it is computed from *interpolated* remote state,
  so the same ride sounds different on every machine.
  Fix: have the physics publish the real metric — **energy dissipation rate at
  the attachment** (friction/edge-hold/impact work per tick, in the sim's own
  units) — as a `PlayerState` field, so every client derives the identical hum
  for every agent from authoritative state, and delete `carveWork`. Note it is
  a *rate*, so it belongs on the state the snapshot carries (like `jetting` /
  `structure_supported`), not in the event stream.

- **Occlusion / reflections deferred** — spatialization today is distance +
  pan only (`spatialize`). One listener→source ray muffle (gain cut + one-pole
  low-pass) against structures/terrain, then optional reflections, is the next
  step; not started (cost-gated, stop-if-hard).
- **Kill/death sounds** not wired yet — sound them from the sim event stream
  (`WorldStepEvents.deaths`, which has attribution) rather than world-diffing;
  for networked clients this needs a death kind on the reliable event channel
  (`NetGameEvent` has none today).
- **Look-ahead lead is authoritative-paths only** — the ~3-tick explosion
  sound lead (`lookAheadExplosions`) runs where `events()` exists (local,
  host); the networked client plays a remote sound when its event arrives
  (~RTT). Deterministic terrain-impact despawns could be led a few ticks
  client-side by forward-simulating the reconstructed trajectory; agent-hit
  despawns inherently arrive at RTT.
- Sounds are **synthesized tones**, not samples; swap for asset-based audio
  when sound design starts.

## Config & front end

- **Config/front-end mini findings** (developer 2026-09-07): (a) `fov_min_deg`/`fov_deg`/`fov_max_deg` hard limits are 20..120 (`config/game_config_fields.cpp` L184–186) — widen to 10..180, and the out-of-range report must name the hard limits, not only say the value was wrong (applies to every `IntField`/`FloatField` range message). (b) Input web editor: some true/false flags render as free text — they are booleans and belong in a dropdown (`serve/config_server.cpp` field kinds). (c) Loadout web editor: hide the weapon slots the selected armour does not have (light: no medium/large). (d) Rename the slots from s/m/l to slot 1/2/3 and make placement a free choice under the capacity rule (at most one medium on a medium suit, wherever it sits); the weapon dropdowns should enforce it live — a medium in slot 1 leaves slots 2/3 offering only small; likewise the arm item: chassis/payload dropdowns only when it is a grenade. Note: (d) touches `physics/loadout.hpp`'s slot model (`InventorySlot` category per slot) and waits until PLAN-arm-alternatives (which adds the arm as a sixth slot) has merged; (a)–(c) are independent and can go now. Backlog candidate for a plan of its own once (d) is in scope.

- **K on the map screen does not respawn at the last selected spawn** — CLOSED 2026-09-04 (`091e211`): K while dead at the spawn-pick stage with a remembered spawn and no countdown re-issues the spawn request (`app/main.cpp` `bind_respawn`); alive or mid-countdown unchanged. PLAYTEST §AF 175.
- **Simplify spawn selection** — CLOSED 2026-09-05 (`2fb12bc`): click places, drag sets the heading, release confirms; free look inside the shell. PLAYTEST §AT.
- **Key mapper leftovers** (PLAN-keymapping, merged 2026-09-02). (a) The
  mapper sets `thrust_z` from up/down alone; the plan's test contract had
  said "only with jet held". Harmless — `step()` reads `thrust_z` only while
  `jet_held` — but `physics/state.hpp`'s field comment ("vertical thrust
  component while jetting") should say the sim gates it, not the mapper.
  (b) Two contract items have no test because the headers do not pin them:
  `k_up_jump_jet` with `has_body == false` → nothing (keymap.hpp's `\detail`
  says "otherwise a jet-up"), and "a version-5 blob is rejected"
  (serialization.hpp exposes no version). Decide the first in the header, add
  a test for the second when the version constant becomes public. (c)
  `nearestFacingNormal` / `physicsCapsuleForSuit` sit in `app/main.cpp` with
  `//` comments; move them next to `egoContextFrom` when `app:ego_context`
  may depend on `physics:sim`, and give them `///`. (d) Personal
  `*.input.cfg` files that bound `bind_jump`/`bind_ski` now bind
  elemental-only actions — rebind to `bind_up_jump`/`bind_ski_down`.

The config overhaul is **complete** — single source of truth (schema descriptor
+ generated `/schema`), schema-driven browser panel, per-domain named configs,
and the schema-driven in-game ImGui menu all landed (see STATUS.md "Config as
data" / "Per-domain named configs" / "In-game config menu"). Only the smaller
follow-ups below remain.

**Config fields not yet enforced / to fold in.**

- **A live edit to `respawn_delay_s` desyncs a listen-host from its joiners**
  (2026-08-08, with the move of that field to the `server` domain). `GameHost::
  setRespawnDelay` is called once at host-thread start and the value is
  announced from `m_respawn_delay_s`, but `fieldAppliesLive` marks the field
  live, so an in-game menu edit changes the HOST's own countdown immediately
  (app/main.cpp reads `config.respawn_delay_s` per confirm) while joiners keep
  the announced one — the same "one player respawns faster than another" the
  domain move existed to remove, narrowed to "after a live edit". Related: the
  menu annotates the field "(live)" even on a joined CLIENT, where an edit does
  nothing at all (the announced value always wins). Three honest ways out, pick
  one: re-announce on change (needs a live channel to the host thread, like
  `constraint_buffer`), drop it from `fieldAppliesLive` so the whole `server`
  domain reads "restart to apply", or make the annotation context-aware. Not
  urgent — nobody retunes respawn delay mid-match — but it is a real divergence
  and should not be rediscovered from scratch.
- **Session tuning constants** (`k_simulated_ping_ms`, `k_snapshot_hz`, interp
  delay, correction-smoother knobs) live at the top of `app/session.cpp`; fold
  into `GameConfig` as they become player-facing.
- **Dash double-tap window is hardcoded** (`k_dash_double_tap_window`,
  input/input_sampler.hpp) — should become a user-adjustable GameConfig
  setting like the bindings.
- **Housekeep-config-files follow-ups** (2026-09-03, `0bcea13`): (a) numbered
  slot keys follow inventory order (sidearm, small, medium, large, empties
  skipped); a per-loadout ordering decided in the `loadouts` domain is a
  follow-up. (b) CLOSED 2026-09-07 `9a70d34` — `bind_weapon_slot_arm` selects the arm slot when the arm is a weapon slot (no-op with the utility arm or the grapple). (c) Two
  wheel notches in one frame count as one press per direction (documented).
  (d) Personal `<name>.input.cfg` files still carrying `bind_weapon_1..5` get
  the unknown-key warning, no back-compat reader (GUIDELINES).
- **Not every key is configurable** (user 2026-08-03, low priority backlog).
  Movement/view/weapon/menu keys are rebindable `Binding` fields, but the
  scoreboard (Tab), suit pick (1/2/3), team pick (F1-F4/F5/F8), spawn confirm
  (Enter), fly camera (F5), debug overlay (F3) and the spectator camera keys
  are raw scancodes compared in `app/main.cpp` — invisible to the browser panel
  and the in-game menu. Goal: **all** keys configurable through the one
  descriptor-table path. [KEYS.md](KEYS.md) tracks the current assignments and
  must be updated with any binding change. Note the F5/F3 gate described there:
  those keys mean different things on the map screen and in play, so folding
  them into bindings has to preserve the `app_mode` gating or they double-fire.

**Front-end placeholders.**

- **Loadouts tab** in the browser panel is still a placeholder (documented in
  the page); the HUD tab landed 2026-09-03 (PLAN-hud-layout).
- **Crosshair legibility** (art critic 2026-09-12 on `/tmp/unbound_sv/crosshair/`, pre-existing in `drawLineElement`, now player-facing because crosshairs are authored by eye): (a) white at alpha 220 with no dark outline vanishes into the yellow out-of-bounds grid (`default_hud_railgun/300.png`: the vertical arms are only findable numerically) — a 1 px dark halo or an `outline=` token; (b) no thickness rasterises crisply: 1.5 px is one solid row plus a 25 % fringe on one side (centre of mass ¼ px down-right of the aim point), 2 px is 0.5/1.0/0.5 over three rows — snap line ends to pixel centres for integer thickness; (c) in third person the centred crosshair lands on the own suit's visor and reads as eyes (`critic_third_disc/300.png`); (d) the `fps` counter over a grid line is barely readable (same cause as (a)); (e) the weapon model runs under the keymap widget in first person (`critic_chaingun/300.png`). Browser panel follow-ups from the plan's Out list: in-game ImGui crosshair editing, an in-game error line for crosshair parse errors.
- **HUD layout follow-ups** (postponed by PLAN-hud-layout, 2026-09-03; weapons backdrop and corner re-lay done by PLAN-hud-polish `00aca87`, whose remaining nit is: no `m/s`/`mph` shot evidenced (pixel pins relational since `aae157f`) — `speedInUnit` and the speed captions fixed `a2260f6`): font
  type per element; minimap (landed `5ff0f5b`); artificial horizon; inheritance indicator;
  curved bars; per-weapon crosshairs (CLOSED 2026-09-12 `a527e72`, PLAN-hud-crosshair-file); crosshair import from file; in-game
  drag (today only the browser preview drags); preview resize handles
  rewriting `size=` (PLAN-hud-editor follow-up, `1bf5071`); unique-name
  validation across lines (names are labels today); the preview strokes a
  `circle` even at `border=0` (1 px, cosmetic); scaling an element's contents
  beyond font size; nameplates / spawn markers / attach indicator / hit
  marker / scoreboard / match banner / join prompt / spawn dialogs are not
  layout elements (world-anchored or modal) and keep their old code paths.
  Small: `HudColor`'s defaulted `operator==` (render/hud_layout.hpp) lost the
  `[[nodiscard]]` the old free operators had (reviewer nit).
- **Shield-regen gate logic lives in three render files** — CLOSED 2026-09-04 (`273831a`): one `render:shield_regen` leaf, `shieldRegenerating(PlayerState const&)`, used by `hud.cpp`, `renderer.cpp`, `suit_render.cpp`; pinned in `shield_regen_test` (inclusive delay boundary). Placed as its own leaf on `physics:types` rather than in `suit_render` to avoid a new `hud`/`backend_2d` → `suit_render` edge; the reviewer notes it does mp-units arithmetic inside `render/` — a pre-existing pattern the leaf now contains.
- **No first-launch setup flow — planned pre-ship work.** Today a fresh
  checkout just seeds `default.*.cfg` from schema defaults and plays with
  whatever's there (see `ensureConfigDir`). Before shipping, a first run with
  no configuration should instead prompt the player for their name,
  preferences, etc. *before* the engine launches, minting `player_uid` there
  — which is why the checked-in `default.player.cfg` carries no `player_uid`
  of its own (identity is minted once, at first-launch setup, not shipped in
  the default config). Not started.

- **`configs/default.loadouts.cfg` keeps turning up modified on main after
  playtests** (twice on 2026-09-03: loadout 2 → thumper/grenade_launcher_s,
  later loadout 1 → shotgun/chaingun_s; both times the developer called it a
  local-testing artefact). Most likely the loadout screen / config save
  writing back to the *active* name, which is `default` on a fresh checkout
  (STATUS "Per-domain named configs": save-as defaults to the selected
  config's name). Either the first in-game save should mint a personal name,
  or `default.*.cfg` should be read-only from the game's side. The second
  edit is parked in `git stash` ("developer local edit: default.loadouts.cfg
  loadout_1 ...") for the developer to drop or replay.

## Refactor / architecture

- **`scripts/check_structural_deps.sh` is red on `main` since `749e9a2`** (found 2026-09-09 by the Windows-port coder, tester and reviewer independently): `//src/unbound/render:visuals_test` transitively reaches `//src/unbound/physics:sim`, which the `rdeps(..., physics:sim) outside physics/ has no audio/render/ui member` assertion forbids. The package-graph half of `dependency-graph.sh --check` is clean (249 edges). Either the test's dependency on `physics:sim` is dropped (pointer: `src/unbound/render/BUILD.bazel`, the `visuals_test` deps introduced by findings pass 2's beam/trail work) or the assertion is relaxed for `_test` targets. Until fixed, every merge gate that runs the script reports red for an unrelated reason.
- **`app/tutorial_channels.hpp` `TutorialDirectorInterface` is a second
  virtual-interface exception** (reviewer 2026-09-05): it breaks the
  `app:session` ⇄ `app:tutorial` target cycle (the director needs
  `makeSpawnState`). Accepted with its documented justification; the
  non-virtual alternative is extracting `makeSpawnState` into its own
  target — do that if a third exception ever appears.
- **The overview (minimap) model should be its own package** — CLOSED 2026-09-05 (`52110bf`): `src/unbound/overview/` (`//src/unbound/overview`), consumers repointed, rules updated; behaviour byte-identical.
- **Housekeep re-cut leftovers** (PLAN-housekeep-architecture, 2026-09-03):
  (a) `render/camera3d.hpp` bundles the untyped `Vec3`/`Vec4` math types with
  the camera code, so `ui:projectile_tracer` (and hence `ui`) depends on
  `render:camera3d` and `render:backend_3d` depends on `ui` — split
  `Vec3`/`Vec4` and their operators into a `render:api`-level leaf
  (`render/vec3.hpp`), then `ui` depends on `render:api` only and both edges
  fall out of `scripts/dependency_rules.txt`. (b) Every file that came from
  `render3d/` keeps the `unbound::render3d` namespace — rename to
  `unbound::render` repo-wide (`grep -rn 'render3d::' src/unbound`), one
  mechanical plan. (c) `docs/graphs/*.svg` were rendered by
  `depgraph.py`'s fallback writer because this box has no `dot`; install
  graphviz and rerun `scripts/dependency-graph.sh --out docs/graphs` for
  legible graphs.

- **Tuning-constant rebuild fanout — FIXED at the header level.** The feel knobs
  in `physics/constants.hpp` were pulled by `state.hpp` (the most-included
  header), so retuning rebuilt nearly the whole tree. Split: the fundamental,
  interface-facing quantities (tick, gravity, shield pool) now live in
  `physics/sim_constants.hpp`, which the DATA/interface headers (`state.hpp`,
  render/net/sync/app) include; `constants.hpp` re-exports it and holds only the
  tuning knobs, included from `.cpp` (and `physics_world.hpp`'s two
  `resolveImpact*` default args) alone. Measured: a `constants.hpp` edit rebuilds
  ~16 actions vs ~46 for a `sim_constants.hpp` edit. GUI affordance thresholds
  are no longer read as raw constants either — `isWalkableFace` /
  `isFreshGrabbableFace` (`surface_contact.hpp`) are the public API the HUD calls.
- **`//src/unbound/physics` back-compat alias** — CLOSED 2026-09-04: the alias no longer exists and nothing names the bare target (checked by a coder 2026-09-04).
- **`physics_world.hpp` still includes `constants.hpp`** — CLOSED 2026-09-04: already split into 2-/3-arg overloads with the default sourced in `physics_world.cpp`; the header excludes `constants.hpp` and says so (checked 2026-09-04).
- **`spawn_select`'s ring search banks distance off the slice a CLAMPED session throws away** — CLOSED 2026-09-06 (`2bc2de1`): `selectSpawn` takes the session's clamp plane (`std::optional<Slice>`) and, when clamped, relocates only along the slice; `GameHost` passes its constraint and `spawnBots`/`makeWorld` take a `MovementConstraint`. The test the entry named had already gone with PLAN-spawn-funnel; new pins in spawn_select_test and session_test.
## 3D render path (deferred, non-blocking)

- **Runtime `2d ↔ 3d` backend switching — implemented, then PARKED with a
  narrowed design** (user 2026-07-19): the swap works (X cycles side-3D ↔
  side-2D; hosts re-clamp their session on X), but the intended availability
  is narrower — only in SOLO play, or when the SERVER was started in 2D/
  clamped mode (forcing every client onto that slice; clients may still
  *render* 3D there). Do not invest further until picked back up; when
  resumed, add that gating (the current host-side X-re-clamps-the-session
  behavior is superseded by it).
- **Terrain LOD + chunk culling** (clipmaps/CDLOD) — needed when maps outgrow
  brute-force drawing: `TerrainRenderer::render()` currently draws every
  chunk unconditionally each frame. `TerrainChunk` already carries per-chunk
  horizontal bounds exactly for frustum/distance culling — wire that first;
  LOD when maps grow further.
- **Lighting beyond one directional light** (shadows, materials) — if it ever
  exceeds a couple weeks of work, evaluate swapping the backend for Filament
  behind the same render3d interface instead of hand-rolling.
- **Asset meshes / skeletal animation** — capsules suffice until then.

## Rendering & visual effects (backlog, user-requested)

- **Grapple leftovers** (art critic + reviewer 2026-09-13, PLAN-grapple-physics `461f37d`, pictures `/tmp/unbound_sv/grapple2/`, `/grapple3/`): (a) the cast lands ~8–11° below the crosshair at every range (11.1° at 4 m, 8.4° at 25 m — angular, not hand parallax; `first_far/1000.png`): at 25 m the hook hits ~3.7 m under the aimed box; pre-existing cast geometry, now the tool's main usability flaw; (b) once the pull ends at contact the whole cord is 2–3 px inside the arm cluster (`tether_swing2/2000+`) — you cannot see you are still hooked; a hook head / taut-slack look (plan's Out list); (c) the swing, the hard stop and the cut have no viewer picture (the cut is in `grapple3/arm_d_grapple_line/2050.png` — gone — but the tension frames are static); the `tether_up` scene's jet action produced no motion while the same case passes in `grapple_step_test` — a viewer scripting quirk to check; (d) cord colour (≈ 200,40,165) is hard-coded and in neither faction palette; (e) from the near side the cord appears to leave the torso, not the arm (`grapple/cord_side/3000.png`); plan's Out list: reel in/out, damage-cut/tension-snap, hooking a home flag, hook-grabbing a flag, flag drag in flight, terrain/region walls as targets, a scripted swing scene. Also the closing half of "Arm-alternatives leftovers" (d) (the 1–2 px hairline at 12 m) — the width clamp keeps ≥ 2 px at 30 m in 1080p.
- **Arm-alternatives leftovers** (art critic 2026-09-07, `/tmp/unbound_sv/arm-alt3/`): (a) CLOSED 2026-09-08 (findings phase 2: the beam from the muzzle along the fired velocity, verified on `rolling_hills`). New from that pass: (a2) the ego's own beam starts 0.3 m from the first-person camera and fills the right-centre quadrant as a cone for 1.5 s — start the ego's beam a metre or two out, or clip it near the camera; (a3) a shot fired dead away from the chase camera is edge-on and invisible — a hitscan tracer wants a minimum screen width or a small lateral muzzle offset; (a4) the scene viewer's `aimTargetFor` synthesises the aim target at foot height 10 m out, ~9° below the crosshair — scenes cannot show a beam ending on the crosshair. (b) The railgun body is the same cyan as the team plate, the visor/hand emissive and the slug's effect colour; at nameplate height it reads as UI and would not survive a colour override. (c) The arm row draws the ammo pips and the 1.5 s reload sweep in two tints of the same orange — two quantities, one colour. (d) The grapple cord is a 1–2 px hairline at 12 m. (e) `arm_e_railgun_back_idle` cannot prove the holstered railgun sits on the back stack (index 5) rather than a side mount — the back camera shows the same face as third person.

- **Deployables leftovers** (art critic 2026-09-07, `/tmp/unbound_sv/deploy2/`): (a) the protector's barrel reads as a nub/door handle at eye level (foreshortened at the scripted aim); a broadside read needs more length past the dome or muzzle articulation. (b) Deployables carry no team/faction colour — `deployableColor` is a grey→red hit-point ramp, so an enemy turret is the same blue-grey as a friendly suit at range and a damaged FRIENDLY turret turns red (the "red = enemy" override colour). (c) CLOSED 2026-09-07 — the protector's shell is a cylinder+sphere hugging tower and dome. (d) The one-pip arm row has the shape of a weapon ammo bar; mid-refill a half bar may read as "half a protector". (e) The checked-in `deployables.sh` scene puts the barrel behind the agent's held weapon — the side camera is the shot that shows it. (f) The chase camera clamps at 20 m so no viewer shot shows a deployable at 40 m+; playtest. (g) Mine: armed vs unarmed is invisible and it is exactly the colour of an in-flight grenade. (h) `loadout_stats.hpp`'s `\detail` still says `grenade_count is grenadeCountForSuit(suit)` and ignores `arm_item` (tester).

- **Bounds grid leftovers** (art critic 2026-09-07, `/tmp/unbound_sv/oob*/`): (a) third person at the edge — the camera sits in the boundary plane 5 m behind the suit, so wall fragments between camera and suit paint yellow over the player's own body; the 1.5 m camera-clear fade does not reach them; fix by comparing each fragment's camera distance against the focus's camera distance (fade what is nearer than the ego) in `bounds_grid.frag`. (b) The grid draws over the player's translucent effects (thruster plume, and by construction explosions/shield shells) because the bounds pass runs after entities with depth test only — order or blend fix in `renderer3d_impl.cpp`. (c) The last metre flush against the plane in first person is a few stray lines with no cell structure (edge-on view); the void does the reading. (d) Nothing marks a corner: the perpendicular face is edge-on, so a corner reads as "fence left, open void right". (e) From a steep camera the vertical face projects over the terrain and a bright line appears metres inside the real edge (honest perspective; taste). (f) Default yellow is a deep-faction primary and matches the suit's hip panel hue; per-map authorable. (g) `k_min_line_width_mm` in the shader carries a `k_` prefix without a source comment.

- **Overview/minimap min-max normalisation crushes bimodal terrain** (coder 2026-09-06): on `tutorial` ~45 % of the 48×48 samples sit at −44..−39 m and the rest at +9..+23 m, so the first half of the course is near-white and the valley near-black in the minimap and the map-select preview. A percentile clip does not help; a rank/equalised mapping does but breaks `overview_terrain_test`'s min→0/max→255 contract across three consumers — needs its own plan (contour/legend redesign of `world/overview_terrain`). Backlog candidate for the developer.
- **The valley renders near-black** (art critic 2026-09-06, `/tmp/unbound_sv/tutorial-findings2/valley_side/8000.png`): floor, pylon face and off-map void are within a few levels of each other, separable only by wireframe lines; a player who falls in sees an unlit box. Ambient/fill lighting in `render/renderer3d_impl.cpp`.

- **Tutorial map reads flat head-on** (art critic 2026-09-06, worktree-tutorial-pass2 shots `/tmp/unbound_sv/tutorial-pass2/`): from the ramp top and from the valley floor the cliff lip, the ledge, the 50 m wall and the tunnel mouth are one grey-beige field with no value separation between terrain and structure or structure and structure; the 52 m wall carries no scale cue beyond the faint 2 m grid; under the corridor/arena roof the world is two near-black tones. Geometry is right (verified in the heightmap); this is shading/material work in the 3D backend (`render/renderer3d_impl.cpp`, terrain vs structure tint, wall banding, interior ambient).
- **Minimap-again leftovers** (art critic + reviewer + tester 2026-09-13, PLAN-minimap-again `a0c677c`, pictures `/tmp/unbound_sv/minimap3/`): (a) minimap structure footprints take the map's `StructureStyle` fill, so their figure/ground depends on map authoring (dc: 3 px grey squares barely off the terrain; rolling_hills: saturated magenta lines under the viewer) — wanted: a fixed subdued contrast under the agents on every map; (b) the map-select terrain lost all hue with the contour lines (90 % greyscale shader constant) and no longer matches the green/tan HUD minimap of the same map; (c) the centred steps-1/2 prompt is centred on the window while the map is offset left, so it covers the map's centre on dc (the crossing) — align it to the map rect; (d) the carried flag's pennant sits on its carrier's glyph and its bright mass reads ~100 m north of the true position at minimap scale; (e) the minimap stays 180 px at 1080p so every glyph is relatively half the size (HUD-config design); (f) the viewer cannot seed extra bots, so "two suits on one minimap" and the team variant of the funnel panel, the column prompt with the button, zoom/pan, the north-up 2D bird's-eye and the browser watch canvas are playtest-only (§BK); (g) pre-existing: rolling_hills' procedural terrain shows a repeating diamond lattice now that the contour lines no longer mask it; a dc bridge slab floats with a corner in the sky (`inplay_minimap_dc_1080`); a flat blue rectangle clips into the top-right corner behind the ping/fps text in first person; (h) the critic's dihedral correlation puts the drawn dangerous_crossing_t2 terrain at rot90 to its source PNG (0.79 vs 0.42) while the hand-authored tutorial matches identity — either the classic importer rotates on purpose or a ported map is 90° off; worth checking against `raindance_t1`/`dangerous_crossing_t1` orientation notes.
- **Minimap normalises height to the map's min/max and draws no structures** (structures half CLOSED 2026-09-13 `a0c677c`, PLAN-minimap-again; the normalisation stays open) (pre-existing, aggravated by the −36 m valley): on `tutorial` the right 45 % is black. `render/hud.cpp` `drawMinimapElement` / `OverviewTerrain`.
- **HUD elements are absolute pixels** (audit 2026-09-05 item 19): at 1920×1080 the 9 px keycap key names sit at the legibility floor.
- **Status-bar numbers inside the fill** are the lowest-contrast HUD text and flip background as the bar drains (`drawBarElement`).
- **Hairline in the sky while jetting** — narrowed 2026-09-07 (night verify, `/tmp/unbound_sv/night-verify/`): absent without `--debug-overlay`, present with it → a debug-overlay vector drawn without a head (F3 only, not a render defect). Cosmetic; `render/renderer3d_impl.cpp` force widget.
- **Backfire sphere swallows the suit** (`k_thruster_backfire_max_radius_mm` 3000, alpha 0.18): faceted rim, washes out the faction colour.
- **No contact shadow under the suit**; no anti-aliasing; lateral map edges show void under structures ending at y = ±40 m (all pre-existing).

- **Scene viewer: jet input never moves the agent** — CLOSED 2026-09-06 (`7126c1c`): it was the sim's hover dispatch (previous entry), not the viewer.
- **Scene viewer draws the debug overlay the game hides** — CLOSED 2026-09-06 (`7126c1c`): `--debug-overlay` (default off) sets `FrameScene::debug_overlay`. Default fixed `aae157f`.
- **Force widget: labels pile up with no arrows** — CLOSED 2026-09-06 (`f99dfd9`): labels only for arrows ≥ `k_force_arrow_min_length_px`, coinciding tips nudged sideways (`hud_overlay_tuning.hpp`); untestable ImGui path, viewer-check with `--debug-overlay`.
- **Art-critic one-liners (2026-09-05, pre-existing, out of hud-polish scope)**: thruster hemispheres/columns when jetting in third person are near-white, tens of metres, off-palette (blocker when judged on its own); terrain far edge is a hard notched sawtooth against sky, no haze; minimap terrain is a blurred checkerboard and the white ego marker vanishes on bright patches; audit items 7, 8, 9, 19, 21 unchanged.
- **Weapon-models-2 leftovers** (reviewer, 2026-09-04, `d5ae478`): (a) double
  blade draw, (b) unused `k_projectile_spawn_clearance_mm`, (c) `serve` arm
  colour comment/hex — **CLOSED 2026-09-04 (`d5d9907`)**: the blade is drawn only
  by `weaponBoxPoses` (`addMeleeSwing`/`drawMeleeSwing` draw the trail only),
  the constant is gone, the JS hex is `#FF8C1A`. (d), (e) CLOSED `cc7d326`: the pose/trail round-trip lives in `render/weapon_presentation_snapshot_test.cc` via `sync/serialization`; `weapon_pose_test` uses the public `weaponPose`; melee-white is a documented contract.
- **A Heavy's held weapon floats ~1 m in front of its body in third person**
  (orchestrator, viewer, 2026-09-04; developer to judge). By design: the hand
  mount is `k_hand_muzzle_forward_mm` (800 mm) × `suitOffsetScale` (7/3 for a
  Heavy) from the eye so the muzzle sits at the same screen place in first
  person on every suit; seen from the side or behind, the box is ~1.1 m past
  the capsule surface. If unwanted, either scale the hand mount's forward
  term less than the lateral ones or use a separate third-person pose.
- **Weapon-box follow-ups** (PLAN-weapon-models Phase B, 2026-09-03): (a) CLOSED 2026-09-07 `7b956e5` (view angles on the wire); (b) `WeaponBoxPose::center` is `Vec3<Length>` for a world position — `Vec3Point<ExactLength>` would keep the affine discipline; (c) `EntityRenderer` has no unit-testable seam — `addOrientedBox`/`addOrientedCylinder` are checked by the checked-in scenes `tools/scene_viewer/scenes/weapons_*.sh`, `arm_a_throw.sh`, `stack_a_back_clearance_jet.sh`. (d) closed 2026-09-03.
- **Models v3 leftovers** (art critic 2026-09-07, `/tmp/unbound_sv/visual-fidelity3/`): (a) redone again 2026-09-08 per the developer's third decision (400 mm segments, exact keyframes, elbow sphere, no capsule clipping pinned); new: the Heavy's joint spheres still scale with the suit while the segments do not, so its arm reads as a bead chain — slim the joints on the Heavy (`k_arm_root_joint_radius_scale`/`k_arm_elbow_joint_radius_scale` × `suitOffsetScale`). Earlier: (a) DONE 2026-09-07 per developer decision (findings merge): idle is a near-vertical zigzag beside the body (elbow below root, hand above elbow, lateral ≤ suit radius + 50 mm in every phase, pinned), throw over the shoulder; re-shot `/tmp/unbound_sv/arm-fold/`. Was: the idle arm folds up-and-out over the right shoulder — 1.1 m past the suit's width, ~0.3 m above the head — a raised tail rather than "folded along the pack"; the fixed 1400 mm segment length forces a near-full elbow bend whenever the hand is near the root (`physics/arm_pose.hpp` `k_arm_elbow_hint_idle`, `k_arm_hand_idle_fraction`; a shorter idle segment or a third joint would fix it). (b) The disc's translucent bead streak outsizes the disc head so a disc in flight still reads as a comet (`drawProjectiles`). (c) The cyan hand sphere renders as a crescent where the forearm cylinder passes through it. (d) chaingun_l was never shown with both 4-barrel clusters visible in any scene (first person puts large weapons in the top-left corner, third person hides the held box behind the body); pinned by `weapon_shape_test` only — PLAYTEST §AY 3. (e) barrels resized 2026-09-08 to fit their rounds (M reads as barrels in a side view); still one flat colour with rounded caps — a darker muzzle face or ring and a value break from the body would make them read on lit terrain; the L's two 4-barrel clusters still read as one blob; `weapons_c_chaingun_l.sh` samples the 4-barrel ring 90° apart, which is its own image — the spin check there is unfalsifiable. (f) The minimap's remote heading still uses the velocity proxy (`overview/overview.hpp`) — one-line switch to `view_yaw`. (g) Bots send `view_yaw = 0` and face +x when idle.
- **scene_viewer hang in `SDL_CreateWindow` — CLOSED 2026-09-03 (`0736d71`,
  hidden window + offscreen `renderFrame`; see STATUS "Scene viewer").**
  Kept for the diagnosis. Nit left open: `GpuContext::renderFrame`'s `\brief`
  still says "swapchain texture"; the `\detail` carries the hidden-window
  exception. Original entry: `bazel run //tools/scene_viewer -- --out D --suit light
  --camera front --at 0,500 --do fire@100` prints nothing, writes nothing and
  never exits. gdb: main thread in `SDL_CreateWindow` → `SDL_FinishWindowCreation`
  → `SDL_ShowWindow` → `X11_ShowWindow` → `XIfEvent` → `xcb_wait_for_event`,
  i.e. waiting for a MapNotify that never comes. `SDL_LOGGING=*=verbose`:
  "Detected XWayland", "SDL chose video backend 'x11'"; the hermetic SDL has no
  Wayland backend (`SDL_VIDEO_DRIVER=wayland` → "wayland not available"). The
  viewer needs no visible window (it renders to `.bmp` via the GPU swapchain
  path); the fix is in `tools/scene_viewer/scene_viewer.cpp`'s window creation,
  not in the game. In the sandbox the viewer cannot run at all (no display
  socket, no `/dev/dri`, no software Vulkan ICD — `vulkan-swrast`/lavapipe is
  not installed); the orchestrator runs it outside the sandbox.
- **Weapon model does not track the aim / view direction** — CLOSED 2026-09-04 (`2fd4882`): 3D via `aimDirFromLook` (models v2), 2D via `render/renderer.hpp` `weaponAimDirFromWorldPoint` (ego, mouse-derived world point, same capsule-centre rule as the fire direction) and `weaponAimDirFromVelocity` (remotes). PLAYTEST §AG 180.
- **Bots spawn outside spawn zones** — CLOSED 2026-09-04 (`cfd4908`): `spawnBots` (app/session) used a raw ±40 m random offset and never called `selectSpawn`; it now feeds that offset as the request to `selectSpawn` — team zone, map extent clamp, clearance against earlier bots and the ego's body (seeded from `makeWorld`). Teamless bots (`team_id == 0`) get `minEnemyClearanceMm()`. PLAYTEST §AN 211.
- **Weapons HUD prints inventory numbers that are not the keys** — CLOSED 2026-09-04 (`cfd4908`): `app/hud_weapon_keys.hpp` builds `render::HudWeaponKeyLabels` from the bindings (recomputed on rebind) into `HudState::weapon_keys`; `drawWeaponsElement` prints the bound key for the n-th occupied non-melee slot (`nthWeaponSlot` ranking), melee/arm their own binding, nothing when unbound or `keys=0`. Leftover: the ranking is re-walked in hud.cpp rather than shared with `nthWeaponSlot`. PLAYTEST §AN 212.
- **Spawn should equip the largest weapon** — CLOSED 2026-09-04 (`cfd4908`): `physics/loadout.hpp` `defaultSpawnSlot(weapons)`: highest category on the sidearm<small<medium<large ladder, ties → highest slot index, never melee/arm; `makeSpawnState` uses it — a Heavy now spawns holding the mortar. PLAYTEST §AN 213.
- **Explosion drawn off-centre from where the disc was heading** — CLOSED 2026-09-04 (`bb994a9`): `stepProjectile` bisects an airborne projectile's tick segment to the true ground/ceiling crossing (20 iterations, sub-mm, deterministic); a body already within `k_ground_epsilon_mm` keeps the old clamp so it still slides. `stepProjectile`'s omitted constraint now defaults to `freeHeading()` (production always passes the session's). PLAYTEST §AM 210.
- **Heightmap pack decode was wrong — the T2 maps are terraced** — CLOSED 2026-09-04 (`bf3385e`): `read_heightmap_png` decodes `height = G ·
  HEIGHTMAP_PNG_METRES_PER_UNIT` (≈ 0.6587 m/unit, a seed that keeps the old
  range: 0–168 m; the pack's true scale would need the `.ter`), B == R kept
  as a format check; `stub_mission_from_heightmap` sizes the area
  `(size−1)·CELL_M` (the 4 m off-centre leftover), so the crop reads 255
  samples and the flags sit at cross-axis 4000 mm in manifest space (4 m off
  the manifest origin, symmetric in the world). The three maps are
  regenerated at ×2 (509², 4 m). Viewer-compared: rolling hills, no risers.
- **Fast projectiles can tunnel past an agent above a ground hit** — CLOSED 2026-09-04 (`bb994a9`): `resolveProjectileCollisions` runs the direct-hit sweep over the corrected segment even on a despawn tick (only the proximity check is skipped); pinned by a chaingun-through-a-capsule test. Leftover: the two duel fixtures retargeted to z = 1500 mm were not moved back — try z = 1000 when next touched.
- **Fired projectiles no longer hit the crosshair — CLOSED 2026-09-04
  (`031ab81`, HIGH)**: `spawnFiredProjectile`/`spawnThrownProjectile` launch
  along `normalize(aim_target − spawn_position)` (muzzle/throw origin) with a
  documented fallback to the capsule-centre `aim_direction` when the aim
  point is behind the spawn or within `k_degenerate_aim_from_spawn_mm`
  (5 mm, public in `projectile.hpp`); pellet spread rotates about the
  corrected direction; pinned for every suit, hand/shoulder/throw, level and
  downward aims. Leftover: the 5 mm "too close" sub-condition is unreachable
  with today's mount offsets (the "behind" clause always fires first; tester
  proved it by grid search) — a defensive backstop, note it in the constant's
  Doxygen when next touched. PLAYTEST §AM 209.
- **Tribes 2 terrain is faceted — flat surfaces and sheer straight corners** — first half CLOSED 2026-09-04 (`2fc561f`): the sim (`sampleGround`/`layerSurfaceAt`)
  and the render mesh now share `world/terrain_square.hpp` — Torque's exact
  two-triangle rule with the per-square diagonal (`|h_bl−h_tr| < |h_br−h_tl|`
  → 45°), replacing the sim's bilinear and the mesh's fixed diagonal; the NaN
  hole case is narrower (a query in the triangle away from a hole corner is
  finite). What the developer saw is mostly the 8 m sample spacing plus flat
  shading with hard creases, which this does not change (viewer-compared).
  **Second half CLOSED 2026-09-04 (`af5cfd0`)**: `ter_to_source.py --upsample <f>`
  (separable Catmull-Rom, clamped edges, exact at the originals, C¹) and the
  three T2 sources regenerated at factor 2 (511², 4 m cells; `.fpsmap` ~11.8 MB
  each, mostly the sky faces). Viewer-compared: ridges rounder, no 8 m
  creases. Leftovers: (a) `stub_mission_from_heightmap` sizes the mission
  area as `size·CELL_M` instead of `(size−1)·CELL_M`, a 4 m off-centre of the
  crop on the heightmap-pack route — the three T2 maps carry it; fix with the
  next regeneration (spawn strips/flags move 4 m). (b) No tool reads a PNG16
  source back into the converter (the coder reconstructed the 256² input by
  hand); a `--from-png16` route would make regeneration reproducible.
  (c) No CLI-level test for `--upsample`.
  Leftovers closed `cc7d326` (fixture via `terrainSquareSplit45`; test comment reworded).
  **Research (orchestrator, 2026-09-04, Torque3D source — the same terrain
  code lineage as T2's TGE):** `TerrainBlock::getHeight(pos)` finds the
  square, takes the fractional `(xp, yp)` inside it and interpolates on one
  of two triangles: with `Split45` (diagonal bottom-left→top-right)
  `xp > yp` → `zBL + xp·(zBR−zBL) + yp·(zTR−zBR)` else
  `zBL + xp·(zTR−zTL) + yp·(zTL−zBL)`; without it (diagonal
  bottom-right→top-left) `1−xp > yp` → `zBR + (1−xp)·(zBL−zBR) + yp·(zTL−zBL)`
  else `zBR + (1−xp)·(zTL−zTR) + yp·(zTR−zBR)`. The per-square flag is chosen
  in `TerrainFile::_buildGridMap` as `split45 = mindev45 < mindev135`; at the
  leaf level that reduces to comparing the two diagonals' endpoint height
  gaps, `|h_bl − h_tr| < |h_br − h_tl|` → Split45 (reviewer-verified against
  the source; ties → the 135° diagonal). Height
  unit 1/32 m, 8 m squares, 256² samples, edges wrap. Recommendation: bake
  the same rule (two triangles per square, least-deviation diagonal) into
  our heightfield mesh and collision so terrain matches the original; plain
  bilinear is an acceptable first cut if the pipeline only has one
  interpolation hook. Sources: `Engine/source/terrain/terrData.cpp`,
  `terrFile.cpp`, `terrCollision.cpp` (TorqueGameEngines/Torque3D).- **Debug view renders over the minimap** — CLOSED 2026-09-04 (`7a7d950`): it was the F3 force widget in `render/hud_overlays_3d.cpp`, hardcoded to the old top-right spot; it now draws at the `debug_vectors` HUD element's rect (default below the minimap) whenever F3 is on, regardless of the element's `enabled` (which gates only the passive layout copy), falling back to the default line's rect when a personal 14-line `.hud.cfg` lacks it; the in-game HUD tab shows a hint when the personal file predates line 15. PLAYTEST §AL 204.
- **Spawn-screen map shows no overview symbols** — CLOSED 2026-09-04 (`7a7d950`): both map screens draw the overview symbols — the 3D map-select through the map camera (`drawOverviewSymbols3d`), the 2D bird's-eye in screen space — via three shared drawers in `render/hud.hpp` (`drawOverviewAgentSymbol/ShotSymbol/BlastSymbol`); 2D rings are 1 px (SDL lines). PLAYTEST §AL 205.
- **M while spectating cannot return to spectating** — CLOSED 2026-09-04 (`7a7d950`): a third arm in `app/main.cpp`'s M handler returns a `JoinFunnel::watching` viewer from the map screen to free-fly. PLAYTEST §AL 206.
- **Shot origin is not viewport-relative across armours — CLOSED 2026-09-04
  (`d5ae478`)**: every eye-frame offset scales by `suitOffsetScale(suit)`, pinned
  by `MuzzleDirectionFromEyeIsSuitInvariantForTheSameWeaponAndAim`.
- **Fired projectile does not start at the muzzle while moving; own fire
  origin must be authoritative** (developer playtest 2026-09-03, verbatim:
  "when moving, you can see even as host that the spawning position is not
  exactly the weapon muzzle, but what the server confirms where the shot
  started => i thought we had it such that the player firing position is
  authoritive ... This may also explain why the trails are not starting from
  the muzzle => revisit shooting net loop regarding this. target is that for
  every player shooting online with any ping feels like shooting without ping.
  this means, that a shot may spawn where a model is not (anymore) due to,
  e.g., knockback a few ms earlier, but that is a price I am willing to pay").
  Seen as host too, so not only the reconstruction path: check the tick the
  fire input is applied versus the state `muzzlePoint(state, aim)` is read
  from (`physics/projectile.hpp` `spawnFiredProjectile`, `physics_world` fire
  step order), the render-side interpolation of the held box versus the
  projectile's first rendered position, and for clients STATUS "Client-side
  projectile prediction" / `client/remote_projectile_reconstructor` (own shots
  are predicted; the server's confirmed origin must not replace the predicted
  one). Design intent, developer's words: shooter's advantage, as in hitscan
  games.
- **scene_viewer usability batch — (g), (h), (i), (l) CLOSED 2026-09-04
  (`e6bb0a0`)**: cameras orbit independently of the aim
  (`FrameScene::third_person_camera_yaw/pitch`, `updateThirdPersonCamera`
  `position_pitch_rad`), `--spawn ground|air` (default ground, resting height
  via `classifyVolumeContact`), `--camera top` really overhead, debug panel
  off unless `--debug-panel`. Verified on the developer's display.
  **Leftovers**: (m) `--debug-panel` — CLOSED `cc7d326`: ImGui hides a just-created window for its first frame; the viewer spends one throwaway frame when the flag is set (confirmed on the display); (n) the
  default map is `flatSlabWithShaft` — a 3 m shaft at the origin, so the
  agent stands on the shaft floor and the slab reads as a ceiling in every
  ground shot; give the viewer a plain-slab default or spawn beside the
  shaft; (o) `SceneSpawn::k_ground`'s Doxygen names `spawnSurfaceHeight`
  where the code uses `classifyVolumeContact`; (p) seen from the side/back,
  a Heavy's idle sidearm box floats ~1 m in front of the body — check the
  right-arm idle mount offset in `physics/weapon_shape.hpp` — resolved
  2026-09-04: it was the *held* sidearm at the hand mount, see "A Heavy's held
  weapon floats" under Weapons / gunplay. (n), (o) CLOSED `d5d9907`: the
  viewer's default map is `testing::flatFloor()` (no shaft), the `k_ground`
  Doxygen names `classifyVolumeContact`.
- **scene_viewer: what the first pictures showed** (orchestrator, 2026-09-03,
  contact sheet sent to the developer; every frame is `light`/`heavy` on
  `flat`, 1280×720): (g) an ImGui "Player Debug / spectating: free fly" panel
  is drawn in every frame at t > 0 and never at t = 0 — some debug overlay
  toggles on after the first tick; the viewer should draw no debug UI unless
  asked. (h) `--camera side` and `--camera back` produce frames
  indistinguishable from `front` (same capsule silhouette, same boxes on the
  chest) — either the camera does not orbit or the agent's facing follows the
  camera yaw; either way "side/back" is not a side/back view. (i) `--camera
  top` shows the slab and its dark circular spawn hole, no suit at all (known
  limit (b), now confirmed worse than "three-quarter"). (j) `heavy --camera
  first --do switch:4@0`: `0.bmp` shows no held box in the lower right;
  `light --camera first` does show a light-grey box there. (k) `heavy
  --camera front --do switch:4@0,fire@200`: the boxes on the chest are
  light-grey / olive-brown / dark-blue, no dark-red mortar box, and `250.bmp`
  is visually identical to `0.bmp` (no shell in front of the box); `600.bmp`
  has a green glow above the capsule; in first person `250.bmp` shows a green
  cone with a trail leaving the bottom-centre. Whether green is the mortar
  shell's colour and where the red box went is the developer's call
  (PLAYTEST §Z 137–138 annotated). (l) **Root cause for (i) and for every
  "where is the ground" frame** (reviewer, 2026-09-04): the viewer spawns
  through `makeSpawnState`, i.e. `k_spawn_height_above_ground_mm` = 10 m above
  the slab, so at t = 0 the agent is falling from 10 m; `--camera top` looks
  past it, shots meant to be "near the ground" are not, and any effect gated on
  ground clearance (backfire sphere, ground-effect gain) needs the agent to
  fall ~1.4 s first. Fix: a `--spawn ground` (or `--start-z`) viewer option
  that places the agent on the surface.
- **Katabatic and Raindance skies replaced by flat/gradient generated skies** — CLOSED 2026-09-04 (`7a7d950`): `maps/tools/gen_sky.py` (stdlib, deterministic) writes 256×128 gradient equirects — Raindance rainy grey, Katabatic blue-black night (no sprinkle; the engine's stars draw over it); viewer-checked. PLAYTEST §AL 207.
- **T:A maps are not smooth** — CLOSED 2026-09-04 (`aefdef9`): the `.r16` route had no `--upsample`; the five `_ta` sources are regenerated at ×2 (2 m cells). The raw data is smooth (run lengths 10–18 samples), so no extra smoothing; the giant flat facet is real source data — Katabatic's north edge is 82 % one value (a plateau/skirt inside the spawn strips), Drydock has flat edge bands. Merged on the coder's viewer-checked regeneration without a separate review (data + one test expectation). PLAYTEST §AO 217 note.
- **Status bars: labels invisible, drawn behind the fill** — CLOSED 2026-09-04 (`fbb4422`): `drawBarElement` draws the label after the fill, above the bar; default shield/health/energy bars are 200×12 at a 40 px pitch (offsets −104/−64/−24), defaults regenerated. PLAYTEST §AP 221.
- **Weapon keys must sit left of the bar and include melee/grenade** — CLOSED 2026-09-04 (`fbb4422`): a 30 px key column left of bar and name when `keys=1`; melee/arm labels from `bind_melee`/`bind_throw` with the slot bindings as fallback. PLAYTEST §AP 222.
- **Minimap heading arrow is wrong** — CLOSED 2026-09-05 (`cc7d326`): the viewer's tick now uses `HudState::viewer_heading_yaw_override` (3D: mouselook yaw; 2D: mouse aim), filled only while the local ego is the viewer row; remotes keep the velocity proxy; the world→screen mapping was already right. PLAYTEST 223.
- **Status bars still taller than weapon bars, name not above** — CLOSED 2026-09-05 (`513bbd0`): status bars are weapon rows — name above (`hudBarStatName`), `k_bar_h` bar, numbers inside (`hudBarValueText`); defaults regenerated. If yours still looks old, your personal `.hud.cfg` carries the old lines (the hint only fires on a missing line 15). PLAYTEST 240 re-check. Finished by PLAN-hud-polish `00aca87` (shared row geometry, backdrop, corners).
- **Spawn weapon still melee, not the heaviest** — CLOSED 2026-09-05 (`513bbd0`): `GameServer::tick()`'s no-input fallback used `PlayerInputState{}` (`desired_slot = 0`) one tick after every spawn, switching to melee; it now seeds `desired_slot` from `current_slot`; pinned. PLAYTEST 213 re-check.
- **Client prediction defaults `desired_slot = 0` for non-ego agents** — CLOSED 2026-09-05 (`9f0702f`): `GameClient::buildInput` and `heldInputForEgo` seed it from each agent's `current_slot`. Same merge: `drawAttachIndicator3d` gated on `modal_open`; the stale-`.hud.cfg` hint also fires when a default line's `type=`/`name=` differs from `defaultHudLines()` (offsets/colours ignored).
- **UI rendering defects the viewer caught** — CLOSED 2026-09-05 (`513bbd0`): `HudState::modal_open` (from `buildHudState`) gates the gameplay/aim/world HUD in both backends and the nameplates/force widget now draw to the foreground list but not under a modal; the loadout window fits the viewport with a scroll region and wrapping combos; the speed bar sits bottom-right beside the weapons and force labels keep a minimum separation. Items 6–21 of `docs/audits/2026-09-05-ui-art.md` remain plan material. Leftovers: `drawAttachIndicator3d` gates only on `playing`; the personal-`.hud.cfg` staleness hint only fires on a missing line 15.
- **Minimap heading is mirrored** — CLOSED 2026-09-05 (`9df01d9`): root cause was the map itself: `overviewToScreen` mapped world +y to screen-down (a mirrored map), so every left turn read as a right turn; it now maps +y up (north-up) for terrain, symbols and the browser canvas alike, and `minimapHeadingDirection` (public) uses plain world-space `(cos yaw, sin yaw)` for the viewer and the velocity vector for remotes; pinned (cardinals, CCW sweep). PLAYTEST 223 re-run.
- **HUD: key caps per weapon row, thinner status bars, numbers inside** — CLOSED 2026-09-05 (`9df01d9`): rounded key caps centred per weapon row (`drawWeaponKeyCap`), status bars 12 px at a 16 px pitch (panel 60 px), numbers inside bottom-right after the fill; defaults regenerated. PLAYTEST 240.
- **Explosion sound on button-down when firing the slot-2 weapon — UNCONFIRMED, partial mitigation `9df01d9`**: the coder could not reproduce it; it fixed a real bug in `produceAuthoritativeSounds`' look-ahead, which applied the ego's held input positionally to `world.agents[0]` (now `heldInputForEgo` by id) — with bots present that could fire another body's explosive weapon in the look-ahead on your button press. Retest (PLAYTEST 241): with bots and without, default bindings, and note whether you fire the spawn weapon (largest, exploding) right before switching to slot 2. (developer
  2026-09-05: "if I start firing the slot 2 weapon, I always get an explosion
  sound first (independent whether there is a disc, chain or other weapon
  equipped there), directly on button down"). Slot 2 = the small slot; the
  sound event is emitted on the fire edge before any projectile exists —
  check `audio/` event mapping for the fire edge vs `ExplosionEvent`, the
  `synthesize()` timbre for the small-slot kinds, and whether the grenade
  chassis/`fire_pressed` path emits an explosion event on press.
- **Classic-maps-t1-ta leftovers** — CLOSED 2026-09-05 (`cc7d326`): module docstring lists all four routes; last-column wrap-check test added; the per-map flag tolerances are the recorded rule.
- **Classic-maps engine-half leftovers** (reviewer 2026-09-04, `f2c4c84`; (a) stbi flip state and (b) `write_png16` test CLOSED `a2260f6`; (c) closed 283713b): (a)
  `stbi_set_flip_vertically_on_load` is global state set differently by
  `loadHeightmapPng`/`loadKindMaskPng` (1) and `loadSkyboxImage` (0) — works
  because `compileMap` calls them in sequence; fragile. (b) `write_png16` in
  `maps/tools/ter_to_source.py` has no direct test (exercised only by a real
  bake); the two spawn-strip axis tests check one team's axis only — `.py`
  is outside the tester's path guard. (c) The coder role is path-guarded from
  `maps/<name>_source/` (`.claude/agents/coder.md`), which blocked the three
  classic maps; decide per plan whether generated map sources are agent-
  writable. (d) The developer's heightmap pack (256×256 RGB PNGs, height =
  R·256+G in 1/32 m, B mirrors R) needs a `--heightmap-png` input route plus
  hand-authored mission metadata (origin, spawn strips) since it has no
  `.mis`; Pillow only on that route. **(c), (d) CLOSED 2026-09-04 (`93f84c7`)**:
  the guard is relaxed (coder may write `maps/<name>_source/`) and the
  `--heightmap-png` route landed. New: (e) the session's Edit/Write guard is
  not hot-reloaded — a coder started before the `coder.md` change still had
  the old deny pattern and wrote via Bash instead; start coders fresh after
  a guard change. (f) inside Bazel's py_test sandbox Pillow is not on
  `sys.path`, so the two Pillow cases in `ter_to_source_test.py` skip there
  (`OK (skipped=2)`); they run under plain `python3 -m unittest`.
- **scene_viewer follow-ups** (PLAN-weapon-models Phase A, 2026-09-03; the HUD/menus half of the developer's 2026-09-05 draft landed `b40da4f`, PNG (a) `a16dd03`; `scene_viewer → net` via `app:session` is pre-existing and stays):
  (a) CLOSED `a16dd03` — PNG via the vendored `stb_image_write.h`.
  (b) `--camera top` is the third-person camera at its pitch limit, not a
  true overhead: the third-person offset is horizontal-only, so a straight-
  down pitch looks past the agent; a real top view needs a camera path
  exposed through `FrameScene`. (c) Spawn is always the origin, never the
  map's first spawn zone. (d) `k_tick_ms` is derived twice
  (`scene_script.cpp`, `scene_viewer.cpp`); one home. (e) `FrameSceneInput`'s
  Doxygen does not state the roster `int` → `RenderColor` conversion, so the
  tests pin names only. (f) `--loadout N` reads the real `configs/` and mints
  a `player_uid` on a fresh checkout exactly like a game launch.

- **Team colours should become configurable** (user, 2026-08-04; not wanted
  now, but the code must not paint itself into a corner). Players should be
  able to pick their own, or take canonical colours that may vary per map /
  game mode. Where this stands today, honestly:
  - **Good**: `render/visuals.hpp`'s `teamColor(team_id)` is the single palette
    and every consumer goes through it or `teamTinted` — capsules and
    nameplates in both backends, the chat overlay, the scoreboard, the spawn
    zones. Swapping its body for a lookup into a configurable palette touches
    that one function plus wherever the palette is sourced. It is `constexpr`,
    but **no call site depends on compile-time evaluation** (every one passes a
    runtime `team_id`), so dropping `constexpr` costs nothing.
  - **The real work is the model, not the plumbing.** Today's palette is
    **absolute** — team 1 is red for everybody. "Own team / enemy team" is
    **viewer-relative**, a different model: the same agent must render green to
    a teammate and red to an opponent. Every `teamTinted` call site currently
    passes only the *subject's* team, not the viewer's, so viewer-relative
    colouring means threading the viewer's team through all of them (the chat
    overlay already does this, and is the pattern to copy). Decide which model
    is wanted before building the config surface — a per-player palette on top
    of the absolute model is cheap; viewer-relative is the invasive one.
  - Per-map / per-mode canonical colours want the palette to arrive with the
    map or the mode rules rather than from client config alone, which argues
    for the palette being *data the server announces*, like `team_count`.

- **Projectile/trail rendering rework** — real traces from the fire position
  along the actual trajectory instead of fading per-snapshot dots. Single
  source `render/visuals.hpp` "Trails"; local/host trace from the fire event's
  muzzle along the actual per-tick path (tapered ribbon/line, not a dot per
  snapshot); remote from `RemoteProjectileReconstructor`'s per-tick trajectory
  through the same builder; retire the dot renderer once both paths use
  traces. Unit-test any pure path-sampling helper (mirror
  `app/projectile_tracer`'s `buildTracerStreak`); the look is a playtest.
  Subsumes "Chaingun tracer look". Do after PLAYTEST §L/§N confirm the
  reconstruction work. (Former PLAN-prediction-buffer Phase C; that plan is
  closed.)
- **Weapon trajectory prediction overlay** (user 2026-07-18, not to start
  yet): holding a button (e.g. Shift) draws a translucent predicted flight
  path + landing point for the current weapon — a pure client-side visual
  forward simulation, nothing sent to the server. Implementation sketch:
  build the would-be projectile via the `spawnFiredProjectile` math (current
  aim + inherited ego velocity), forward-integrate with the pure
  `stepProjectile` against the map for N ticks, render the polyline like a
  trail. Helps players judge inherited velocity.
- **2D ego trail → thruster effect** (low priority, user 2026-07-18): the 3D
  path now shows a thrust-direction exhaust plume while jetting (no motion
  trail); the 2D path still draws the old motion-history trail — align it
  with the 3D thruster visualization.
- **Smoke trail** (low priority, user 2026-07-19; the "thruster plume v2" half
  closed 2026-09-04 `72bccec` — cone flames per thruster, STATUS "Jet ground
  effect" → Modelled thrusters): add a "smoke trail" — glowing particles that
  hover in place where a jetting player passed, so far-off trajectories stay
  readable. (Particle lifetime/density as k_ tuning.)
- **Ski-state bowl indicator** (consider, user 2026-07-19): replace/augment
  the bottom-cap ski glow with a shallow bowl under the model — round for
  omnidirectional sliding, ellipsoid stretched along the steering axis for
  directional skiing — visual clarity of ski mode + direction for observer
  and self. Note: EntityRenderer is uniform-scale only (normals), so an
  ellipsoid needs a new mesh or shader path.
- **Attached-capsule visual tilt** (user 2026-07-20): when a player is
  attached to a structure surface (wall/pipe wall-ride), tilt the rendered
  capsule to HALF the attachment angle from vertical (e.g. 45° model tilt on
  a 90° wall) — visual clarity for observer and self, mirroring the ski-bowl
  indicator idea. Purely presentational (both render paths); do not touch
  the sim's actual capsule collision volume.
- **Chaingun tracer look** (low-low priority, user 2026-07-18): trail window
  retuned to 60 ms (90% of fire cooldown → near-continuous beam) with a
  bright 0.7 head alpha and no taper; trail seeding back-fills history
  for remote projectiles that arrive mid-flight. Revisit with the full
  trajectory-trace rework above if the sphere-fill density is still too
  sparse on screen.

## Map & world / structures

- **Structure style leftovers** (art critic + reviewer 2026-09-13, PLAN-structure-style `b955180`, pictures under `/tmp/unbound_sv/structure_style2/`): (a) map select: structures thinner than ~5 m (the rolling_hills arc rails) rasterise into disconnected fragments — the grey fill drops out between samples and the crease outline turns the object into a dotted trail; decks of 10 m and wider read fine; needs coverage (MSAA or a minimum-width pass) in the overview camera, not a shader change in the structure pass (`rh_overview/100.png`). (b) scene_viewer `--distance` above 20 m is silently clamped by the third-person dolly limit (`k_chase_distance_max_mm`, `render/view_tuning.hpp`), so no scripted shot can frame a whole 10 m wall or a mid-distance target; raise the clamp for the viewer or add a free camera placement flag (joins the missing spawn-position override). (c) rolling_hills rails sink into the hillside; the crease outline now traces the intersection as a dotted purple fringe with dark scalloped fragments that read like depth fighting a few metres from the player (`rh_back_8m/500.png`) — the burial is map authoring, the conspicuousness is new. (d) the world x/y grid draws two families of arcs on cylindrical surfaces, overlapping into a chain-link pattern on the rolling_hills rails — the busiest element on the main traversal surface (taste). (e) at a grazing angle a 0.6 m deck face is filled edge to edge by its own outlines (taste). (f) walls carry vertical grid lines only, so a wall's height has no reference, and a metre-aligned small box shows no line at all on its faces — the cost of dropping the z-lines (developer decision; judge in the playtest). (g) CLOSED `fd373f4` (README lists the six colour keys) — was: `maps/tools/README.md` does not yet list the six colour keys. (h) 2D backend slices ignore `StructureStyle`; the minimap half CLOSED 2026-09-13 `a0c677c` (PLAN-minimap-again draws footprints in the style's fill).
- **Parcours geometry leftovers** (art critic 2026-09-12 on `mapselect/100.png`, PLAN-tutorial-3d-parcours `b4bbcc3`; all from the plan's own §4 table, none from the retune; the human map maker's playground, decide before handing it over): (a) CLOSED 2026-09-12 `84dfff3` (developer: "pipes must be aligned, it is not working as is"): pipes now `yaw = θ`, tangent to the track; the `k_p_grind` / `k_p_pipe` checkpoints moved 3 m back / 14 m forward to clear the pipe rims (`spawnSurfaceHeight` treats an arc as a full ring regardless of sweep — a remaining sharp edge for any future placement). Was: **the four half-pipes lie across the route** — an `arc`'s `length_mm` runs along local y, so the table's `yaw = θ+90°` points the 40 m run radially; four transverse barrels 23 m apart covering half the 80 m corridor instead of a pipe run along it (`rolling_hills.json`'s ring uses `yaw = polar angle`). (b) **the dash wall is collinear with the grind walls** — 60 m along the tangent, one continuous ~250 m hairline from above, no readable gate. (c) **the five grind walls interpenetrate** — 40 m long, 23 m apart along their axis, centrelines 1.21 m apart laterally, 2 m thick: ~17 m overlap at each junction and a 1.21 m sideways step every 23 m (expect doubled faces; no picture yet). (d) `stationFlatWeight` zeroes the rollers continuously from θ 51° to 112°, so the dash→grind→pipe leg (~230 m) is a constant-slope ramp; the shoulders rise ~8 m over 40 m (≈11°), so the corridor's edges do not read as edges from above. (e) θ 112°–180° (speed gate, beacon, home) has no built landmark. (f) `k_p_grind`/`k_p_pipe` respawn on the previous obstacle's own top (7 m / 17.5 m up). (g) from the start spawn a 13 px sky sliver shows on the west wall at the top of the 2.2 m entry slot: a sight line under `tunnel_wall` out of the base's open ±40 m side, not a mesh crack — the base is open at its sides now that the world extends past y = ±40 m. (h) the 26.6° → 81° lip is physically intact (zero fillet) but reads as a soft brow under smooth normals; a structure box at the lip would give a real edge.
- **Map editor: click offset** — FIXED 2026-09-12 (merge of `ffa98e2`: `canvasPointerPosition` scales by `canvas.width / rect.width`; layout is now the 2×2 grid; unverified in a browser — PLAYTEST §BF 337/338). Was (developer 2026-09-12, first browser run): "clicking has an offset, if I place the observer position, the actual selected position is always to the bottom right of the actual click (the further away from the top left corner, the more distance between click and view point)". A scale error: screen→canvas conversion in `maps/tools/editor/editor.js` ignores `canvas.width / boundingRect.width` (CSS box vs. backing store). Same round: the developer's layout — plan view top-left, x-section to its right, y-section below it, info/controls bottom-right.
- **Map editor launcher leftovers** (PLAN-map-editor-launcher `caccab3`, 2026-09-15): (a) the editor page has still never run in a browser — PLAYTEST §BQ is the first execution of `server.js` and the new `editor.js` paths (no JS harness on this machine: no node/qjs); (b) a map created with New and saved gets its `maps/<name>_source/` but no genrule, so Bake fails with Bazel's "no such target" — registering it is a manual `maps/BUILD.bazel` edit (plan's Out list; follow-up: a glob-driven `maps_sources()` macro); (c) `pollBake` re-arms on every state other than `done`, so a server that ever reports a new state would poll forever — fine while the server only knows idle/running/done; (d) the tester agent's guard regex (`.claude/agents/tester.md` `GUARD_ALLOW_RE='(_test\.cc|BUILD\.bazel|…)$'`) blocks Write/Edit on `_test.py`; the tester wrote through Bash heredocs — extend the regex with `_test\.py$` before the next Python plan; (e) commit `c3a098f`'s message says "163/163 targets" — the verified count is 160/160 (prose typo, history not rewritten); (f) `docs/MAP.md`'s map bullet and the plan said 16 maps; `slice_valley` makes 17 (`list_map_sources` never hard-codes a count).
- **Browser map editor leftovers** (reviewer 2026-09-12, PLAN-map-editor-web `ed1d143`; the editor is unexecuted — PLAYTEST §BF first): (a) `png.js` and `zip.js` each carry their own CRC32; (b) `map_pack_test.py`'s smoke test asserts `check_bundle` clean, not the byte-exact pack→unpack diff the acceptance criterion names (the orchestrator ran that diff by hand on all 16 sources: identical); (c) the test reads the module-private `_PNG_SIGNATURE`; (d) (confirmed 2026-09-13 not a one-liner: a stroke always replaces the active layer's samples, so the win needs per-layer min/max caching in `terrainMinMax`) `updateSectionZFit` rescans every sample of every layer once per brush-stroke frame because a stroke replaces the `layers` array (identity cache misses) — cache by layer sample identity instead; (e) the plan's fixture asked for 2 layers, but `bakeMap` needs an odd layer count (layers past 0 come in ceiling/ground pairs), so the fixture has 3 — a plan bug, code correct. Design section in git history of the plan.
- **Scene viewer cannot start away from the origin** (2026-09-12, PLAN-tutorial-3d-parcours R3): `scene_viewer.cpp` calls `makeSpawnState(map, 0.0, 0.0, …)`; the tutorial's parcours stations sit 190–240 m from the origin behind the arc's shoulder, so the only way to picture them is a scripted 25 s+ jet flight (scripts under `/tmp/unbound_sv/tutorial-retune/scripts/`), and the `top` orbit camera clamps against nearby geometry (150 m and 320 m `--distance` gave the same frame). Wanted: `--spawn-xy <x_mm>,<y_mm>` and an orbit distance that ignores collision. Same need for every `rolling_hills`-size map.
- **Stale `.fpsmap` fails as `std::bad_alloc` with a wrong hint** — hint CLOSED 2026-09-07 (maps come from runfiles now; the message says `bazel build //...`); the `bad_alloc` on a stale file remains (developer 2026-09-06): after the layer-style format change (`d5a967b`) an old `maps/*.fpsmap` makes `loadMap` read garbage counts and throw `bad_alloc`; the message then says to run `gen_rolling_hills`. Fix: a format magic/version word at the head of `.fpsmap` (dev formats are unversioned by GUIDELINES, but a magic + layout hash costs nothing) with a clear "rebake: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`" message, and the same text in the load-failure hint.
- **Improve-maps-again follow-ups** (`d5a967b`): 2D backend and overview read `LayerStyle`; structure style per map (CLOSED 2026-09-13 `b955180`, PLAN-structure-style — 3D backend only; the 2D slices and the minimap still draw structures in the fixed grey); `bridge_deck` is flat only (riverdance's sloped span sits at the midpoint 119 m, ~10 m steps at the ends); aqueduct pillars; `raindance_t1`/`dangerous_crossing_t1` orientation unconfirmed (their heightmaps are not the T2 terrain); `serializeManifest` z-rounding (pre-existing, deferred by the plan).
- **Classic-map placement research needs three developer calls** (art-critic 2026-09-06, files under `screenshots/reference/<map>/PLACEMENT.md` in the improve-maps-again worktree, gitignored — copied to `docs/audits/2026-09-06-placement.md` if the worktree is gone): (a) `katabatic_ta`'s flags sit on the bowl's rim wall; the only base-like features are two hills 351 m apart, below `classic_maps_test.cc`'s 400 m floor — either the assumed 4 m cell of `KATA_height585_529.r16` is too small (map should be bigger) or the floor moves for this map; left unchanged until decided. (b) `raindance_ta`'s heightmap is featureless rolling hills correlating ≤ 0.13 with raindance_t2 under every transform — PLAYTEST "reads like the original" cannot pass; a better source is needed. (c) `katabatic_ta` has a dead-flat 132.41 m plane over 7 % of the grid along the north edge (in the `.r16`; only a crop removes it). Also found: the T1 heightmaps are NOT the T2 terrain (raindance correlation 0.015, dangerous_crossing 0.297), so T1 got the T2 bases but no bridges; the original Arx Novena aqueduct is a viaduct on arches 15–20 m up — ours is a hanging trough (pillars out of scope).
- **Layer-0-only helpers (multi-layer maps) — deferred, documented, not
  currently blocking.** The core movement/projectile ground contact
  (`physics_world.cpp`'s `step()`, `projectile.cpp`'s ground block) already
  runs through the full solid-volume/region model (STATUS.md); the items
  below are the remaining cosmetic/tooling call sites that still only ever
  see layer 0 (terrain-only, honest, extend later):
  - **Aim/spawn raycast** (`render3d/heightfield_pick.cpp`
    `intersectRayWithHeightfield`) raymarches layer 0 only (its own header
    says so) — a crosshair or map-select ray passes through a cave ceiling
    and lands on the floor below.
  - **Spawn height** (`world/map_data.cpp` `spawnSurfaceHeight`, sole caller
    `app/session.cpp` `makeSpawnState`) takes the max of layer-0 terrain and
    structure tops, never a higher `MapLayer` — a spawn/map-select pick can
    never land on a ceiling ledge or a mountain top, only ever the floor.
    Not blocking: upper layers stay reachable on foot after spawn.
  - **2D slice + birds-eye views** (`render/renderer.cpp` `drawGround`,
    `drawBirdsEyeView`) shade/contour layer 0 only — a cave's ceiling/shafts/
    upper floor are invisible in both, same honest-about-the-rest disposition
    as the existing structures cross-section handling.
  - **`map_compile_lib.cpp`'s `ground_relative` structure placement**
    resolves z against layer 0 only (`placeStructures`); latent, not yet
    exercised (no checked-in map combines multi-layer + structures) —
    compiler-side, watch for it if one ever does.
  - Rendering layers > 0 in the 3D path (`terrain_mesh`/`terrain_renderer`/
    `structure_renderer`) draws every layer's own quads unconditionally; a
    region-aware pick/raycast/2D view over the *volume* those layers plus
    regions describe is the same deferred extension as the three bullets
    above, not a separate gap.
- **Region authoring is analytic shapes only — no freeform painted regions.**
  A region is a circle, a thick line segment, or a hand-entered polygon
  (`world/region.hpp`); there is no tool path from a painted vertical-outline
  mask to a fitted polyline region. Deferred until a map wants a freeform
  cave wall a hand-picked polygon can't approximate well.
- **Region walls are always vertical.** `Region` has no taper/slant field, so
  a boundary can't lean the way an authored slab surface can tilt. Deferred;
  if added, the sim's per-column vertical-face assumption needs the same
  bake-time validation wall verticality never got a chance to skip.
- **A body spawned into a column whose layers have already crossed has no
  bearing face, so nothing bounds it.** The pinch constraint reads the void
  between the bearing layer and the one above it; where the two have crossed the
  intervals have merged into unbounded rock, there is no bearing face to name
  the pair from, and the body falls. Unreachable by movement — the pinch stops a
  body at the column where it stops fitting, well before the crossing — so it
  takes a spawn or a teleport into solid rock, the same disposition as the
  embedded-in-unbounded-rock case below. Where the merged rock does still carry
  a top (a cavern rim under a mountain slab), the failure is the mirror image:
  the clamp lifts the body onto that top, tens of metres up and outside. A
  **round** in that state is now caught — `stepProjectile`'s `insideSolid`
  backstop holds it where it started and counts a map impact, so an exploding
  kind detonates in the rock — while the **capsule** still has no such backstop.
  Give `step()` the same treatment if a spawn/teleport ever puts a body there.
- **The ego and projectile map-collision paths share the rules but not their
  order.** Both now run the same edge walls, region sweep + push-outs, pinch clip
  and interval clamps, through the same helpers. Two differences remain,
  deliberate but unverified: `stepProjectile` resolves **structures after** the
  pinch and the vertical clamps while `step()` resolves them before, and it
  builds its region cylinder inline rather than through `bodyCylinder`, so a
  round is not inset by the grounded tolerance a capsule is (a round resting
  exactly on a region's top can read as being inside it). Neither has produced an
  observed defect; fold them together when the projectile path next changes.
- **A body deeper inside a region's solid than its own radius gets no lateral
  push-out.** Deliberate: the lateral resolve is bounded to a shallow contact so
  it can never teleport a body across a slab to the nearest shaft, and an
  embedded body is the bearing face's job (it resolves out along the nearer of
  the interval's bounds). The remaining gap is a body embedded in a column of **unbounded**
  rock, which has no interval top to resolve against at all — only reachable by
  spawning or teleporting into one.
- **A body can climb the top of a solid region from inside its own footprint.**
  Falls out of the least-penetration rule now governing region volumes: a body
  whose feet are less than its lateral penetration below a region's *exposed*
  top is lifted onto that top by the interval clamp instead of being pushed
  sideways. On a body radius of 300 mm that is at most a 300 mm step up, taken
  only from inside the footprint (a body outside it is pushed out first), so it
  reads as stepping onto a low ledge rather than as a climb. Tighten only if a
  map authors a region whose top must be unmountable from beneath.
- **A structure ride that loses its adhesion no longer falls through to a region
  boundary in the same tick.** The unified face-support classification returns
  one winner, structure first, so a region boundary is not re-probed when the
  structure's `requiredAttachPull` exceeds the budget. Needs a structure and a
  region wall within a body radius of each other to be observable at all.
- **Culled quads leave their vertices in the buffer** (a few percent of a
  layer's vertex buffer on a map with a converging rim). Compacting needs a
  second pass; measure before bothering.
- **Polygon region clipping/loop tessellation is unexercised beyond
  closure/winding unit tests** — the plan's own risk call (ship circle/wall
  first). `regionBoundaryLoop`'s polygon path emits the authored vertices
  verbatim (no resampling, since straight edges need none), and
  `clipCellAgainstLoop` treats it identically to circle/wall, but no map uses a
  polygon region yet to exercise it end-to-end. `region_wall_mesh`'s top/bottom
  cap fan (centroid-based) is ALSO unexercised for a concave polygon — a
  reflex corner could wind a fan triangle backwards; circle/wall are always
  convex so this is untested rather than known-broken. The spawn-zone overlay's
  fill (`render3d/spawn_zone_mesh.cpp`) fans from the centroid the same way and
  inherits exactly the same gap. Narrowed 2026-08-09: the shipped maps now DO
  author polygon spawn zones (rolling_hills squares, cave triangles), so the
  overlay's polygon path is exercised for the first time — but both shapes are
  convex, so the concave/reflex-corner fan remains the untested case. No
  polygon *region* exists yet either way.
- **Region surface-clip straddling detection is corner-based, so a hole
  small enough to graze a cell edge without ever containing a lattice corner
  is invisible to the clip entirely** (`terrain_mesh.cpp`'s `emitClippedCell`
  and its `any_touch` fast-path pre-check both decide "does this region touch
  this cell" by testing the 4 lattice corners against `pointInRegionFootprint`
  — never the cell's edges/interior directly). For the shipped cave shafts
  (radius 7-12 cells against a 1-cell-radius sagitta of a few tens of mm)
  this is unreachable in practice: a chord that shallow can't duck into a
  whole cell without touching a corner. It IS reachable for a small hole
  whose boundary happens to graze a cell edge near its midpoint — confirmed
  with a synthetic fixture (`shallowGrazeOnOneLatticeEdge` in
  `terrain_mesh_test.cc`) where the cell is rendered whole, missing the
  bite completely, rather than ragged. Fixing it means testing a cell's
  edges/interior against the region shape directly (or against the
  tessellated boundary loop's segments), not just its 4 corners.
- **`regionBoundaryLoop` never resamples a straight segment (a wall shape's
  flat sides, a polygon's authored edges) even when the layer surface it is
  pinned to varies non-linearly along that segment's real-world length** — only
  the two endpoints are ever resolved. Plan-view straightness has no curvature
  to refine, but the VERTICAL span can still swing between those two sparse
  samples on an undulating floor (`gen_cave.py`'s ~60 m wall/divider runs).
  `region_wall_mesh`'s per-vertex fix (each quad vertex now uses its own
  endpoint's resolved z, see below) removes the systematic gap/sliver this
  caused, but a residual few-hundred-mm deviation from the true mid-span floor
  can remain between the two sample points on a sharply undulating floor.
  Fixing it means resampling a straight segment by height curvature, not just
  plan-view curvature, in `world/volume_sample.cpp` (owned by the sim side of
  the map-volume-rework split, not render3d) — flagged here rather than
  duplicated into the renderer.
- **Structure queries have no broad phase — interiors would make counts
  non-tiny.** `queryStructureContacts`, `classifyStructureSupport` and
  `nearestStructureSurface` each loop over **every** structure with a
  per-structure bounding-sphere reject and no spatial index ("structure counts
  are tiny, so nothing fancier"). That is O(bodies x structures) per tick, where
  heightfield/layer geometry is O(1) per body because the grid is spatially
  indexed by construction. A room (~6 boxes) or a building (dozens) is nothing; an
  interior *complex* of hundreds of primitives makes the loop the dominant
  per-tick cost. The fix is cheap and self-contained when it bites: structures are
  **static map data** (loaded once, never mutated by the sim), so a uniform grid
  or AABB tree is built once at load and never invalidated — and sweep-and-prune
  already exists for ball-vs-ball. **Measure before building it.** Relevant
  because using structure primitives for built interiors is the accepted plan.
- **Volume-query cost is unmeasured** — and the third-person camera arm is now
  a per-FRAME consumer, not just a per-tick one. `render3d/camera_arm.cpp`
  marches the pivot→camera segment at `k_camera_arm_step_mm` (250 mm) and then
  bisects `k_camera_arm_refine_iterations` (20) times, calling `solidIntervals`
  at every sample — order tens of allocating calls per camera per frame, on the
  render thread. Measure this one alongside the per-tick costs below; a coarser
  step, a cached last-hit interval, or a non-allocating interval query are all
  cheap answers if it shows. On a map with layers or regions, every
  agent pays two `classifyVolumeContact` calls (each `solidIntervals` over every
  layer, plus up to nine footprint samples), two `nearestBoundaries` probes and
  one boundary sweep per tick, and every projectile a lighter version of the
  same — all allocating. Never profiled; measure before optimising — layer and
  region counts are both tiny today.
- **Map overview functionality — (a) minimap and (c) browser watch view CLOSED
  2026-09-04 (`5ff0f5b`, STATUS "Map overview + minimap")**. Remaining (b): the
  spawn-screen overview — zones + markers layers on the shared
  `OverviewTerrain`, replacing `drawBirdsEyeView`/2D `drawSpawnMarkers`, and
  respawn-location setting from it.
- **Minimap leftovers** — CLOSED 2026-09-05 (`cc7d326`): (a) `overviewViewContains` deleted; (b) `world/projectile_palette.hpp` is the single projectile colour source for `render/visuals.hpp` and the browser JS table; (c) terrain cells culled by index range; (d) the watch interval guard; (e) the inline comment. Shot dots coloured since `7a7d950`.
- **Server status tab in `--configure`** (user, 2026-08-04; **unblocked 2026-09-04** — the map-overview "watch" view, its live-view half, landed in `5ff0f5b`). `serve/ConfigServer` is a *launcher*: each start action `posix_spawn`s
  an independent child and keeps serving, but **nothing tracks or stops the
  children**. So a started server cannot be stopped from the panel, and
  starting another on the same port throws a runtime error the user has to
  resolve by hand. Wanted: a **per-running-server status tab** listing the
  servers this machine has launched, each with its settings **editable**, a
  **restart/stop** control, and the **live low-fidelity map view** as its
  preview pane. Needs the panel to own child handles (pid + port + config set)
  and survive its own restart (children outlive the panel today).
  **Separable and doable sooner if the port collision gets annoying**: track the
  spawned children, offer stop, and turn "port already in use" into a readable
  panel error instead of a runtime throw — none of that needs the map view.
- **A never-spawned joiner cannot become a server-side spectator** (2026-08-04,
  with the join funnel). A joining client has no agent id until its first spawn
  request, so an F8 before that is only local (it gets the free-fly camera, and
  the host holds no spectator record for it). Harmless today — it is bodiless
  either way — but it means the host's spectator list misses a player who never
  spawned. Fix with an id minted at connect rather than at first spawn.
- **Local play does not consult spawn zones server-side** (2026-08-04,
  narrowed 2026-08-04: the PICKER now refuses an out-of-zone click on every
  path, local included, so a local pick lands in a zone in practice).
  Single-player local respawn still rebuilds its whole `GameServer` from
  `makeSpawnState` directly rather than going through `GameHost`, so it
  bypasses `selectSpawn` -- the safety net for a pick made before the team was
  known is missing there. Harmless today (zones only matter for team modes,
  which need a host), but "the server places you" is true for hosted play only.
  The same bypass now also skips the minimum-separation rule (STATUS.md), which
  costs nothing while local play seats one human.
- **A mirrored map cannot mirror a team's spawn zone** (2026-08-04). Zone
  mirroring is opt-in and the reflected copy keeps its team binding, so a
  symmetric two-base map must author both teams' zones by hand. A ctf-shaped
  map wants a "reflect and flip the team" convention instead; decide it with
  the first ctf map, not before.
- **Flag: developer findings 2026-09-13** — CLOSED `f29bcb4` (patch centred on the pole; `heldFlagPose` anchored 0.3 m behind / 0.35 m right / 0.1 m below the eye (suit-scaled) leaning up-forward-right so the patch's near corner projects inside the upper-right quadrant on every suit (tan ratios light 0.36/0.30, medium 0.53/0.30, heavy 0.74/0.29); `applyFlagHits`: a direct hit within `flagTouches` gives a free flag the impactor's velocity × 0.5, an explosion within its own `explosion_radius_mm` a 2000 mm/s upward kick with distance falloff, return timer untouched, never on home/carried; `DamageEvent` gained position/velocity, always collected in `stepWorld` — see the 2D pole note under "Flag leftovers"). Was (first look after `ba2ba9a`): (a) "flag model has the flag not centered on the T but to the side" — `physics/flag_pose.hpp` `FlagPose::patch_center` hangs the patch from the T-bar's +axis half; centre it on the pole. (b) "flag model is held in front of ego rather than on the back: it should be held there by the arm and held from the back over the right shoulder such that it is barely (but still always) visible from first person view" — `heldFlagPose` (2.6 m ahead of the eye since `71cfd6a`); wanted: anchored behind the right shoulder, pole leaning up-forward so the patch's edge stays in the first-person frame's top-right corner. (c) "flag object shall be affected by physics, i.e., it can be shot and this moved if, and only if, it is not in someone's hand and obviously not when it is on the flag stand, but when it is in the air or at the ground" — `physics/flag_step.cpp` `advanceFlags`: a projectile hit or explosion on a `k_flying`/`k_dropped` flag applies an impulse and sends it `k_flying` again; never on `k_home`/`k_carried`.
- **dangerous_crossing_t2 bases are built wrong** — CLOSED `f29bcb4` (four ground-relative boxes per base: bottom slab, ceiling slab, two walls; 5 m × 5 m tunnel z 17–22 m under a 24 m block top, open on local ±y; stand at z 17 m relative; `classic_maps_test` pins the relations). Was (developer 2026-09-13): "they should be reverted to the blocks from before, but now make a tunnel through that block (maybe 5x5m) 2m below the ceiling of the block. also the direction shall be orthogonal to what you did now (side to side, not back to front) — I guess you will model this as 4 blocks, front wall, back wall, bottom block and ceiling block." `maps/dangerous_crossing_t2_source/dangerous_crossing_t2.json`: the PLAN-flag three-box version (tunnel along the bridge direction at ground level) is replaced by the original 16 m × 16 m × 24 m block volume as four boxes with a 5 m × 5 m tunnel running side to side (local y), its ceiling 2 m below the block top; the flag stand on the tunnel floor.
- **Structure grid lines look bad** — CLOSED `a03cacc` (`StructureVertex` gained `local_position` (52 B); `structure.frag` grids the structure-local x/y/z every 1 m with the axis guard on the local flat normal, arcs use developed arc length / axis / radius so rings fall every 1 m of arc; default grid 0.744 vs fill 0.80, ≈7 % darker; scene viewer `--box-yaw`; known: an arc whose local angle range straddles ±π shows one seam line). Was (developer 2026-09-13): "they should be aligned to the structure's coordinates. right now a flat bridge has diagonal crosses on them that are not even aligned with the terrain grid. => re align to object coordinate systems (i.e., a wall has the grid aligned to its edges) — also dim the default color such that the difference between the fill and the grid is very small." `render/shaders/structure.frag` draws the grid in world x/y (PLAN-structure-style's choice); wanted: grid in each structure's local frame (a yawed deck gets lines along its own edges, a pipe along its axis and around it), and `StructureStyle` default grid alpha reduced to a barely-there difference.
- **Tutorial map: human pass first** (developer 2026-09-13): "tutorial map still has issues, but a human will fix them, let's not use more time there until there was that human pass." No further agent rounds on `maps/tutorial_source/` or the parcours until then; PLAYTEST §BG stays as the map maker's checklist.
- **Flag not shootable off-stand** — CLOSED `c2aa740` (`resolveProjectileFlagHits` in the projectile step: a live round whose swept segment enters a free flag's grab cylinder is despawned and yields a sentinel `DamageEvent` (`source_owner == target_agent == owner`, amount 0) that `applyFlagHits` consumes; no kill/damage/hit-confirm from it; the round lingers one tick past its terrain-hit equivalent before the prune — `world_state.hpp`'s `stepWorld` doc does not yet place the two flag passes in the tick). Was (developer 2026-09-13): "flag is still not shootable when off-stand". Cause: `applyFlagHits` consumes `DamageEvent`s, which only projectile-vs-agent/deployable impacts produce; a round aimed at a dropped or flying flag never collides with it (the flag is not a collision target in `resolveProjectileCollisions`), so only explosions could ever move it. Fix: test each live projectile against the free flag's grab cylinder in the projectile step and consume it as a hit on the flag (impact position/velocity → the same velocity rule).
- **dangerous_crossing_t2 red base malformed** — CLOSED `c2aa740` (the two walls' relative z re-derived so all four boxes bake to the slab's ground sample; `classic_maps_test` pins both bases' walls level within 200 mm). Was (developer 2026-09-13): "dangerous crossing t2's red base is malformed (blue looks good, there the blocks match up)". Root cause (coder 2026-09-13, verified in the baked `.fpsmap`): every box is `ground_relative` and samples the terrain at its own centre; team 1's terrain slopes steeply across the 16 m footprint, so its two walls baked ~0.95 m below / ~2.35 m above the slab's frame (team 2's slope error is ~50 mm, invisible). Not a yaw/offset sign. Fix in flight: the walls' relative z re-derived so all four boxes bake to the slab's own ground sample. Class of bug: any multi-box `ground_relative` structure on a slope; a structure `group` sharing one ground sample would remove it.
- **CTF HUD leftovers** (PLAN-ctf-hud `77cd644`, reviewer + art critic 2026-09-15, pictures `/tmp/unbound_sv/ctf-hud/`): (a) the score bar says "has the blue flag" — a colour word that a local colour override (backlog `add-advanced-customizable-color-handling.md`) would falsify; the announce lines use your/enemy, the score bar does not, even for the viewer's own flag — developer's call (the plan asked for the colour word); (b) the flag highlight box is ~3× wider than the flag (half-width 0.35 × pole height on a 0.25:1 object): corners sit in empty space, two markers interleave into eight brackets (`j_team2_back_markers`), and at 1080p the 10 px legs are specks on a 470 px box — hug the flag and scale the legs; (c) score bar: the side columns' second row sits higher than the centre clock, and the left third is empty with one flag off-stand (`crops/k_score.png`); (d) five saturated team-coloured borders at once while the speed bar stays borderless and looks orphaned — default taste, configurable; (e) the ATT keycap renders empty because `bind_attach` is unbound in `configs/default.input.cfg` — dim or hatch an unbound cap; (f) green feed lines over green terrain are the weakest of the three tones on `dangerous_crossing_t2` (the halo carries them); (g) `scoreClockText` in `hud.cpp` duplicates the clock formatter removed from `hud_common.cpp` because `render:hud` may not depend on `render:hud_common` — a shared leaf would remove the copy; (h) a dropped flag is drawn perfectly upright, identical to a home flag except for the marker (viewer-synthesised pose; check in play); (i) the carried flag's minimap pennant sits on top of the player's own marker (`a_hud_720_first`); (j) the coder's first commit `7f2888f` lacks the attribution trailer (history not rewritten). Pre-existing, seen in these shots: the carried flag covers ~11 % of the first-person frame directly under the score bar's right column; the banner is a quad skewered down its middle by the pole so a stand reads as a road sign; the nameplate is drawn across the banner with no halo; a grey structure on `dangerous_crossing_t2` floats with sky under one corner (`crops/f_slab.png`, medium confidence); suit art follows neither faction palette.
- **Flag-physics leftovers** (PLAN-flag-physics `14d23e8`, reviewer + art critic 2026-09-15, pictures `/tmp/unbound_sv/flag-physics/`): (a) flight, landing, slide and the resting flag have no viewer picture — the scene viewer's thrower reverts to the grenade arm and re-grabs the flag the moment it lands within 1.5 m (`n_throw_far/` shows the thrown flag standing beside the agent); a `--arm-item weapon` swap after the throw or a longer floor would fix the scene — developer playtest §BO 3–5 covers it in play; (b) the 2D backend's leaning pole segment is unphotographed (§BO 7); (c) in first person the windup pullback reads as the patch growing and sliding toward the top-right corner, not as an arm pulling back (`a_first_level` vs `d_first_windup`); the third-person read is fine — a corrected picture would drop the patch slightly instead of enlarging it (taste); (d) the carried patch covers ~11 % of the frame at both 720p and 1080p and ~16 % on the heavy suit, and in the viewer's layout it sits in front of the distant home stand, blue on blue — the "visible rather than barely visible" note under "Flag leftovers (2)" still stands; (e) `j_side_throw_seq/800.png` shows two flag icons on the minimap while the world still draws the carried pose — either the free flag is drawn with the carried lean for a tick or the minimap leads the world by one tick (medium confidence; check with `--at 700,720,...,800`); (f) the arm-slot bar for "Flag" is orange under a blue flag (PLAN-ctf-hud territory); (g) plan wording: `DamageEvent::impactor_mass` for deployables does not exist because deployable hits use `DeployableDamageEvent` — the header doc is right, the plan's acceptance line was not; (h) tests pin `10.0` and `20000` literally for the mass share and hit cap instead of reading `k_flag_mass_kg`/`k_flag_hit_max_delta_mm_s`, and no focused test covers the return timer decaying *while sliding* (the smoke test does end-to-end). Art critic, pre-existing: the viewer suit shows four or five hues (mauve body, brown spheres, yellow box, cyan disc, blue plate) with no faction reading, against the three-colour rule in `csvs/unbound - artwork prompt draft.md`, and class silhouette is not legible from behind.
- **Flag leftovers (2)** (f29bcb4): ~~the 2D backend draws the pole as an axis-aligned box~~ (CLOSED `14d23e8`, PLAN-flag-physics: both backends draw the pole along its axis). Held-pose framing on a medium suit is "visible" rather than "barely visible" in the viewer (`/tmp/unbound_sv/flag4/flag_b_first_medium/300.png`) — developer to judge in play.
- **Flag leftovers** (PLAN-flag `ba2ba9a`, art critic + reviewer + tester 2026-09-13): (a) ~~the carried flag floats 2.6 m ahead~~ (CLOSED `14d23e8`: the pole now starts at the throwing arm's hand); (b) unphotographed: the tunnelled bases and the stand on sloped terrain (the 5 cm disc's underside is coplanar with the ground — z-fighting possible), and the 2D backend while carrying (developer screenshots, PLAYTEST §BI 369/372); (c) `spawnSurfaceHeight`'s `k_arc` case treats every arc as a full ring regardless of sweep (bit the tutorial pipe checkpoints 2026-09-12); (d) `classic_maps_test` `SpawnZonesSitBehindTheirFlag` gained a 2000 mm slack constant because dangerous_crossing_t2's stands moved to the building centres — calibrated to this map, not a relation; (e) Doxygen gaps: `game_server.hpp` does not state the capture→score rule, `spawn_zone.hpp`'s `MapObjective` doc still says "nothing reads it yet", `serialization.hpp` `deserializeWorldState` does not list the flag rejections; (f) `flagStandObjectives` duplicated in main.cpp and scene_viewer.cpp; (g) the editor has no model test for the `ground_relative` round trip (no JS harness). Plan's own Out list: ~~announcements~~, minimap flag icon (CLOSED `a0c677c`, PLAN-minimap-again), ~~per-mode scoreboard columns, grab/return/capture stats~~ (announcements, captures/returns columns and stats CLOSED `77cd644` PLAN-ctf-hud), slow return without the normal arm, grapple-to-flag, forced drop on kinetic/emp hits, ctf overtime/base protection.
- **Map objectives carry no logic** — CLOSED 2026-09-13 `ba2ba9a` (PLAN-flag: `initialFlags` reads them; `dangerous_crossing_t2` declares two). Was (2026-08-04). `MapObjective` /
  `ObjectiveKind::k_flag_stand` are baked, validated and round-tripped, but
  nothing reads them and every map's list is empty — deliberate: the format is
  ready so ctf/control need no format change. The flag entity, carry/capture
  rules and scoring are the mode work itself.
- **Spawn flow leftovers** (the flow itself is landed — see STATUS.md "Spawn
  flow"): picking a NEW spot during an active countdown is not treated as a
  re-pick/reset (the confirm is committed, further confirms ignored — the
  countdown is short); team-only spawn-marker visibility (today all markers
  are visible to everyone) belongs with the minimap work above.
- **Tutorial "mission" map** (placeholder, user 2026-08-03): a simple guided
  map teaching movement (ski/jet/attach) and gunplay — wanted alongside the
  ship-v0 deliverable ([PLAN-ship-v0.md](PLAN-ship-v0.md)) but out of its
  scope. Authoring only (PNG + manifest + structures); no scripting system
  implied — signage/geometry can carry the teaching.
- **Manifest prefabs section** (former map-format plan Phase 4): named groups
  of primitives in a local frame, instanced with position/yaw (and optionally
  a local mirror). The flat structure list suffices to ship; design prefab
  semantics with real authored maps in hand. Acceptance sketch: instancing
  round-trip tests; a house expressed as a prefab matches its hand-placed
  primitive list.
- **Structure-primitive backlog** (user 2026-07-20): full 3-axis orientation
  (yaw+pitch+roll — today yaw-only; a field addition, not a redesign) and
  "pipe corner" primitives connecting pipes of different orientations.

## Hygiene

- **`core/vec3.hpp` `normalized()`/`magnitude()` truncate for integer-rep quantities** (2026-09-08): component-wise division on an integer `mp_units::quantity` (e.g. `ExactSpeed`) is integer division, so `normalized()` of a real velocity collapses to `{0,0,0}`. The two railgun callers convert to doubles first; every other caller today uses a double-rep type. Add a `static_assert`/deleted overload rejecting integer reps, or a specialisation that promotes.
- **The default scene-viewer floor is 16 m across**: any projectile fired far enough hits its wall; `--box 40000` scenes cannot show a hit. The railgun scenes should use `--map` (e.g. `rolling_hills_1600x1600`) or the viewer should grow its default floor.

- **`default_config_files_test` reads `configs/default.*.cfg` from the working tree** (2026-09-07): the game rewrites those files during play (player name, loadout edits), so a developer's playtest state makes `bazel test //...` red on `main` with a parse warning while the committed files pass. Either the test reads the committed defaults from runfiles (`data` dep) or the game must never write `default.*.cfg` (write the personal/active config instead). Cheap agent job.

- **Spawn-funnel leftovers** — stale comments and decode doc CLOSED `a2260f6`; still by design: `SpawnPickRefusal` in `world/spawn_zone.hpp`, `k_bot_spawn_separation_mm` (2 m) addition, `drawSpawnExclusionRing` orthographic assumption.
- **Repo-wide code-hygiene sweep — STANDING, resumable; `core/`, `sync/`,
  `platform/`, `audio/`, `server/`, `client/`, `net/`, `ui/`, `world/`, `physics/`, `render/` and `testing/` are DONE** (orchestrator-owned standing task; may run alongside a
  plan on a disjoint directory). One directory at a time: read
  every function, prefer references/`std::optional` over pointers, `///`
  Doxygen comments with a real `@pre` where a precondition is genuinely
  unstated, internal comments pruned to a functional minimum, `#pragma once`,
  and no test pinning an arbitrary constant (a value that IS the documented
  contract stays). Comment-and-signature work only — no functional change and
  no capability to move to STATUS, which is why it lives here.
  `core/` finished 2026-08-11, `sync/` 2026-08-14, `platform/` 2026-08-31
  (two files changed, `process.hpp` and `socket.hpp`, `///` plus two real
  `@pre`; the other seven were already compliant); **`audio/` finished 2026-09-03** (`8af4ce9`: `sound.hpp`, `sound_player.hpp`; `runSoundThread` keeps raw pointers as a `std::jthread` target, documented as `\pre`). **`server/` + `client/` finished 2026-09-03** (six headers, comment-only, no signature change; "call between ticks" and loadout-validated contracts now `\pre`). **`net/` + `ui/` finished 2026-09-03** (`22820b8`: 18 headers, comment-only; `decodeDeliveredEvents` got its `\pre`; `messages.hpp`'s encode/decode siblings share one group contract — tag them individually if wanted). **`world/` finished 2026-09-03** (`e8931bd`: 12 files, comment-only; `setPlanShape`'s `Region*` got its `\pre`). **`physics/` finished 2026-09-03** (`099f592`: 21 headers, comment-only, zero signature change, `replay_test` byte-identical; `loadout.hpp` skipped — on the housekeep branch — and `jet_ground_effect.hpp`'s four plain-`//` constants left as found; `MovementConstraint::slice()` got its `\pre`). **`render/` finished 2026-09-03** (`53acc1b`: 24 headers, comment-only; renderer constructors/`render` got `\pre device outlives`/`\throws`/pass-ordering `\pre`s; `suit_render.hpp`'s two `toRenderVec3` overloads had swapped docs, fixed; `view_tuning.hpp`/`hud_overlay_tuning.hpp` constant leaves left `//`; old-style include guards left as they are — `ui/` still has eight, a separate mechanical pass if wanted). **`testing/` finished 2026-09-03** (`70fa0f2`: three headers, fixture geometry stated in mm, `[[nodiscard]]` on the fixture builders). **`config/` + `serve/` finished 2026-09-04** (`62fa995`: `config_section.hpp`, `game_config.hpp`, `game_config_fields.hpp`, `config_server.hpp` — comment-only; `input/` and `physics/loadout.hpp` were checked and already compliant, no commit). The three leftover inline member comments and `ui/`'s eight old-style include guards were done in the 2026-09-06 night hygiene merge. **`app/` finished 2026-09-04 (`c1ed1d3`: nine headers `///`-documented, `main.cpp` section comments only, zero signature change; `session.cpp:45` keeps one `// ----` banner). THE STANDING SWEEP IS COMPLETE — every directory under `src/unbound/` has been through it; future hygiene is per-finding, not per-directory.**
  The conventions the two finished directories settled, so the next one does
  not re-derive them:
  - `///` goes on **public header declarations** only. Anonymous-namespace
    test helpers and `.cpp`-internal helpers keep plain `//`.
  - A **file- or class-level** comment that explains rationale stays plain
    `//`; a comment that states one declaration's contract becomes `///`.
  - `@pre` only where a precondition is real and unstated. A total function
    (clamps/wraps/handles any input) documents its behaviour instead, and
    "throws on hostile bytes" is `@throws`, not `@pre`.
  - A **nullable, non-owning raw pointer** return or out-param is the
    intentional pattern and stays (`StateHistory::at`,
    `deserializeWorldState`'s `sections_out`).
  - Trivial one-liners (component-wise operators, `size`/`empty`/`clear`)
    stay uncommented — name plus signature says it all.

- **Pre-commit clang-tidy naming fix-it doubles the `k_` prefix on
  `inline constexpr` declarations** (coder report 2026-09-04): a new
  `inline constexpr` table came back as `k_k_scoreboard_columns` on first
  commit and had to be corrected by hand; the same doubling is fossilised in
  `src/unbound/testing/map_fixtures.hpp` (`k_k_n`, `k_k_cell` in every
  fixture). Look at the readability-identifier-naming rule for constexpr in
  `tools/format_and_tidy.sh` / `.clang-tidy`, then rename the fixture locals.
  2026-09-04 follow-up: a coder ran three probes through the real pre-commit
  hook (local- and namespace-scope `inline constexpr`, shared header across
  two TUs, LLVM 22.1.8) and could not reproduce the doubling — every fix
  collapsed to one `k_`; `.clang-tidy` and the hook were left alone, the
  `k_k_` fossils were renamed in `2fd4882`. Root cause still
  unconfirmed; if it recurs, capture the exact staged set.
  **Root cause found 2026-09-04**: a tester wrote a local named `kN`
  (Google-style camel-case with a `k` prefix) and the hook's
  readability-identifier-naming fix-it rewrote it to `k_k_n` — it splits
  `kN` into `k_n` and then prepends the required `k_` prefix. Not a rule
  bug to fix in `.clang-tidy`; the guidance is: write `k_snake_case` names
  directly and never `kCamelCase`. Add that line to GUIDELINES when next
  edited (developer-owned wording). Second hook hazard 2026-09-05: the fix-it
  renamed a lambda-local `static const page` to `k_page`, shadowing the
  file-scope `k_page` it was initialised from (UB, caught by the coder in
  883fc50) — any nested constant promoted to `k_<name>` can shadow a
  file-scope one; `-Wshadow` is not in the tidy set.
- **clang-tidy never lints imgui-touching translation units** — CLOSED 2026-09-04 (`273831a`): not an include-rewrite bug — Bazel only symlinks an external repo into the execroot once an action using it has run, so `bazel aquery` alone leaves fetched-but-unbuilt repos (imgui in a fresh worktree) unresolvable; `tools/gen_compile_commands.py` now rewrites top-level `external/<repo>` flags to absolute `output_base` paths (`bazel-out/...` flags untouched).
- **`docs/STATUS.md` is 1600 lines and grows with every landed item.** Every
  agent that opens it whole pays for all of it. Condense it per section into
  what explains the *current* shape (GUIDELINES "Living plans": no history, no
  rationale beyond what the code needs), move investigation narratives into
  git history, and keep `docs/MAP.md` the entry point. Orchestrator task,
  section by section, no functional change.

- **Weapon tuning pass**: cooldown/launch-speed numbers beyond the CSV's
  qualitative rate-of-fire tags are invented placeholders (e.g. the Mortar
  cooldown) — schedule a balance pass when tuning starts in earnest.
- **Bazel-built SDL3 has only X11 + ALSA backends.** The sandboxed
  `rules_foreign_cc` CMake configure reports Wayland, PulseAudio and PipeWire
  as "wanted: ON, off" although their -dev packages are installed — its
  bootstrapped pkg-config does not see the system `PKG_CONFIG_PATH`. Harmless on
  this box; a Wayland-only or PulseAudio-only machine would get no window / no
  sound. Fix is in `third_party/sdl3/BUILD.bazel` (`cmake()` env or
  `cache_entries`), not in code. CMake summary:
  `bazel-bin/third_party/sdl3/sdl3_linux_foreign_cc/CMake.log`.
- **Hermetic `clang`**: `.bazelrc` still pins the system clang-21 via
  `--repo_env=CC`; the last non-Bazel dependency of the build.
- **`layering_check` blocked on `fmt`'s own module layering.** Every `cc_test`
  now declares `@googletest//:gtest` directly (done), but
  `--features=layering_check //...` still fails immediately — even
  `//src/unbound/physics:types` alone — because `fmt` (pulled in via mp-units)
  doesn't declare its transitive STL includes (`<string>`, `<new>`, ...) as
  module deps of its own target. Needs a patched/hermetic `fmt` build (Phase 0
  territory); `.bazelrc` left without the feature until that lands.
## Playtest-confirm backlog

Changes that landed but the user may not have re-verified since. **The
step-by-step version of this list, written for someone to work through at the
keyboard, is [PLAYTEST.md](PLAYTEST.md)** — keep the two in sync when adding
here.

- **Omni-ski energy phases**: the energy-fed edge hold (grind self-terminates
  at 0 energy; a heavy downward attach sinks then levels), the speed-scaled
  rate-capped carve (a fast wall-dive levels within a sane distance; ground
  carving still costs speed to turn hard), the jet-gated active hold
  (attached + ski + jet holds height and costs energy; ski-alone does not),
  and edge-balancing atop rails/copings still working after all of it.
- **NW speed park**: top speed reached by ramp end; each wall angle and both
  pipe runs (incl. outside/top-of-pipe riding and the rotating-gap 270°
  segments) attachable from a run.
- **Compiled rolling-hills map feel**: the shipped `.fpsmap` now comes from
  the PNG source, not the generator (normals differ up to ~2.3°) — confirm
  ski feel is unchanged.
- **Prediction-buffer netcode** (needs a real `--host` + `--connect` pair, not
  simulated ping): agents glide sub-tick in both render paths with no
  capsule/nameplate/effect decoupling; remote projectiles render at full rate
  with correct trajectories and endings (no ghosts, no double own-shots); own
  predicted shots don't flicker between lean/full snapshots; every remote
  shot/blast produces a sound (~RTT delay is inherent, not a bug);
  reconnect/rejoin still converges.
- **Chat** (needs a real `--host` + `--connect` pair): Y/U open the field with
  mouselook released and nothing leaking into movement or firing, Enter sends,
  Escape cancels without sending, lines fade out at a readable pace, a team
  line never shows up on the other team, and a spectator still sees all-chat.
- **Spawn zones on all three maps** (authored 2026-08-09): the rolling_hills
  north/south squares and the cave NW/SE triangles are the first polygon
  footprints any shipped map uses, so the picker's zone overlay draws a polygon
  for the first time — check it renders correctly in BOTH backends. Also
  confirm the cave triangles sit on genuinely walkable floor (they were fitted
  to the rim radius by reading `gen_cave.py`, not by walking the map), and that
  testbed's six circles feel spread rather than cramped.
- **The join funnel redesign** (landed 2026-08-09) — and one part of it could
  NOT be verified without playing. The `is_spectator` conflation it fixes was
  confirmed by reading, and two concrete bugs found alongside it (a watcher's
  team keys being dead, M from the spectator view silently swallowing the
  spawn) are pinned by unit tests. But **no `--host`-specific mechanism was
  ever identified**: `runPhysicsThread` and `runHostThread` are structurally
  symmetric here (both spectate their ego immediately, both start at the
  spectator sentinel), so why the symptom was reported for `--host` and not
  local play is still unexplained. Confirm on a real `--host` start that you
  land in the funnel; if you still do not, the cause is something neither the
  ISSUES entry nor this pass named, and it wants fresh eyes rather than another
  patch. Also confirm a watcher can get back into play with F1-F4/K/M.
- **In-game config menu feel** (Escape; live rebinds/sensitivity/identity).
- Remote-entity interpolation + own-shot prediction feel.
- Correction smoothing feel on a jittery link.
- Two-machine LAN play generally (the transport only became LAN-capable after
  the INADDR_ANY fix; earlier "two-machine" tests were same-host).


## MISC / to-be sorted:

- when bots die, their names changes to agent X on the scoreboard -> name shall persist

## Debt critic

- **Run 2026-09-13** (first run; window: whole history, weighted to the last four weeks; HEAD `94d995d`). Overdue: PLAYTEST §D (11–14) and §N (19–21, 54) — the two ship-v0 gates needing two real machines, untouched since early August; PLAN-ship-v0 rows #7/#8 still cite PLAYTEST §L/§M, deleted in `21c1b5a` (their content lives under "Playtest-confirm backlog" here, without step numbers); `check_structural_deps.sh` red since `749e9a2`; three "developer to judge" items without a verdict (deployables arm envelope, the Heavy's floating held weapon, structure-style (f) wall z-lines); the slot-2 explosion sound unconfirmed since `9df01d9`. Implicit decisions: mines are team-owned although the weapons CSV says "friend and foe"; flag grab limited to the grenade/protector arm (CSV implies universal pickup; roughball's "zero energy on pickup" not implemented); structure outlines default to ON with neon purple while the backlog draft said "off by default"; `flag_return_s = 30` has no CSV backing; `configs/default.hud.cfg` keeps getting rewritten by a running game (same root cause as `default.loadouts.cfg`, unfixed). Clusters proposed as backlog items (developer to accept or dismiss; cross-references: `improve-scene-viewer-reach` ← "Structure style leftovers" (b), "Scene viewer cannot start away from the origin", "Deployables leftovers" (f), "Arm-alternatives leftovers" (a4), "scene_viewer follow-ups" (b)(c); `improve-minimap-rendering` ← the two minimap normalisation entries, "Models v3 leftovers" (f), "Structure style leftovers" (h), and the existing draft `improve-the-minimap-again.md`; `improve-sound-system` ← attach hum, kill/death sounds, "Melee leftovers" (a), slot-2 explosion sound, look-ahead lead). Accepted/dismissed: pending the developer.
