# PLAN-RUNWAY-advent: the advent video series (02–11), what is left

Status: runway (not implementable; no coder reads this as a task)
Backlog source: `docs/backlog/short-videos.md` (human-owned; the series blueprint, videos 2–5, titles, transitions, ad still); for 06–11 the developer's brief in a planning session (no backlog file) and `docs/backlog/advent-learning-weapon-slots.md` for video 10; this runway is their record.
Owner: planner + developer. The orchestrator may edit only the "Branch state" block and tick the "Pieces" table's status column; everything else is the planner's.

The handover between planner sessions for the advent videos. A planner reads it before writing a `PLAN-advent-NN-*` plan for videos 10–11. A piece becomes its own `PLAN-<slug>.md` in the template's shape; this file shrinks as pieces land and is deleted when 11 is accepted and batch 1 is merged back.

## The series

Logo start colours continue the faction cycle of `tools/capture/advent/ASSEMBLY.md`; the series data is in `tools/capture/advent/series.json`, the assembly in `tools/capture/advent/assemble.py`.

**Batch 1 (02–05)** is rendered and assembled (`generated/advent/final/02.mp4` 31.97 s, `03.mp4` 28.52 s, `04.mp4` 30.68 s, `05.mp4` 28.4 s, main checkout); scripts under `tools/capture/advent/02`–`05`. No plan for 02–05 is open. What is left is the developer's acceptance, any re-render it asks for, and the merge-back. Batch 1 runs on the branch (below).

**Learning videos (06–11):** six short videos, one mechanic each, in the advent look; they run on `main`.

| NN | topic | `logo_from` | state |
|---|---|---|---|
| 06 | jetting | `merc.effect` | landed: `tools/capture/advent/06/` (`lesson.json`, `SCENES.md`), `generated/advent/final/06.mp4` |
| 07 | skiing | `merc.player` | landed: `tools/capture/advent/07/`, `final/07.mp4` |
| 08 | arm slot | `core.effect` | landed (reworked once): `tools/capture/advent/08/`, `final/08.mp4` |
| 09 | throwables | `core.player` | landed: `tools/capture/advent/09/`, `final/09.mp4` |
| 10 | weapons | `deep.effect` | merged |
| 11 | invite: a message card ("come play with us", "2026-12-15 21:00 cet", "Unbound discord"), no lesson | `deep.player` | merged |
| 12–14 | interviews: origin story, what differentiates Unbound, why this project (`interview.py`) | `merc.effect`, `merc.player`, `core.effect` | merged |

The target laser left the series (developer); it comes back as 12 or later only if the developer asks.

## Where the learning videos run (06 and later)

- On `main`, in the normal loop: scripted `scene_replay` runs on the current kernel, no playtest replays.
- Each scene script checks its trace or digest lines before capturing and stops with `<script>: scene: expected '<line>'`. A sim change that moves a scene shows up there and is re-tuned in a plan of its own.
- `scene_replay --mode ctf` runs a 3010 ms pre-roll: trace times run 3010 ms ahead of the script's `--do` times.
- Scripts and tracks: `tools/capture/advent/NN/`; intermediates `generated/advent/NN/`; finals the main checkout's `generated/advent/final/NN.mp4`, rendered from `main` after the asm plan merges.
- Track `fov` is horizontal (`render/fov.hpp`): at 1536 × 1080 the half-angles are 35° horizontal and 26.2° vertical.

## Batch 1 (02–05): branch state

- Phase: **B**. `feature/advent-videos` holds the working kernel; its worktree is `.claude/worktrees/advent-videos`. Recordings made with a `main` binary do not play on the branch.
- Working kernel (the branch): `k_kernel_identity_hash` = `0xee984015f120775c`, `k_ski_lock_identity_hash` = `0xeab0b9a4ca1916aa` (`src/unbound/physics/kernel_identity_test.cc`), `k_snapshot_format_version` = 84 (`src/unbound/sync/serialization.hpp`).
- Fork commit: `32b0615`.
- `main` for reference: `k_kernel_identity_hash` = `0x8c43565b2cb25b1f`, `k_ski_lock_identity_hash` = `0xee43f59fd28bb8c6`, `k_snapshot_format_version` = 86.

## Branch rule (phase B)

