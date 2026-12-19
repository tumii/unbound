# PLAN-RUNWAY-female: female suit bodies and voices, the series

Status: runway (not implementable; no coder reads this as a task)
Concept rows: none. `guidance/` has no row on gender; `guidance/unbound - gameplay.csv` "voicecommands (vgs)" is the voice-line system the voices extend. `docs/background/suit.md` "Open decisions" 2 ("Female variants: how proportions change under the armour") is the human-owned art question this series answers in code; the developer updates that file.
Source: the developer's request in the planning session of 26-12-17 (no backlog file), quoted:

> Add female models/voices!
> * Add option per player config male/female
> * Add player model for female for all fractions
>   * same height, slightly thinner arms/legs, slightly narrower shoulders, slightly broader hips/larger booty; visibly narrower waist; clearly visible addition of breasts
>   * The overall proportions shall be very similar; the gameplay shall not be affected, but it should be distinguishable which gender the model represent
>   * The "no collision" promises shall largely still hold, though in the first pass I do not want to re-search all animations only due to 1cm of clipping somewhere with an unfinished model.
> * Also add female voices (beat AE/BE+distinct third)

Owner: planner + developer.

## Goal of the series

A player picks male or female in the player config; every client draws that player's suit with a female or male body and voices their callouts with a female or male voice, in every faction, suit and mesh quality.
Gameplay does not change: no sim rule, hitbox, hold table, muzzle, kernel hash or tuning value reads the gender.
The series runs on branch `feature/female`; it merges into `main` when the series is complete.

## Decisions that bind (developer, 26-12-17)

