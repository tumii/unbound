# Known issues & smaller TODOs

Open, self-contained items — safe to hand to a cheap agent or pick off between
larger work. Closed items are not kept here (see git history; compacted 2026-09-15 — every fully closed entry removed, closed entries with open leftovers kept). "Next big thing"
lives in [TARGET.md](TARGET.md)'s feature horizon, not here.

Organized by theme and, within each theme, by priority (real defects first,
nice-to-haves and backlog last) — not by the date an item was added.

## Correctness / robustness

- **Developer findings 2026-09-07, second round** — CLOSED 2026-09-08: phase 1 (protector tests as relations, π/4 cone + 3-shot burst, capsule shell, side-view aim from the mouse; format 21) and phase 2 (railgun beam, muzzle-seeded trails, persistent capped mines, 400 mm arm keyframes, chaingun barrels; format 23) both landed. Left open on purpose: a remote client watching a side-view player still sees the frozen slice yaw (`view_yaw` is written by main.cpp — write the mouse aim's angles into the input in side view if wanted), and the turret's round leaves along the lead solution while the barrel shows the current yaw (cosmetic). Was tracked in `docs/plans/PLAN-protector-arm-mines-findings.md` (phase 1 live with PLAN-arm-alternatives; phase 2 after): protector tests pinned turn-rate numbers (red on main after the developer's tuning), protector fires only when converged and idles after a kill (fire within π/4, 3-shot burst at the last hittable point), protector shield not the suit's capsule, mines expire and regenerate while placed (persist; cap = carry count with crossed-out pips; detonate on a loadout switch away from mines), arm segments too long (0.4 m each, exact keyframes), chaingun barrels too thin for their rounds, 3D side view aim still frozen.

- **Deployables playtest findings** — CLOSED 2026-09-07 (findings merge after `d99c4ee`): (a) mines trigger on teammates and on the placer; decision: mines belong to the placer's team and never trigger on friendlies (friend-or-foe like the turret); (b) the protector's rounds are invisible even on the host — must draw like a player's chaingun rounds (`stepProtector` spawns k_chaingun_round with a deployable owner; suspect the projectile draw/tracer path keys on an agent owner or a fire event that the turret never emits); (c) the protector's shield shell is a box — make it hug tower+dome; (d) add a maximum turn rate and turn acceleration to the turret so one player's volleys from one side are all tracked but a siege from several directions overwhelms it; (e) arm: root between the shoulder thrusters with a stand-off sphere at the root, idle first segment down / second up, windup first segment up-right then the second swings down and half-circles over the right shoulder to release at the top. Root causes: (b) `updateTrails` seeded a new trail with the post-step position only, so a round that dies on its spawn tick never had the two points `buildTracerStreak` needs — the first entry is now the round's `prev_position`; (e) the first root attempt was the 3D midpoint of the shoulder thrusters, inside the capsule (caught in the orchestrator's re-shoot) — the root is now that midpoint pushed onto the back surface plus the joint sphere. Wire format 19 (`aim_yaw_rate`). Leftovers: the active swing's lateral envelope is 2.05 × suit radius (geometry: `throwOrigin` is far from the new root) — developer to judge from `/tmp/unbound_sv/findings2/arm_back/600.png`; inline comment blocks in `armPose`, `updateTrails` and the shield-shell branch; `wrappedAngleDelta`/`stepYawTowardTarget` and the two `angle.hpp` rate conversions lack `\brief`.

- **Spawn still comes up with melee on current main** — CLOSED 2026-09-07 (findings merge): root cause was the tutorial director's own `resetAgent` spawns bypassing the `RespawnRequest` guard; `TutorialDirectorInterface::takeFreshEgoSlot()` now arms `ego_slot_override` after every director spawn. Every other `resetAgent` site was audited and already guarded. PLAYTEST 276 re-test.
- **Investigate shotgun tracer visibility in the 2D view** — CLOSED 2026-09-22 (PLAN-tutorial-course-zones `b1a105a`): root cause was presentation, the pellets were drawn below a pixel in 2D; `sliceProjectileDrawRadiusMm` floors every 2D projectile at 1.5 px, and `BossFiresAShotgunVolleyAtAnEgoInFront` proves the in-front volley fires through real `stepWorld`. Confirm in PLAYTEST §DH 595. History: (developer 2026-09-09, moved out of PLAN-tutorial-key-setup): "boss still does not shoot his shotgun. The behavior changes (he throws the grenades), even takes out the shotgun, but never fires?" Facts: `k_boss_volley_slots = {4, 3, 2, 1}` fires the shotgun as the **last** of four shots, ≈ 4 s after the boss lands and after a 3 s jet climb each cycle; the shotgun row is 6 `k_chaingun_round` pellets at 833 m/s with a 900 ms cooldown — in the slice view a handful of near-invisible dots. The entry below proves the branch fires; suspect presentation (tracer draw in the 2D backend, `render`), not the boss script.
- **Tutorial boss never fires the shotgun at a player behind it** — CLOSED 2026-09-22 with the entry above (sub-pixel pellets in 2D, not the sim). History (developer 2026-09-07): NO CODE DEFECT FOUND — `bossLoadout()` carries the shotgun in the sidearm slot and a real-`stepWorld` test now proves the behind-target branch fires a six-pellet volley. Next suspects if it persists in play: arena line of sight / the boss's aim target vs. the player's actual position under the roof, or the sidearm's slot switch (15 ticks) never completing because the alternation flips back too early. PLAYTEST 281 re-test with the player clearly behind and level.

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

- **Night10 leftovers** (2026-09-21; merged `e846042` after the developer's
  decision for a jump rate limit). (a) The 1400 ms interval exceeds the
  ~930 ms hang time by necessity, so a jump press within ~470 ms of landing
  from a single hop is dropped, and a fast wall-to-wall chain can lose its
  second hop; PLAYTEST 572. The cause underneath is unchanged:
  `resolveImpactVelocity` at the ground landing (`physics_world.cpp` ~1214)
  turns fall energy into 500 to 650 mm/s of horizontal speed per shallow
  landing. A charged jump, as the movement CSV describes, removes the need
  for the limit. (b) `step()` reads `jump_pressed` as a level: a press still
  asserted when the cooldown clears fires; the keymap's rising edge makes that
  one tick in play, but no header says so. (c) `state.hpp` ~178 splits
  `k_shared_jump_min_interval_ns` across a line inside backticks.
  (d) `checkedNonNegativeNanos` throws "negative spawn_hold_remaining_ns" for
  all three of its fields (pre-existing). (e) The downhill test runs Light
  only and its comment names the wrong axis; acceptance 2 and 3 are pinned at
  the unit level only.

- **Tutorial: stuck on melee at the fire phase, grenade bar shown** — CLOSED 2026-09-06 (`7dcaef6`): root cause was not the spawn fallback but the grant itself — `setAgentWeapons` wrote `current_slot`, and the client's next input still mirrored the old slot, which `stepWorld` read as an explicit switch back; `GameServer` now arms a one-tick slot-grant override that `tick()` spends (recorded in the replayed input, per agent, swept with dead agents). The arm/grenade row is hidden in the tutorial via `armVisibleForPhase`/`hide_arm_slot` (no phase grants a throwable). Pinned in tutorial_director_test, game_server_test, tutorial_course_test. PLAYTEST 262.
- **Tutorial leftovers** — CLOSED 2026-09-06 (tutorial pass 2): `valley_roof` and `shore_wall` are gone; the far shore is now a 50 m wall with a 4 m ledge the jet cannot reach from the valley floor (`tutorial_course_test` (c)).
- **Tutorial leftovers (pass 2 + findings pass)** — mostly CLOSED 2026-09-06 night (hygiene merge): the k_name line now waits for non-empty key names; `k_spawn_height_above_ground_mm` is exported from `session.hpp`; direct `//src/unbound/world` dep on `tutorial_course_test`; `TutorialDirector` no longer takes a map (REVERSED 2026-09-12 `b4bbcc3`: the parcours spawns resolve from the map surface, so the director takes the map pointer again, by plan); `m_pistol_hit_landed` counts only during `k_shielded`. Still open: (a) no `session_test` pins the BOSS_2D `PlayerTag`; (b) CLOSED 2026-09-22 (PLAN-tutorial-course-zones: `sectionSpawnXmm` and the zone-phase functions are gone); (c) CLOSED 2026-09-22 (same plan: the marker is the active phase's own zone, no display lag); (d) CLOSED (night hygiene merge).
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

- **Night8 leftovers** (2026-09-21, art critic, review and coder; pictures
  under `/tmp/unbound_sv/night8`). (a) The default player effect colour
  `#33CCFF` is one green step from `k_shock_hue` `#33F2FF`: once the blade box
  is gone the lance's trail and the blade's are the same picture
  (`b_*_front_1080/400.png`), and the lance's leading slab does not stand out
  of its own trail. Belongs with Night2 leftovers (b); design decision.
  (b) The default melee weapon is named "Melee", so the combo reads
  "Melee: Melee" next to "Shock Lance". (c) `meleeStatLines` is empty for the
  blade: the N screen's weapon block is blank with the melee slot focused (2026-09-26: the block is now per-slot cards; the blade card is titled but has no lines, see "Loadout-weapon-cards leftovers" (a)).
  (d) The dimmed melee row keeps a full-white name; a press below the cost
  gives no cue near the crosshair and the energy bar has no mark at the cost.
  (e) No suit shows its melee weapon at rest; on the heavy the blade leaves
  the capsule at head height (pre-existing pose). (f) `scene_viewer --at <ms>`
  silently shoots nothing when ms is not a multiple of 10, and `--weapons`
  never reaches `--menu loadout` (it opens the config's own loadouts): the
  g_loadout_focus shots are byte-identical to the unfocused ones. (g) Unused
  `k_weapon_slots` in `app/loadout_config.cpp` (`-Wunused-const-variable`,
  pre-existing). (h) `weapon_pose_test` cannot tell lance from blade while
  their rows share range and box.

- **Night7 leftovers** (2026-09-20, review and art critic; pictures under
  `/tmp/unbound_sv/night7`). (a) By the plan's own formula the pitch-0 hit
  volume changed: reach is 3D, thickness is target half height plus attacker
  radius (light on light 1200 mm, was 1800); no test sits on the old edge.
  (b) A downward hit pushes a grounded target into the floor, the horizontal
  part of the knockback is small. (c) At -80 the blade is inside the suit for
  the first half of the sweep, then leaves through the belly and the floor
  (`c_light_down_side_720`); whether the ground occludes it is unshot.
  (d) A steep up-swing overdraws the nameplate glyphs while the health bar
  overdraws the blade (`c_heavy_up_side_720/200.png`): inconsistent overlay
  order. (e) The trail is a fixed count of slabs; face-on it opens into a rake
  (`d_light_up_top_1080/300.png`), and a tilted plane is face-on to ordinary
  cameras. (f) First person draws no trail and at high pitch the blade barely
  enters the frame. (g) `MeleeSwingEvent` carries yaw only. (h) The trail is
  cyan whatever the team or payload language says (see Night2 leftovers (b)).

- **Night5-mines-neutral leftovers** (2026-09-20, review). (a) Two new
  stepWorld tests pin behaviour no header promised before the header-only
  round (`explosions.size() == 2` on a teammate blast rests on the
  chain-reaction sibling test). (b) New test code in `physics_world_test.cc`
  carries inline comments, as the file already does. (c) A mine's blast
  ignoring `friendly_fire` for the placer's teammates is by plan; PLAYTEST 557.

- **Night1-launcher-kinetic leftovers** (2026-09-20, review). (a) The fired
  push cap `k_fired_kinetic_push_cap_vs_disc` never binds with today's
  disc/grenade peak ratio of 5 (raw 333 %, clamped to 200 %), so fired and
  thrown kinetic blasts push equally; it bites only if the ratio drops below
  about 3. Playtest §CS 543 decides whether that is enough. (b) AC3's "more
  than the old explosive blast" lower bound has no test. (c) The blast-push
  smoke test's 1500 mm offset leans on today's radii for margin. (d) The
  weapon/payload to `Explosion::impulse_percent` mapping is documented across
  three headers; `explosion.hpp` now points at `kineticImpulsePercent`.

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

- **Impaler leftovers** (PLAN-impaler, merged 2026-09-16 `9f156d4`, pictures `/tmp/unbound_sv/impaler/`): (a) bolts should stick in surfaces (visual) — the plan's own follow-up; a direct hit currently has no visual feedback at all beyond the target's health bar; (b) the limb spin carries no information: the 2/4/6-limb rosette is exactly 2π/limbs symmetric and the step is 2π/limbs, so 6/6, 1/6 and a frozen reload are the same picture (`l_burst_side/1500 vs 3000` byte-identical); a corrected read needs bolts drawn on the loaded limbs (the CSV's "after top fired, bottom spins top") or one marked limb; the CSV's alternating firing order (6, 8, 6, 8 o'clock) is not what the uniform step does; (c) `weapons_h_impaler_l_burst.sh` cannot show its own claim (side camera perpendicular to the spin axis, every sample on the symmetric pose); no picture shows more than one bolt in the air; (d) the trail (40 mm physics radius) swallows the 15 mm bolt — a fat dark banded worm with a white tip; the ex-tip's red body + dark trail is near-invisible against unlit ground; (e) the silhouette does not read as a crossbow: the stock is ~520 mm long × 60 mm square (as long as one limb span), the limbs pass through the stock and each other; the whole weapon is a ~0.5 m cross with 16 mm limbs — a dot at 25 m; (f) first person: a "#" lattice across the lower centre with the trail threading through it; (g) HUD: ready and one-tick-before-reload-complete are the same full bar; the impaler rows' pale pink sits close to melee's white; (h) the ex-tip's translucent red blast tints the blue victim purple during the blast; its drawn extent (~3.4 m at 300 ms) vs the 6 m damage diameter is unphotographed; (i) the S (dual crossbow) silhouette was never photographed; (j) pre-existing: held weapons float ~1.3 m in front of the suit with nothing connecting them.
- **Shuriken leftovers** (PLAN-shuriken-launcher, merged 2026-09-16 `dac98af`, pictures `/tmp/unbound_sv/shuriken/`, `/shuriken2/`): (a) DEVELOPER CALL: the near-white round and its launcher (141,157,166 shaded) sit ~10 % luminance from an overcast sky — sky-coloured, not white; a blue-tinted core or darker rim would separate it from cloud; (b) edge-on in flight the body is light grey-blue (0.65 of the palette), the trail carries no hue (the disc's is blue) — both fine over dark terrain, both lost against sky; (c) the launcher is 4–6 % thinner than the disc launcher of the same size — unlikely to read as a distinct family at range (unphotographed; `--camera side --distance 5000` on the two L rows would show it); (d) a direct hit has no impact visual — the trail ends in mid-air and the nameplate bar is the only feedback (shatter fragments are the plan's Out list); (e) the flight scene `weapons_g_shuriken_l_flight.sh` fires the viewer's unaimed large-slot pose 15.7° down, so the round hits the arena wall at 7.9 m after 40 ms and the 300/600 ms frames show only a hanging trail — the scene comment claims 28/69 m; add `aim_at`/`look:` (viewer note: any unaimed large-slot flight scene dies ~5–8 m out); (f) `render/visuals.hpp` gives the melee box pure white — at a glance the shuriken launcher box and the melee box are the same colour; (g) pre-existing: the trail from the receiving end is a broad translucent cone; trails are world-anchored and outlive the round by 150 ms+; "stack of coins" ribbing; (h) `scene_runner` reads the ego's suit/weapons from the script's top level and silently ignores `agents[0].weapons` — the existing two-agent test sets it and passes only because its assertion is weak (debt-critic); (i) no 2D-backend picture (the viewer is 3D-only).
- **Loadout-pips leftovers** (PLAN-loadout-capacity-pips-and-grenade-descriptions, merged 2026-09-23 `00a37b3`, pictures, `shoot.sh` and the throwaway config under `/tmp/unbound_sv/loadout-pips/`): (a) the browser JS restates the pip counts (`config_server.cpp` `loadoutCapacityPipRows` `pipCount`) beside `capacityPipCount`, as `loadoutCapacityHolds` already restates the class rank -- GUIDELINES "never duplicated"; carrying the counts in `/loadout_tables` would end it; (b) the browser does not sanitize on a suit change, so after heavy->light the hidden positions 3/4 still show as pip rows (pre-existing, same for `loadoutCapacityHolds`) -- the "panels never disagree" goal holds only for saved loadouts; (c) an unknown grenade token on disk gives an empty browser line where C++ falls back to bouncy/explosive; (d) "Ground_mine" (combo, arm line) beside "Ground mine:" (description) on one panel -- the pre-existing `capitalized` underscore, now side by side; (e) `grenadePayloadDescription`'s Doxygen says "formatted like `meleeStatLines`" but not the exact "<pct> %" / "<s> s" forms the test pins (small contract gap); (f) taste (art critic): "-" for a free row reads like a list bullet; nothing links the focused slot to its pip row; "Weapon slots N" now repeats the row count; (g) `loadout_stats.cpp` `classRank` is `capacityPipCount` under another name, and the two new anonymous helpers carry no doc comment; (h) combo-option tooltips and the browser tab are unphotographed (PLAYTEST 605, 606).
- **Loadout-screen-v2 leftovers** (PLAN-loadout-screen-v2, merged 2026-09-19 `81b3dc1`; art critic on `/tmp/unbound_sv/loadout-v2{,b,c}/`): (a) nothing marks the focused slot in the left column — the link between the picked combo and the weapon block is only in the player's head; (b) the window is capped at 900 px and the font is 13 px at every resolution, so at 1080p two thirds of both columns are empty (no DPI scale anywhere — see "HUD elements are absolute pixels"); (c) CLOSED 2026-09-23 `00a37b3` (PLAN-loadout-capacity-pips: pip rows per capacity slot); (d) the settings-menu hint/button sits in the LAST of six default-open sections, below ~150 rows — nobody meets it there (plan specified the place; developer to judge moving it next to Save); the scene viewer cannot scroll the settings menu, so it is unphotographed (PLAYTEST 492); (e) taste: zero-capacity lines CLOSED 2026-09-23 `00a37b3`; three casings in one column, INVALID tag and flag warning share one red, no suit/weapon preview (scoped out by the plan — backlog idea, developer's); (f) pre-existing: menu panels are 94 % opaque so the world grid reads through the number column; ragged picker label widths; (g) `loadout_stats_test.cc` pins catalogue literals (magazine 4, reload 2.0, splash 4.5) beside the table-derived assertions — the plan asked for them, they break on tuning; (h) `app/loadout_config.cpp:173` unused `k_weapon_slots` (pre-existing); (i) the browser tab has no picture and no automated check beyond `/loadout_tables` — the JS `capacityHolds` mirror is hand-kept in sync with `physics/loadout.hpp`.
- **Free-slots leftovers** (PLAN-loadout-free-slots, merged 2026-09-19 `9fd9a93`): (a) the legacy monolithic `parseGameConfig` (raw `POST /config` body, old single-file migration) has no aliases for the old loadout keys — only the per-domain loader does; (b) the arm slot's restored small-category check for `arm_only` rows is untestable today (the railgun is the only such row and it is small) — pin it when a second `arm_only` weapon appears; (c) `sanitizeLoadout`'s keep-first rule changed which weapon an over-capacity loadout loses (the later position, not the mismatched one) — the tutorial, bots and `setAgentWeapons` were reviewed, not playtested; (d) `weapon_test.cc` lost its `weaponFitsSlot` suite with the function; `armCapacity` and the other `weapon.hpp` functions naming `k_arm` have thin coverage (tester's note); (e) app/loadout_stats_test.cc still says "sidearm"/"large slot" in prose comments.
- **Mine-behaviour leftovers** (PLAN-mine-behaviour, merged 2026-09-19 `370b755`, pictures `/tmp/unbound_sv/mine/`, `/mine2/`). One readability follow-up, per the art critic: (a) the dark brown body is at or below the contrast of the ground it lies on (lit face luma 58, rim 40, floor 48 on the grey test floor; worse on brown terrain) — it wants one small always-on emissive pip; (b) unarmed, armed-idle and the off-half of the alert blink are the same pixels — only a 200 ms flash separates counting-down from live (an arming indicator is the plan's Out list); (c) in flight a thrown mine is pixel-for-pixel an orange grenade with a grenade trail and pops to a brown disc when it settles; (d) the hovering disc is one flat tone with no underside value, shadow or bob — it reads as a decal, not as something holding itself in the air. DEVELOPER CALLS: (e) no friend-or-foe means your own mine blinks at you whenever you stand inside its 4.8 m radius, and both throw variants land 2–4 m from the thrower, i.e. inside it — the mine arms already alerted and detonates when the placer walks away; (f) CLOSED 2026-09-19 `c381f1c` (PLAN-mine-nearest-surface: distances are capsule-surface distances and the single-nearest masking is the documented rule in `stepMine`'s `\\detail`; per-agent tracking stays out) — was: `stepMine` tracks the single nearest agent, so a nearer stationary agent masks a farther agent's retreat; (g) `k_mine_armed`'s 880 Hz equals TestBall's fire tone. Tests/tools: (h) CLOSED 2026-09-19 `c381f1c` (`StepMineTest.TouchingHeavyDetonatesDespiteANearerByAxisNonTouchingLight`) — was: no test for the mixed-suit contact case; (l) doc gaps from PLAN-mine-nearest-surface (tester, reviewer): `stepMine`'s "ties toward the lower agent index" is unobservable through `DeployableState`, so untestable; `stepWorld`'s `\\detail` in `physics/world_state.hpp` never says it steps mines and protectors (pre-existing); replays containing mines diverge across `c381f1c` (accepted by the plan; fixtures have none); (i) scene grammar: `--agent yaw=` sets the spawn facing only — `move:f` follows the input's view yaw (0 unless `look:`/`aim_at`), so a scripted agent with `yaw=180` walks into the wall behind it; and an unknown `--grenade`/`grenade=` chassis token (`hover_mine`) silently becomes bouncy:explosive — both bit the orchestrator; (j) the alert red is the colour a "paint every enemy thing red" override would use; (k) the 2D backend's mine colour is unphotographed.
- **Shock-payload leftovers** (PLAN-shock-payload-flag-drop, merged 2026-09-19 `fe4f8da`): (a) CLOSED 2026-09-20 `d567eee` (PLAN-overcharge-visuals) — was: overcharge has no visual on the suit; (b) `emp` and `rubber` payloads still open ("Weapons-balance follow-ups" (b)); (c) the in-place drop is not exactly in place in play: the direct-hit `DamageEvent` that forced the drop also passes `applyFlagHits`' per-hit push (`event.velocity * m/(m+flag_mass)`), so the flag moves ~64 mm over 50 ticks — inside the plan's 500 mm bound; exempting that one event would make it exact; (d) CLOSED 2026-09-20 `d9a206f` (PLAN-overcharge-state: the shocked carrier is overcharged and `resolveFlagTouches` skips overcharged agents; test inverted to `...IsNotReGrabbedWhileOvercharged`) — was: WORSE since PLAN-flag-physics-2 `4a49cf5`: the re-grab now happens in the SAME tick as the drop (the in-place flag plants at once and a planted flag no longer keeps the hit's momentum), so a shock hit on a standing carrier only produces the `k_dropped` event; pinned as known behaviour in `StepWorldFlagIntegrationTest.ForcedInPlaceDropOnAStandingStillCarrierIsReGrabbedBeforeTheTickEnds`, which the re-grab-lockout fix must invert. Was: after a shock drop on a standing carrier the flag lands at their feet and the ordinary grab rule re-grabs it 2 ticks after landing — the drop only matters against a moving carrier or with an enemy nearby; developer to judge whether a short re-grab lockout for the hit carrier is wanted; (e) `DeathEvent`'s doc does not state the same-tick attribution rule (now "last event with amount > 0"), so no test pins that a zero-amount event never wins attribution; (f) the first commit of the branch tracked the sandbox's nine empty placeholder files (`.claude/commands` … `.mcp.json`) via a blanket `git add`; untracked again in `36d465e`, and coder briefs now say "explicit paths only" — a `.gitignore` line for them would end it (developer's file).
- **Two sources for projectile numbers** (found 2026-09-19 when the developer's hand-tuning `c30b9b6` turned main red): each projectile kind's numbers are authored in its entity class in `physics/projectile.hpp` (e.g. `MortarShell`) AND copied into `physics/projectile_properties.hpp`'s constexpr table (what `audio`/`render` read on `:types`); `projectile_test` pins that the two agree, and `MortarShellTest.MatchesChosenConstants` pins the literals a third time. A tuning pass has to edit all three or main goes red. Make the table the one authored source (the entity classes read it) and drop the literal-pinning test. Also: any damage or cooldown tune on a rated row must keep `weapon_rating_test`'s ±15 % band (the mortar's 1200 needed a 2.1 s cooldown), and a barrel-radius tune must regrow the chaingun envelopes.
- **Rating-baseline leftovers** (PLAN-weapons-rating-baseline, merged 2026-09-16 `bbd046e`): (a) the tutorial boss fires the retuned pistol (~56 hp per hit instead of ~16) — the course was not re-tuned; PLAYTEST §BZ 466 checks it stays completable; (b) the protector turret's chaingun-S rounds lost 2 hp per round with the chaingun retune; (c) `nominalShotDamage` is a continuous approximation (no `max(1, llround)`), fine for rating, say so in the brief; (d) `weapon_rating.hpp` includes `core/units.hpp` beyond the plan's list (needed for `kg`).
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
- **Trajectory-preview leftovers** (PLAN-trajectory-preview, merged 2026-09-28 `c70d6c4`; one fix round (continuous beam, uncapped tube, testable cache); art critic `/tmp/unbound_sv/trajectory-preview/` (`r1/` is the merged state)). (a) Developer call: in third person the beam for a target straight ahead is hidden behind the ego's own body (`c_laser_*_third`), and the laser owner's colour tints the lasered target where its tube starts (`r1/c_laser_medium_first_1280x720/500.png`), which fights faction colours and a future "enemies red" override. (b) Taste: the beam's width steps at segment joins; faint 1 px seams where tube segments meet; no wrist points the beam (left arm hangs). (c) `EntityRenderer::addTranslucentOrientedTube` relies on `buildCylinder` emitting the side quads first, which `primitives.hpp` does not promise (state it or test it). (d) The plan's Numbers table lacks `k_marker_beam_segment_distance_fraction` (0.25) and `k_marker_beam_max_segments` (64), added in the fix round. (e) Tests: the render primitives are untested (need a GPU); the cache's "hidden part survives only within one tick" and the laser's equal-distance tie are not pinned. (f) The laser end lies up to one 25 cm solid step past a surface; a wall thinner than a step can be skipped. (g) Never photographed: a crossing target at engagement range (the far shot hit a hill), hold/toggle, chat typing. (h) Pre-existing, seen in the pictures: a ~3 m backfire dome under a heavy jetting near the ground; an opaque cyan ski glow at the feet wider than the body; the ego's own nameplate over its head in third person; the first-person weapon is a flat blue slab. (i) `scripts/dependency-graph.sh --check` stays red with main's 11 render edges (Debt critic cluster `fix-render-dependency-edges`), so criterion 11 could not pass on any branch.
- **Server-commands leftovers** (PLAN-server-commands, merged 2026-09-28 `cf7e1cc`; one fix round; no art critic, nothing new is drawn). (a) Developer, please approve: a second wire change beyond the plan's budget, `MatchStateData::mode_changes` (u32 after `zone_owners`), the only client signal for `/mode <current mode>` (run log 2026-09-28 O1). (b) The cap refusal counts latched, unexecuted spawns as "present" ("bot limit is 32 (32 present)" with 30 in the world) — wording is the planner's call. (c) `k_max_bots` (server) and the config `bots` range literal 32 are two sources; config may not depend on server, a world-level home would unify them; `teamPlayable` has a private copy in `chat_commands.cpp` for the same reason (ui). (d) Execution-time failures are silent: a `/kick` or `/team` target that left between parse and execution gets no follow-up line although the sender was told "kicking X". (e) `/bot spawn 1 16` puts 16 "joined team" lines on the feed (`addBot` → `assignTeam`). (f) The session-thread executor (roster persistence, `/team <bot>` replacement, kick removing a roster entry) and the client's same-map Welcome rule have no test; they rest on PLAYTEST §EG. (g) `mode_changes` rides the unreliable `k_match_state` rebroadcast: a lost datagram delays the joiner's funnel reset to the next rebroadcast; a reconnect to a restarted host gives one spurious (harmless) reset. (h) Pre-existing: the dedicated and host overview responders capture the startup map, not `active_map`, after any `/map` (see "Chat-command leftovers" (c)). (i) Nits: `playerById` returns a raw pointer; tests pin 32/16 through the refusal lines as the plan's test contract asked.
- **Chat-command leftovers** (PLAN-chat-commands, merged 2026-09-15 `41111be`): (a) admin rights / passwords — every player may run `/map` (plan's Out list); (b) on a listen host or dedicated server a map that fails to load after a `/map` only logs to the console (`takePendingMapChange` returns no requester id), local play gets the private "failed to load" line; (c) the browser watch view (`buildOverviewFrame`/`buildOverviewTerrain`) keeps the thread's original map pointer after a change — stale terrain/dimensions in the browser panel until restart; (d) the map-change `k_session_info`/`k_welcome` are unreliable sends; the client's re-Hello cadence covers a lost Welcome, a lost SessionInfo is covered by the cadence resend; (e) mode switch CLOSED 2026-09-28 `cf7e1cc` (PLAN-server-commands, with /restart, /bot, /kick, /spec, /team); score/time limits by command remain open, `runChatCommand` is the seam; (f) the map choice is not persisted into config.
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
- **CLOSED 2026-09-26 (PLAN-client-actions `845d09c`, the late path reads it):** **`GameServer` retains an unread `StateHistory`** (`history()`): recorded
  every tick, never consumed — no lag-compensated hit-rewind exists yet.
  Build that consumer or stop retaining the history.
- **CLOSED 2026-09-26 by PLAN-client-actions `845d09c` (one reliable stream, actions as facts):** **Netcode simplification pass — FAR BACK IN THE BACKLOG, functionality
  first** (user 2026-08-08). The message set, its ordering guarantees and the
  reliability layers have grown one feature at a time and want a review for
  simplification: `net/messages.hpp`'s message zoo, what is broadcast vs sent
  per joiner vs cadence-rebroadcast for self-healing, and above all the **two
  parallel reliable mechanisms** (`net/reliable_events` and
  `net/reliable_stream`) whose seq/ack/dedup semantics already match — the
  merge is described in the asymmetric-reset item above. Explicitly NOT
  scheduled: nothing here is a defect, and it must not displace ship-v0 work.

- **The "10 ms" LAN ping is not a defect** (PLAN-win1, recorded 2026-09-21). On the joining path the ping is measured (`session.cpp` `case MessageType::k_pong`, `rtt_ewma_ns`), not faked; the 60 ms `k_simulated_ping_ms` only applies to the local single-player path. Pongs are consumed once per 10 ms net tick, so a sub-millisecond LAN round trip reads as up to one tick.
- **Win1 leftovers** (PLAN-win1-net-connect-diagnostics, merged 2026-09-21 `c31d4ba`). (a) Art critic, should-fix, introduced by win1: the four checklist lines in the connecting box look like the status line above them (same colour, indent, no marker, no heading), so "host running and on the same release" reads as a claim, not a thing to check; a heading line would break `connectHintLines`' "exactly four lines" contract, markers or dimming would not (`app/connect_progress.cpp`, `app/shell_panels.cpp` `drawConnectingBox`). (b) Critic, taste: the box grows from about 240 to 560 px wide at 5 s and the first line jumps left; a constant width would avoid it. (c) Critic, pre-existing: no dim behind the connecting box although config and loadout dim (`main.cpp` near the `k_connecting` draw). (d) Critic, pre-existing: in `k_connecting` the bird's-eye camera still shifts the world 176 px left for the funnel column (`render::k_funnel_dialog_reserved_width_px`, `view_cameras.cpp`, `renderer.cpp`) although no funnel is drawn. (e) Critic, pre-existing, same root as "HUD elements are absolute pixels": ImGui text does not scale with resolution, 13 px glyphs at 1080p for a 78-character sentence. (f) Scene viewer passes a default `ConnectProgress`, so the checklist state cannot be photographed; a `--connect-seconds` flag would do (belongs with `improve-scene-viewer-reach`). (g) Reviewer nits: `connect_progress_test.cc` boundaries 4.999/5.0 pin the 5 s constant the plan said not to pin (the plan's own test contract asked for them); `socket_test` depends on `net` for `isIpv4Literal` (test-only reverse edge); inline comments on the new `SocketError` value and `m_log_new_peers` follow the files' style against GUIDELINES; `connected = true` is published a few microseconds late, after the handshake loop. (h) The Windows arms (`SIO_UDP_CONNRESET`, `GetAdaptersAddresses`, `iphlpapi` linkopt, include order in `socket_windows.cpp`) have never been compiled; first compile is PLAN-win2 step 1.

- **Win3 leftovers** (PLAN-win3-upnp-port-mapping, merged 2026-09-21 `b5c82be`). (a) Against the developer's Fritz!Box the manual test was refused (403) before the router allowed the device to share ports and mapped and released after (developer, 2026-09-21); the host's own line, renewal, release on window close and double NAT are PLAYTEST 577 and 578. (b) `strupnperror` has no text for 403, so the player reads "403 UnknownError"; a one-line hint for 403/606 ("the router does not let this device open ports") in `net/port_mapping.cpp` would help. (c) Ctrl-C on `--serve` does not release the mapping, there is no signal handler anywhere in the repo; the lease (3600 s) ends it. (d) A failed renewal retries silently every 30 min with no console line (reviewer F7, documented in `app/host_port_mapping.hpp`). (e) The half-granted-lease renewal and its 30 s floor have no test: nothing pure is exposed (`renewPeriodFor` is file-local in `app/host_port_mapping.cpp`). (f) The comment on `k_min_renew_period` claims a 1 s lease was "observed"; nobody observed it, reword. (g) `scripts/dependency-graph.sh` cannot see any third-party edge (its query keeps `cc_library`/`cc_binary` under `//...`; external repos and aliases fall out), so "one new third-party edge" criteria are unverifiable through `--check`. (h) The host's chat line for the mapping was left out as the plan allows: `HostPortMapping` starts before `GameHost` exists. (i) miniupnpc's Windows `select()` arm and `WSAStartup` path are uncompiled until PLAN-win6.

- **Win4 leftovers** (PLAN-win4-windows-pipeline-fixes, merged 2026-09-21; nothing has parsed or run the PowerShell, `pwsh` is not on the Linux box; first run is PLAN-win6 step 1). (a) Reviewer, low defect: `tools/windows/setup.ps1` protects an existing `--output_user_root=` line in the user `.bazelrc` but appends a second `--disk_cache=` line when the Bazel root differs between runs (Bazel takes the last; the file collects stale lines). (b) Nits: `$PSScriptRoot` is empty when a script body is pasted instead of run with `-File`, the `MODULE.bazel` guard then names an unrelated folder; `Split-Path -Qualifier` on a UNC repo path yields a network Bazel root; `Read-Host` blocks a non-interactive run without `-NoShortcutPrompt`. (c) `WINDOWS.md` step 4 carries one `cd D:\unbound` example line because an elevated PowerShell does not open in the chosen folder; PLAYTEST 319 was reworded for it.

- **Win5 leftovers** (PLAN-win5-portable-zip, merged 2026-09-21 `cb4e59d`). (a) Unverified until PLAN-win6: `build:windows --features=static_link_msvcrt` with clang-cl against mp-units, imgui, miniupnpc and the prebuilt SDL3 import lib; that `pkg_files` packages only the `.exe` (`include_runfiles = False` is set); `build.ps1 -Package`. (b) `bazel build //dist:unbound_windows_zip` named explicitly on Linux fails as incompatible (Bazel semantics; under `//...` it is skipped). (c) A fresh output base needs `bcr.bazel.build` once for `rules_pkg` 1.1.0; in the agent sandbox that host must be allowed for the first build after this merge. (d) `launch_test` covers the `k_local` and `k_tutorial` flags only; `k_host`, `k_connect`, `k_serve` have never had a test.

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

- **Event-log leftovers** (PLAN-scoreboard-event-log, merged 2026-09-15 `5345754`, pictures `/tmp/unbound_sv/scoreboard-event-log/`): (a) the eventlog default box (top-right, 520 wide, inset 16) ends under the Speed column, so the last word of a long line sits over the speed bar (`hud_match_first_720_r2/300.png`); shrink the width or add a left offset so the box ends left of the speed column — one number in `defaultHudLines()`/`configs/default.hud.cfg`/`game_config.hpp` seed; (b) the plate is the full 240 px box even with four lines — size the plate to the content; (c) DESIGN DECISION NEEDED: a name whose player colour equals the line's tone colour (team-1 red ≈ `k_banner_bad_color`, lime ≈ `k_banner_good_color`) no longer reads as a name, so the plan's "names in their own colours even when the line is green/red" does not hold for red-on-red; options: non-name words at lower saturation, or the tone moved out of the body text into a gutter mark; (d) taste, art critic: the fade tail (alpha < 0.3) is screen noise; the log reads newest-at-top while chat reads newest-at-bottom; a saturated dark player colour fades faster than the tone words; "k.o.'d out" is hard to parse at font 16 and flattens self-splash vs fell-off-map (detail 250/251/self all print it); the two feeds share one band and palette with no hierarchy; scoreboard names stay uncoloured while both feeds colour them; (e) the SCORE column and the Tab board are unphotographed (no scene-viewer scoreboard flag); (f) pre-existing: the chat element overlaps the centred announce feed at 1280 wide the same way the event log did; (g) pre-existing, coder: `app/session.cpp`'s tutorial `PlayerScore{tutorial::k_tutor_agent_id, 0, 0, 0, 0, 0, k_spectator_team}` initialises positionally into a struct with more fields, so `k_spectator_team` lands in `captures` and the tutor's `team_id` stays 0 (the comment above it claims otherwise); (h) `ui/event_log.hpp` duplicates `k_chat_line_hold_s`/`k_chat_line_fade_s` by value because `ui` may not depend on `render:common`.
- **Per-mode scoreboard columns and total score** — CLOSED 2026-09-15 (`5345754`, PLAN-scoreboard-event-log: per-mode column set and weighted SCORE). Was: (user, playtest 2026-08-09; PARTLY CLOSED `77cd644` PLAN-ctf-hud: `captures`/`returns` columns exist unconditionally with sums; the mode-dependent column *set* and the weighted total stay open;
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
- **Physical-damage leftovers** (PLAN-physical-damage, merged 2026-09-23 `f6901d0`; item (f), the four `massForSuitType` copies, closed 2026-09-26 by PLAN-suit-common-table; one fix round, no art critic because the scene viewer's kill feed is scripted and cannot show the new line). Verdicts wanted after PLAYTEST §DM: (a) crash split, centre of mass vs equal halves (616); (b) Heavy dash-down self-damage, exempt or not (618); (c) map-edge wall damage, fair or not (615); (d) a per-suit impact knob, only if the playtest asks for one. Follow-ups: (e) last-attacker credit: a death from being knocked into a wall or the ground reads "k-ed out", nobody gets the kill; (f) de-duplicate the four file-local `massForSuitType` copies (`physics_world.cpp`, `explosion.cpp`, `projectile.cpp`, `grapple_step.cpp`) behind `suit.hpp` (`suitArmorMax` is its twin); (g) a pair already touching at tick start (`hit_t == 0`) keeps the end-pose push-apart, so two touching agents that gain 60+ m/s toward each other in one tick (a blast) can still swap sides unhurt, and the `resolveAgentCollisions` doc's "never pass through each other" does not state this exception (reviewer nit, medium); (h) on a swept crash both bodies stop at their contact poses for the rest of the tick, and the straight-line contact pose can sit below terrain on a convex crest until the next `step()` (616); (i) a body killed by a fall that tick still enters `resolveAgentCollisions` and can damage, and be credited against, a live agent before the prune (same window projectile kills already have); crash damage also lands on the last spawn-hold tick, like melee and projectiles. Test nits: the server smoke's `heavy_lost <= light_lost` is always true once the Light dies, and at 100 m/s it goes through the end-pose branch, so the no-tunnelling check rests on the unit tests; crash and fall tests use literal speeds (30, 47, 50, 100 m/s) that assume `k_impact_*` stay below them; the hurt-direction test writes the 16-bit yaw quantum as literals instead of `yawToQuantum`; `map_fixtures` has no wall builder (`surface_impact_test.cc` builds one locally); `resolveAgentCollisions`' doc says "massed from suit_type" rather than naming `Suit::mass()`. `scripts/dependency-graph.sh --check` stays red with the same 11 render edges (see the Debt critic cluster `fix-render-dependency-edges`); no new edge.
- **Scoreboard-presence leftovers** (PLAN-scoreboard-reconnect-presence, merged 2026-09-23 `dd520a0`; root cause: `removeAgent`'s departed mark was also taken by `assignTeam`, `assignSpectator` and `sliceWarsRoundEndReset`, never cleared -- the restart path itself was sound, all 24 matrix cells pass on the old main). (a) The developer's 2026-09-22 grey row is explained if that match was round-based, the player switched team or spectated, or the grey row was the host's own; if it was plain roam/tdm with none of those, nothing covered reproduces it and a log is needed (PLAYTEST 607); the plan's UDP reproduction (step 2) was skipped once an in-process case reproduced. (b) reviewer_high, by reading, not run: a round-based match can stall in intermission -- a duelist released mid-match shifts the queue, the next entrant holds a front slot but is still on `k_spectator_team`, `promoteFromQueue` runs only in `k_warmup` (`game_server.cpp` ~l.811), `resetAgent` refuses spectators (~l.461) and the intermission branch (~l.845) waits on `duelistsPresent()` forever; the same if the queue drops below `team_count`. (c) Side fix: on the old main a same-uid live twin that switched team had its row, name, team and uid entry folded into the other twin. (d) `GameServer::stats()`'s doc says it "grows with each new agent id", but a row appears only on the first `tick()` or event (only `GameHost::scores()` says so). (e) The offline session's ego row (`session.cpp` `assignSpectator(k_ego_agent_id)`) is covered by the GameServer tests, not by a session-level test. (f) Inline comments remain in the new tests.
- **Prenet-identity-and-blast leftovers** (2026-09-21, PLAN-prenet-identity-and-blast `101b51a`, review two passes, one fix round). (a) `k_stats` is one datagram: 107 bytes per row worst case, 858 B at the default 8 players, above 1200 B from about 12 players, 6850 B at the config maximum of 64 (it was 4674 B there before this plan); splitting the batch is the follow-up. (b) Pre-existing: `app/session.cpp`'s local-play tutor row `PlayerScore{k_tutor_agent_id, 0, 0, 0, 0, 0, k_spectator_team}` is positional, so `k_spectator_team` lands in `captures` and `team_id` stays 0, against its own comment; use designated initialisers. (c) A remote player's thrown grenade BODY colour still has no payload (`FireEvent`/reconstruction, the plan's Out list); watch for it in PLAYTEST 588. (d) `GameHost::scores()` has no row for an agent baked into the starting world until the first `tick()` (documented and pinned; harmless today). (e) `isPresent` reads true for a folded-away id (the unknown-id rule; pinned). (f) Nits: `reliable_events_test` `DecodeRejectsAnOutOfRangePayloadByte` assumes the payload is a single-event batch's trailing byte (from the plan, not the header); the first coder pass wrote its own tests against the role split, the tester audited and kept all of them. (g) No picture exists of the grey rows or a joined client's blast: the scene viewer has no scoreboard flag and no second client (fits the pending `improve-scene-viewer-reach` cluster).
- **`GameServer::m_stats` is never pruned** (2026-09-21: `m_uid_archive` is gone, a rejoin now folds into one row, so uid-bearing players no longer add rows; the general growth below stands) — kept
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

- **Tutorial-course-zones leftovers** (2026-09-22, PLAN-tutorial-course-zones `b1a105a`, one fix round plus a Doxygen-only contract-gap round, no art critic: the scene viewer has no 2D view, no tutorial director and no dialog mode, so nothing this plan shows was photographed; PLAYTEST §DH carries it). (a) If a blocker group is fully destroyed before its hit phase starts (splash through the lintel slot), `k_shielded`/`k_mixed` now complete at once, but the SHIELDS or GRENADES popup is in the view for about one tick and `TutorialShell` hides it as soon as the view stops reporting it, so the player never reads it (the grants still happen). Fix: the shell keeps a popup until it is dismissed (`app/tutorial_shell.cpp`). (b) While the WELCOME dialog is open, `main.cpp`'s tutorial-dialog event filter (~1634-1640) swallows every KEY_DOWN, Escape included: no menu, no quit except closing the window. (c) `tutorial_director.cpp:389` converts the respawn delay with a bare `* 100.0` (pre-existing), and the boss test uses an unstated `k_boss_launch_ticks + 1000` cycle. (d) `pointInPolygon` stays half-open (east/north edges outside) for region carving; zones and spawn zones use the edge-inclusive `pointInOrOnPlanShape`; `map_compile_lib.hpp`'s "inside, inclusive" claim about bake anchors still routes through the half-open test (pre-existing). (e) `loadGameConfigNamedSet` keeps the rest of a domain when a key is unknown or bad, and drops the whole domain only for a cross-domain field; the plan said "malformed keeps that domain's defaults" (documented deviation). (f) Editor JS for the zone kind select and span fields was reviewed by reading only (no `node` in the sandbox); PLAYTEST §DH 597. (g) Spawn-zone spans at start, step and bowl_exit are `[z-1000, z+1000]` with no surface inside, so spawns there fall back to the highest surface, about 2 m lower than the old explicit z. (h) `session.hpp` `makeSpawnStateOnSurface` has no tutorial caller any more.
- **Prenet-visual-fixes leftovers** (2026-09-21, PLAN-prenet-visual-fixes `b3a4a56`, art critic one round and review; pictures and scripts under `/tmp/unbound_sv/prenet-visual-fixes/`, enlarged rows in `crops_sheet.png`). (a) DEVELOPER CALL: the reload overlay (white, alpha 90, the arm row's literal as the plan asked) reads on empty pips, is faint over the pistol's yellow pips and invisible over the impaler's pale pips (`crops/reload_impaler_1500.png`), so a partly spent magazine reloading still looks like one that is not; a stronger alpha, a hard leading edge or a dark bar would fix it; this keeps "Night4 leftovers" (a) half open. (b) Spawn-zone fills in the 3D picker are opaque and hide relief and structure lines under them (`zones_hills_1920x1080/0.png`); a tint would let the landing ground read. (c) Pre-existing: the "CHOOSE YOUR TEAM" toast sits on the map preview and covers part of the own-team zone while two thirds of the frame are empty. (d) No picture of the ego's own beam in first person or straight from behind (`beam2_third` is edge-on, see "Arm-alternatives leftovers" (a2)(a3)), of a remote shooter's beam, or of the host/joined picker. (e) Taste, pre-existing: the beam trail does not fade over 200 ms; rail pips sit close to the Health bar's green; the rail viewmodel is a featureless capsule; the impaler viewmodel reads as a tangle of bars overlapping the minimap panel; pistol/shotgun viewmodel overlaps the key-hint panel; `rolling_hills` reads as an egg-carton from above with magenta dashed lines; `cave` is blown out from above with a yellow-olive line on the top and left edge only. (f) Review nits: `drawProgressOverlay` has a plain comment, no `\brief` (file convention); the reconstructor's 500-tick catch-up cap now bites one tick earlier; `TrajectoryParityWithStepProjectile` runs under the default y-clamping `MovementConstraint`, which flattens its y = 500 mm fixture; `remote_projectile_reconstructor_test` depends on `//src/unbound/render:visuals` (test-only, documented in the BUILD file); plan steps 6 and 7 landed as one commit. (g) `scripts/dependency-graph.sh --check` was an acceptance criterion and is red on main with the same 11 `hurt_ring`/`overcharge_visual` edges before and after (see Debt critic cluster `fix-render-dependency-edges`); the two new `entity_shader_uniforms` edges are in `scripts/dependency_rules.txt`. Closed by this plan: "Arm-alternatives leftovers" (c) (pips and sweep no longer share one orange).
- **Night4 leftovers** (2026-09-20, art critic and review; pictures under
  `/tmp/unbound_sv/night4`). (a) A reloading row and a partly spent row look
  alike (`b_pistol_empty_1280x720/800.png` against `1600.png`); the old name
  suffix plus bar carried both. Developer's call: a distinct tone or frame
  while reloading. (b) `draw_arm_row`'s `ArmItem::k_weapon` branch in
  `render/hud.cpp` shows no round count at all for a magazine weapon in the arm
  slot (pre-existing since PLAN-impaler, now reachable with the pistol).
  (c) Pips stretch to the row width, so the shotgun's two read as two bars;
  12 pips are counted where a numeral is read (taste). (d) `drawPipRow` lacks
  `\brief`; `weaponRowPipFills` takes `InventorySlot` while the older row
  helpers take `uint8_t`. (e) The "magazine over the cap" branch has no test.
  (f) `physics_world.hpp` `step()` does not state that cooldown decays before
  the fire check; the cadence tests infer it. Pre-existing, seen in the same
  shots: the impaler L burst is a tangle of slabs drifting up-left; the HUD
  does not scale with resolution; 1 px between the pistol pips and the next
  row's highlight on the six-row heavy panel; the kill-feed backdrop is offset
  from its text.

- **Night3-fullscreen leftovers** (2026-09-20, review). (a) A window-mode
  change saves the WHOLE graphics domain (`main.cpp` top-of-frame block,
  `saveConfigDomain`), so unsaved graphics edits from an open settings menu are
  written too; the plan only described saving `window_mode`. Developer's call.
  (b) A settings-menu edit of `window_mode` applies live and auto-saves, same
  path as F11; dropping it from `fieldAppliesLive` restores "restart to apply".
  (c) Alt+Enter with chat open still submits the chat line (ImGui
  `EnterReturnsTrue`, pre-existing). (d) The round-2 fix left an explanatory
  inline comment in `main.cpp`'s inner catch; GUIDELINES wants none.

- **Config/front-end mini findings** (developer 2026-09-07): (a) `fov_min_deg`/`fov_deg`/`fov_max_deg` hard limits are 20..120 (`config/game_config_fields.cpp` L184–186) — widen to 10..180, and the out-of-range report must name the hard limits, not only say the value was wrong (applies to every `IntField`/`FloatField` range message). (b) Input web editor: some true/false flags render as free text — they are booleans and belong in a dropdown (`serve/config_server.cpp` field kinds). (c) CLOSED 2026-09-19 `81b3dc1` (PLAN-loadout-screen-v2) — was: Loadout web editor: hide the weapon slots the selected armour does not have (light: no medium/large). (d) CLOSED 2026-09-19 `9fd9a93` (PLAN-loadout-free-slots: positions 1–4, `capacityHolds`, live filtering via `weaponFitsLoadout`; the arm item's chassis/payload dropdowns are PLAN-loadout-screen-v2's) — was: Rename the slots from s/m/l to slot 1/2/3 and make placement a free choice under the capacity rule (at most one medium on a medium suit, wherever it sits); the weapon dropdowns should enforce it live — a medium in slot 1 leaves slots 2/3 offering only small; likewise the arm item: chassis/payload dropdowns only when it is a grenade. Note: (d) touches `physics/loadout.hpp`'s slot model (`InventorySlot` category per slot) and waits until PLAN-arm-alternatives (which adds the arm as a sixth slot) has merged; (a)–(c) are independent and can go now. Backlog candidate for a plan of its own once (d) is in scope.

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

- **Loadouts tab** CLOSED 2026-09-19 `81b3dc1` (PLAN-loadout-screen-v2: nine two-column cards from `GET /loadout_tables`).
- **Crosshair legibility** (art critic 2026-09-12 on `/tmp/unbound_sv/crosshair/`, pre-existing in `drawLineElement`, now player-facing because crosshairs are authored by eye): (a) white at alpha 220 with no dark outline vanishes into the yellow out-of-bounds grid (`default_hud_railgun/300.png`: the vertical arms are only findable numerically) — a 1 px dark halo or an `outline=` token; (b) no thickness rasterises crisply: 1.5 px is one solid row plus a 25 % fringe on one side (centre of mass ¼ px down-right of the aim point), 2 px is 0.5/1.0/0.5 over three rows — snap line ends to pixel centres for integer thickness; (c) in third person the centred crosshair lands on the own suit's visor and reads as eyes (`critic_third_disc/300.png`); (d) the `fps` counter over a grid line is barely readable (same cause as (a)); (e) the weapon model runs under the keymap widget in first person (`critic_chaingun/300.png`). Browser panel follow-ups from the plan's Out list: in-game ImGui crosshair editing, an in-game error line for crosshair parse errors.
- **HUD layout follow-ups** (postponed by PLAN-hud-layout, 2026-09-03; minimap and per-weapon crosshairs since landed): font type per element; artificial horizon; inheritance indicator; curved bars; crosshair import from file; in-game drag (today only the browser preview drags); preview resize handles rewriting `size=` (`1bf5071`); unique-name validation across lines (names are labels today); the preview strokes a `circle` even at `border=0` (1 px, cosmetic); scaling an element's contents beyond font size; nameplates / spawn markers / attach indicator / hit marker / scoreboard / match banner / join prompt / spawn dialogs are not layout elements (world-anchored or modal) and keep their old code paths. Small: `HudColor`'s defaulted `operator==` (render/hud_layout.hpp) lost the `[[nodiscard]]` the old free operators had.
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

- **Disallowed edge `render:overcharge_visual -> world`** (2026-09-20, found in
  the night3 review, introduced by night2 `9d7b2dc`). `overcharge_visual.hpp`
  includes `world/projectile_palette.hpp` for `k_shock_hue`;
  `scripts/dependency-graph.sh --check` now reports 11 disallowed edges (10
  before, all `render:*`). Either allow the edge in the script and MAP or pass
  the hue in through `render:visuals`.

- **Dash-energy leftovers** (item (b), the heavy's vertical lunge, closed 2026-09-26 by PLAN-dash-gravity-loss; item (c), the tutorial dash wall, may now need lowering: PLAYTEST 665; PLAN-dash-energy-and-magazine-swap, merged 2026-09-22 `46fffd6`): (a) tests pinned from outside the headers: the 0.9x..1.0x dash-speed tolerance (from the older dash tests), "light affords exactly three dashes" (plan playtest text), and the swap-back tests assume a weapon switch completes within 2x `magazine_reload` (no header promises a switch delay); (b) `k_dash_jet_efficiency` is the only knob: the heavy lunge (~32 m/s) and its 3.2 s dead arm are for the developer to judge (PLAYTEST 599); (c) if the light dash no longer clears the tutorial dash wall, the wall height is a map-editor change (PLAYTEST 600); (d) `collision_performance_test` flaked once more under load in the coder's run (10.22 ms vs 10 ms), see "Flag-physics-2 leftovers" (e).
- **Overcharge-state leftovers** (PLAN-overcharge-state, merged 2026-09-20 `d9a206f`). DEVELOPER DECISION: (a) a throw already committed (in its ~60 ms swing) when overcharge starts is suppressed and its grenade / mine / turret slot is NOT refunded, the cooldown runs out on schedule (`physics_world.cpp` arm block, documented in `isOvercharged`); the plan is silent, the reviewer calls it defensible but punitive for rare arm items -- refund or keep. Other: (b) the throw-swing animation still plays while nothing leaves the hand (render reads the cooldown; for PLAN-overcharge-visuals or later); (c) no header says what happens when two overcharge sources land on the same tick; (d) CLOSED 2026-09-22 `46fffd6` (light dash now ~5.3 m/s; feel is PLAYTEST 598); (e) `replay_test` `WallRideWorldReSimulatesIdentically` starts 3.4 m off-centre: still needed after the weaker dash (the script's dashes alone do not carry a centred start to the wall), comment reworded; (f) no bot dashes, so no bot carrier drops a flag this way; a remote client or future bot that dashes while carrying just drops the flag (input-side rule only, by design); (g) `dash_while_carrying` parses `true`/`false`, the plan said 0/1 (consistent with the other bool fields); (h) no picture was taken: the only visible change is the existing " OC" suffix appearing after a dash.
- **Flag-carrier-load leftovers** (PLAN-flag-carrier-load, merged 2026-09-20 `31628ca`): (a) reviewer: `physics_world.cpp` `step()` decides whether gravity is in the tick's dv by re-deriving the jetting dispatch's branch choice (`jet_cancels_gravity = jetting && (face_support_active || (!walk_direction_engaged && dir_z == 0.0))`), ~200 lines below the dispatch; a fifth jetting branch must update both -- better: the dispatch records `gravity_in_accel` where it decides; covered today by `FlagCarrierGravityGatingTest` (5 mm/s tolerance against an 8.9 mm/s error); (b) the tangential gravity that remains while resting on a slope is shared with the flag (documented simplification in the block comment); (c) tester: `step()`'s Doxygen names "a face attachment" as a no-gravity state, but no header says which input produces it without `jet_hold`; only the `jet_hold` case is tested (same predicate); (d) the ctf smoke test crosses the map by running, so it mostly exercises the drag term; (e) no HUD readout of the load (plan's Out list).
- **Flag-physics-2 leftovers** (PLAN-flag-physics-2, merged 2026-09-19 `4a49cf5`; item (a), the push-scale docs, closed 2026-09-26 by PLAN-flag-as-projectile, which deleted the scales): (a) reviewer, guideline: `physics/flag.hpp` Doxygen on `k_flag_unearth_min_delta_mm_s` (new) and on `k_flag_explosion_impulse_scale` (older) says a disc gives ~20 m/s at the blast centre and unearths within ~85 % of its radius; the tables give 40 m/s and ~93 % (4,000,000 x 0.1 / 10 kg); CLOSED 2026-09-20 `3a39a39` (merged with `31628ca`); (b) reviewer nit: `flagThrowSpeed()` makes the data leaf `flag.hpp` include `weapon_table.hpp` / `projectile_properties.hpp` (the plan put it there); (c) tester: a settled agent's `PlayerState::position` is at the terrain's z, while `flag.hpp` speaks of the capsule centre -- the grounded-height convention is documented nowhere; (d) no picture and no scene of the new flag dynamics (the two flag scenes are static poses); (e) `collision_performance_test` is wall-clock based and fails under a parallel `bazel test //...` load about one run in four (three sightings in this run, always green alone).
- **`scripts/check_structural_deps.sh` is red on `main` since `749e9a2`** — CLOSED 2026-09-27 (PLAN-extract-0 `bc6f5c0`, run log D1: the `stepWorld` beam case moved to `//tests/render_sim`; the script passes run directly and assertion 7 is live) (found 2026-09-09 by the Windows-port coder, tester and reviewer independently): `//src/unbound/render:visuals_test` transitively reaches `//src/unbound/physics:sim`, which the `rdeps(..., physics:sim) outside physics/ has no audio/render/ui member` assertion forbids. The package-graph half of `dependency-graph.sh --check` is clean (249 edges). Either the test's dependency on `physics:sim` is dropped (pointer: `src/unbound/render/BUILD.bazel`, the `visuals_test` deps introduced by findings pass 2's beam/trail work) or the assertion is relaxed for `_test` targets. Until fixed, every merge gate that runs the script reports red for an unrelated reason. (2026-09-25: still red, direct edge per `somepath`; `dependency-graph.sh --check` only reaches this script after its own check passes, which the 11 render edges prevent, so today it runs only by hand.)
- **Depgraph-unbound leftovers** (2026-09-25, depgraph `//unbound` support, merged `3f073db`, one contract-gap round). (a) `scripts/depgraph_test.py` is not a Bazel target, so `bazel test //...` never runs it. (b) `depgraph.py`'s `main` has no docstring; its exit 2 on a `//unbound`/`//src/unbound` package-name collision is untested. (c) Assertions 1-5 of `check_structural_deps.sh` still pass vacuously when their `bazel query` errors (`2>/dev/null || true`); assertion 6 (new: `//unbound/common` reaches nothing in `//src`) does not. (d) The rules file now also sees the edges the old query hid (about 50, e.g. every `tools/scene_viewer` out-edge); two scene_viewer edges were added as pre-existing BUILD deps.
- **Weapon-common-cleanup leftovers** (PLAN-weapon-common-cleanup, merged 2026-09-26 `0363c91`; one fix round: mine chain null dereference for a non-grenade payload, mine blast contracts). (a) A placed ground mine's blast reads the hover-mine row of its payload (equal today); if the rows ever differ, `DeployableState` needs a sim-side placed/hover field (`mine_hovers` is a render hint). (b) The developer's PLAN-night1 rule "fired kinetic knockback at most 66.6 % of a light disc" is no longer written anywhere since `k_fired_kinetic_push_cap_vs_disc` went; the test only says "below a disc" and pins two table rows (run log 2026-09-25 O2). (c) `ProjectileState::payload` still drives direct-hit shock and the forced flag drop while the blast reads the weapon: two sources until PLAN-projectile-weapon-identity. (d) Test nits: `//unbound/common:arm_weapon_test` lives in `weapon/arm_weapons_test.cc` beside `weapons.test.cpp` (the tester guard cannot write `.cpp`), merge the two; `physics/weapon_token_test.cc` now tests only common functions from physics and duplicates `WeaponFromNameTest`; the sticky-grenade and thumper-vs-disc tests were relaxed to orderings rather than removed. (e) `render/visuals.hpp` still includes the full `projectiles.hpp` table (mp-units) because it reads `describe(kind).radius`. (f) `checkedMinePayload` runs for every deployable kind although the field is "k_mine only" (harmless: others keep `k_explosive`).
- **Projectile-weapon-identity leftovers** (PLAN-projectile-weapon-identity, merged 2026-09-26 `4667a24`; high pair, one fix round: wire `arm_weapon` legal set, BUILD deps). (a) Follow-up: a mine deployable should take its payload from its weapon (`DeployableState::payload` is still its own field). (b) Follow-up: one `loadout_N_arm` config field instead of the behavior/payload pair. (c) `serve/config_server.cpp` `/loadout_tables` still hardcodes the chassis and payload lists; read `armThrowBehaviors()`/`armThrowPayloads()`. (d) `armPlaces(k_grenade, k_protector)` is false but `armCarriesMines(k_grenade, k_protector)` is true (impossible combination, asymmetric; the plan's test contract wording "a k_placed weapon" includes the protector). (e) Nits: `resolveProjectileCollisions` doc says a mine's proximity is gated on motion but no mine projectile reaches it; `checkedPayload`'s Doxygen puts its throw under `\pre`; the scene trace now prints body `mine` for a thrown mine.
- **Weapon-behavior-everywhere leftovers** (item (f) closed 2026-09-26 by PLAN-projectile-pair-contacts; PLAN-weapon-behavior-everywhere, merged 2026-09-26 `1552ca3`; high pair, two fix rounds: sticky pass-through at a wall, carry and ingest contracts, wire `attach_offset` bound; then loose rounds frozen in mid-air and launched, zero hit velocity; art critic, pictures `/tmp/unbound_sv/wbe/`, `wbe_critic/`). (a) Art should-fix: an attached ex-tip bolt turns with its carrier's walking direction and draws a flight trail (pose and trail follow velocity; `wbe_critic/a_top/2800.png`); run log 2026-09-25 O4. (b) Art should-fix: a sticky grenade on a player sits mostly inside the capsule, red on a red-team suit, no countdown cue (`wbe_critic/c_yaw90/front/3000.png`); O4. (c) Ex-tip stuck and attached bolts use the +x fallback axis (see "Impaler leftovers" (a)); a floor-stuck bolt reads as a stick lying flat. (d) Follow-up: the CRTP projectile classes duplicate the body table. (e) Follow-up: rounds stuck on a destroyed deployable stay in the air. (f) Pre-existing: two free, non-loose large rounds that overlap at tick start are rewound to `prev_position` every tick and can freeze in mid-air (coincident pairs stay coincident despite the doc's "pushed apart by half the overlap"); no longer reachable by stacked sticky rounds. (g) Pre-existing, harmless: an exploding round is pushed by its own blast on its despawn tick. (h) The crossing-hit velocity is the segment average, so an early stick understates speed (direction is right). (i) The carrier's own `position` is wire-supplied and not range-checked before `position + attach_offset` (pre-existing for every position add). (j) Art taste: the attached bolt is a ~15 px stub at 5 m, gone at engagement range; blasts start at radius 0 so a shot 50 ms after detonation shows nothing.
- **Flag-as-projectile leftovers** (PLAN-flag-as-projectile, merged 2026-09-26 `e1e1de1`; high pair, two fix rounds: flag rounds damaging deployables, protectors targeting flags (D10), then the grapple un-landing reverted (D11); art critic, pictures `/tmp/unbound_sv/fap/`). (a) Art should-fix: a flag resting against a wall clips its cloth into the wall (collision body is the 40 mm pole; `fap/c_wall/side_1920x1080/4500.png`). (b) A remote player's thrown flag on a joined client is held between full snapshots (no smooth flight until then). (c) Grapple drag moves a planted flag every other tick (D11 trade-off). (d) Open for the developer: should protectors ever shoot flags (D10), is the centre-of-mass unearth point right, should the containment backstop plant the flag (run log O5). (e) The `k_flag_throw` row repeats the 300 ms cooldown literal instead of following the arm throwables. (f) `collision_performance_test` failed once under a parallel run (14 ms vs 10 ms), see "Flag-physics-2 leftovers" (e). (g) Art, pre-existing: the "CAPTURE" marker label draws over the score-box timer and announcement lines; a dropped and a home flag look identical with markers off; the flag snaps from the carried diagonal to upright at release; the scene viewer's scripted score box keeps "has the flag" after a throw.
- **Arm-item-extensions leftovers** (PLAN-arm-item-extensions, merged 2026-09-26 `fdace24`; one fix round, docs and includes). (a) DEVELOPER: the protector turn-rate docs said 180 °/s and 360 °/s² for 4π rad/s and 8π rad/s²; the values (720 °/s, 1440 °/s²) are unchanged and now documented as such; confirm which was meant. (b) Follow-up: an "arm pouch" extension for the grenade, railgun, grapple and protector reloads (the protector's `static_assert(pouch_reload == 5 * k_grenade_reload_ns)` in `physics/weapon.hpp` repeats `Protector::min_grenade_slots` as a literal 5). (c) The plausibility relations (turret gun fires a projectile, `track_radius > radius`, grapple `range > flag_hit_radius`) are tested but not stated as invariants in the headers. (d) Nits: `renderer3d_impl.cpp` renamed a derived render constant to `k_turret_tower_half_height_mm` only to pass the plan's grep; grapple numbers are bound file-locally in `grapple.cpp`/`grapple_step.cpp` but read inline elsewhere (verbose `extension<weapon::Protector>(k_protector)->...`); `grapple_pose.hpp` spells `mm / mp_units::si::second` because a local `s` shadows the unit.
- **Suit-common-table leftovers** (PLAN-suit-common-table, merged 2026-09-26 `b39900b`; high pair, no fix round, one contract-gap round (preconditions, parse and decode contracts, spawn-marker suit byte now range-checked)). (a) Kernel identity with the CRTP kernel rests on the coder's uncommitted replay-hash patch (`replay_test` compares a replay only with itself); a committed golden hash would make such refactors checkable. (b) Targets still depending on `physics:types` with no physics include: `render:entity_visual_tuning_test`, `ui:attach_support_test`, `ui:event_log`, `ui:event_log_test`, `app:server_main`, `input:input`. (c) Hand-written suit lists and counts that could read `suit::k_suits`: `app/loadout_screen.cpp:120` (a local `k_suits` that shadows the table), `app/session.cpp` `spawnBots`, `serve/config_server.cpp` `loadoutTablesJson`, `tests/stress/stress_harness.cpp`, `render/entity_renderer.hpp` `k_suit_mesh_count = 3`. (d) Tests that still pin literals or hand-picked tolerances: `weaponPositionCount` == 2/3/4 (`physics/loadout_test.cc`), `CapsuleCenterUpKnownValues` (900/1000/1100), `StictionConstantsTest`, `GroundFrictionCoeffStaysClose...` (0.1/s), `ThrustAccelDecreasesWithSuitWeight` (an ordering no header promises). (e) `render/overcharge_visual_test` uses `PlayerState` but reaches physics only transitively. (f) `collision_performance_test` (10 ms wall-clock budget) failed twice under full-suite load in this series and passes alone; see "Flag-physics-2 leftovers" (e).
- **Client-actions leftovers** (PLAN-client-actions, merged 2026-09-26 `845d09c`; high pair, two fix rounds plus a developer-approved third; the tester's lossy smoke test found the in-flight late-action defect). (a) CLOSED 2026-09-28 `cf7e1cc` (PLAN-server-commands: a Welcome whose map generation differs is adopted as a map change, also in `stress_client`). Old text: `/map` to the map already loaded: the client does not treat it as a map change, refuses both Welcome copies as stale and, since its event generation stays old, drops every new-map `k_game_events` batch until a reconnect (pre-existing half on main; fix: bypass the staleness guard when the Welcome's generation differs, reset like a map change; `app/session.cpp` ~1728, ~1994). (b) Late actions landing on one tick are ordered by tick only within a kind: a late fire then reload, or cast then cut, can refuse the dependent action (documented in `step()`; acceptance 15 not met in that rare case). (c) The client-side generation drop rule and duplicate-Welcome idempotence live in `runClientThread` and private `StressClient` members, with no public seam, so only the host side is tested. (d) Pre-existing, now producing two authored actions: one input reused for two predict steps can double an edge (a double dash has no cooldown). (e) `melee_pressed` and `reload_pressed` are not latched in `LatchedInputBuffer`. (f) A degenerate aim point uses the server's own state for the fallback direction; a late `k_arm_throw` uses the item held when applied; a coasting `select_slot` edge is dropped. (g) A rejected predicted placement stays on the client until the next full snapshot. (h) `k_game_events` of 255 events is ~27 KB per datagram (fragmentation out of scope). (i) `server:game_server` now depends on `net:messages` (`loadoutChanges()` returns `AgentLoadoutEntryData`). (j) Equivalence was checked for in-time lists over every suit and weapon; bit identity with the pre-plan kernel is not claimed (the plan changes behaviour by design).
- **HUD-findings leftovers** (PLAN-hud-findings, merged 2026-09-26 `5fd677c`; two fix rounds: dash markers hidden by the value label (D3: values moved to the caption row), FOV wedge invisible on terrain (now a dark fill with haloed white rays, not the plan's "filled white"), speed value split from its unit; art critic, pictures `/tmp/unbound_sv/hud*/`). (a) A flag word tinted in the same colour as its line vanishes (a red-team player's own flag in a red "bad" line; announce band and event log); ownership is now carried by colour only, so this belongs with the colour-override and competitive-mode work (extends "Event-feed-polish leftovers" (b)). (b) On a user-authored narrow horizontal bar, the left-aligned name and the right-aligned value can overlap on the caption row. (c) The rail beam in flight has never been photographed (only the model); the `color_a_rail_vs_mortar.sh` scene now fires at 300 ms but the critic still saw no beam; check whether the arm-slot railgun fires on `fire` at all in the scene viewer. (d) The score bar's "has the flag" uses a private twin of `ui::flagWordSegment` because render may not depend on ui (plan claimed otherwise). (e) Nits: `drawBarElement`'s comment opens with "sits OUTSIDE the bar body", wrong for the speed bar; `scene_script.hpp` ~242 split flag text; a >100-column line in `color_a_rail_vs_mortar.sh`; `event_log.hpp` ~83 "/// rief" (pre-existing). (f) Art, pre-existing: HUD panels keep one pixel size from 720p to 1080p; the heavy's first-person mortar model covers the top-left under the minimap; the disc launcher viewmodel sits behind the key hints; the world-space CAPTURE label draws over the kill feed.
- **Projectile-pair-contacts leftovers** (PLAN-projectile-pair-contacts, merged 2026-09-26 `69913b5`; high pair, two fix rounds: fast pairs passed through each other (D4), then the rebound advance was unchecked against the map (D4 amended); closes "Weapon-behavior-everywhere leftovers" (f), the pre-overlapping pair freeze). (a) Pre-existing, now pinned: the pair pass's half-overlap push and the agent-pass `k_ball` push (`projectile.cpp` ~791) are not checked against terrain, because `resolveProjectileCollisions` has no map: a round resting on the ground and hit from above sinks up to a quarter of the pair's combined radius on the first contact tick (ball under mortar 150 -> 81 mm, then 41) and recovers on its next step (tested, D6); fix direction: a ground/structure clamp after the pair pass in `stepWorld`, or pass the map in. (b) Three-body contacts in one tick are approximate: a later pair sweeps the straight line from `prev_position` to wherever an earlier pair left the round. (c) The plan's AC3 wording ("no `hit_t` interpolation for a continuing round") no longer matches: mid-tick bouncing pairs stop at their `hit_t` points (D4). (d) The zero-length-normal fallback is unreachable (kept as the plan asked). (e) A chaingun round's inelastic share on a 5 kg ball is ~24 m/s per hit (same as main); PLAYTEST 666's "nudged" may look like a shove.
- **Flag-hit-volume-and-mass leftovers** (PLAN-flag-hit-volume-and-mass, merged 2026-09-26 `07181d0`; one fix round: rounds froze beside a planted flag after rebounding, and a grenade drifted through a flying flag (D7: partner's own restitution)). (a) The rail slug (50 m per tick) mostly misses the flag's thin patch and pole because the swept test is capped at 64 substeps (~781 mm steps against a 120 mm slab): the flag is hard to hit with the railgun. (b) The planted-flag obstacle pass runs after the agent pass and skips rounds already `should_despawn`, so a fast disc aimed at the pole's foot can explode on the ground behind it, and an agent behind the flag within one tick's segment is hit through it (same pattern as "Fast projectiles can tunnel past an agent above a ground hit"). (c) A heavy, barely bouncy partner (mortar, if ever in a bounce window) would not fully separate from a flying flag even with its own restitution. (d) Terrain collision still uses the pole sphere ("Flag-as-projectile leftovers" (a) stays open). (e) `projectile.hpp` forward-declares `FlagState` for the `std::span` default (include-cycle risk). (f) Test nit: the flying-flag separation test pins "within 3 ticks".
- **Loadout-weapon-cards leftovers** (PLAN-loadout-weapon-cards, merged 2026-09-26 `f23b625`; one fix round (a snprintf rounding defect caught by the tester), a contract-gap round, an art round (full-width focus frame, scroll-into-view)). (a) Menu polish (art critic taste): card titles share colour and size with their stat lines; numbers are not in a column, so comparing dps down the cards means hunting; the blade card "Melee: Melee" has no lines and looks like a placeholder; "Arm: N x Bouncy Explosive" below the cards looks like a malformed card; left column says "Slot 1", cards say "1:", capacity rows "1 sidearm". (b) Deltas are red/green only apart from the sign (colour-blind and colour-override risk). (c) The preview title colour is a copied literal of `render/hud.cpp`'s amber (no named palette constant). (d) `serve/config_server.cpp` ~1227 comment still says the browser weapon block mirrors `focused_slot`. (e) Pre-existing: menu UI does not scale with resolution (same pixel size at 1080p). (f) The arm-weapon card has never been photographed (no saved row with an arm weapon in the viewer config).
- **Server-view-policy leftovers** (PLAN-server-view-policy, merged 2026-09-26 `4563c69`; one fix round: a 2D-only no_slice host now clamps to y0, and a clamped session always announces the slice view as allowed). (a) On a no_slice listen host whose forced 2D→3D swap fails, `leave_mouselook()` re-clamps the whole served session to the host's slice via `GameHost::setConstraint`, so one host's GPU failure demotes every joiner to the clamped slice view (logged; design consequence). (b) A 2D-only no_slice listen host's own local `SessionInfo` (`runHostThread` `setSession`) carries `slice_view_allowed = false` while its session is clamped; harmless because `forcesMouselook` needs an unclamped session, but inconsistent with the host stamping. (c) `encodeSessionInfo`'s Doxygen does not give `map_name`'s length-prefix width (1 byte). (d) Nothing public copies the decoded flag into the client's `SessionInfo` (session.cpp ~1729; playtest-covered, PLAYTEST 681). (e) Test nits: the config test pins `bad_warnings.size() == 1`; host tests assume a cadence re-broadcast within 600 ticks.
- **Projectile-map-edge leftovers** (PLAN-projectile-map-edge, merged 2026-09-27 `58069d1`; one fix round: a round resting or rolling at the edge froze there until its fuse, now it crosses (a contact holds it in only if it moves it more than 2 mm from the crossing point or turns it back); D10: a round crossing the edge this tick still takes the direct-hit agent sweep). (a) On the crossing tick the proximity pass is skipped: a fused bouncy round past its bounce window grazing an agent near the edge does not detonate. (b) On the crossing tick a round that hit no agent skips the pair and planted-flag passes: two rounds meeting just inside the edge pass through each other. (c) A round whose stamp is cleared by a crossing-tick agent hit did not tick its countdown or hard fuse that tick (one-tick drift). (d) Within 2 mm of the edge a real ground or wall contact no longer wins: a bouncy round loses its bounce and falls through the terrain outside while fading, a disc flies on instead of exploding, a sticky round does not stick (AC2 hole; only near-vertical shots hit it). (e) The rail beam now runs up to ~0.5 km past the edge at full hold alpha (art critic: acceptable, more truthful; unphotographed, PLAYTEST 690). (f) Rounds past the edge ignore the ground and fall below the terrain line while fading (hidden by the fade for a lobbed mortar; a downward rail shot is the visible case). (g) A trail whose last snapshot came before stamp + fade lingers faintly for its own window (snapshot gaps only). (h) Clients drop an out-of-map round one tick before the server (fade is 0 then; same as lifetime). (i) AC1's "present for the whole fade" cannot hold for short-lifetime rows (railgun 100 ms); the implementation keeps lifetime expiry, the plan text over-stated it. (j) Tests: the MapEdgeRollTest cases may not fail against the pre-fix code (flatFloor heights and radii are whole mm); add a case with a non-integer ground or deck height at the edge; `WallBounceMatchesRestitution` now duplicates the structure-wall bounce test and nothing tests an edge-wall bounce of the flag beyond position; the old `stepWorld` "crosses an agent, then leaves the map" sticky-attach coverage is unit-level only. (k) Pre-existing (art critic): the disc trail is dark navy on the night sky and barely visible; fast-round streaks break into beads; large solid shapes (held weapon or arm models) cover the top corners of the first-person view in the scene viewer (check in game). (l) Nit: `left_map_at`'s doc says "the tick this round's centre left the map rectangle", but a stored whole-mm centre can sit exactly on the edge.
- **Client-session-fixes leftovers** (PLAN-client-session-fixes, merged 2026-09-27 `f0f87f1`; one fix round: Escape with a combo open did nothing because ImGui closes popups on Escape only with keyboard nav on (the plan assumed otherwise), now the loadout screen closes its combos itself; `runClientThread`'s contract documented and tested end to end). (a) Holding Escape with the loadout screen open over an M-opened map screen closes the loadout screen and then, by key repeat, the map screen (the map-screen Escape branch does not filter `event.key.repeat`). (b) A click outside an open combo and an Escape in the same frame's events cost one Escape press (harmless). (c) Transitions applied after the mouse-delta read (death, spawn confirm, spectator camera swap, closing via the window X) take effect on mouse capture one frame later. (d) Nits: inline `//` comments in `main.cpp` bodies and a plain `//` file comment in `app/mouse_mode.hpp` (GUIDELINES comment rule); session tests hard-code `GameHost(…, 256, 5)` and a 2 s wall-clock deadline; the pre-commit clang-tidy printed "mp-units/framework.h not found" for the new header-only library (tidy include path).
- **Tracer-visibility leftovers** (PLAN-tracer-visibility, merged 2026-09-27 `e9f1157`; one fix round: stale trails re-seeded after a local respawn (now `SessionView::round_epoch`), a joiner ledgering remote rounds from its predicted world so streaks overshot the target (D12: reconstructor remotes + own predicted rounds), the floor formula written twice (now `projectileTrailFloorRadiusMm`); art critic four batches `/tmp/unbound_sv/tracer/`). (a) On a joiner a remote round whose whole flight is shorter than the fire-event delay (about one RTT: close shotgun volleys, fast chaingun rounds out to tens of metres) is never observed and stays undrawn (pre-existing in the reconstructor; `observeRounds` \detail). (b) Art: side-on shotgun pellets at the 3 px floor merge into one hatched band of stepped edges (720p worst); the olive semi-transparent tracer is nearly invisible over light grey structures (colour and alpha pre-existing, relates to colour-override work); a dim notch behind the bright tracer head makes the head read as a detached dot; six 2-3 px specks stay at pellet impact points (check they are intended); the near end of the first-person pellet bundle is a 13 px rounded rod starting beside the gun model, not at its barrels (muzzle vs model mismatch, pre-existing); a held chaingun reads as one continuous laser. (c) Plan deviations kept: `EndedRound` is its own leaf `render:ended_round` with `k_trail_history_retention_ns` moved into it and four new allowed edges in `scripts/dependency_rules.txt` (AC6 said unchanged); the 3D tracer uses max(tapered radius, floor) instead of `projectileTrailRadiusMm` per sample; hover-mine heads are not floored; mp-units types (`Vec3Point`, `TickPoint`, `MilliMeterF64`) in render headers (plan-sanctioned, against GUIDELINES). (d) 3D beam caches are re-created and pruned every snapshot while the ledger still lists the beam round (churn, invisible). (e) The ended list is copied three times per frame and walked per snapshot in each renderer; unmeasured under sustained chaingun fire. (f) The scene viewer fills no round ledger, so rounds that end between frames cannot be photographed. (g) Nits: plain `//` comment above the retention `static_assert` in `visuals.hpp`; `round_ledger_test` pins same-tick ordering by ascending id (from `std::map`, documented). (h) Pre-existing art: the back camera shows no weapon on the suit; the side camera's held weapon floats beside the suit; the purple structure outline breaks into dashes at range and along the half-pipe's bottom edge; the `scene_viewer` nametag is illegible over bright sky.
- **Extract-0 leftovers** (PLAN-extract-0-game-package, merged 2026-09-27 `bc6f5c0`; two fix rounds, both on the kernel-identity scenario (D2 widened it, D3 added a capture), plus D1 clearing assertion 5). The kernel-identity hash `0x13d2a44498e66d6b` (`//src/unbound/physics:kernel_identity_test`) is the extraction series' guard; only an intended simulation change or a snapshot-serialization change may edit it. Known limits of its scenario: (a) the flag return timeout is set to 2 s in the test, so the 60 s `k_flag_return_default_ns` never enters the hash (server tests cover it); (b) `mine_gone` cannot tell a proximity trigger from a mine shot down; (c) `shock_hit` accepts shock damage from either the shock grenade or a shock mine row; (d) `mine_placed`/`mine_armed` were satisfied by the mine seeded at tick 0 (sent to the extract-1 coder as an assertion-only fix); (e) departures from the plan's scenario: six agents on two teams, a wall and two flag stands on `flatFloor`, a seeded box and a seeded mine with 1 s left to arm, throw held 60 of every 211 ticks, aim high until tick 500, the mine agent never jets or dashes. (f) `freshAgent()` is duplicated in `render/visuals_test.cc` and `tests/render_sim/beam_segment_step_world_test.cc`.
- **Extraction-series comment sweep** (collected from PLAN-extract-1 onward; one sweep after extract-6, not per plan). Comments and Doxygen that name the old physics paths of moved headers: `src/unbound/audio/BUILD.bazel:13-17` (now false: `physics:types` is needed only for `physics/projectile.hpp`), `physics/physics_world.hpp:544`, `physics/weapon_test.cc:212`, `physics/loadout_stats.hpp:16-17,154`, `render/visuals.hpp:191`, `serve/config_server.hpp:54`, `serve/config_server.cpp:2033`, `serve/config_server_test.cc:721`, `app/loadout_config.hpp:16,22`, `app/tutorial_boss_test.cc:241`, `config/game_config_fields.cpp:126,145`, `config/game_config.hpp:428`, `tools/scene_viewer/scenes/{shock_lance_a,melee_pitch_a,melee_pitch_b}.sh`; common's own `@details numbers mirrored from src/unbound/physics/...` lines in `unbound/common/weapon/{explosion,projectiles,weapons,magazine,melee}.hpp`. The moved common headers' Doxygen still names physics consumers (`stepMagazine`, `spawnFiredProjectile`, `physics/shock.hpp`, `contactRule`, `render/visuals.hpp`) — a leaf documenting its callers. `weapon_token_test` (now in common) tests `weapons.hpp` and reaches `weapon_table.hpp` only transitively. From PLAN-extract-2: `arm.hpp`'s `k_arm_spinup_ns` Doxygen ("weapon.hpp's ArmThrow"), `state.hpp:196`, `hud.hpp:21`, `game_server.hpp:158` ("(weapon.hpp)"), `render/visuals.hpp:412` (says the shield constants "stay in physics/constants.hpp"); `physics/weapon.hpp` keeps includes only the moved arm code needed, and ~17 files include it without using `firingPropertiesForWeapon` (transitive-include reliance: `keymap.hpp`, `renderer.hpp`, `serialization.cpp`, `loadout_config.cpp`, `tests/stress/stress_client.hpp`, ...); new `//unbound/game:*` BUILD deps sit unsorted at the top of their lists; `arm_test`'s `WeaponAndGrappleShareTheirOwnDedicatedThirtySecondReload` pins "30 s" in its name. From PLAN-extract-3: ~20 comments still say `physics/loadout.hpp` (`physics/state.hpp:179`, `render/hud.cpp:886`, `render/view_state.hpp:112`, `serve/config_server.cpp:1261,1289,1303`, `app/loadout_config.hpp:10`, `app/session.hpp:260`, `app/session_test.cc:265,637`, `app/main.cpp:867`, `config/game_config.hpp:248,329,424,427,432`, `config/game_config_fields.cpp:48`), `physics/weapon_test.cc:149` says `physics/weapon_rating.hpp`; `game/damage.hpp`'s `\detail` and `game/weapon_rating.hpp`'s file comment name old paths; `core/units.hpp:61-64` introduces a "Boundary helpers" set that lost `toNanos(NanosecondI64)` to common (whose moved line has no `@brief`, uses `std::int64_t`), and `docs/GUIDELINES.md:47` still says helpers live in `core/units.hpp` (developer's file); `game/loadout.hpp` has no comment saying why its `detail` block sits outside `game`. Dead or indirect deps: `app/loadout_config.cpp:8` includes `physics/weapon.hpp` unused — the only thing keeping `app:loadout_config` on physics; `physics/weapon.hpp` and `app/tutorial_director_test.cc` include `game/loadout.hpp` unused; `//unbound/game:loadout -> common:units` and `physics:types -> game:damage` are unused deps the plan asked for; `loadout.hpp` uses `toUnderlying` without including `common/enum.hpp`. From PLAN-extract-4: `game/loadout_stats.hpp:138` Doxygen and `serve/config_server.cpp:2034`, `serve/config_server_test.cc:809` name `physics/flag.hpp`'s `armCanHandleFlag`; `physics/flag_test.cc:17-18` still lists `armCanHandleFlag`; `app/session.hpp:19` includes `physics/flag.hpp` unused; files that use moved flag/deployable names only transitively (no direct `game/flag.hpp` / `game/deployable.hpp` include): `render/renderer.cpp`, `render/renderer3d_impl.cpp`, `render/hud.cpp`, `app/main.cpp`, `overview/overview.cpp` (so the depgraph shows no `overview -> game`), `server/slice_wars.cpp`, `physics/grapple.cpp`, `physics/flag_pose_test.cc`, `client/game_client_test.cc`, `physics/world_step.cpp`, `physics/deployable_step.cpp`, `physics/physics_world_test.cc`, `physics/replay_test.cc`, `server/game_server.cpp`, `tools/scene_viewer/{scene_viewer,scene_runner}.cpp`. `FlagThrowSpeedTest.EqualsTheArmThrowEnergyFormula...` stays in physics because `EXPECT_QUANTITY_NEAR` lives in `//src/unbound/testing` (moving `quantity_matchers` to `//unbound` would let it follow). From PLAN-extract-5: moved Doxygen `pose/flag_pose.hpp:29,56`; `physics/weapon_shape.hpp:670`, `physics/world_step.cpp:331`, `physics/state.hpp:238`, `render/entity_visual_tuning.hpp:100`, `render/renderer.cpp:1243,1298,1325`, `render/entity_effects.hpp:82,97,120`, `render/visuals.hpp:322` name `physics/{arm_chain,arm_pose,flag_pose}.hpp`; `render/renderer.cpp` and `renderer3d_impl.cpp` use `FlagPose`/`flagPoseAt` only through `pose/flag_pose.hpp`; `render/renderer.hpp:18` includes `pose/flag_pose.hpp` for a Doxygen mention only; `pose/flag_pose_test.cc:118` uses `k_flag_pole_height_mm` without including `game/flag.hpp`. `physics/flag_standing_pose.hpp` also owns `FlagPose`, the pose type of held flags too, which its name does not suggest. (The file comments of `flag_hit_volume.hpp`, `pose/arm_pose.hpp`, `pose/arm_chain.hpp` and the two plan-citing `detail` comments went to the extract-6 coder.) From PLAN-extract-6: `pose/weapon_parts.hpp:133` (`physics/arm_chain.hpp`), `physics/weapon_shape.hpp:27,30,143,398` (point at names now in `pose/`); the two `detail` comments in `pose/arm_pose.hpp:260` and `pose/flag_pose.hpp:100` say a nested detail "would make detail:: ambiguous" (it would hide, not be ambiguous; and there is no `pose` namespace) — reword to "the helpers keep their `unbound::detail` names, which headers outside pose already use"; the three mixed ForSlot cases in `pose/weapon_parts_test.cc` now carry `heldMountForSlot`'s (physics) assertions — check `physics:weapon_shape_test` still covers its arm-slot case alone.
- **`isDiscLikeProjectile` compares `k_disc` twice** (found 2026-09-27 by the PLAN-extract-6 reviewer, pre-existing, moved verbatim to `src/unbound/pose/weapon_parts.hpp:125`): `return kind == k_disc || kind == k_disc;` while its Doxygen says "`k_disc` or the shuriken". Either the shuriken shares `k_disc` now and the clause is dead, or a case is missing (a shuriken would then draw with the wrong shape).
- **`app/tutorial_channels.hpp` `TutorialDirectorInterface` is a second
  virtual-interface exception** (reviewer 2026-09-05): it breaks the
  `app:session` ⇄ `app:tutorial` target cycle (the director needs
  `makeSpawnState`). Accepted with its documented justification; the
  non-virtual alternative is extracting `makeSpawnState` into its own
  target — do that if a third exception ever appears.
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

- **`physics_world.hpp` still includes `constants.hpp`** — CLOSED 2026-09-04: already split into 2-/3-arg overloads with the default sourced in `physics_world.cpp`; the header excludes `constants.hpp` and says so (checked 2026-09-04).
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

- **Night9 leftovers** (2026-09-21, art critic and review; pictures under
  `/tmp/unbound_sv/night9` and `night9b`). (a) The flash is a darkening, not a
  light: the shell is a translucent dark-navy skin at the old 0.3 alpha, at
  25 m the block frame differs from the next by 18/255 on 4 % of the body
  (`g_far_side_1080/510.png`), and on a blue suit only the rim changes
  (`e_light_team2_side_720/510.png`), so a colour override to blue kills the
  cue. Same amplitude as the old permanent shell, but now it has to carry a
  message. Wants a follow-up plan: a rim brighter than suit and sky, not
  relying on hue contrast. (b) A shock hit's cyan overcharge rim swallows the
  shield flash in the same silhouette band; a blast absorbed by the shield is
  in no shot. (c) The shell does not enclose the arm and the weapon
  (pre-existing geometry). (d) The victim gets no shield-specific cue, the
  hurt ring is the same red (out of the plan's scope). (e) `step()` carries a
  new inline comment like its neighbours. Pre-existing, seen in the same
  shots: the centre announce stack draws through the nameplate and its bar;
  white digits on the filled light-blue shield bar; the shock blast's
  full-screen teal wash for about 150 ms; `scene_viewer --arm-item protector`
  with a throw places nothing, use `--deployables`.

- **Night6 leftovers** (2026-09-20, art critic and review; pictures under
  `/tmp/unbound_sv/night6` and `night6b`). (a) On an EXPLOSIVE hover mine the
  arm-flash and alert red equals the payload red: the armed mine is a
  featureless red ball (`hover_mine_c_alert/4650.png` of the first batch). The
  critic's most urgent item; needs a design answer (other value, or the cue
  elsewhere than the whole horizontal face). (b) The disc angles pop at the
  settle instant: the flying round uses `projectile.id`, the settled mine
  `deployable.id`. (c) Both periods share a 0.4 s divisor, so every mine runs
  the same shape sequence, only time-shifted. (d) The disc axes come within
  about 15 degrees of parallel every 1.1 to 1.9 s; unphotographed. (e) No shot
  beyond 9 m; edge-on the figure is a thin cross. (f) Taste: at range it reads
  as a payload-coloured ball like a thrown grenade; from above the brown body
  disc vanishes on dark ground. (g) New test code carries inline comments.
  Pre-existing: a yellow grid line drawn over the suit and floor ignoring depth
  in the viewer's front camera (`e_kinetic_front_1080`).

- **Night2-color-redesign leftovers** (2026-09-20, art critic and review;
  pictures under `/tmp/unbound_sv/night2` and `night2b`). (a) Overcharge
  recolours the arm-row pips cyan, so the payload is unreadable while
  overcharged and cyan pips mean two things (`render/hud.cpp` arm row).
  (b) Cyan is also the core faction's tertiary emissive in `csvs/` and sits
  next to the shield-border blue on a blue suit; decide before more shock
  visuals land (night8). (c) Explosive red is the dimmest payload after the
  0.65 body shading (lum 0.19 against 0.40 orange, 0.51 cyan). (d) Rail and
  mortar separate by brightness inside one hue family; no frame shows the slug
  and the shell together (shoot at 160-200 ms, not 250). (e) Minimap shot and
  blast dots stay flat orange: `OverviewShot`/`OverviewBlast` carry no payload.
  (f) `overcharge_visual_test` `DerivedFromTheSharedShockHue...` repeats the
  defining expression and cannot fail. (g) During the red arm flash a red core
  is invisible and an orange one weak; transient. Pre-existing, seen in the
  same shots: a camera inside an overcharged suit floods the frame; the mortar
  trail reads as a row of suit-sized ellipses; the kill feed clips at the
  right edge; blast spheres cover the crosshair at close range.

- **Chaingun-mass-mortar-unique leftovers** (PLAN-chaingun-mass-mortar-unique, merged 2026-09-20 `20f028b`, pictures `/tmp/unbound_sv/chaingun-mass-mortar-unique/`). Nothing the plan put on screen is wrong; the critic's picture findings are all PRE-EXISTING projectile/weapon presentation: (a) a fresh shell's trail starts 1.5-2 m beside the shooter with empty space between (same in `/tmp/unbound_sv/chaingun-tracer/cg_m_side/500.png`), so no picture shows a round leaving the muzzle; looks like one tick of path missing; (b) a flat, unlit, hard-edged rectangle in the projectile's colour hangs at shoulder height ~1.2 m beside the shooter 50 ms after a shot (green for the mortar, gold for the chaingun, absent when idle): probably the trail's first segment drawn as a screen-facing quad; repro: `--suit heavy --weapons melee,pistol,chaingun_s,disc_launcher_m,mortar --camera side --distance 8000 --do "switch:4@0,fire@100" --at 100,110,120,140`; (c) from the side the held mortar is a thin bar ~90 % hidden by the torso; (d) QUESTION: in `mortar_two_shots_*` the heavy's shield is full at 150 ms and nearly empty at 1950 ms with no enemy in the scene -- its own shell's 12 m splash in the 16 m test box, or a shell detonating before its arming time; check the scene trace's damage events; (e) the loadout block prints rate 0.56/s and dps 667 although 0.56 x 1200 = 672: two decimals hide the 1.8 s cadence (print the cooldown or a third decimal); (f) loadout form: ragged value column, and the panel does not scale with resolution. Code-side: (g) the plan's acceptance line about a "0.6x knockback on a stationary agent" described nothing that exists (only `k_test_ball` pushes agents); `resolveProjectileCollisions`' Doxygen now says so; (h) `ChaingunRoundTest.MatchesChosenConstants` pins the literal 0.15 kg against the plan's "do not test the new numbers", following that file's convention (reviewer: nit); (i) the round's mass is stated in `projectile.hpp` and in the `projectile_properties.hpp` table, kept equal by a test (pre-existing duplication); (j) the last fix commit (comments only) was checked by the orchestrator, not re-reviewed.
- **HUD-overcharge-ring leftovers** (PLAN-hud-overcharge-ring-and-minimap-fov, merged 2026-09-22 `0f02577`, pictures and `shoot.sh` under `/tmp/unbound_sv/hud-overcharge-ring/`). DEVELOPER DECISION: (a) art critic: during an overcharge the damage bearing arc can never show, because the damage peak `k_hurt_ring_peak_alpha` 0.45 is below the overcharge floor `k_overcharge_ring_alpha` 0.6 and the vertex rule is `max(damage x arc, overcharge)`; the plan's sentence "directional damage during overcharge still brightens its arc" does not hold (a heavy shot during its 3.2 s dash overcharge gets no hit direction); raise the damage peak, lower the floor, or add rather than max (`render/hurt_ring.hpp` `hurtRingVertexAlpha`). Other: (b) at 720p the ring's top runs under the centre event text, now for up to 3.2 s (taste); (c) the FOV wedge is ~8 px long at the light's glyph size and does not scale with resolution (taste, PLAYTEST 603); (d) the viewer's `--camera side` is a third-person orbit, not `ViewMode::k_side`, so no picture shows the single tick in the slice view, fly camera, followed remote, map-select or 2D (PLAYTEST 603); (e) pre-existing: the viewer glyph and its rays are clipped at the minimap panel edge when the ego leaves the map bounds; (f) pre-existing: HUD panels keep their 720p pixel size at 1080p while the hurt ring scales (see "Loadout-screen-v2 leftovers" (b) for the same family); (g) test nits left: an inline comment in `hurt_ring_test.cc` and `minimap_layout_test.cc`, a hand-written `k_pi`, hand-written max/clamp in `hurtRingVertexAlpha`, and `parseSceneArgs`'s error list does not name the `--fov` error.
- **Hurt-ring leftovers** (PLAN-hurt-ring, merged 2026-09-20 `2f7ce04`, pictures `/tmp/unbound_sv/hurt-ring3/`, earlier `/hurt-ring2/`, `/hurt-ring/`). DEVELOPER DECISIONS, measured by the art critic: (a) under sustained chaingun fire (a hit every ~70 ms) the ring is a steady glow, not a pulse: the age never passes 17.5 % of the 400 ms window, arc alpha 0.32-0.38 for the whole burst (peak-to-trough 1.47:1 at ~14 Hz, was 1.21:1 with the linear fade) -- a shorter `k_hurt_ring_duration_ns`, a lower sustained level, or accept; (b) over bright sand 0.45-alpha red is salmon (213,139,119) and the cue is gone after ~150 ms (on dark sky ~250 ms); (c) the bright arc flips a third party's blue suit to maroon ((60,96,151) -> (126,82,109)); the shooter itself is rarely under its own arc because the arc is a compass bearing, not a screen position; (d) the ring's red is team 1's red and `k_banner_bad_color`'s family, its yellow is team 3's gold, and it shares its red with the hit marker ("I hit" vs "I was hit" differ only in shape); not wired to any colour override; (e) no competitive variant, size or off switch (the plan excludes a HUD layout element); (f) at 1280x720 the ring's top reaches the centre announcement stack (a red name over a red arc), at 1920x1080 it does not, because the ring scales with height and the text does not; (g) in third person the ego's own red suit sits inside the annulus at the bottom and mimics a second arc. Other: (h) `shock_behind/1200` does not show "ring gone, overcharge still running" (both have ended by then); (i) reviewer nits: a broken line in `resolveMeleeHits`' Doxygen (`physics_world.hpp` ~L359); `hurtRingRadialFactor` says nothing about t outside [0,1] (no caller produces it); (j) the fix rounds' new pure function and fade were tested by the coder and audited by the reviewer, not by the tester; (k) "several sources in one tick: last hit wins" is the plan's Out list and undocumented; (l) pre-existing: over the testbed's bright ground the whole HUD loses contrast (kill feed, fps).
- **Overcharge-visuals leftovers** (PLAN-overcharge-visuals, merged 2026-09-20 `d567eee`, pictures `/tmp/unbound_sv/overcharge-visuals2/`, before the fix `/overcharge-visuals/`): (a) critic, artifact, should-fix: at close range the yellow ring is cut where ground or other geometry is nearer than the far side of the inflated shell -- the bottom arc is missing and the shield's pale blue shows there (`enemy8_blue_1920x1080/550.png`, `ego_third_1920x1080/550.png`); expected also for a suit in front of a wall or on a slope (no shot). Cause (reviewer): the outline pipeline depth-tests against the whole opaque scene, not the body alone (`render/entity_renderer.cpp` `m_outline_pipeline`). Proper fix: stencil the body during its opaque draw and let the outline pass test stencil-not-equal with depth ALWAYS (the entity pass has no stencil channel today); a negative depth bias is a partial mitigation; `addOutlineCapsule`'s Doxygen should state the limitation; (b) on a gold (team 3) suit the ring has about half the contrast it has on blue; (c) the ring merges with the suit's own yellow thruster panels; (d) at 25 m the ring is 1 px at 720p (2 px at 1080p): legible in a still, unproven for a single 150 ms window in motion; the nameplate's health bar is far more salient than the suit at that range (pre-existing); (e) the railgun's active-slot outline in the arm row is not dimmed while overcharged, the non-railgun arm's is; (f) the 2D border is unpictured and is an opaque ring, so 2D and 3D may differ in loudness; (g) a custom HUD without energy bar, arm bar and weapons element shows no HUD cue (by design); (h) critic: a future colour override or competitive flat-colour mode must treat `k_overcharge_color` as a reserved role colour (team 3 gold is nearly the same hue); (i) scene_viewer: a bare `dash@<ms>` does nothing, a dash needs a direction held (`move:f:60@480,dash@500`); undocumented in the scene grammar; (j) pre-existing per the critic: a remote agent's nameplate clamps onto the kill feed when the agent is close or off-frame; the centre message block draws over the suit in third person; suits cast no ground shadow; (k) still open from PLAN-overcharge-state: the throw-swing animation plays while nothing leaves the hand.
- **Event-feed-polish leftovers** (PLAN-event-feed-polish, merged 2026-09-20 `19380b2`, pictures `/tmp/unbound_sv/event-feed-polish2/`, before the fix `/event-feed-polish/`). DEVELOPER DECISIONS, both from the plan's Design and measured by the art critic: (a) the weapon tint collides with player-name colours: victim "bot_medium" (63,140,255) and "disc" (51,102,255) are one colour at 12 px where the weapon word used to be white; every team hue has a near-twin in `world/projectile_palette.hpp` (team 2 blue/disc, team 3 gold/chaingun, team 4 green/mortar, team 1 red/test_ball and bolt_ex); (b) the team-tinted "flag" is invisible inside a same-hued tone: team 1 (0.95,0.30,0.25) vs `k_banner_bad_color` (0.95,0.35,0.30), team 4 (0.35,0.85,0.45) vs `k_banner_good_color` (0.35,0.95,0.35); since "your/enemy" is gone the tint is the only carrier of whose flag it was, and for two of four teams it carries nothing -- palette work or a different carrier; (c) three vocabularies on screen at once: score bar "has the blue flag", banner "enemy flag was taken", feed "grabbed the flag" (plan-deferred). Other: (d) a standing carrier hit by a shock shows "X dropped the flag" and "X grabbed the flag" in one batch (both true; the re-grab is "Shock-payload leftovers" (d)); (e) the plate's bottom edge steps 22 px whenever a line arrives or expires -- unjudged in motion; (f) the oldest centre announcement goes nearly black over bright ground now that its outline stays opaque (taste); (g) pre-existing: the `ms` / `fps` readouts have no halo and wash out to ~1.3:1 over bright terrain; (h) reviewer nits: scene_viewer's `--match` feed and announce lines are hand-written literals that can drift from `eventLogLineFor`; `ThrowingTheFlagFires...` drives the throw with `k_arm_spinup_ns` / `k_arm_throw_swing_ns`; the palette tests depend on the float-to-byte truncation; (i) critic: up to four hues in one feed line is loud for a competitive config, and the tint resolver reads the canonical palettes, so a future local colour override must treat the feed as a consumer; (j) flag lines now appear in roam free play too (intended by the plan).
- **Rail-idle-and-crosshair leftovers** (PLAN-rail-idle-and-crosshair, merged 2026-09-19 `bf75a48`, pictures `/tmp/unbound_sv/rail-idle-and-crosshair/`, `rail-idle-r2/`, `rail-idle-before/`): (a) DEVELOPER DECISION: the cap is the held pose's top z as the plan's Design says, which leaves the idle tip ~0.1 m (light), ~0.3 m (medium), ~0.38 m (heavy) above the capsule top, while the plan's playtest text and the scene scripts `arm_e_railgun_back_idle.sh` / `arm_j_railgun_idle_side.sh` call a tip above the helmet wrong -- retune `idleArmWeaponTopZ` per suit or correct the three texts; a world-z cap also reads higher in the third-person view because the weapon is nearer the camera; (b) critic, artifact: on the heavy with the default loadout the idle arm grazes the stowed disc-launcher box (depth order flips between elbow sphere and forearm in `idle_side_heavy/300.png`); vintage unknown -- compare with main before `bf75a48`: `--suit heavy --arm-item weapon --camera side --distance 4000 --at 300`, no `--weapons`; (c) in profile the stowed rail floats 0.15-0.6 m behind the back, attached only to the hand (placement from PLAN-weapon-presentation); (d) the idle railgun is a thin bar in the beam's own cyan -- may read as a beam fragment at range, no shot beyond 4 m; (e) the crosshair's centre mark (`rail_dot`, radius 1 border 2) rasterises as a 5x2 px slanted dash and is darker than a bright line behind it; the ring was only shot at 720p over dark sky; (f) `--camera top` shows only the crown of the head at this distance (useless for back-stack checks); (g) reviewer nits: no byte-identity pin for the held pose (argued from the code path), parameter named `aim_dir` instead of the plan's `heading`. Critic taste: HUD fps/ms counters sit on the held railgun in first person; orange ammo pips on a cyan weapon.
- **Rail-beam-visibility leftovers** (PLAN-rail-beam-visibility, merged 2026-09-19 `dcd00ad`, pictures `/tmp/unbound_sv/rail-beam-visibility3/`): (a) art critic, should-fix: the translucent beam loses to the grid overlay -- a 1 px gap at every grid line it crosses (12 on the viewer box); unsized on real terrain grid/height lines, pre-existing draw order in `render/renderer3d_impl.cpp` `drawBeamTrail`, newly visible because the beam now lives 1.5 s; (b) critic, should-fix: held railgun model, nameplate bar and beam are three teal shapes stacked at head height (weapon and beam share RGB `(33,157,166)`); the critic also reads the held railgun as drawn above the helmet instead of in the hand in `--camera side` (side forces the rendered yaw, so pose and shot disagree by 90 degrees there -- check in game first); (c) no picture of the beam's far end, of a real map (`--map rolling_hills` fails: `maps/rolling_hills.fpsmap` not found when the viewer runs from a worktree's bazel-bin), of a remote shooter or of the 2D backend -- PLAYTEST §CG; (d) the viewer renders only at `--at` times and a rail slug lives one tick, so a scene must list the fire ms in `--at` or no beam is ever cached (`arm_b` fixed in `6e34d7c`; worth a viewer-side fix: render every tick, capture at `--at`); (e) comments in scenes `arm_c/arm_g/arm_h_railgun_*` still describe the old linear fade; (f) `jet:<ms>` does not lift the agent in scene_viewer or scene_trace (z stays 0 for 1800 ms, coder's trace; not root-caused); (g) reviewer nits: a beam-kind round with `despawn_requested` that exhausts `k_max_catchup_ticks` without ending is undocumented (cannot happen for the 100 ms slug); the reconstructor constructor lacks a `\brief`; `IsBeamTrailProjectileTest` lists 6 of 9 kinds (full coverage lives in `projectile_properties_test`). Critic taste: constant screen-space beam width gives no range cue; from behind the shooter the beam is ~50 px.
- **Grapple-rope leftovers** (PLAN-grapple-rope, merged 2026-09-15 `e6f7c27`; item (b), the bare-double fly-off speed, closed 2026-09-26: it is `Grapple::flyoff_speed`, `MilliMeterPerSecondI32`, pictures `/tmp/unbound_sv/grapple-rope/`): (a) no scene-viewer picture of a bend or of the three-bend cut: `--box` takes one structure; multi-box CLI plumbing in `scene_script` is the missing piece (the wrap is pinned by `replay_test` only); (b) `k_grapple_flyoff_speed_mm_s` is a bare double, not an mp-units alias (reviewer; render-facing borderline); (c) the cord's player end is the arm hand behind the body, so the cord runs through the torso and the retracting hook is swallowed by the chest, and the player end whips with the throw follow-through — pre-existing on main, PLAN-weapon-presentation moves the end to a muzzle; (d) all three cord states share one hard-coded magenta with no per-player colour hook; (e) the fly-off is a rigid 40 m segment sliding away — a trailing, shortening rope would read as a rope (taste); (f) no real-map contrast shot judged (`miss_sky_map/` exists, unjudged); (g) PRE-EXISTING ARTIFACT: every scene-viewer `--box` scene shows a solid dark blue-grey triangle ~0.3 m across hanging ~1.8 m in front of the suit at chest height before any cast (`attached_box_side/150.png` at ≈(685, 358)) — unexplained geometry, present on main.
- **Grapple leftovers** (art critic + reviewer 2026-09-13, PLAN-grapple-physics `461f37d`, pictures `/tmp/unbound_sv/grapple2/`, `/grapple3/`): (a) the cast lands ~8–11° below the crosshair at every range (11.1° at 4 m, 8.4° at 25 m — angular, not hand parallax; `first_far/1000.png`): at 25 m the hook hits ~3.7 m under the aimed box; pre-existing cast geometry, now the tool's main usability flaw; (b) once the pull ends at contact the whole cord is 2–3 px inside the arm cluster (`tether_swing2/2000+`) — you cannot see you are still hooked; a hook head / taut-slack look (plan's Out list); (c) the swing, the hard stop and the cut have no viewer picture (the cut is in `grapple3/arm_d_grapple_line/2050.png` — gone — but the tension frames are static); the `tether_up` scene's jet action produced no motion while the same case passes in `grapple_step_test` — a viewer scripting quirk to check; (d) cord colour (≈ 200,40,165) is hard-coded and in neither faction palette; (e) from the near side the cord appears to leave the torso, not the arm (`grapple/cord_side/3000.png`); plan's Out list: reel in/out, damage-cut/tension-snap, hooking a home flag, hook-grabbing a flag, flag drag in flight, terrain/region walls as targets, a scripted swing scene. Also the closing half of "Arm-alternatives leftovers" (d) (the 1–2 px hairline at 12 m) — the width clamp keeps ≥ 2 px at 30 m in 1080p.
- **Scene-trajectories leftovers** (PLAN-scene-trajectories, merged 2026-09-16 `949a4dd`): (a) `--deployables` fixtures are cosmetic only — a trace that needs deployables wants them promoted into `world.deployables` (a real physics change: collidable); (b) the plan's own example combined `--verify-determinism` with `--trace -`, which its grammar forbids — plan wording; (c) `grenade=` tokens on `--agent` fall back silently to bouncy:explosive (the token helpers' contract), unlike `weapons=` which rejects unknown names; (d) the ego's grenade still comes from `resolveLoadout` (saved config), scripted agents from `grenade=` — a latent asymmetry for `--loadout ≥ 1` scenes; (e) the viewer's older gaps stand: the ego is placed at the map origin (a `--spawn-xy` now exists — use it to frame a real base for "Structure-outline leftovers" (a)), one `--box`, `--camera top` framing.
- **Session-view leftovers** (PLAN-session-view, merged 2026-09-16 `052a2cd`): (a) main.cpp is ~2820 lines against the plan's "< 2000" — the remaining orchestration (input handling, ImGui menus, spawn funnel, view-mode switching, `FrameScene` composition) needs its own plan naming what moves; (b) `session_derivations.hpp` duplicates `k_chat_line_hold_s`/`k_chat_line_fade_s` by value (same precedent as `event_log.hpp`: `ui` may not depend on `render:common`) — a shared leaf for these two numbers would end the duplication; (c) the unknown-name fallback is now "agent <id>" everywhere (was "player <id>" in two places); (d) `chatOverlayLinesFrom` takes `stats` for the sender's team (not in the plan's sketch); (e) the render thread no longer sees the two mid-tick world publishes (respawn rebuild, `/map`) until the tick's end — by design, verify nothing flickers (PLAYTEST §BX).
- **Structure-outline leftovers** (PLAN-structure-outline-union, merged 2026-09-16 `48785ec`): (a) NO PICTURE: the scene viewer places the agent at the map origin and takes one `--box`, so `dangerous_crossing_t2`'s three-box base and the tutorial's plate-on-pylons could not be photographed — a viewer position/look-at flag (or a multi-box list, cf. "Grapple-rope leftovers" (a)) is the missing tool; PLAYTEST §BW carries the check; (b) partial suppression along an edge is not expressible (an edge half covered keeps its whole line — plan's Out list); (c) arc shells as coplanar partners (a box meeting a pipe wall keeps its edges); (d) outlines against terrain ("Structure style leftovers" (c)) untouched; (e) two float guards (`1e-9` degenerate edge, `-1e-6` polygon side) are literals in `pointOnFacePlaneAndInside`; (f) plan wording: "a wedge's sloped face against a box's coplanar sloped face" is impossible (a box has no sloped face); tested as two end-to-end wedges.
- **Weapon-presentation leftovers** (PLAN-weapon-presentation, merged 2026-09-16 `2b9dab2`, pictures `/tmp/unbound_sv/weapon-presentation/`; art critic one round + orchestrator re-shoot): (a) CLOSED 2026-09-19 by the developer's hand-tuning `c30b9b6` (barrel draw radius 12 → 30 mm; envelopes regrown in `506910c`) — was: DEVELOPER CALL: 12 mm barrels are ~4 px at 3 m and sub-pixel past ~20 m, and the spin is no longer readable (`weapons_c_chaingun_l/700 vs 740` differ by 260 px) — the draft's "too thick" overshot; a cluster that reads at 20–30 m wants thicker barrels or a darker muzzle ring; (b) rounds spawn at the ring's topmost point, spin-independent, so with 5 barrels the trace usually starts between two barrels (`weapons_b_chaingun_m_firing/700.png`); (c) the 5 % patch is reached by clipping at the top edge — reads as a blue slab, not a flag; the pole and patch do not read as one object; at +30° the patch is 12 % across the centre-right; (d) the stowed railgun stands ~1 m above the head and crosses the nameplate/health bar, and its cyan abuts the cyan bar at 8 m; (e) the stowed mortar covers the left shoulder thruster; (f) the grapple's grip target pull-back (500 mm) exceeds the chain reach on medium/heavy at some aims — the drawn arm stops short of the launcher's rear face (reach-sphere fallback; the muzzle and cord are exact); (g) the first arm segment's flat cylinder cap at the root, floating off the back — still open (needs visual iteration); (h) taste: stowed railgun silhouette ≈ flag carrier at distance; the heavy's back is a pile of coloured boxes in profile; held non-arm weapons float 1.5 m in front of the body with nothing connecting them (pre-existing, now more visible); the attach-indicator arrow draws in HUD-less viewer scenes; (i) absences: no release-height re-shot after the fix, no stow top view, no railgun-held first person, no flag through the chase camera; (j) reviewer nits: `projectedPatchFraction` allocates (metric/test only, say so); `detail::clipConvexPolygon`/`convexPolygonArea` lack `\pre`; arm-slot weapon parts drawn with spin 0; no stepWorld smoke for "cast origin == grappleMuzzlePoint" because the cast's aim derivation is undocumented in a public header. Closed by this plan: "Arm-kinematics leftovers" (a)–(c) (release height, idle hand on the railgun, hand colour); "Flag-physics leftovers" (d) (patch ~11–16 % → ~5 %); "Arm-alternatives leftovers" (e) (railgun no longer in the back stack).
- **Arm-kinematics leftovers** (PLAN-arm-kinematics, merged 2026-09-15 `51926be`, pictures `/tmp/unbound_sv/arm-kinematics-r3/`; art critic two rounds): handed to PLAN-weapon-presentation in its brief — (a) the release target is z-clamped to the head band while `throwOrigin` sits above the head, so the grenade leaves 180/347/513 mm (light/medium/heavy) above the hand; (b) the idle hand parks on the stowed back-stack railgun and hides it; (c) the hand is the same colour as the joints — once an item hangs off it, it must be distinguishable; (d) the first segment shows a flat cylinder cap at the root and floats ~0.1 m off the back. Not handed off: (e) the arm sweeps through the back-stack weapon boxes mid-cycle (real interpenetration, `heavy_back/660.png`); (f) the throw port is 0.7 m out in open air on the heavy (`k_throw_origin_right_mm` × scale) — the throw reads as a sideways fling and the silhouette widens to 1.6 body widths at release (taste); (g) scene viewer `--camera top` frames the suit half off the bottom edge with the arm out of frame — a viewer defect; (h) no far-distance (20–50 m), flag-carry or 2D-backend arm picture exists; (i) the grenade's afterimage ribbon extends backwards past its spawn point (pre-existing effects); (j) reviewer nits: `utilityArmSpec`/`armPhaseSpec` lack `\pre suit_scale > 0`; (k) two tests depended on the old low cast origin and were re-aimed (`grapple_step_test` swing scenario, `physics_world_test` tap cast) — a third may exist. ISSUES "Models v3 leftovers" (a) (bead chain on the Heavy) is CLOSED by the suit-scaled joints.
- **Arm-alternatives leftovers** (art critic 2026-09-07, `/tmp/unbound_sv/arm-alt3/`): (a) CLOSED 2026-09-08 (findings phase 2: the beam from the muzzle along the fired velocity, verified on `rolling_hills`). New from that pass: (a2) the ego's own beam starts 0.3 m from the first-person camera and fills the right-centre quadrant as a cone for 1.5 s — start the ego's beam a metre or two out, or clip it near the camera; (a3) a shot fired dead away from the chase camera is edge-on and invisible — a hitscan tracer wants a minimum screen width or a small lateral muzzle offset; (a4) the scene viewer's `aimTargetFor` synthesises the aim target at foot height 10 m out, ~9° below the crosshair — scenes cannot show a beam ending on the crosshair. (b) The railgun body is the same cyan as the team plate, the visor/hand emissive and the slug's effect colour; at nameplate height it reads as UI and would not survive a colour override. (c) CLOSED 2026-09-21 by PLAN-prenet-visual-fixes `b3a4a56` (rail pips in the rail hue) — was: the arm row draws the ammo pips and the 1.5 s reload sweep in two tints of the same orange. (d) The grapple cord is a 1–2 px hairline at 12 m. (e) `arm_e_railgun_back_idle` cannot prove the holstered railgun sits on the back stack (index 5) rather than a side mount — the back camera shows the same face as third person.

- **Deployables leftovers** (art critic 2026-09-07, `/tmp/unbound_sv/deploy2/`): (a) the protector's barrel reads as a nub/door handle at eye level (foreshortened at the scripted aim); a broadside read needs more length past the dome or muzzle articulation. (b) Deployables carry no team/faction colour — `deployableColor` is a grey→red hit-point ramp, so an enemy turret is the same blue-grey as a friendly suit at range and a damaged FRIENDLY turret turns red (the "red = enemy" override colour). (c) CLOSED 2026-09-07 — the protector's shell is a cylinder+sphere hugging tower and dome. (d) The one-pip arm row has the shape of a weapon ammo bar; mid-refill a half bar may read as "half a protector". (e) The checked-in `deployables.sh` scene puts the barrel behind the agent's held weapon — the side camera is the shot that shows it. (f) The chase camera clamps at 20 m so no viewer shot shows a deployable at 40 m+; playtest. (g) PARTLY CLOSED 2026-09-19 `370b755` (PLAN-mine-behaviour: dark brown body, arm flash, alert blink) — what remains is in "Mine-behaviour leftovers" (a)–(d). Was: Mine: armed vs unarmed is invisible and it is exactly the colour of an in-flight grenade. (h) CLOSED 2026-09-19 `81b3dc1` (header rewritten in `physics/`) — was: `loadout_stats.hpp`'s `\detail` still says `grenade_count is grenadeCountForSuit(suit)` and ignores `arm_item` (tester).

- **Bounds grid leftovers** (art critic 2026-09-07, `/tmp/unbound_sv/oob*/`): (a) third person at the edge — the camera sits in the boundary plane 5 m behind the suit, so wall fragments between camera and suit paint yellow over the player's own body; the 1.5 m camera-clear fade does not reach them; fix by comparing each fragment's camera distance against the focus's camera distance (fade what is nearer than the ego) in `bounds_grid.frag`. (b) The grid draws over the player's translucent effects (thruster plume, and by construction explosions/shield shells) because the bounds pass runs after entities with depth test only — order or blend fix in `renderer3d_impl.cpp`. (c) The last metre flush against the plane in first person is a few stray lines with no cell structure (edge-on view); the void does the reading. (d) Nothing marks a corner: the perpendicular face is edge-on, so a corner reads as "fence left, open void right". (e) From a steep camera the vertical face projects over the terrain and a bright line appears metres inside the real edge (honest perspective; taste). (f) Default yellow is a deep-faction primary and matches the suit's hip panel hue; per-map authorable. (g) `k_min_line_width_mm` in the shader carries a `k_` prefix without a source comment.

- **Overview/minimap min-max normalisation crushes bimodal terrain** (coder 2026-09-06): on `tutorial` ~45 % of the 48×48 samples sit at −44..−39 m and the rest at +9..+23 m, so the first half of the course is near-white and the valley near-black in the minimap and the map-select preview. A percentile clip does not help; a rank/equalised mapping does but breaks `overview_terrain_test`'s min→0/max→255 contract across three consumers — needs its own plan (contour/legend redesign of `world/overview_terrain`). Backlog candidate for the developer.
- **The valley renders near-black** (art critic 2026-09-06, `/tmp/unbound_sv/tutorial-findings2/valley_side/8000.png`): floor, pylon face and off-map void are within a few levels of each other, separable only by wireframe lines; a player who falls in sees an unlit box. Ambient/fill lighting in `render/renderer3d_impl.cpp`.

- **Tutorial map reads flat head-on** (art critic 2026-09-06, worktree-tutorial-pass2 shots `/tmp/unbound_sv/tutorial-pass2/`): from the ramp top and from the valley floor the cliff lip, the ledge, the 50 m wall and the tunnel mouth are one grey-beige field with no value separation between terrain and structure or structure and structure; the 52 m wall carries no scale cue beyond the faint 2 m grid; under the corridor/arena roof the world is two near-black tones. Geometry is right (verified in the heightmap); this is shading/material work in the 3D backend (`render/renderer3d_impl.cpp`, terrain vs structure tint, wall banding, interior ambient).
- **Minimap-symbols leftovers** (PLAN-minimap-symbols, merged 2026-09-20 `e11b49c`, pictures `/tmp/unbound_sv/minimap-symbols3/`, before the fix `/minimap-symbols2/`): (a) critic, should-fix, out of the plan's scope: the EGO light reads as a tadpole, not a dot -- the white 1.5 px heading tick starts at the disc centre and runs 2.5 x radius (~16.7 px), fusing with the 2 px dot; start the tick at the disc rim (`render/hud.cpp` `drawOverviewAgentSymbol` and the two renderer twins); (b) the ego's team ring (r 6.67) and viewer ring (r 8.2) sit 1.5 px apart and read as one two-tone rim; (c) pre-existing: on map-select the heavy inverts to a white disc with a dark H (bar thickness scales with that screen's symbol scale while the disc sits at the 8.5 px floor); (d) the HUD minimap corner is byte-identical at 1280x720 and 1920x1080 because the HUD font does not scale, so the em floor does not answer "Minimap-again leftovers" (e) below; (e) the agent disc fill (luma 41) is invisible on the darkest terrain cells (42-50); (f) medium's bar is vertical, heavy's two are horizontal; (g) reviewer nits: `serve/config_server.cpp` ~L1688 `suitRadii = [3, 4, 5]` is a second source of truth for the browser watch canvas; a test comment says radius 10 where the code uses 8 (`minimap_layout_test.cc` ~L313); the "Art round 1" block in `minimap_layout.hpp` still says the dot is "legible at any size" (corrected three lines below); (h) the 2D renderer's bird's-eye symbols have no picture (the viewer links the 3D backend only) -- PLAYTEST §CM; (i) scene_viewer `--map <name>` only resolves when the compiled file is `<name>.fpsmap`; `rolling_hills` compiles to `rolling_hills_1600x1600.fpsmap`, so pass a full `.fpsmap` path (`bazel-bin/maps/testbed.fpsmap` works from any worktree) -- this also answers "Rail-beam-visibility leftovers" (c).
- **Minimap-again leftovers** (art critic + reviewer + tester 2026-09-13, PLAN-minimap-again `a0c677c`, pictures `/tmp/unbound_sv/minimap3/`): (a) minimap structure footprints take the map's `StructureStyle` fill, so their figure/ground depends on map authoring (dc: 3 px grey squares barely off the terrain; rolling_hills: saturated magenta lines under the viewer) — wanted: a fixed subdued contrast under the agents on every map; (b) the map-select terrain lost all hue with the contour lines (90 % greyscale shader constant) and no longer matches the green/tan HUD minimap of the same map; (c) the centred steps-1/2 prompt is centred on the window while the map is offset left, so it covers the map's centre on dc (the crossing) — align it to the map rect; (d) the carried flag's pennant sits on its carrier's glyph and its bright mass reads ~100 m north of the true position at minimap scale; (e) the minimap stays 180 px at 1080p so every glyph is relatively half the size (HUD-config design); (f) the viewer cannot seed extra bots, so "two suits on one minimap" and the team variant of the funnel panel, the column prompt with the button, zoom/pan, the north-up 2D bird's-eye and the browser watch canvas are playtest-only (§BK); (g) pre-existing: rolling_hills' procedural terrain shows a repeating diamond lattice now that the contour lines no longer mask it; a dc bridge slab floats with a corner in the sky (`inplay_minimap_dc_1080`); a flat blue rectangle clips into the top-right corner behind the ping/fps text in first person; (h) the critic's dihedral correlation puts the drawn dangerous_crossing_t2 terrain at rot90 to its source PNG (0.79 vs 0.42) while the hand-authored tutorial matches identity — either the classic importer rotates on purpose or a ported map is 90° off; worth checking against `raindance_t1`/`dangerous_crossing_t1` orientation notes.
- **Minimap normalises height to the map's min/max and draws no structures** (structures half CLOSED 2026-09-13 `a0c677c`, PLAN-minimap-again; the normalisation stays open) (pre-existing, aggravated by the −36 m valley): on `tutorial` the right 45 % is black. `render/hud.cpp` `drawMinimapElement` / `OverviewTerrain`.
- **HUD elements are absolute pixels** (audit 2026-09-05 item 19): at 1920×1080 the 9 px keycap key names sit at the legibility floor.
- **CLOSED 2026-09-26 (PLAN-hud-findings `5fd677c`, values moved to the caption row):** **Status-bar numbers inside the fill** are the lowest-contrast HUD text and flip background as the bar drains (`drawBarElement`).
- **Hairline in the sky while jetting** — narrowed 2026-09-07 (night verify, `/tmp/unbound_sv/night-verify/`): absent without `--debug-overlay`, present with it → a debug-overlay vector drawn without a head (F3 only, not a render defect). Cosmetic; `render/renderer3d_impl.cpp` force widget.
- **Backfire sphere swallows the suit** (`k_thruster_backfire_max_radius_mm` 3000, alpha 0.18): faceted rim, washes out the faction colour.
- **No contact shadow under the suit**; no anti-aliasing; lateral map edges show void under structures ending at y = ±40 m (all pre-existing).

- **Art-critic one-liners (2026-09-05, pre-existing, out of hud-polish scope)**: thruster hemispheres/columns when jetting in third person are near-white, tens of metres, off-palette (blocker when judged on its own); terrain far edge is a hard notched sawtooth against sky, no haze; minimap terrain is a blurred checkerboard and the white ego marker vanishes on bright patches; audit items 7, 8, 9, 19, 21 unchanged.
- **Weapon-models-2 leftovers** (reviewer, 2026-09-04, `d5ae478`): (a) double
  blade draw, (b) unused `k_projectile_spawn_clearance_mm`, (c) `serve` arm
  colour comment/hex — **CLOSED 2026-09-04 (`d5d9907`)**: the blade is drawn only
  by `weaponBoxPoses` (`addMeleeSwing`/`drawMeleeSwing` draw the trail only),
  the constant is gone, the JS hex is `#FF8C1A`. (d), (e) CLOSED `cc7d326`: the pose/trail round-trip lives in `render/weapon_presentation_snapshot_test.cc` via `sync/serialization`; `weapon_pose_test` uses the public `weaponPose`; melee-white is a documented contract.
- **A Heavy's held weapon floats ~1 m in front of its body in third person** — CLOSED 2026-09-28 (`792bf57`, PLAN-modelling-firing-positions: the heavy's hand muzzle is 650 mm forward of the eye, the box is aligned to it; now it is mostly inside the capsule, see "Modelling-firing-positions leftovers")
  (orchestrator, viewer, 2026-09-04; developer to judge). By design: the hand
  mount is `k_hand_muzzle_forward_mm` (800 mm) × `suitOffsetScale` (7/3 for a
  Heavy) from the eye so the muzzle sits at the same screen place in first
  person on every suit; seen from the side or behind, the box is ~1.1 m past
  the capsule surface. If unwanted, either scale the hand mount's forward
  term less than the lateral ones or use a separate third-person pose.
- **Weapon-muzzle-alignment leftovers** (PLAN-weapon-muzzle-alignment, merged 2026-09-28 `b5a2f53`; High pair, one fix round plus a doc-only contract round (velocity rounding); art critic `/tmp/unbound_sv/weapon-muzzle-alignment/` (`r1/` is the merged state, `x3_shotgun_top` the shotgun alternation)). (a) **First-person chaingun L blocks ~45% of the heavy's 1080p view** and its inner muzzle ends ~40 px left of the crosshair (`r1/fp_heavy_chaingun_l/330.png`); worse than the pre-fix 380 mm inset, so "Modelling-firing-positions leftovers" (a) stays open; needs first-person weapon placement or a show-weapon option (competitive mode). (b) Chaingun L barrels cross one side of the heavy's visor seen head-on (`r1/clear_heavy_chaingun_l_p0_front_1920x1080`); taste. (c) Rounds are 1–2 px olive tracers close to the weapon colour, faint in first person (pre-existing; colour-override work). (d) Ego first/third-person thrusters still use `look_heading_yaw` while the ego body uses the aim frame (a few degrees apart with a near aim point); the plan only moved the side view. (e) The scene viewer's aim point is always 10 m along the eye ray, so the third-person frame turn toward a near point is never photographed; no picture of a remote peer, the side-view peer, the carried flag or remote thrusters following the aim frame (PLAYTEST §EF 720). (f) The Doxygen promise "each inset is the smallest multiple of 10 mm that clears" is not test-checked (the plan forbids pinning inset values). (g) History: `5f1c0f7` on the merged branch most likely does not compile alone (`roundedAimPoint` ambiguous with the backends' anonymous copies until `298a3c2`); matters only for bisecting. (h) Nits: a three-line comment inside the loop of `MuzzleAlignmentSweepTest`; the plan's smoke text said "pre-step pose" where the header (correctly) says post-step; the heavy's chaingun L sits on the left shoulder while S/M sit on the hand side (table, pre-existing); `collision_performance_test` flaked again in the coder's run (13 ms), see "Flag-physics-2 leftovers" (e).
- **Held-weapon audit** (orchestrator, 2026-09-28, on `14858a0`; items (1), (3), (4), (5), (6) CLOSED 2026-09-28 `b5a2f53` by PLAN-weapon-muzzle-alignment (rounds from the drawn barrel, box along the round, insets, scene viewer aims from the eye, a barrel per round); (2), (7), (8), (9) remain open; computed from the real headers by a throwaway probe over every suit × held weapon × pitch −45/0/+45 (1° scan ±80), not committed). Ranked by what a player notices first. (1) **Defect: rounds spawn 4–30 cm from the drawn muzzle** (5–7 cm at 10 m): `fireLaunchBasis` (and `throwLaunchBasis`) in `physics/action_gate.cpp` place the muzzle along `spawnAimDirection` (capsule centre → aim target) while the box is drawn along the view angles; `grappleLaunchBasis` uses `aimDirFromViewAngles` and matches exactly (0 mm). Smallest fix: `muzzlePoint(author, aimDirFromViewAngles(author))`, `spawnAimDirection` only as the degenerate fallback (server check recomputes the same function); first confirm the side view's view pitch tracks the mouse. (2) **Design: hand weapons sink into the chest when looking down**: every hand weapon from −17…−42° (sidearms) or −0…−21° (small/medium), 25–230 mm deep at −45°, because `firingPoint` is rigid in the aim frame and the body is pitch-invariant; neither slide nor shrink fixes it (chaingun front faces are themselves in the chest); needs a pitch-aware mount (e.g. pivot about the shoulder) or a torso that follows pitch; moves the spawn point, developer's call. (3) **Defect: boxes intersect the body at level aim** (third person): chaingun_m chest 100/120 mm (medium/heavy), grenade_launcher_m 20/40, impaler_s 10 (light), chaingun_l inner barrels 33 mm into the helmet (also at +45°). Smallest fix, presentation only: a negative `forward` inset in `weaponMuzzleOffset` (firing point inside the barrel; `firingWeaponPose` already subtracts it): chaingun_m −120, grenade_launcher_m −40, chaingun_l −50, impaler_s −10; the "forward == 0" doc and its test change; the grip stays within arm reach at level and +45°. (4) **Tool defect**: `aimTargetFor` (`tools/scene_viewer/scene_runner.cpp`) targets feet + 10 m; from `eyePoint` instead, the pictured convergence drops from 8.8–12.7° to the game's 1.1–2.3°. (5) **Design: the round is not parallel to the box**: convergence toward the crosshair target, 6–17° at 2 m, 1.1–2.3° at 10 m, 0.24–0.43° at 50 m (heavy left shoulder worst); every part axis is exactly the box forward (no barrel misalignment). Optional: draw the ego's box along `normalize(aim − firingPoint)`. (6) **Rounds do not leave from a barrel**: chaingun_l always 116 mm from any barrel (midpoint between clusters); chaingun s/m up to 85/77 mm off the spinning barrels; shotgun 32 mm between its barrels; impaler, crossbow, railgun on axis. Fix: a barrel per round (code, needs a round index) or, for chaingun_l, the offset on one cluster. (7) **Data defect: shotgun pattern biased 0.31° up-right** (`k_shotgun_pattern`, `unbound/common/weapon/weapon_table.hpp`; mean mix (+0.0033, +0.0042)); a symmetric set drops the centre pellet (design call). (8) Large weapons float above the left shoulder (disc/shuriken L 140–220 mm, others 37–229 mm; only chaingun_l rests on it), one shared `k_left_shoulder` for all sizes; a per-weapon `up` in `weaponMuzzleOffset` would seat them. (9) Heavy shotgun/thumper grip 699–727 mm from the shoulder at +45° against a 690 mm arm (matters only with hand IK). Not an issue: no weapon puts the eye inside it at any tested aim (closest chaingun_l barrels 117 mm vs the 100 mm near plane, box outline 25 mm); utility arm reaches the railgun and grapple (hand misses the grip by ≤17 mm) and clears the body within ±54–64° pitch.
- **Suit-body-model leftovers** (PLAN-suit-body-model, merged 2026-09-28 `98bdca8`; two fix rounds plus a developer-approved third that removed round 2's own-body flame clip; art critic `/tmp/unbound_sv/suit-body-model/{body,capsule,r2}/`). (a) **Accepted artifact (developer, 2026-09-28):** jet flames pass through the suit's own limbs; in a sideways jet the far shin thruster's flame slices the near shin's thruster sphere (`r2/body/thruster_c_jet_left/300.png`, `r2/extra/jet_left_{medium,heavy}_back/300.png`); a fix needs a pure, tested ray-vs-body helper in pose that includes thruster housings and the drawn arm aim (the withdrawn clip in `71129b0` sampled only the axis, only body and level-aim arm, and would have hidden medium/heavy boot flames whenever the exhaust leans ~1.4°/5.5° forward). (b) The held weapon floats at head height, 25–40 cm above the chest-height ready-pose fists (medium, heavy); from the front the chaingun reads as a claw on the shoulder; needs the hand-on-weapon IK follow-up or a ready pose that meets the gun (the ready pose is a developer decision). (c) Enemy visors have no contrast: the visor takes `effect_color`, grey for bots, blue for team 2, so facing of other players is unreadable at 9 m+ and would break under an all-enemies-one-colour override. (d) Flag framing margin is thin: heavy 0.031 against the 0.03 floor now documented in `flag_pose.hpp`; any proportion or keyframe change will flip `flag_pose_test` (`k_flag` idle keyframe retuned to (200,-300,115) Light mm; window ~112–117 mm in up). (e) Art taste: the idle utility arm forms a large "A" across the back and dominates the rear silhouette; thrusters read bolted on (spheres outside joints) rather than embedded in shafts; limbs stick out of the capsule-shaped shield shell and hit volume; stowed and back-stack weapons tower above the helmet (heavy; idle railgun tip above the helmet, pre-existing). (f) Default third-person camera (directly behind) hides the held weapon and its muzzle flash behind head and back stack. (g) Scene viewer: `close_*_top` framing crops the suit; the `dash@0` action alone shows no dash (jet first, as `thruster_e_dash` does); no shot at engagement range on a real map. (h) Reviewer nits: `scene.suit_model` is set after `buildFrameScene` instead of through `FrameSceneInput`; unrequested public helpers in modelling (`bodyLandmarks`, `derived*`, `makeSuitGeometry`), kept as good factoring; `body.hpp` mixes data and `buildBody` as the plan asked.
- **Modelling-firing-positions leftovers** (PLAN-modelling-firing-positions, merged 2026-09-28 `792bf57`; High pair, one fix round plus a contract-gap round; art critic `/tmp/unbound_sv/modelling-firing-positions/{before,after,after2}/`). (a) [2026-09-28 `b5a2f53`: chaingun L's box moved 110 mm forward, barrels no longer flank the eye, but it now covers ~45% of the first-person view, see "Weapon-muzzle-alignment leftovers" (a); still open] **Developer, 2026-09-28: merged now, to be fixed after it. PLAN-suit-body-model covers only the third-person part (the capsule is replaced); it keeps firing positions and eye height, so the first-person part needs its own backlog item:** [2026-09-28 body merged: side and front views now show the whole held gun; from the default behind camera it is still hidden, see Suit-body-model leftovers (f).] first person puts the camera inside the held chaingun L (barrels around the eye, ~40% of the view blocked; `after/weapons_c_chaingun_l/700.png`; audit 2026-09-28: geometrically the barrels flank the eye at 117 mm, just outside the near plane, and the inner barrels sit 33 mm in the helmet — see "Held-weapon audit" (3)); chaingun S/M chassis sits behind the eye so only foreshortened barrels show (`after/weapons_b_chaingun_m_firing/700.png`); shoulder weapons fill a large block of the upper screen (mortar ~25%×46% top-left, disc L, arm railgun upper-right, larger on light than heavy); in third person a heavy's/medium's held weapon is almost entirely inside the capsule (front view: three dots on the face). All follow from the approved firing table plus "box aligned to the muzzle". (b) Idle sidearm and melee sit inside the shoulder-thruster flame columns (`stack_a_back_clearance_jet`, pre-existing, positions kept; still true with the body, whose derived side mounts now hang ~2 cm beside the thighs instead of 100 mm off the capsule; idle mounts per the armor CSV are a later plan). (c) [first half CLOSED 2026-09-28 `b5a2f53`: `aimTargetFor` now starts at the eye; the spawn-slot half stays open] Scene viewer: `aimTargetFor` (`tools/scene_viewer/scene_runner.cpp`) puts the aim target 10 m out at feet height, so rounds converge ~130 px below the crosshair and "hit where the crosshair is" cannot be judged in pictures (pre-existing); every agent spawns on `defaultSpawnSlot`, so `switch:<largest>@0` in heavy scenes is a no-op and shows no gate. (d) Rail slugs tunnel through structures thinner than ~1.5 m: a slug moves 50 m/tick and `chooseSweepSubstepCount` caps the structure sweep at 64 samples (~0.78 m), so the first overlapping sample can lie past the box centre and the push-out exits the far face (pre-existing; `beam_segment_step_world_test` fixture box enlarged 1 m → 2 m to keep testing what it tests). (e) Remaining floats in `//unbound/common`: `SuitDescription::mass`, `air_drag`, weapon and projectile radii (plan's out-of-scope list). (f) Plan follow-ups: switch-gating late authored fires (with NEXT--2's event rework); chaingun barrels spin during a switch; throwing arm's return trajectory and throw origin. (g) Nits: `weapon_motion_test` pins part-table literals (shotgun parts ±32 mm, chaingun-S barrel forward 80) instead of relations; a plain `//` comment above a namespace in `weapon_geometry.hpp` explains a code decision; the throw origin's "right offset > radius + 70 mm" is a table fact, not a `static_assert`; `arm_j_railgun_idle_side` idle arm and railgun sit ~12 cm lower than before although the arm geometry was value-preserving (low confidence, unexplained); the larger held pistol runs under the HUD key overlay; the heavy's held railgun muzzle touches the name/health bar in front view.
- **Weapon-box follow-ups** (PLAN-weapon-models Phase B, 2026-09-03): (a) CLOSED 2026-09-07 `7b956e5` (view angles on the wire); (b) `WeaponBoxPose::center` is `Vec3<Length>` for a world position — `Vec3Point<ExactLength>` would keep the affine discipline; (c) `EntityRenderer` has no unit-testable seam — `addOrientedBox`/`addOrientedCylinder` are checked by the checked-in scenes `tools/scene_viewer/scenes/weapons_*.sh`, `arm_a_throw.sh`, `stack_a_back_clearance_jet.sh`. (d) closed 2026-09-03.
- **Models v3 leftovers** (art critic 2026-09-07, `/tmp/unbound_sv/visual-fidelity3/`): (a) redone again 2026-09-08 per the developer's third decision (400 mm segments, exact keyframes, elbow sphere, no capsule clipping pinned); new: the Heavy's joint spheres still scale with the suit while the segments do not, so its arm reads as a bead chain — slim the joints on the Heavy (`k_arm_root_joint_radius_scale`/`k_arm_elbow_joint_radius_scale` × `suitOffsetScale`). Earlier: (a) DONE 2026-09-07 per developer decision (findings merge): idle is a near-vertical zigzag beside the body (elbow below root, hand above elbow, lateral ≤ suit radius + 50 mm in every phase, pinned), throw over the shoulder; re-shot `/tmp/unbound_sv/arm-fold/`. Was: the idle arm folds up-and-out over the right shoulder — 1.1 m past the suit's width, ~0.3 m above the head — a raised tail rather than "folded along the pack"; the fixed 1400 mm segment length forces a near-full elbow bend whenever the hand is near the root (`physics/arm_pose.hpp` `k_arm_elbow_hint_idle`, `k_arm_hand_idle_fraction`; a shorter idle segment or a third joint would fix it). (b) The disc's translucent bead streak outsizes the disc head so a disc in flight still reads as a comet (`drawProjectiles`). (c) The cyan hand sphere renders as a crescent where the forearm cylinder passes through it. (d) chaingun_l was never shown with both 4-barrel clusters visible in any scene (first person puts large weapons in the top-left corner, third person hides the held box behind the body); pinned by `weapon_shape_test` only — PLAYTEST §AY 3. (e) barrels resized 2026-09-08 to fit their rounds (M reads as barrels in a side view); still one flat colour with rounded caps — a darker muzzle face or ring and a value break from the body would make them read on lit terrain; the L's two 4-barrel clusters still read as one blob; `weapons_c_chaingun_l.sh` samples the 4-barrel ring 90° apart, which is its own image — the spin check there is unfalsifiable. (f) The minimap's remote heading still uses the velocity proxy (`overview/overview.hpp`) — one-line switch to `view_yaw`. (g) Bots send `view_yaw = 0` and face +x when idle.
- **scene_viewer hidden-window nit** (hang CLOSED 2026-09-03 `0736d71`; diagnosis in git history): `GpuContext::renderFrame`'s `\brief` still says "swapchain texture"; the `\detail` carries the hidden-window exception. The sandbox cannot run the viewer (no display socket, no `/dev/dri`, no software Vulkan ICD); the orchestrator runs it outside.
- **Weapons HUD prints inventory numbers that are not the keys** — CLOSED 2026-09-04 (`cfd4908`): `app/hud_weapon_keys.hpp` builds `render::HudWeaponKeyLabels` from the bindings (recomputed on rebind) into `HudState::weapon_keys`; `drawWeaponsElement` prints the bound key for the n-th occupied non-melee slot (`nthWeaponSlot` ranking), melee/arm their own binding, nothing when unbound or `keys=0`. Leftover: the ranking is re-walked in hud.cpp rather than shared with `nthWeaponSlot`. PLAYTEST §AN 212.
- **Explosion drawn off-centre from where the disc was heading** — CLOSED 2026-09-04 (`bb994a9`): `stepProjectile` bisects an airborne projectile's tick segment to the true ground/ceiling crossing (20 iterations, sub-mm, deterministic); a body already within `k_ground_epsilon_mm` keeps the old clamp so it still slides. `stepProjectile`'s omitted constraint now defaults to `freeHeading()` (production always passes the session's). PLAYTEST §AM 210.

- **Fast projectiles can tunnel past an agent above a ground hit** — CLOSED 2026-09-04 (`bb994a9`): `resolveProjectileCollisions` runs the direct-hit sweep over the corrected segment even on a despawn tick (only the proximity check is skipped); pinned by a chaingun-through-a-capsule test. Leftover: the two duel fixtures retargeted to z = 1500 mm were not moved back — try z = 1000 when next touched.
- **`k_degenerate_aim_from_spawn_mm` is unreachable** — CLOSED 2026-09-28 (`b5a2f53`, PLAN-weapon-muzzle-alignment: the constant moved to `weapon_pose.hpp` and serves `weaponAim`/`roundDirection`; the "behind" fallback is reachable for targets closer than the mount's forward offset). Old text: (leftover of the crosshair fix `031ab81`): the 5 mm "too close" sub-condition in `spawnFiredProjectile` never fires with today's mount offsets (the "behind" clause always wins; tester proved it by grid search) — a defensive backstop; say so in the constant's Doxygen when next touched.
- **T2 terrain leftovers** (faceting and upsampling CLOSED 2026-09-04 `2fc561f`/`af5cfd0`; the Torque split-45 research is in git history of this entry): (b) no tool reads a PNG16 source back into the converter (the coder reconstructed the 256² input by hand); a `--from-png16` route would make regeneration reproducible; (c) no CLI-level test for `ter_to_source.py --upsample`.
- **Debug view renders over the minimap** — CLOSED 2026-09-04 (`7a7d950`): it was the F3 force widget in `render/hud_overlays_3d.cpp`, hardcoded to the old top-right spot; it now draws at the `debug_vectors` HUD element's rect (default below the minimap) whenever F3 is on, regardless of the element's `enabled` (which gates only the passive layout copy), falling back to the default line's rect when a personal 14-line `.hud.cfg` lacks it; the in-game HUD tab shows a hint when the personal file predates line 15. PLAYTEST §AL 204.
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
- **Status bars still taller than weapon bars, name not above** — CLOSED 2026-09-05 (`513bbd0`): status bars are weapon rows — name above (`hudBarStatName`), `k_bar_h` bar, numbers inside (`hudBarValueText`); defaults regenerated. If yours still looks old, your personal `.hud.cfg` carries the old lines (the hint only fires on a missing line 15). PLAYTEST 240 re-check. Finished by PLAN-hud-polish `00aca87` (shared row geometry, backdrop, corners).
- **Spawn weapon still melee, not the heaviest** — CLOSED 2026-09-05 (`513bbd0`): `GameServer::tick()`'s no-input fallback used `PlayerInputState{}` (`desired_slot = 0`) one tick after every spawn, switching to melee; it now seeds `desired_slot` from `current_slot`; pinned. PLAYTEST 213 re-check.
- **Client prediction defaults `desired_slot = 0` for non-ego agents** — CLOSED 2026-09-05 (`9f0702f`): `GameClient::buildInput` and `heldInputForEgo` seed it from each agent's `current_slot`. Same merge: `drawAttachIndicator3d` gated on `modal_open`; the stale-`.hud.cfg` hint also fires when a default line's `type=`/`name=` differs from `defaultHudLines()` (offsets/colours ignored).
- **UI rendering defects the viewer caught** — CLOSED 2026-09-05 (`513bbd0`): `HudState::modal_open` (from `buildHudState`) gates the gameplay/aim/world HUD in both backends and the nameplates/force widget now draw to the foreground list but not under a modal; the loadout window fits the viewport with a scroll region and wrapping combos; the speed bar sits bottom-right beside the weapons and force labels keep a minimum separation. Items 6–21 of `docs/audits/2026-09-05-ui-art.md` remain plan material. Leftovers: `drawAttachIndicator3d` gates only on `playing`; the personal-`.hud.cfg` staleness hint only fires on a missing line 15.
- **Explosion sound on button-down when firing the slot-2 weapon — UNCONFIRMED, partial mitigation `9df01d9`**: the coder could not reproduce it; it fixed a real bug in `produceAuthoritativeSounds`' look-ahead, which applied the ego's held input positionally to `world.agents[0]` (now `heldInputForEgo` by id) — with bots present that could fire another body's explosive weapon in the look-ahead on your button press. Retest (PLAYTEST 241): with bots and without, default bindings, and note whether you fire the spawn weapon (largest, exploding) right before switching to slot 2. (developer
  2026-09-05: "if I start firing the slot 2 weapon, I always get an explosion
  sound first (independent whether there is a disc, chain or other weapon
  equipped there), directly on button down"). Slot 2 = the small slot; the
  sound event is emitted on the fire edge before any projectile exists —
  check `audio/` event mapping for the fire edge vs `ExplosionEvent`, the
  `synthesize()` timbre for the small-slot kinds, and whether the grenade
  chassis/`fire_pressed` path emits an explosion event on press.
- **Classic-maps-t1-ta leftovers** — CLOSED 2026-09-05 (`cc7d326`): module docstring lists all four routes; last-column wrap-check test added; the per-map flag tolerances are the recorded rule.
- **Classic-maps engine-half leftovers** (reviewer 2026-09-04, `f2c4c84`; (a)–(d) CLOSED): (e) the session's Edit/Write guard is not hot-reloaded — a coder started before a `coder.md` change still had the old deny pattern and wrote via Bash instead; start coders fresh after a guard change; (f) inside Bazel's py_test sandbox Pillow is not on `sys.path`, so the two Pillow cases in `ter_to_source_test.py` skip there (`OK (skipped=2)`); they run under plain `python3 -m unittest`.
- **scene_viewer follow-ups** (PLAN-weapon-models Phase A, 2026-09-03; PNG and the HUD/menus half landed): (b) `--camera top` is the third-person camera at its pitch limit, not a true overhead — a real top view needs a camera path exposed through `FrameScene`; (c) spawn is always the origin, never the map's first spawn zone (`--ego-team`, `--flag-dropped` since `77cd644` seed relative to it); (d) `k_tick_ms` is derived twice (`scene_script.cpp`, `scene_viewer.cpp`); (e) `FrameSceneInput`'s Doxygen does not state the roster `int` → `RenderColor` conversion; (f) `--loadout N` reads the real `configs/` and mints a `player_uid` on a fresh checkout exactly like a game launch; (g) a thrown flag is re-grabbed on landing because the thrower's arm reverts to the grenade — flight cannot be photographed without an arm swap.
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
- **Chaingun-tracer leftovers** (PLAN-chaingun-tracer, merged 2026-09-19 `89c1d98`, pictures `/tmp/unbound_sv/chaingun-tracer/`; this is the chaingun slice of "Projectile/trail rendering rework", which stays open): (a) critic, should-fix, NOT covered by the plan: the cone's world radius is 8 mm (`k_chaingun_round_draw_radius_mm`), ~0.6 px at 15 m, so at the plan's own smoke distance the stream is a 1 px dotted hairline `(92,84,32)` that disappears over any bright surface -- needs a screen-space minimum thickness (2-3 px) and more contrast before "Chaingun tracer look" below can close; in first person at 1080p it is the continuous tapered line the plan asks for; (b) scene `weapons_j_chaingun_m_tracer_third.sh` shows no tracer (the suit hides it) and `weapons_i_..._side.sh` at 15 m cannot resolve the cone; re-aim both (side at 4 m, 1080p); the 16 m box holds one round at a time, so no picture shows a stream or the age taper; (c) shotgun volley reads as a fan of faint dashes, not six needles (same cause as (a)); (d) check, probably pre-existing: rounds leave ~9.5 degrees below a level aim in the side view and ~200 px below screen centre in first person at 1080p -- spread and muzzle offset may not explain it; a `--hud default --camera first` shot settles it; (e) no headless test reaches the new `addTranslucentOrientedCone` overload or the shader (no GPU harness); evidence is the byte-identical disc shot branch vs. main; (f) reviewer nits: `ChaingunRoundTapersToAPoint` pins the literal 0.0 (the acceptance criterion's own value), `drawTracer` lacks a `\\pre`, the overload's Doxygen does not say the side normals ignore the taper. Pre-existing per the critic: held weapons float ~1.5 m in front of the suit as untextured slabs; chaingun M viewmodel shows 3 barrels for a 5-barrel weapon; stowed chaingun intersects the shell at the left shoulder.
- **Chaingun tracer look** (low-low priority, user 2026-07-18): trail window
  retuned to 60 ms (90% of fire cooldown → near-continuous beam) with a
  bright 0.7 head alpha and no taper; trail seeding back-fills history
  for remote projectiles that arrive mid-flight. Revisit with the full
  trajectory-trace rework above if the sphere-fill density is still too
  sparse on screen.

## Map & world / structures

- **Structure style leftovers** (art critic + reviewer 2026-09-13, PLAN-structure-style `b955180`, pictures under `/tmp/unbound_sv/structure_style2/`): (a) map select: structures thinner than ~5 m (the rolling_hills arc rails) rasterise into disconnected fragments — the grey fill drops out between samples and the crease outline turns the object into a dotted trail; decks of 10 m and wider read fine; needs coverage (MSAA or a minimum-width pass) in the overview camera, not a shader change in the structure pass (`rh_overview/100.png`). (b) scene_viewer `--distance` above 20 m is silently clamped by the third-person dolly limit (`k_chase_distance_max_mm`, `render/view_tuning.hpp`), so no scripted shot can frame a whole 10 m wall or a mid-distance target; raise the clamp for the viewer or add a free camera placement flag (joins the missing spawn-position override). (c) rolling_hills rails sink into the hillside; the crease outline now traces the intersection as a dotted purple fringe with dark scalloped fragments that read like depth fighting a few metres from the player (`rh_back_8m/500.png`) — the burial is map authoring, the conspicuousness is new. (d) the world x/y grid draws two families of arcs on cylindrical surfaces, overlapping into a chain-link pattern on the rolling_hills rails — the busiest element on the main traversal surface (taste). (e) at a grazing angle a 0.6 m deck face is filled edge to edge by its own outlines (taste). (f) walls carry vertical grid lines only, so a wall's height has no reference, and a metre-aligned small box shows no line at all on its faces — the cost of dropping the z-lines (developer decision; judge in the playtest). (g) CLOSED `fd373f4` (README lists the six colour keys) — was: `maps/tools/README.md` does not yet list the six colour keys. (h) 2D backend slices ignore `StructureStyle`; the minimap half CLOSED 2026-09-13 `a0c677c` (PLAN-minimap-again draws footprints in the style's fill).
- **Parcours geometry leftovers** (art critic 2026-09-12 on `mapselect/100.png`, PLAN-tutorial-3d-parcours `b4bbcc3`; all from the plan's own §4 table, none from the retune; the human map maker's playground, decide before handing it over): (a) CLOSED 2026-09-12 `84dfff3` (developer: "pipes must be aligned, it is not working as is"): pipes now `yaw = θ`, tangent to the track; the `k_p_grind` / `k_p_pipe` checkpoints moved 3 m back / 14 m forward to clear the pipe rims (`spawnSurfaceHeight` treats an arc as a full ring regardless of sweep — a remaining sharp edge for any future placement). Was: **the four half-pipes lie across the route** — an `arc`'s `length_mm` runs along local y, so the table's `yaw = θ+90°` points the 40 m run radially; four transverse barrels 23 m apart covering half the 80 m corridor instead of a pipe run along it (`rolling_hills.json`'s ring uses `yaw = polar angle`). (b) **the dash wall is collinear with the grind walls** — 60 m along the tangent, one continuous ~250 m hairline from above, no readable gate. (c) **the five grind walls interpenetrate** — 40 m long, 23 m apart along their axis, centrelines 1.21 m apart laterally, 2 m thick: ~17 m overlap at each junction and a 1.21 m sideways step every 23 m (expect doubled faces; no picture yet). (d) `stationFlatWeight` zeroes the rollers continuously from θ 51° to 112°, so the dash→grind→pipe leg (~230 m) is a constant-slope ramp; the shoulders rise ~8 m over 40 m (≈11°), so the corridor's edges do not read as edges from above. (e) θ 112°–180° (speed gate, beacon, home) has no built landmark. (f) `k_p_grind`/`k_p_pipe` respawn on the previous obstacle's own top (7 m / 17.5 m up). (g) from the start spawn a 13 px sky sliver shows on the west wall at the top of the 2.2 m entry slot: a sight line under `tunnel_wall` out of the base's open ±40 m side, not a mesh crack — the base is open at its sides now that the world extends past y = ±40 m. (h) the 26.6° → 81° lip is physically intact (zero fillet) but reads as a soft brow under smooth normals; a structure box at the lip would give a real edge.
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
- **Tutorial map: human pass first** (developer 2026-09-13): "tutorial map still has issues, but a human will fix them, let's not use more time there until there was that human pass." No further agent rounds on `maps/tutorial_source/` or the parcours until then; PLAYTEST §BG stays as the map maker's checklist.
- **Flag not shootable off-stand** — CLOSED `c2aa740` (`resolveProjectileFlagHits` in the projectile step: a live round whose swept segment enters a free flag's grab cylinder is despawned and yields a sentinel `DamageEvent` (`source_owner == target_agent == owner`, amount 0) that `applyFlagHits` consumes; no kill/damage/hit-confirm from it; the round lingers one tick past its terrain-hit equivalent before the prune — `world_state.hpp`'s `stepWorld` doc does not yet place the two flag passes in the tick). Was (developer 2026-09-13): "flag is still not shootable when off-stand". Cause: `applyFlagHits` consumes `DamageEvent`s, which only projectile-vs-agent/deployable impacts produce; a round aimed at a dropped or flying flag never collides with it (the flag is not a collision target in `resolveProjectileCollisions`), so only explosions could ever move it. Fix: test each live projectile against the free flag's grab cylinder in the projectile step and consume it as a hit on the flag (impact position/velocity → the same velocity rule).
- **CTF HUD leftovers** (item (a) closed 2026-09-26 by PLAN-hud-findings; PLAN-ctf-hud `77cd644`, reviewer + art critic 2026-09-15, pictures `/tmp/unbound_sv/ctf-hud/`): (a) the score bar says "has the blue flag" — a colour word that a local colour override (backlog `add-advanced-customizable-color-handling.md`) would falsify; the announce lines use your/enemy, the score bar does not, even for the viewer's own flag — developer's call (the plan asked for the colour word); (b) the flag highlight box is ~3× wider than the flag (half-width 0.35 × pole height on a 0.25:1 object): corners sit in empty space, two markers interleave into eight brackets (`j_team2_back_markers`), and at 1080p the 10 px legs are specks on a 470 px box — hug the flag and scale the legs; (c) score bar: the side columns' second row sits higher than the centre clock, and the left third is empty with one flag off-stand (`crops/k_score.png`); (d) five saturated team-coloured borders at once while the speed bar stays borderless and looks orphaned — default taste, configurable; (e) the ATT keycap renders empty because `bind_attach` is unbound in `configs/default.input.cfg` — dim or hatch an unbound cap; (f) green feed lines over green terrain are the weakest of the three tones on `dangerous_crossing_t2` (the halo carries them); (g) `scoreClockText` in `hud.cpp` duplicates the clock formatter removed from `hud_common.cpp` because `render:hud` may not depend on `render:hud_common` — a shared leaf would remove the copy; (h) a dropped flag is drawn perfectly upright, identical to a home flag except for the marker (viewer-synthesised pose; check in play); (i) the carried flag's minimap pennant sits on top of the player's own marker (`a_hud_720_first`); (j) the coder's first commit `7f2888f` lacks the attribution trailer (history not rewritten). Pre-existing, seen in these shots: the carried flag covers ~11 % of the first-person frame directly under the score bar's right column; the banner is a quad skewered down its middle by the pole so a stand reads as a road sign; the nameplate is drawn across the banner with no halo; a grey structure on `dangerous_crossing_t2` floats with sky under one corner (`crops/f_slab.png`, medium confidence); suit art follows neither faction palette.
- **Flag-physics leftovers** (PLAN-flag-physics `14d23e8`, reviewer + art critic 2026-09-15, pictures `/tmp/unbound_sv/flag-physics/`): (a) flight, landing, slide and the resting flag have no viewer picture — the scene viewer's thrower reverts to the grenade arm and re-grabs the flag the moment it lands within 1.5 m (`n_throw_far/` shows the thrown flag standing beside the agent); a `--arm-item weapon` swap after the throw or a longer floor would fix the scene — developer playtest §BO 3–5 covers it in play; (b) the 2D backend's leaning pole segment is unphotographed (§BO 7); (c) in first person the windup pullback reads as the patch growing and sliding toward the top-right corner, not as an arm pulling back (`a_first_level` vs `d_first_windup`); the third-person read is fine — a corrected picture would drop the patch slightly instead of enlarging it (taste); (d) the carried patch covers ~11 % of the frame at both 720p and 1080p and ~16 % on the heavy suit, and in the viewer's layout it sits in front of the distant home stand, blue on blue — the "visible rather than barely visible" note under "Flag leftovers (2)" still stands; (e) `j_side_throw_seq/800.png` shows two flag icons on the minimap while the world still draws the carried pose — either the free flag is drawn with the carried lean for a tick or the minimap leads the world by one tick (medium confidence; check with `--at 700,720,...,800`); (f) the arm-slot bar for "Flag" is orange under a blue flag (PLAN-ctf-hud territory); (g) plan wording: `DamageEvent::impactor_mass` for deployables does not exist because deployable hits use `DeployableDamageEvent` — the header doc is right, the plan's acceptance line was not; (h) tests pin `10.0` and `20000` literally for the mass share and hit cap instead of reading `k_flag_mass_kg`/`k_flag_hit_max_delta_mm_s`, and no focused test covers the return timer decaying *while sliding* (the smoke test does end-to-end). Art critic, pre-existing: the viewer suit shows four or five hues (mauve body, brown spheres, yellow box, cyan disc, blue plate) with no faction reading, against the three-colour rule in `csvs/unbound - artwork prompt draft.md`, and class silhouette is not legible from behind.
- **Flag leftovers (2)** (f29bcb4): ~~the 2D backend draws the pole as an axis-aligned box~~ (CLOSED `14d23e8`, PLAN-flag-physics: both backends draw the pole along its axis). Held-pose framing on a medium suit is "visible" rather than "barely visible" in the viewer (`/tmp/unbound_sv/flag4/flag_b_first_medium/300.png`) — developer to judge in play.
- **Flag leftovers** (PLAN-flag `ba2ba9a`, art critic + reviewer + tester 2026-09-13): (a) ~~the carried flag floats 2.6 m ahead~~ (CLOSED `14d23e8`: the pole now starts at the throwing arm's hand); (b) unphotographed: the tunnelled bases and the stand on sloped terrain (the 5 cm disc's underside is coplanar with the ground — z-fighting possible), and the 2D backend while carrying (developer screenshots, PLAYTEST §BI 369/372); (c) `spawnSurfaceHeight`'s `k_arc` case treats every arc as a full ring regardless of sweep (bit the tutorial pipe checkpoints 2026-09-12); (d) `classic_maps_test` `SpawnZonesSitBehindTheirFlag` gained a 2000 mm slack constant because dangerous_crossing_t2's stands moved to the building centres — calibrated to this map, not a relation; (e) Doxygen gaps: `game_server.hpp` does not state the capture→score rule, `spawn_zone.hpp`'s `MapObjective` doc still says "nothing reads it yet", `serialization.hpp` `deserializeWorldState` does not list the flag rejections; (f) `flagStandObjectives` duplicated in main.cpp and scene_viewer.cpp; (g) the editor has no model test for the `ground_relative` round trip (no JS harness). Plan's own Out list: ~~announcements~~, minimap flag icon (CLOSED `a0c677c`, PLAN-minimap-again), ~~per-mode scoreboard columns, grab/return/capture stats~~ (announcements, captures/returns columns and stats CLOSED `77cd644` PLAN-ctf-hud), slow return without the normal arm, grapple-to-flag, ~~forced drop on kinetic/emp hits~~ (kinetic and shock CLOSED `fe4f8da` PLAN-shock-payload-flag-drop; emp has no payload yet), ctf overtime/base protection.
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

- **`//src/unbound/physics:collision_performance_test` is a wall-clock flake**
  (2026-09-20, night3 coder): 11.35 ms against its 10 ms tick budget once under
  `--cache_test_results=no` on a loaded machine, green on rerun.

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
- **The join funnel redesign** (landed 2026-08-09): no `--host`-specific mechanism was ever identified for the reported "bypassed funnel" (`runPhysicsThread` and `runHostThread` are symmetric); confirm on a real `--host` start that you land in the funnel and that a watcher gets back into play with F1-F4/K/M (PLAYTEST §D/§N). If it recurs it wants fresh eyes, not another patch.
- **In-game config menu feel** (Escape; live rebinds/sensitivity/identity).
- Remote-entity interpolation + own-shot prediction feel.
- Correction smoothing feel on a jittery link.
- Two-machine LAN play generally (the transport only became LAN-capable after
  the INADDR_ANY fix; earlier "two-machine" tests were same-host).

## MISC / to-be sorted:

- when bots die, their names changes to agent X on the scoreboard -> name shall persist

## Debt critic

- **Run 2026-09-13** (first run; window: whole history, weighted to the last four weeks; HEAD `94d995d`). Overdue: PLAYTEST §D (11–14) and §N (19–21, 54) — the two ship-v0 gates needing two real machines, untouched since early August; PLAN-ship-v0 rows #7/#8 still cite PLAYTEST §L/§M, deleted in `21c1b5a` (their content lives under "Playtest-confirm backlog" here, without step numbers); `check_structural_deps.sh` red since `749e9a2`; three "developer to judge" items without a verdict (deployables arm envelope, the Heavy's floating held weapon, structure-style (f) wall z-lines); the slot-2 explosion sound unconfirmed since `9df01d9`. Implicit decisions: mines are team-owned although the weapons CSV says "friend and foe"; flag grab limited to the grenade/protector arm (CSV implies universal pickup; roughball's "zero energy on pickup" not implemented); structure outlines default to ON with neon purple while the backlog draft said "off by default"; `flag_return_s = 30` has no CSV backing; `configs/default.hud.cfg` keeps getting rewritten by a running game (same root cause as `default.loadouts.cfg`, unfixed). Clusters proposed as backlog items (developer to accept or dismiss; cross-references: `improve-scene-viewer-reach` ← "Structure style leftovers" (b), "Scene viewer cannot start away from the origin", "Deployables leftovers" (f), "Arm-alternatives leftovers" (a4), "scene_viewer follow-ups" (b)(c); `improve-minimap-rendering` ← the two minimap normalisation entries, "Models v3 leftovers" (f), "Structure style leftovers" (h), and the existing draft `improve-the-minimap-again.md`; `improve-sound-system` ← attach hum, kill/death sounds, "Melee leftovers" (a), slot-2 explosion sound, look-ahead lead). Accepted/dismissed: pending the developer.
- **Run 2026-09-15** (window: since 2026-09-13; HEAD `e7af1a4`, after PLAN-flag-physics, PLAN-ctf-hud, PLAN-map-editor-launcher and tonight's compaction). Overdue, unchanged from the last run: PLAYTEST §D (11–14) and §N (19–21, 54); PLAN-ship-v0 rows #7/#8 citing deleted §L/§M; `check_structural_deps.sh` red since `749e9a2`; the three "developer to judge" items (deployables arm envelope, the Heavy's floating held weapon, structure-style (f) via §BJ 382); the slot-2 explosion sound (§241 unconfirmed since `9df01d9`). Implicit decisions since the last run: (a) PLAYTEST §BI 374 still said 30 s after the 60 s default landed — corrected by the orchestrator in this commit; (b) mines team-owned vs. the weapons CSV's "no friend or foe detection" — CSV still not updated (repeat); (c) the score bar's colour word ("has the blue flag") vs. the feed's your/enemy wording — see "CTF HUD leftovers" (a); (d) flag mass 10 kg, drag, friction, stiction and the 20 m/s hit cap have no CSV row (the backlog said "e.g. 10kg"); (e) captures/returns columns show in every mode, not only ctf (see "Per-mode scoreboard columns"). Clusters proposed (developer to accept or dismiss; the 2026-09-13 clusters `improve-scene-viewer-reach` and `improve-sound-system` are unchanged and still pending): `polish-flag-presentation` ← "Flag-physics leftovers", "Flag leftovers (2)", "Flag leftovers" — the one decision that unblocks all of them: is ~11 % (light) to ~16 % (heavy) of the first-person frame for the carried patch acceptable, or does the anchor move further behind the shoulder; `improve-hud-legibility` ← "Crosshair legibility", "HUD elements are absolute pixels", "Status-bar numbers inside the fill" — decision: DPI-aware scaling or authored breakpoints (720/1080/1440); `improve-minimap-rendering` (re-proposed, changed since PLAN-minimap-again) ← "Minimap-again leftovers", "Overview/minimap min-max normalisation crushes bimodal terrain", "Minimap normalises height to the map's min/max…" — decision: which normalisation replaces min-max (equalisation, contour palette, per-map author min/max); `improve-weapon-model-fidelity` ← "Deployables leftovers", "Arm-alternatives leftovers", "Models v3 leftovers" — decision: do deployables carry the owner's team colour (breaking the grey→red damage ramp) or get a separate friend/foe indicator. Accepted/dismissed: pending the developer.
- **Run 2026-09-21** (window: since 2026-09-15; HEAD `c2efa82`, after the regular series of 09-19/20 and the night series, nine plans merged, night10 stopped). PLAYTEST holds about 307 unplayed steps (11 to 569); §CS to §DA (543-569) are new by design. Overdue: §D (11-14) and §N (19-21, 54), seven weeks now, and PLAN-ship-v0 rows #7/#8 still cite the deleted §L/§M (repeat); §AK to §BC (197-318, about 53 steps, merged 09-04 to 09-08: minimap, classic maps, spawn funnel, tutorial, OOB grid, deployables, arm alternatives, findings pass 2) crossed the two-week line; `check_structural_deps.sh` red since `749e9a2` (repeat), nine more plans merged past it; slot-2 explosion sound, step 241 (repeat); the night run log's open points O1 to O11 unanswered, costliest first O11 (night10 merge blocked on the Light bound), O7 (explosive hover mine red on red), O1 (b) (cyan; night8 was built on it under D10). Implicit decisions: mines are team 0 and their blast hurts the placer's team with friendly fire off, beyond the weapons CSV's "friend and foe", CSV still not updated (third run); cyan is the shock hue although the artwork draft gives cyan to the core faction's emissive, three plans build on it; pistol magazine 12 / 100 ms / 1 s where the CSV says "medium"; the level melee hit band shrank from 1800 to 1200 mm by the plan's own formula. The critic also listed the thrown-only flag drop against the CSV's "kinetic ... cause flagdrop"; the orchestrator notes the night1 plan header quotes the developer's clarification of 2026-09-20 ("NO flagdrop, this is unique to the two grenades"), so that one was decided, only the CSV lags. Clusters proposed (developer to accept or dismiss; the five older pending clusters are unchanged, `improve-scene-viewer-reach` now has a backlog draft): `resolve-cyan-shock-collisions` <- "Night2-color-redesign leftovers" (a)(b), "Night8 leftovers" (a), "Night9 leftovers" (b), run log O1 (b), O9; decision: does shock keep cyan, and which colliding role moves (core emissive, shield border, default effect colour, overcharge pip recolour). `improve-night-cue-legibility` <- "Night6 leftovers" (a), "Night9 leftovers" (a), "Night4 leftovers" (a), "Mine-behaviour leftovers" (a), "Event-feed-polish leftovers" (a)(b); decision: one distinct visual channel per game-state cue, or overlap with a fallback such as sound. `fix-render-dependency-edges` <- "Disallowed edge `render:overcharge_visual -> world`", "`scripts/check_structural_deps.sh` is red on main", "Housekeep re-cut leftovers" (a); decision: are render -> world / physics edges allowed for leaf data, so the script can gate merges again. Accepted/dismissed: pending the developer.
