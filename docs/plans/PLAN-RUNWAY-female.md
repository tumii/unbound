# PLAN-RUNWAY-female: female suit bodies and voices, the series

Status: runway (not implementable; no coder reads this as a task)
Branch: `feature/female`, worktree `.claude/worktrees/female-voice-packs`
Concept rows: none. `guidance/` has no row on gender; `guidance/unbound - gameplay.csv` "voicecommands (vgs)" is the voice-line system the voices extend. `docs/background/suit.md` "Open decisions" 2 ("Female variants: how proportions change under the armour") is the human-owned art question this series answers in code; the developer updates that file.
Source: the developer's request in the planning session of 26-12-17 (no backlog file), quoted:

> Add female models/voices!
> * Add option per player config male/female
> * Add player model for female for all fractions
>   * same height, slightly thinner arms/legs, slightly narrower shoulders, slightly broader hips/larger booty; visibly narrower waist; clearly visible addition of breasts
>   * The overall proportions shall be very similar; the gameplay shall not be affected, but it should be distinguishable which gender the model represent
>   * The "no collision" promises shall largely still hold, though in the first pass I do not want to re-search all animations only due to 1cm of clipping somewhere with an unfinished model.
> * Also add female voices (beat AE/BE+distinct third)

Owner: planner + developer for the goal, decisions, facts and pieces; the orchestrator keeps the state sections current (marked "orchestrator").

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

### FB-9 Front-end picks: done, two plans, independent (disjoint files, may run in parallel)

- FB-9a `PLAN-gender-pick-wizard.md` (merged): a gender `<select>` on the first-start wizard's player step, an optional `gender=` line in POST /setup/player, a `gender` parameter on `createPlayerSet`. Module `serve` only. New playtest step P-CFG-62 supersedes P-CFG-09.
- FB-9b `PLAN-gender-pick-tutorial.md` (merged): a Male/Female radio pair in the tutorial WELCOME dialog, passed through `NameDialogResult` into the installed set (`withNameDialogAnswers`). Modules `tutorial` and `app`. New playtest step P-CFG-63.

The tutorial's scripted agents (`tutorial/director.cpp` `rosterIdentities`) stay male.

### FB-10 Gun arm clear of the breasts: done, merged into `feature/female`

- FB-10 `PLAN-right-arm-bust.md` (ready, pair normal; module `animation`, seven files). Closes issue 26-12-19-02.
- Where the right arm's core would lie more than 10 mm inside the female breasts, its elbow turns about the shoulder→wrist line (at most −30°, measured −19.8° at worst) just far enough to clear. The hand and gun do not move.
- The pose is shared, so male elbows move up to 53 mm (within the accepted 5–9 cm). It affects presentation only: no sim, server or net target depends on `:human_arm`.
- Probes `right-arm-1` … `-4`:
  - worst depth 10.0 / 10.0 / −12.9 mm (light / medium / heavy), from 38.4 / 43.8 / −12.9;
  - hold tables unchanged;
  - full suite 1074 of 1074 with the 5 mm sample-count fix.

### FB-11 Suit skins built after start-up: done, merged into `feature/female`

- FB-11 `PLAN-suit-mesh-background.md` (ready, pair normal; modules `render` and `app`, six files). The developer asked for it on 26-12-19: skins may appear within the first seconds.
- Today the window stays black about 25.5 s while every faction skin builds (`startup-1`). Built on 14 worker threads they take about 8 s, and the result is byte-identical.
- Until they are ready, `mesh` suits draw as the mannequin.
- The scene viewer, offscreen and `--capture` runs keep the blocking build.
- Up front it still builds the mannequins, hands, arms, clearance tables, orbs and flags: 0.42 s (`startup-2`).
- It shares no file with FB-10, so the two may run in parallel.

## Open decisions for the developer

None. Decided by the developer on 26-12-18:
- **MERC chest (FB-5, merged):** keep it as shipped, a mirrored faceted plate per breast with a chamfered band over the valley on the heavy.
- **DEEP tassets (FB-6, merged):** keep the flare as final, the female DEEP look. The tassets hang straight from the hip flare like a short skirt, 7–8 cm wider than the male's. No narrower-tasset follow-up.
- **CORE heavy (FB-7):** keep two milky breast domes in place of the one chest dome.
- **Start-up (FB-7):** accept about +1.9 s in `-c opt`, all of it CORE's female skin. The worker-thread build of all faction skins is FB-11. MERC and DEEP cost about what their female undersuit pass cost before.

## Branch rules

- Merges from `main`: allowed whenever the orchestrator likes.
- Kernel hash and snapshot format: may change (the branch holds snapshot format 87 and its own kernel hash; every merge from `main` re-pins the hash).
- Issue IDs: the branch files under `main`'s date scheme; check `main`'s `docs/issues/` before taking a number.
- Smoke: deferred (`.smoke-deferred` on the branch) until "Branch end".

## Branch state (orchestrator)