- **Same skeleton.** The female body keeps every joint and length of its suit's male row (every `*_up`, `shoulder_half_width`, `hip_half_width`, `upper_arm_length`, `forearm_length`, eye, helmet): `buildSkeleton(female) == buildSkeleton(male)` is static_asserted. Only drawn surfaces change: thinner limb radii, smaller shoulder balls and yoke (the narrower shoulder), narrower waist, new breast, glute and hip-flare forms. Thrusters, pack, stows, tube arms and carrier arms stay derived from the male row.
- **Bots alternate by agent id:** odd id female, even id male (`botGender`, FB-1a). Agent ids are minted sequentially from 1 (`GameServer::m_next_agent_id`), so a batch of bots alternates.
- **Voices:** DEEP `af_heart` (`en-us`), CORE `bf_emma` (`en-gb`), MERC `af_alloy` (`en-us`), Kokoro-82M as the male stand-ins. No accented voices: the developer found that non-English Kokoro voices read English words with their own language's letter rules.
- **Order:** the setting and wire first (FB-1a, FB-1b), then voices (FB-2) and the body (FB-3) in parallel, then the per-faction armour.
- **Clipping tolerance:** a first-pass female body may intersect an attachment, a held gun or an animated arm by up to 10 mm. Each body plan measures and lists these contacts with their depth. Two exceptions the developer accepted after measuring (26-12-17, probes `female-clear-1`, `female-clear-2`): the support arm crossing the breasts (below), and thruster exhaust columns through the glutes and hip flare (below). Neither is fixed by changing an animation or a hold search inside this series.
- **The female look (developer's picks from probes `female-look-1` … `female-look-3`, `female-clear-1`):** limbs 10 % thinner, shoulders 8 % narrower, waist 14 % narrower; breasts sized 4.75 % / 5.5 % / 6.25 % of stature (light / medium / heavy); egg-shaped glutes (round on top, tapering into the thigh) whose rearmost point lies 5 mm inside the pack's rear face, cheeks halfway between the hip joint and a slight overlap; a hip flare widening the outer hip by 5 %. The exact rules are in FB-3a and FB-3b.

## Measured facts

26-12-17, BASE `eafb4574b` (dependents) and `5ffefa16c` (probes; the modelling and animation sources are identical on `feature/female`):

- Dependents (`bazel query 'rdeps(//..., T)' | wc -l`): `//unbound/state:agent_identity` 453, `//unbound/modelling:suit` 762, `//unbound/modelling:anatomy` 96, `//unbound/modelling:body_solid` 179, `//unbound/game:voice_line` 477, `//src/unbound/render:faction_style` 151, `:anatomy_mesh` 58, `:seat_form` 61, `:mannequin_mesh` 60, `:core_muscle` 51, `:suit_mesh` 47, `:entity_effects` 30, `//src/unbound/session:voice_feed` 61. So the female rows must not go into `//unbound/modelling:suit` (`suit_geometry.hpp`): a presentation-only leaf keeps the sim out of the rebuild.
- Sim readers of body proportions: `kinematics/weapon_pose.hpp` (`shoulder_up`) and `kinematics/look_rig.hpp` (eye rest point, proportions), both joint-level; no physics, sync, server or rules file reads `suitBody`, `suitCoreBody` or `bodyLandmarks`.
- Drawn suit: `graphics` `suit_model` is `body` (the mannequin, `buildMannequinMeshes(suit)`), `capsule` or `mesh`; `mesh_quality` `high` or `ultra`. The mesh model is `buildSuitMeshes(suit, factionStyle(f).mesh, quality)`: an anatomy undersuit (`render/anatomy_mesh.hpp`, 13 parts per suit, independent of the faction style) plus the faction's armour (MERC `k_faceted_plates`, CORE `k_grown_muscle` whose base layer is the grown skin, not the undersuit, DEEP `k_scale_plates`). `buildSuitMeshUpload` (`render/renderer3d_impl.cpp`) builds every suit × distinct style at start-up into one `SuitMeshTable` per faction. A female body changes only the undersuit base meshes and the mannequin meshes, so a female table is the male table with those indices replaced.
- Clearance of the chosen female forms (probes `female-clear-1`, `female-clear-2`, over the weapon-clearance contract poses: every suit, carrier, contract weapon, yaw 0 and 125, every contract pitch):
  - Held weapons never enter the breasts, glutes or flare (0 mm on every suit).
  - The left upper arm (the support arm) enters the breasts: deepest 42 / 42 / 64 mm with the male core arm, 52 / 62 / 94 mm with the drawn arm (light / medium / heavy). Narrowing the breasts does not cure it (the slimmest tried still 19 / 23 / 46 mm at pitches from level to −45°). Accepted as first-pass clipping; a female support-arm pose is a follow-up (see Pieces).
  - Rest exhaust columns of the lower thruster cells pass about 25 mm into the glutes and 24 / 24 / 25 mm into the flare (the shipped male glute: 9.9 / 12.6 / −2.2 mm; accepted overlap `k_seat_column_overlap_mm` 13). Trimming the glute by up to 38 % of its volume leaves it at 25 mm: the columns run through where the glutes sit. Accepted by the developer.
  - The glutes stay 0.1 / 5.9 / 10.5 mm off the nearest orb at rest (no contact; the male glute keeps 15) and 33 / 42 / 30 mm off every stowed weapon.
- Start-up cost (probe `female-build-1`, `-c opt`): one suit's 13 undersuit meshes take 108–141 ms and its mannequin 21–26 ms; male undersuit 44.6k–47.7k and male mannequin 51.5k–57.1k triangles (budgets 60000 each). `.bazelrc` builds every configuration at `-O2`, so fastbuild times equal these.
- 2D draws every suit as a capsule: unaffected.
- Identity: `AgentIdentity` (`unbound/state/agent_identity.hpp`) travels in `k_player_info`, `k_roster` (recordings) and `k_roster_batch` (wire); bots have no roster entry (`agentGender` gives `botGender`).

## Pieces

### FB-1a, FB-1b Gender on the wire and the `player_gender` setting: done on `feature/female`

### FB-2 Female voices: planned, three plans, in this order

1. FB-2a voice packs: done on `feature/female` (`sounds/voice/standin_{deep,core,merc}_female/`, `generate_standin.py --gender`).
2. FB-2b: done on `feature/female`: six voice banks (faction × gender); every callout picks its speaker's gender from the roster on the live, host, client and replay paths.
3. FB-2c: done on `feature/female`: keys `voice_pack_{deep,core,merc}_female`.

FB-2 may run beside FB-3 (disjoint files).

### FB-3 Female body: planned, four plans, in this order

1. FB-3a: done on `feature/female`: the female `BodyProportions` rule and the female core and drawn bodies per suit in a new presentation-only leaf `//unbound/modelling:female_body`; same skeleton static_asserted.
2. FB-3b: done on `feature/female`: the breast, glute and hip-flare forms in the render leaf `female_form`; the anatomy host and undersuit for a gender; `anatomyBaseMeshes(suit, gender, style)` extracted from `buildSuitMeshes`; the measured contacts listed.
3. FB-3c: done on `feature/female`: the female mannequin; female mesh tables built eagerly at start-up (probe `female-build-1`: 436 ms for undersuit and mannequin over three suits in `-c opt`, under the 1500 ms rule); `RenderAgent::gender`, `FrameScene::ego_gender`; `meshesFor(state, gender)`; debris by gender.
4. FB-3d: done on `feature/female`: the shell fills the gender (roster, `player_gender`); the scene viewer's `--gender` / `--agent gender=` keys and the art critic's scene `female_a_bodies.sh`; playtest `P-REN-149`.

This replaces the earlier FB-3 (data and mannequin) and FB-4 (undersuit). FB-3c was split, because as one plan it would have touched about 18 files.

### FB-3e Female look pass: done on `feature/female`

The chest bottom and abdomen top keep 88 % of the male widths (`k_female_chest_waist_permille`), the developer's pick from probes `female-look-4`, `female-look-5`. The breasts' horizontal underside is intended. Not taken: a larger or narrower bust, a softer bust underside, smaller glutes with a thigh fillet, an 8 % flare. Issue 26-12-17-12 (seat join) stays open; the DEEP undersuit colour is ISSUE 26-09-28-06.

### FB-5 … FB-7 Female armour per faction: planned, three plans, strictly in this order (they share `suit_mesh.cpp/.hpp` and the renderer's female pass)

1. FB-5 `PLAN-female-merc-armour.md` (done, merged into `feature/female`):
   - `buildSuitMeshes(suit, gender, style, quality, pack)` with `SuitPackBuild::k_skipped`, which leaves out the gender-independent backpack, nearly all of a build's cost;
   - MERC on the female bodies, the chest a faceted "gem" over both breasts;
   - the renderer's female MERC table.
2. FB-6 `PLAN-female-deep-armour.md` (done, merged into `feature/female`):
   - DEEP's breastplate refined to 11 × 13 and cast onto chest and breasts, with the cascade and the heavy shell;
   - the pelvis cascade and tassets on the female seat.
3. FB-7 `PLAN-female-core-skin.md` (done, merged into `feature/female`):
   - the gendered CORE skin (pectorals and pelvis muscles dropped, breasts and female seat fused on);
   - the heavy's two breast domes;
   - start-up grows by about 1.9 s (`-c opt`) for the female CORE skin.

Probes `female-merc-1` … `female-merc-7` (`probes/`, BASE `d51ba3426`; round 7 `d6855cb84`) carry every number in those plans.

### FB-8 Support-arm pose that clears the breasts (done)

The left upper arm crosses the breasts (above). Developer's decisions (26-12-19):
- One shared skeleton and one shared pose set for both genders. The male left arm may move; only a large change justifies two pose sets. "Large" means the male left elbow moving more than 5 cm from today's pose at any settled hold.
- Target: the female *core* left arm (upper arm, elbow, forearm) sinks at most 10 mm into the breasts (issue 26-12-17-10's tolerance).
- Every aim pitch from −89° to +89°. Letting go of the gun with the support hand at extreme pitches is accepted. That is today's mechanism: the per-gun steady intervals of `k_steady_pitch_intervals`, searched against the male body.
- Levers, in this order:
  1. a shared settled left elbow hint, replacing today's `-chest.right - chest.up`;
  2. shared steady intervals re-searched with the female breasts as an extra left-arm check;
  3. a female-only hint, only where levers 1 and 2 would cost a gun its steady near level aim.
- Probes `female-arm-1` … `-3` (BASE `f9add5150`):
  - no shared hint keeps the male elbow within 5 cm and the female arm within 10 mm;
  - the cheapest that does turns the elbow 30° below outward and 20° forward;
  - its male elbow shift is median 4.6 / 4.8 / 6.1 cm and at most 6.8 / 6.7 / 8.8 cm (light / medium / heavy).
- Developer, 26-12-19:
  - "Shared, accept ~5–9 cm": one pose set.
  - Accepts the support hand letting go on steep down-aim, as long as nothing changes inside ±30°.
  - Asked whether shoulder-fired large guns were checked in hand. They were not: the held-arm cases cover only the side-arm, small and medium carriers (2–4), never the large one (5).
- The laser hold keeps today's hint: under the new hint the male laser arm left its joint limits at −80…−89°.
- The right (gripping) arm also enters the breasts, up to 38 / 44 mm on light and medium, worst airborne with a side arm. It is not addressed here; it is a follow-up.
- Plans:
  - FB-8a `PLAN-female-bust-model.md` (merged) moves the breast form into `//unbound/modelling` so the held-arm model can read it;
  - FB-8b `PLAN-support-arm-pose.md` (merged):
    - the support elbow hint (30° down, 20° forward) for steady and support holds, the laser keeping today's;
    - the held-arm model's left-arm breast check (`k_bust`, more than 10 mm);
    - `k_steady_pitch_intervals` re-searched, closing issues 26-12-17-10 and 26-11-28-02.
    - Probe `female-arm-4` ran the real search: every window keeps [−30, 30], and A4 has 0 violations on all suits.

### FB-9 Front-end picks: planned, two plans, independent (disjoint files, may run in parallel)

- FB-9a `PLAN-gender-pick-wizard.md` (merged): a gender `<select>` on the first-start wizard's player step, an optional `gender=` line in POST /setup/player, a `gender` parameter on `createPlayerSet`. Module `serve` only. New playtest step P-CFG-62 supersedes P-CFG-09.
- FB-9b `PLAN-gender-pick-tutorial.md` (ready, Pair low): a Male/Female radio pair in the tutorial WELCOME dialog, passed through `NameDialogResult` into the installed set (`withNameDialogAnswers`). Modules `tutorial` and `app`. New playtest step P-CFG-63.

The tutorial's scripted agents (`tutorial/director.cpp` `rosterIdentities`) stay male.

## Open decisions for the developer

None. Decided by the developer on 26-12-18:
- **MERC chest (FB-5, merged):** keep it as shipped, a mirrored faceted plate per breast with a chamfered band over the valley on the heavy.
- **DEEP tassets (FB-6, merged):** keep the flare as final, the female DEEP look. The tassets hang straight from the hip flare like a short skirt, 7–8 cm wider than the male's. No narrower-tasset follow-up.
- **CORE heavy (FB-7):** keep two milky breast domes in place of the one chest dome.
- **Start-up (FB-7):** accept about +1.9 s in `-c opt`, all of it CORE's female skin. A lazy or worker-thread build of the female tables is a later follow-up, not planned yet. MERC and DEEP cost about what their female undersuit pass cost before.

## For the orchestrator

Run nothing from this file as a task. Implement the plans marked `Status: ready` on `feature/female` and ping the planner on each merge.

- FB-3e merged into `feature/female` (`bf0731cf4`). Art critic: mergeable, no blockers; the narrowing reads on the medium in the close 1920x1080 front shot and, where the arms leave the outline free, on light and heavy. Its notes: the bots' sword rest pose holds the forearms over the waist and hides that region on light and heavy (already the scene-viewer follow-up above); a faint shading crease where chest meets abdomen, visible only enlarged (taste, low confidence). Next ready piece: none; FB-5 … FB-7 wait for the planner.
- Planner, 26-12-18: FB-5, FB-6 and FB-7 are written and `Status: ready`.
  - Run them one after another: FB-6 only once FB-5 has merged, and FB-7 only after FB-6.
  - Each states the FB-5 tests it narrows.
  - FB-5 is committed as `d6855cb84`.
- Planner, reply to FB-5 merged (`b470b55b0`): lessons applied.
  - FB-7 (`PLAN-female-core-skin.md`, still ready):
    - the call-twice determinism test is removed;
    - the breast domes are now stated as binding constraints, with the probed spoke rule as the starting point the coder may change if the art critic blocks it. The constraints: two mirrored, separately closed domes; each meets every chest-dome clause on the female skin; the `+z` ray from each breast apex crosses one.
    - Whether the two domes read as bridging the valley is the critic's call, not a test: on the heavy the probed footprint's inner edge lies only about 1.6 mm off the midline.
  - FB-6 (already with the coder): please drop its test-contract line "Determinism." (GUIDELINES.md, state-free functions).
    - Its breastplate is cast at 11 × 13 onto the chest and breasts, so there are no free flat facets of the MERC kind. Your critic addendum stands.
- Planner, reply to FB-6 merged (`593254d28`): acknowledged; FB-7 needs nothing more from the planner.
  - The addendum covers the one figure FB-7's header sketch prints, "measured `R + 0.07 mm`" in the light-pelvis orb clause: the bound is `|v - c| >= R`, and the figure belongs in the plan or a test comment, not the header.
  - The three points for the developer (blade-like tassets, glossy shared material, white lips) are noted for the morning hand-over.
  - Later plans will name the level-surface cast for stacked layers and keep /tmp defaults in scene scripts.
  - Probes are unavailable until about 22:00 (Europe/Berlin): the prober's model has reached its weekly usage limit.
- Planner, 26-12-19: FB-8 is planned as two plans, strictly in this order:
  - FB-8a `PLAN-female-bust-model.md` (ready, pair low), the move of the breast form into `//unbound/modelling`;
  - then FB-8b `PLAN-support-arm-pose.md` (ready after FB-8a, pair normal).
  - FB-8b changes the male left arm too; the developer accepted that. Its scene shoots both genders.
  - At FB-8b's merge, file the right-arm issue its Out-of-scope section names, delete issues 26-12-17-10 and 26-11-28-02, and swap the P-REN-149 known line as marked below.
- Still open from the earlier reply: issue 26-12-17-13 stays standalone; a scene-viewer key for "no arm item" or "rest pose" goes into the next scene-viewer plan; P-REN-149 and P-AUD-22 are held until the main merge.

### Playtest steps held for the merge into main

PLAYTEST.md is over its 150-step cap; these go in when the branch merges into `main`, against steps retired then.

`P-REN-149` Female bodies in play. Set up `./play --host` on map `flat`, mode tdm, `bots 4`, 3D, 1280x720 then 1920x1080; `suit_model = mesh`, then `body`; `mesh_quality = high`, then `ultra`.
- (1) Set `player_gender = female` in the player config. Pick each suit in turn, in third person, and orbit at 2 m and 5 m.
  - Correct: your suit shows breasts on the chest, a narrower waist, thinner arms and legs, and round glutes and broader hips under the pack. Its height and stance are unchanged.
  - Wrong: your body looks the same as with `player_gender = male`; or a female form floats apart from the body.
- (2) Look at the four bots in each faction (`/bot spawn <team> <count> [l|m|h]` for others).
  - Correct: about half of them are female (the odd agent ids).
- (3) A second client, `./play --connect 127.0.0.1` with `player_gender = male`, watches the host.
  - Correct: it sees the host female and itself male.
  - Then set the joiner to female and reconnect: the host now sees the joiner female.
- (4) Kill a female bot with debris on.
  - Correct: its falling pieces show the breasts and glutes.
- Known and accepted for now:
  - DEEP's female hip tassets flare out like a short skirt (FB-6; the developer's final look);
  - the right (gun) arm may enter the breasts when airborne with a side arm;
  - the rest exhaust flames pass through the glute edges.

It supersedes no existing step.
- FB-5 merged into `feature/female` (`b470b55b0`; 1070 unit + 25 smoke green). Two fix rounds:
  - art critic round 1 blocked the plan's 6 × 7 grid: undersuit showed under and beside the bust, and the same-way diagonals read as a sawtooth. The coder replaced it with a 5 × 4 mirrored grid per half (floor row below the bust, flank column round it, diagonals toward each apex, lift by bisection) and the heavy's shell with a chamfered band bridging the valley; the header holds the current rule, the plan's grid table does not;
  - round 2 mirrored the rim walls' splits and tied `k_merc_female_chest_plate_vertices` to the grid.
  - Filed: 26-12-18-03 (the female pelvis plate's top stands 1.3–4.5 mm proud of the abdomen plate: two bright dashes in close shots), 26-12-18-04 (pre-existing: torn lattice at the female seat-to-waist seam and shoulders).
  - Taste for the developer: the flank wall meets the body in a concave scallop; the heavy band reads as a straight bumper bar from the quarter.
  - Plan lessons: a determinism test ("two calls give equal results") is forbidden by GUIDELINES; a picture-judged grid table is better stated as the Correct line plus constraints than as fixed rows and columns.
  - P-REN-149's "Known and accepted" line drops MERC. Next: FB-6.
- FB-6 merged into `feature/female` (`593254d28`; 1070 unit + 26 smoke green). One fix round plus one header-only round:
  - the coder applied FB-5's lessons up front and departed from the plan's chest: its own mirrored 11 × 9-per-half breastplate grid (floor row below the bust, flank column cast onto it), 2232 vertices (`k_deep_female_breastplate_vertices`), smooth outer normals, a new heavy shell (`k_deep_female_chest_shell_vertices`); the plan's acceptance count and vertex table are superseded by the header;
  - round 1: a flipped corner triangle (plate not closed), the medium's second chevron lip broken (casts offset along the normal folded the chevrons; now every female chest cast lands on a level surface of F along its own ray), the heavy shell quilted and leaving the bust's underside bare; the scene script's default `out` back under /tmp (an orchestrator brief error);
  - header round: the shell's level bound (`F >= g + 4t` for every non-standoff vertex), `smin` defined, cast tolerance 0.01 mm.
  - Filed: the seat speckle in the female DEEP base mail joins 26-12-18-04 (same seat region; base mail, not armour).
  - For the developer: the tassets still read as two diverging blades (the male's do too; the female's flare 7–8 cm further), and the smooth plates make the shared glossy material prominent (`deep.md` asks matte); the lit lips draw white, not orange (pre-existing).
  - The scene has 18 shots (a `low_front` per suit added). Next: FB-7.
- FB-7 merged into `feature/female` (`ac0226321`; 1070 unit + 26 smoke green). No fix round; the tester needed two extra passes to cover the plan's dome and clearance clauses on the female (none failed).
  - Deviation: the breast domes' footprint share is 0.8, not 0.95: at 0.95 the two domes cut into each other across the midline. The header now promises every right-dome vertex lies right of the midline (tested).
  - Critic: mergeable. Share 0.8 is right (do not move the centres outward). Taste for the developer: in profile each dome reads as a thick lens (about the male chest dome's rise over a smaller footprint; a male side shot at the same camera shows the male's thinner, orchestrator-judged as parity, not a defect); at 2.5 m the two white domes read more like discs than grown armour.
  - Not re-timed: the +1.9 s eager female build.
  - With FB-7 the female armour series FB-5…FB-7 is complete. P-REN-149 is no longer blocked by missing faction armour; FB-8 (support-arm pose) stays unplanned.
