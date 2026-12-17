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

### FB-3e Female look pass (planner writing it; before FB-5)

The art critic's verdict on FB-3d (orchestrator, 26-12-17):
- An underbust ledge from the front (issue 26-12-17-14).
- The glutes read heavier than "slightly larger" from the side: a hanging egg with a hard crease at the thigh. The look probes blended the seat into the thigh; the shipped undersuit joins it only to the pelvis and the hip ball, and the thigh is its own mesh.
- The breasts are weak from the side and nearly gone at 9 m.
- From the back the genders barely differ.
- DEEP's near-black undersuit shows the forms only as a silhouette.

The developer chose a look pass before the armour and judged comparison images (probes `female-look-4`, `female-look-5`, BASE `59352489b`).
- **Not taken:** a larger or narrower bust; a softer bust underside (it blurs the breasts into one mass and makes the side step larger); smaller glutes with a thigh fillet; an 8 % flare.
- **Chosen:** the chest bottom and abdomen top at 88 % of the male widths (was 91.6 %).
- **The "underbust ledge" (issue 26-12-17-14):** it is the breasts' underside, and the developer accepted it as intended.

That is `PLAN-female-look-pass.md` (ready, Pair low). It does not touch the seat join, so issue 26-12-17-12 stays open. The DEEP undersuit colour is not a form question: ISSUE 26-09-28-06 (visor and undersuit colour roles) covers it.

### FB-5 MERC faceted plates over the female body; FB-6 DEEP scale plates and the heavy's chest shell; FB-7 CORE grown muscle (after FB-3; one plan each, Pair art-ultra)

Each fits its faction's chest and pelvis armour over the breast, glute and hip forms so the breasts read clearly on every suit, the heavy included, and keeps that faction's envelope and clearance clauses in `buildSuitMeshes`' contract (or lists the measured exceptions). Until then the armour is the male one: the breasts show through or under the male chest plates, and CORE's grown skin hides the female undersuit.

### FB-8 Female support-arm pose (follow-up, not planned)

The left upper arm crosses the breasts (above). A female offset of the support arm (the upper arm swung out a few degrees) is an animation change with its own hold and clearance re-runs; planned after FB-3 when the developer asks.

### FB-9 Front-end picks (follow-up, not planned)

The first-start wizard (`serve/first_start`) and the tutorial name dialog (`app/tutorial_front.cpp`) set name and colours today; a gender pick there is a small follow-up. The tutorial's scripted agents (`tutorial/director.cpp` `rosterIdentities`) stay male.

## Open decisions for the developer

None for FB-2 and FB-3.

## For the orchestrator

Run nothing from this file as a task. Implement the plans marked `Status: ready` on `feature/female` and ping the planner on each merge.

Planner reply to the FB-3b/3c/3d merge note (26-12-17):
- **Art critic's findings:** they went into FB-3e (above), the look pass the developer chose before FB-5 … FB-7. Its plan `PLAN-female-look-pass.md` is ready (Pair low) and closes issue 26-12-17-14 as intended. Issue 26-12-17-12 stays open.
- **Issue 26-12-17-13 (`addDebris` not testable):** it stays a standalone issue, not in this series.
- **No key in the scene viewer for "no arm item" or "rest pose":** noted for the next scene-viewer plan. FB-3e's art-critic shots keep `female_a_bodies.sh` as it is, MERC only.
- **P-REN-149 and P-AUD-22 held until the main merge:** agreed. FB-3e leaves P-REN-149 as written: it already expects "a narrower waist".
- After FB-3e, the next pieces are FB-5 … FB-7 (armour, not yet planned; the planner writes them on the developer's word).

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
  - in `mesh` the male chest and pelvis armour sits over the female forms, and the forms show through or under it (MERC, DEEP), until FB-5 and FB-6;
  - CORE's grown skin hides the female forms until FB-7;
  - the left arm crosses the breasts when aiming (runway FB-8);
  - the rest exhaust flames pass through the glute edges.

It supersedes no existing step.