Why: the 12-01 and 12-02 playtest replays (snapshot 84, main checkout's `replays/`, git-ignored) are the only source of the gameplay and shenanigans scenes; bot routes, capture windows, camera-track times and edit-list cuts, and the scripted choreography of 03–05 are tuned to the branch kernel. `tools/capture/advent/02/feature.sh` stops when the digest differs from its edit list.

- **Where advent 02–05 plans run.** On the branch only, with `Branch: feature/advent-videos` under the plan's `Status:` line.
  - The orchestrator runs them from a session started inside the branch worktree (`cd .claude/worktrees/advent-videos && claude --agent orchestrator`), merges into the branch with `--no-ff` and runs the full merge gate there.
  - A `main` session never spawns a branch plan, and a branch session never spawns any other plan.
- **The branch keeps the working kernel.** `kernel_identity_test` stays green with the values above; a branch plan that would change either hash goes back to the planner.
- **No merges from `main` into the branch.** A non-sim fix the videos need goes over with `git cherry-pick -x <commit>`, only if it does not touch `kernel_identity_test.cc` or `serialization.hpp`. A tooling fix needed first is made on the branch and reaches `main` with the merge-back.
- **Ids.** Issues filed on the branch take `NN` from 50 up; playtest steps on the branch take area `VID`. The orchestrator keeps the branch's knowledge docs current.
- **Recordings.** Only snapshot-84 replays play on the branch. A playtest recorded with a post-fork binary is usable only through a capture made on `main`; the plan says which checkout captures which clip.
- **Outputs.** Intermediates go to `generated/advent/NN/` of the running checkout; a finished video is copied to the main checkout's `generated/advent/final/NN.mp4` via `$(git rev-parse --path-format=absolute --git-common-dir)/../generated/advent/final/`.

## Merge-back (when the developer accepts 02–05)

1. Tag the branch tip `advent-batch-1` (on `main` the 02–05 scripts no longer run; the tag is where they do).
2. On `main`: `git merge --no-ff feature/advent-videos`. Expected conflicts are in the knowledge docs only: keep `main`'s sim facts (the version block in `STATUS.md`, `status/*.md` numbers), add the branch's tooling lines. Run the full gate on `main`.
3. `bazel clean --expunge` in the branch worktree, `git worktree remove .claude/worktrees/advent-videos` (outside the sandbox), `git branch -d feature/advent-videos`. The tag stays.
4. Delete the batch-1 sections of this runway (branch state, branch rule, merge-back, replays) in the merge's docs commit; name the tag in the run log.

## Replays (main checkout `replays/`, snapshot 84)

Spare material for a re-render; `replay_info --highlights FILE` and `--kills FILE` list midairs and kills.

| file | content |
|---|---|
| `20261202-211148-ubd_drop-client-low.ubreplay` | 5 exact midair kills (best 90.0 m disc, fire 210100, kill 210740); used by 02 |
| `20261202-214646-ubd_drop-client-low.ubreplay` | 115.2 m impaler S kill (fire 102870, kill 104080), the longest |
| `20261202-212413-ubd_drop-client-low.ubreplay` | 81.6 m disc candidate at 518050 |
| `20261202-204524-raindance_ta-client-low.ubreplay` | 47.3 m disc kill at 217390; 79.4 m candidate at 210170 |
| `20261202-202000-arx_novena_ta-client-low.ubreplay` | two disc kills of about 22 m; 62–66 m candidates |
| `20261202-203218-ubd_rabbit_hole-client-low.ubreplay` | two disc hits of 41.6 and 46.8 m |

## The learning-video template

Implemented by `tools/capture/advent/lesson.py`; format and layout in `tools/capture/advent/LESSON.md`. The decisions that bind new videos:
- Order: logo, title card (kicker `today we learn about`, title, tagline), points, summary card, optional outro or coda, ad card (every learning video ends on it).
- Split view: a 1536 × 1080 capture beside the info column, which shows **only the current point** (per scene, not accumulated). Within a point the body may be a growing list of up to six unwrapped lines (as in 09); no highlight of the newest line.
- Grids: 2 × 2, 3 × 3 or 4 × 4 tiles, HUD `no`, no keys overlay; a tile may be the logo `U`. 2 × 2 tiles are captured at 1536 × 1080, 3 × 3 and 4 × 4 at 1024 × 720.
- Text limits are measured widths (`lesson.text_width`): panel lines 328 px; summary keys 520 px, bodies 1000 px; up to six summary rows.
- Big shots show the `keymap` element lit by the followed agent's recorded keys (advent HUD set `keys`, `tools/capture/advent/config.sh`).

## Video 10: weapons (storyboard decided; point 1 measured)

Backlog source: `docs/backlog/advent-learning-weapon-slots.md` (the developer's draft; its slide text is quoted below).

Concept sources (no deviation or under-playtest file touches them, except `deviation-mortar-fuse.md` for the mortar's fuse: it arms 0.5 s after launch and bounces 1 s before it bursts):
- `guidance/unbound - weapons - public summary.csv`:
  - "default weapons" / "general": "here we have a handful of weapons available in three alternatives: small, medium and large; those should be the bread-and-butter weapon";
  - "chaingun": "... high rof, small spinup time, no reload, best at continuous damage"; "impaler": "... high rof but long reload; best at burst damage"; "shuriken launcher": "... best alround"; "grenade launcher": "... large splash ...; best at denial of area"; the S/M/L sub-rows of the disc and grenade launchers: "only dps increase with size";
  - "unique weapons" / "general": "armor specific weapons that can have special effects"; heavy "(large)" "mortar" and "boom blaster";
  - "arm slot weapons" / "railgun": "as many shots as grenade slots, shots special reeeealy fast projectile".
- `guidance/unbound - loadout.csv`: "general" ("Slots in comon: melee, sidearm and small weapon slots"), "light" ("comes with no additional slot"), "medium" ("comes with an additional medium slot"), "heavy" ("comes with a medium and a large slot"), "specific" ("a mortar ... is only available in 'large' and thus restricted to 'heavy armor'").

Game rules the scenes rely on (code, read for this runway):
- **Categories** (`unbound/common/weapon/weapon_categories.hpp`): side arm, small, medium, large (plus melee and arm). The video uses these names; light, medium and heavy stay the suits' names (developer). The draft's gist line "side arm, light, medium, heavy" becomes "side arm, small, medium, large".
- **Suit slots** (`unbound/common/suit/suits.hpp` `capacity`): light side arm + small; medium + medium; heavy + medium + large. A medium weapon may ride a heavy's large carrier (`capacityHolds`, `unbound/game/loadout.hpp`). Mortar and boom blaster are large, so heavy only.
- **Main lines and their sizes** (`unbound/common/weapon/weapons.hpp`, `magazine.hpp`, `explosion.hpp`, `spinup.hpp`). Each S/M/L line differs in one attribute, as the draft says:
  - disc launcher S/M/L: blast yield 250 / 312.5 / 375 (push 4.0 / 5.0 / 6.0 kg·m/s); shuriken (the disc variant, no splash) hits 635 / 795 / 950;
  - grenade launcher S/M/L: pure push, ×1.0 / 1.24 / 1.5 (its damage is the push part, `bluntHitpoints`);
  - chaingun S/M/L: a round every 66.7 / 50 / 40 ms; spin-up 250 / 500 / 750 ms;
  - imploder S/M/L (and impaler, the variant without explosive tips): magazine 2 / 4 / 6.
  - **The side-arm column:** the chaingun line's side arm is the **pistol** (the chaingun S bullet and rate, 16-round magazine); the grenade line's is the **thumper** (one impulse grenade, push as the GL L, 800 ms cooldown); the imploder's is the **imploder XS** (1 round). There is no side-arm disc, so that cell is the U.
- **Unique weapons:** railgun (arm only, `fitsArmSlot`; slugs refill one per 30 s, `k_railgun_reload_ns` in `unbound/game/arm.hpp`); side arms revolver and shotgun; large mortar and boom blaster. The ball launcher is the tutorial's teaching side arm (`unbound/game/weapon_rating.hpp`) and stays out.
- **Side-arm draw:** 50 ms (`k_sidearm_switch_divisor` in `unbound/game/loadout.hpp`, a third of the suit's 150 ms switch). At x0.25 that is 200 ms of video, so 1d slows to x0.1 around the draw.
- **Shotgun:** 8 pellets of about 31–33, cooldown 900 ms (`weapons.hpp`). A light has 500 armour and 500 shield, so one blast does not kill a full light.
- **Factions:** team 1 draws CORE, team 2 DEEP, team 0 MERC (`render::factionOfTeam`; `scene_script.hpp` `team` 0..4); faction styles differ in helmet and mail (`render/faction_style.hpp`).
- **Health keys:** `armor=`/`--armor` and `shield=`/`--shield` (percent; the shield key also starts the 3 s regeneration gate).

**Stage (developer): `ubd_stalactite_s`, the DEEP (team-2, north) bastion** (the flag terrace; `maps/ubd_stalactite_source/gen_stalactite.py` `stalactite_s_layout()`; the north half is the 180° image of the south, so a south point P(x, y) maps to (−x, −y)). Measured geometry (`learn10-stage-1`, BASE `874c445`), world mm:
- flag at (0, 237000), z 186670;
- the terrace spans x −98…+37 m, y 246…290 m; floor 183.33 m at the back (y ≥ 280) rising to 186.67 m from y ≤ 261 to the front edge at y ≈ 246, which falls to 164 m (y 244) and below 100 m (y 238);
- the gangway floor is 183.33 m along y = 285 over x −272…+290; its ceiling is 211–222 m (lowest 210.9 m at x 130). East of the bastion (x ≥ 40) the floor falls to 142 m at y 260 and 101 m at y 240: the cliff 1c flies up;
- the serpentine's top lies west of the bastion (x −98…−26, y 230–245, rising into the terrace); the ramp head is east, at the gangway's end (x ≈ 217–270 m).

**Developer's spots** (from play on the team-1 side, screenshots `screenshots/screenshot_20261214_141727.png` … `141745.png`, mirrored to the north): 1a the mortar fired from the bastion's gangway end along the gangway toward the ramp head; 1b the medium comes up the serpentine and is shot down; 1c the light disc-jumps (in the measured run: thumper-jumps) up from the ramp side over the gangway lip; 1d the capper comes in from the heavy's right, behind, along the back wall.

Points (N = 5) and shots. Bullet texts are drafts, measured below; the final text lives in `10/lesson.json`.

| scene | point | shots (stage) | body / new bullet (draft) |
|---|---|---|---|
| 1a | 1 categories | a DEEP heavy (loadout: shotgun, impaler S, disc M, mortar) on the bastion; two CORE lights come up the ramp; it fires the mortar and both die | "large: mortar" |
| 1b | 1 | a CORE medium comes up the ramp; the heavy switches to the disc M and knocks it off the ramp | "medium: disc launcher" |
| 1c | 1 | a CORE light jumps up toward the bastion's front; the heavy switches to the impaler S and hits it twice in mid-air; it dies | "small: impaler" |
| 1d | 1 | a CORE light (capper) comes in fast from the right; the heavy turns, draws the shotgun (slowed x0.1 over the draw, a `slow` mark) and kills it at near point-blank range | "side arm: shotgun" |
| 2a | 2 main lines | **2 × 2 grid, the tiles play in turn** (the others hold a still: the first frame before their turn, the last after it). A DEEP medium on the bastion fires at a CORE light standing near the edge: disc M (two discs kill), GL M (the second or third shell knocks it off), chaingun M (melts it), imploder M (one burst kills). One grid segment per playing tile, so the body grows by one line per tile | "disc: all-rounder", "grenades: area denial", "chaingun: sustain", "imploder: burst" (one per segment, growing) |
| 2b | 2 | **2 × 2 grid, pairs play in sync:** top row disc M beside shuriken M, bottom row imploder M beside impaler M; the top pair plays, then the bottom pair (two segments). Body: the four 2a lines | note "shuriken: no splash", then "impaler: no splash" |
| 3 | 3 in every size | **4 × 4 grid, all 15 tiles play at once.** Rows disc, grenades, chaingun, imploder; columns side arm, small, medium, large; the top-left (side-arm disc) is the U. No headings on the grid. A DEEP heavy fires at a CORE medium from the 2a spot, one weapon per tile (side-arm column top to bottom: U, thumper, pistol, imploder XS). No kill required | one line per row, top to bottom: "disc: damage", "grenades: damage", "chaingun: fire rate", "imploder: magazine" |
| 4a | 4 unique weapons | three-quarter orbit (from behind left round the front to behind right) of one model drawing the railgun (arm) and firing once | "railgun: arm only"; note "slugs regrow" |
| 4b | 4 | the same orbit round two models side by side, a MERC and a CORE suit: one draws the revolver and fires, then the other the shotgun | + "revolver: side arm", + "shotgun: side arm" |
| 4c | 4 | the same orbit round a DEEP heavy: it fires the mortar, then the boom blaster | + "mortar: large", + "boom blaster: large" |
| 5a | 5 slots per suit | three-quarter orbit round the back of a MERC light, showing its mounted weapons (side arm, small) | "light: side arm, small" |
| 5b | 5 | the same round a CORE medium | + "medium: + medium" |
| 5c | 5 | the same round a DEEP heavy | + "heavy: + large" |

Rules fixed for the scene plans:
- **No row labels** on the 4 × 4 grid (developer); the row differences are the body list, top to bottom in row order.
- **The 2a and 2b stills** are the same captures as their playing turns: a still before the turn shows the frame at the turn's `in_ms`, a still after it the frame at its last played time (`still` tiles, `LESSON.md`). Consecutive segments of one point join by a cut, so the grid continues without a fade.
- **Orbits** use the track's `orbit` key (example: `tools/capture/advent/06/s3_orbit.track.ubd`). Point 4 orbits run from behind left round the front to behind right (270°); point 5 orbits run round the back.
- **Factions:** CORE attackers (team 1), DEEP defenders (team 2) in `ctf`; the MERC models of points 4 and 5 are team 0 in a `roam` scene on the same map.
- **Staged health, no note on screen (developer):** 1c's light at armour 60, 1d's capper at armour 40 and shield 0.
- **Keywords** at 40 px bold (limit 328): "categories" 210, "main lines" 205, "in every size" 246, "unique weapons" 328 (at the limit; "uniques" if a later font change moves it), "slots per suit" 258.
- **Bullet widths** at 30 px (limit 328): 1a–1d 187, 320, 199, 256; 2a 228, 306, 249, 218; 3 186, 264, 260, 281; 4 241, 253, 256, 187, 276; 5 292, 276, 272. Notes at 26 px: "shuriken: no splash" 237, "impaler: no splash" 224. Point 4's growing body reaches five lines (limit 6). Too wide, so replaced: "grenades: damage per shot" 390, "imploder: magazine size" 342, "railgun: arm, slugs regrow" 372, "side arms: revolver, shotgun" 401, "heavy: + medium, large" 330.
- **Summary rows (6)**, measured at 48 px bold / 38 px (limits 520 / 1000 px):
  - "categories" (252) : "side arm, small, medium, large" (551);
  - "main lines" (246) : "disc, grenade launcher, chaingun, imploder" (775);
  - "unique weapons" (394) : "railgun, many side arms and large weapons" (780);
  - "light suit" (214) : "side arm and small" (338);
  - "medium suit" (301) : "side arm, small and medium" (507);
  - "heavy suit" (246) : "side arm, small, medium and large" (619).
- **Length:** about 75 s: logo 2 + title 1.5 + point 1 four scenes of about 4 s + point 2 four turns of about 3 s and two pair turns of about 3 s + point 3 about 4 s + point 4 three orbits of about 3.5 s + point 5 three of about 3 s + summary 7 + ad 4, less fades.

### Point 1 picks (L-10-stage)

Probes `learn10-stage-1` … `-10` (output in `probes/learn10-stage-<n>/output.txt`). The scene plan re-runs each pick under `scene_replay --mode ctf` (3010 ms pre-roll) and pins the lines it cuts on. World mm; the heavy is ego, team 2, `--weapons buckler,shotgun,impaler_s,disc_launcher_m,mortar`.

- **1a mortar** (`learn10-stage-2`, BASE `2af555a`):
  - lights: L1 at (245280, 273280), L2 4 m behind at (248975, 271750), both team 1; `look:157.5,0@0`, `move:f:20000@0`, then `look:180,0` at 3850 (L1) and 4440 (L2). They climb from z 175.5 m and run west along the gangway at y 284.5 m.
  - heavy at M1 (33000, 278000), z 183440, `--slot 4` (mortar), `look:3.75,11.25@0`, `fire@750`.
  - The shell bursts at 3700 at (218461, 283591, 184191) and kills both (1000 each). Fire 1000 and 1250 at the same aim also kill both. Pitches above about 30° scrape the ceiling, so the shot stays flat (10–17.5°).
- **1b disc M** (`learn10-stage-3`, BASE `2af555a`):
  - medium (team 1) walks strip 0 of the serpentine: at (−91.6, 169.5) m at 500 ms, reaches the terrace at x −37 at 7500 ms; unshot it walks off the front at x ≈ −22 (9500 ms).
  - heavy at (−55000, 251000), z 186670, `--slot 3` (disc M), `aim_lead:1@0`, `fire@5250`. The disc hits at 5310 (1155 damage, the medium lives); the medium leaves the strip at 7030 and falls down the cliff.
  - **Margin is thin:** one spot, fire 5000/5250/5500 only. A heavy further back on the terrace cannot see the strip.
- **1c impaler S** (`learn10-stage-8`, BASE `2af555a`): the draft's disc jump became the developer's thumper boost (run, jump and jet forward, a thumper shot straight down, stop the jet before the ceiling). No scripted flight lands on the terrace under the ceiling, so the light dies in the air (developer's "midairs the offender twice, dead").
  - light: `suit=light,team=1,x=199999,y=156107,yaw=152,weapons=speed_lance;thumper;impaler_s,slot=1,armor=60`; `1:look:152,0@0`, `1:move:f:15000@0`, `1:jump@500`, `1:jet:4500@500`, `1:thrust_z:u:800@500`, `1:look:152,-89@780`, `1:fire@800`, `1:look:152,0@820`, `1:look:175,0@5000`. Apex z 202.5 m, 2.2 m under the ceiling.
  - heavy at A (25000, 252000), z 186670, `--slot 2`, `aim_lead:1@0`, `fire@5500`, `fire@5800`.
  - Hits at 5850 (401) and 6080 (211, the kill), in the air at (41309, 228605, 192876), 17 m in front of the front edge. Fire 5250 and 5750 also qualify. At default armour the two rounds fall 10 short.
- **1d shotgun** (`learn10-stage-10`, BASE `c76b531`): the capper needs no route; it spawns airborne at the back wall's wedge (the only fast approach, about 14 m/s).
  - capper: `suit=light,team=1,x=-3000,y=283000,z=192000,yaw=-86.0,weapons=speed_lance;pistol;disc_launcher_s,slot=2,armor=40,shield=0`; `1:look:-86.0,0@0`, `1:move:f:6000@0`, `1:dash@40`, `1:jet:1500@0`.
  - heavy at H3 (3000, 257000), `--slot 3`, `look:-90,0@0`, `aim_at:1@1400`, `switch:1@1400` (shotgun, drawn in 50 ms; the x0.1 mark covers 1400–1450), `fire@1700`.
  - At the turn the capper is 5.8 m away at relative bearing −131° (right, behind); the blast at 1710, 4.0 m away, kills on that tick at (−1034, 256859, 186670). Turns 1300 and 1500 with fire at turn + 300 also kill, and so does armour 30.

### Points 2–5 picks (L-10-stage)

Probe `learn10-stage-11`, BASE `1139924` (output in `probes/learn10-stage-11/output.txt`); sanity passed. Each shooter fires a tap every 100 ms from 500 ms (`fire_hold` for the chaingun and pistol), with `aim_at:1@0`.
- **Set-up L1N15** (one set-up for 2a, 2b and point 3):
  - The target stands at L1 (−32000, 243500), on the serpentine top level with the terrace, 2 m north of a 34 m drop at y 241.5.
  - The DEEP shooter stands 15 m north at (−32000, 258500). Both are at z 186670.
  - L3N15, 3 m further north, gives the same outcomes. Shooters 25 m back, and the terrace-edge spot above strip 0, fail at least one weapon.
- **2a** (CORE light at default armour; DEEP medium `--weapons sword,pistol,<weapon> --slot 2`):
  - disc M: hits at 610 (661) and 1440 (133); the light dies on the second hit.
  - GL M: shells hit at 710 and 1160 (159 each); the second knocks the light down the drop (3 m under its start at 1260).
  - chaingun M: fires from 1000 after spin-up, 33 per round; the light dies at 2510, 1.5 s of melting.
  - imploder M: rounds fire at 510–1110, one magazine of 4; the light dies at 1540 on the third implosion, before the reload (next fire 1910).
  - Planner correction to the probe's rule: it counted the imploder's damage ticks (impacts plus implosions, 7) as "hits", so every set-up showed 3/4. Counted by rounds fired, which is what the rule meant ("one magazine"), L1N15 and L3N15 pass all four at default armour. No number changes.
- **2b** (same set-up and armour):
  - shuriken M: hits 831, then 169; kills at 1310.
  - impaler M: hits 402, 401, then 197; kills at 1040 with its third round.
- **Blast push:** the Tribes 2 agent blast push (`393a62d`) came after the 2a numbers above. Since then one disc M throws a full-health light 30 m off the edge (`learn10-lines-2`).
  - Developer: 2a and 2b stay at the edge, with the light at `shield=0`.
  - Measured (`learn10-lines-3`): the disc M and the shuriken M kill in one hit; the GL M's first shell throws the light off; the chaingun M kills it in 0.76 s; the imploder M kills it inside one magazine; the impaler M kills it in two rounds. L-10-asm's bullets follow these outcomes.
  - Tried and rejected (`learn10-lines-4`, BASE `332bda0`): aiming the first disc at the floor 1–3 m beside or in front of the light, and moving the light 3 m back from the edge. The splash still deals 400–624 and throws a full-health light out of reach, so the second disc never hits (0 of 64 runs).
  - Point 1 under the new push: 1a, 1c and 1d keep their outcomes. 1b's climber is thrown further, and `PLAN-advent-10-cats.md` is re-pinned to `learn10-lines-2` and `-3`.
- **Point 3:** a DEEP heavy at the shooter spot (`--weapons buckler,<weapon> --slot 1`) against a CORE medium at L1, default armour. All 15 grid weapons fire and hit within 3 s (side-arm column thumper, pistol, imploder XS included). No kill is needed.
- **Orbit centres (points 4, 5):** 55 terrace points have floor flat within 7 m.
  - Most headroom: (−82000, 256000), floor 186670, at least 32.5 m above the floor within 7 m. Neighbours (−80000…−86000, 256000) have 31–32 m.
  - Next nearest the flag: (−44000, 256000), with 30.9 m.

## Pieces

Video 10, in order: L-10-cats writes 10's `scene_lib.sh`, so L-10-lines and L-10-orbits wait for it; then L-10-asm. Status: open / plan ready / merged.

| id | piece | waits for | status |
|---|---|---|---|
| L-10-compose | `lesson.py`: 2 × 2 / 3 × 3 / 4 × 4 grids, `still` tiles, a grid's audio from its first playing tile | nothing | merged |
| L-10-stage | Planner probes on `ubd_stalactite_s`: geometry, point 1 picks, points 2–5 picks (above) | nothing | done |
| L-10-cats | Point 1, scenes 1a–1d: 10's `scene_lib.sh`, script, tracks, captures, `SCENES.md` | L-10-stage | merged |
| L-10-lines | Points 2 and 3: the 2a turns, the 2b pairs, the 15 4 × 4 tiles | L-10-cats, L-10-stage | merged |
| L-10-orbits | Points 4 and 5: six orbit captures (`PLAN-advent-10-orbits.md`; 4c is two heavies, since a heavy holds one large weapon) | L-10-cats, L-10-stage | merged |
| L-10-asm | `10/lesson.json`, dry run, worktree render; `final/10.mp4` from `main` after merge | L-10-cats, L-10-lines, L-10-orbits | merged |

Video 11 is a message video (logo, message card, ad), not a lesson: `PLAN-advent-11-invite.md`. The "spawning, roles and VGS" lesson is not planned.

## Known issues the pieces will meet

A re-render or piece that hits one names it.
- 26-12-06-05: a slowed capture draws discs at whole ticks, no blast.
- 26-12-06-06: the follow camera can sit inside walls; use `pose`/`orbit` keys near walls (the bastion's back wall in 1d).
- 26-12-08-03: the still-frame rule runs short on slowed captures; event stills are measured (1d's x0.1 draw).
- 26-12-07-16: the weapon list's grey labels are hard to read over a bright first-person weapon.
- 26-12-11-04: lesson grids' top row starts out of step with rows 2 and 3 in 06's render. A synthetic probe (`learn10-grid-1`, BASE `33a6ec0`) found no composer offset; 10's 2 × 2 and 4 × 4 grids check their first frames for it.

## Open decisions for the developer

- Accept videos 02–05 (P-REP-39, P-REP-48 to 58). Acceptance triggers the merge-back; P-REP feedback that asks for a re-render runs on the branch (expected to touch only the 05 scenes).
- Not planned, comes back only on request: animate one logo letter per video instead of the colour fade.
- Info and summary texts are drafts; they live in each video's `lesson.json` and can be changed there without a plan.
- Video 08 (landed): `guidance/unbound - weapons - public summary.csv` says a suit without the utility arm can still return a flag, slowly. The game refuses any return (`armCanHandleFlag`), and the video follows the game. Whether that becomes a `guidance/deviation-*.md` is the developer's call.