- Forked from `main` at `eafb4574b`; `main` last merged in at `e14f40f82` (merge `a35ad68e0`; kernel hash re-pinned to `0x198460c6c9e081e4`, ski-lock hash and snapshot format 87 kept).
- Branch head after merging `main` (`242e169dd`; `main` at `b7e2f40af`, no kernel-hash or snapshot change from `main`); unit gate green there: 1093 tests (smoke deferred).
- Open issue files the branch filed: 26-12-17-12, 26-12-17-13, 26-12-18-03, 26-12-18-04.
- Done and merged into the branch: FB-1a/1b, FB-2 (three plans), FB-3a–3e, FB-5, FB-6, FB-7, FB-8a, FB-8b, FB-9a, FB-9b, FB-10, FB-11.

## In flight (orchestrator)

None.

## Resume here (orchestrator)

Every piece but the cleanup is done. Branch end step 1 done (`main` merged at `242e169dd`, unit gate green, 1093 tests). Next: step 2 (reconcile docs and held steps against `main`), then the planner writes `PLAN-female-cleanup.md` from "Leftovers for the cleanup plan" and the orchestrator runs it.

## Leftovers for the cleanup plan (orchestrator)

- FB-5: the female MERC flank wall meets the body in a concave scallop; the heavy band reads as a straight bumper bar from the quarter (taste, for the developer).
- FB-6: the DEEP tassets read as two diverging blades (the male's too); the smooth plates make the shared glossy material prominent (`docs/background/deep.md` asks matte); lit lips draw white, not orange (pre-existing).
- FB-7: in profile each CORE breast dome reads as a thick lens, and at 2.5 m the two white domes read more like discs than grown armour (taste). The eager female skin build costs about +1.9 s at start-up (FB-11 addresses it).
- FB-8b critic, pre-existing: blown-out white chest highlight on the heavy; the imploder stock against the visor at pitch 30; a floating pale slab near the left wrist.
- FB-9a nit: no test pins "male" as the wizard's preselected option (`serve/config_server.hpp` page comment promises it).
- FB-9b nit: the tutorial WELCOME dialog's "Gender" label sits right of its radio pair (matches the colour pickers).
- A scene-viewer key for "no arm item" or "rest pose" (the bots' sword rest pose hides the waist on light and heavy) belongs in the next scene-viewer plan.
- `//src/unbound/render:spine_foot_test` runs near its 300 s timeout under load (it timed out once at load 16-21, passed alone); may need a larger `size` or `timeout`.
- FB-11 nits: the ready line's clock starts after the start upload, not at the constructor (`renderer3d_impl.cpp`, `m_suit_build_start`); `suit_mesh_upload.cpp` names `ThrusterClearance` without its include and without the `//src/unbound/animation:thruster_clearance` dep; `suit_mesh_upload_test.cc` uses `std::optional` without `<optional>` and compares `ThrusterClearance` member by member; the blocking build briefly holds a second copy of the faction meshes.
- FB-11, **must-fix before the branch merges into `main`**: `--ui-capture` live captures (the advent videos) build the suit skins in the background, so captured `mesh` suits draw as the mannequin for the first seconds. `capture_mode` (`app/main.cpp:801`) is `--capture` only; the two `want_3d && !capture_mode` choices of `create3dRendererBuildingSuits` (`app/main.cpp:1009`, `:1027`) must also exclude `early_net.ui_capture_dir`. Checked after merging `main` at `242e169dd`.
- FB-10: `arm_bust_smoke_test`'s assertion that `heldArmPoseViolations` reports no right-arm `k_bust` holds by contract (that function never reports `k_bust`); drop it or base it on `heldArmReport`. `HeldArmBustDepthTranslationTest` does not by itself prove the 5 mm step-count fix. Intermediate commit `0e0c4385d` is red (commits in reverse plan order). Critic, pre-existing: the small chaingun's grip shows a thin grey wire rectangle like a debug frame; the chaingun barrels overlap the helmet in the front view.

## Held playtest steps (orchestrator)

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
  - the rest exhaust flames pass through the glute edges.

It supersedes no existing step.

`P-SHELL-12` Start-up with background suit build, 3D, `suit_model = mesh`, `mesh_quality = high`, at 1280x720 and 1920x1080 windowed; `./play` local play with `map_path = maps/dangerous_crossing_t2.map.ubd`. It supersedes `P-SHELL-10` (a) (delete that part at the merge into `main`).
- Correct: the window shows the loading box "loading dangerous_crossing_t2 (<mode>)" within 2 s of launch, its 6 lines ticking from "[ ]" to "[x]"; on the spawn screen and in play, suits first show as the plain mannequin, then switch to their faction skins in a single frame (that one frame may stutter); stdout has one line `[render] suit meshes ready after <s> s (upload <ms> ms)` with `<s>` at most 15 on an 8-core or larger machine; closing the window during the loading box exits 0 within 10 s.
- Wrong: a black window for more than 5 s before the box; suits that never get their skins; the ready line missing or printed twice; skins flickering between mannequin and mesh.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches"; the merge into `main` waits for the developer's word. P-REN-149 moves into `PLAYTEST.md` then.
