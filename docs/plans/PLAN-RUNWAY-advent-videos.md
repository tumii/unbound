# PLAN-RUNWAY-advent-videos: the advent video series, branch rule and what is left

Status: runway (not implementable; no coder reads this as a task)
Backlog source: `docs/backlog/short-videos.md` (human-owned; the series blueprint, videos 2–5, titles, transitions, ad still).
Owner: planner + developer. The orchestrator may edit only the "Branch state" block and tick the "Pieces" table's status column; everything else is the planner's.

This is the handover between planner and orchestrator sessions working on the videos. A planner reads it before writing an advent plan; an orchestrator reads "Branch rule" before every merge into `main` while the series is open.
A piece becomes its own `PLAN-<slug>.md` in the template's shape; this file shrinks as pieces land and is deleted with the merge-back.

## Branch state

- Phase: **A** (`feature/advent-videos` is `main`; no ref exists yet).
- Working kernel: `k_kernel_identity_hash` = `0xee984015f120775c`, `k_ski_lock_identity_hash` = `0xeab0b9a4ca1916aa` (`src/unbound/physics/kernel_identity_test.cc:64`, `:488`), `k_snapshot_format_version` = 84 (`src/unbound/sync/serialization.hpp:44`).
- Fork commit: none yet.

## Branch rule

### Why the kernel matters to the videos

The video material depends on the kernel and the snapshot version:
- **The 12-01 and 12-02 playtest replays.** They are snapshot 84 and live in the main checkout's `replays/` (git-ignored). The next snapshot version bump makes them unreadable, and they are the only source of the gameplay and shenanigans scenes.
- **The bot routes and the scene recordings made from them.** A sim change moves every grab and capture time, and so every capture window, camera-track time and edit-list cut. `tools/capture/advent/02/feature.sh` checks the digest against its edit list and stops when they differ.
- **The scripted scenes of videos 3–5.** Their choreography (mortar timing, mine hits, buckler blocks) is tuned to one kernel.

Every snapshot bump changes the kernel hash (the version byte is hashed), so one trigger covers both cases: **either identity hash changes**.

### Phase A: one line of history (now)

- Advent plans run in the normal loop and merge into `main`; so do the tools and fixes this runway asks for.
- Before merging any branch into `main`, the orchestrator runs:
  ```sh
  git diff main...<branch> -- src/unbound/physics/kernel_identity_test.cc src/unbound/sync/serialization.hpp | grep -E '^[-+].*(k_kernel_identity_hash|k_ski_lock_identity_hash|k_snapshot_format_version) '
  ```
  If it prints nothing, merge as usual. If it prints a line and the series is still open, **fork first**: run the steps below, then merge.

### The fork (orchestrator, once)

1. `git branch feature/advent-videos main`. The branch sits on the last commit with the working kernel; that commit is the fork commit.
2. `git worktree add .claude/worktrees/advent-videos feature/advent-videos`. Run this outside the sandbox, since `.git/worktrees` is read-only inside it.
3. Fill "Branch state": phase **B**, the fork commit, the new `main` hashes for reference. Commit that edit on `main`.
4. Merge the hash-changing branch into `main` as usual.
5. Tell the developer in the merge summary that the fork happened and that new recordings are not playable on the branch.

The developer can also fork early by asking for it; the procedure is the same.

### Phase B: two lines until the first batch is done

- **Where advent plans run.** On the branch only. Each advent plan carries `Branch: feature/advent-videos` under its `Status:` line.
  - The orchestrator runs them from a session started inside the branch worktree (`cd .claude/worktrees/advent-videos && claude --agent orchestrator`), so coder worktrees branch from the branch's `HEAD`.
  - It merges into the branch with `--no-ff` and runs the full merge gate in that worktree.
  - A `main` session never spawns an advent plan, and a branch session never spawns any other plan.
- **The branch keeps the working kernel.** `kernel_identity_test` stays green with the values above on every branch merge. A branch plan that would change either hash is wrong; send it back to the planner.
- **No merges from `main` into the branch**, since that would bring the new kernel.
  - A non-sim fix that lands on `main` and that the videos need goes over with `git cherry-pick -x <commit>`, and only if it does not touch the files of the trigger check.
  - A tooling fix the videos need first is made on the branch; it reaches `main` with the merge-back.
- **Ids.** Collisions at merge-back are avoided by:
  - issues filed on the branch take `NN` from 50 up (`<sev>-<YY-MM-DD>-5N-<slug>.md`);
  - playtest steps on the branch take area `VID` (`P-VID-01`, ...; `docs/PLAYTEST.md` has none today).
  - The orchestrator keeps the knowledge docs on the branch current as on `main`.
- **Recordings.**
  - Only snapshot-84 replays play on the branch: the files in the main checkout's `replays/` listed under "Replays", and anything `scene_replay` or `route_replay` records on the branch.
  - A playtest recorded with a post-fork binary is usable only through a capture made on `main`. The planner says in the plan which checkout captures which clip.
- **Outputs.** Scripts write intermediates to `generated/advent/NN/` of the checkout they run in.
  - A finished video is copied to the main checkout's `generated/advent/final/NN.mp4`, by the path `$(git rev-parse --path-format=absolute --git-common-dir)/../generated/advent/final/`, the same way `gameplay.sh` reads the replays.
  - Removing the worktree does not delete the finals.

### Merge-back (when the first batch is done)

- **Done means:** videos 2–5 each exist as `generated/advent/final/0N.mp4` of the main checkout, and the developer has accepted them (P-VID steps).
- **Steps:**
  1. Tag the branch tip `advent-batch-1`. On `main` the scripts no longer run (their replays and routes belong to the old kernel), and the tag is where they do.
  2. On `main`: `git merge --no-ff feature/advent-videos`.
     - Expected conflicts lie in the knowledge docs only. Resolve them keeping `main`'s sim facts (the version block in `STATUS.md`, `status/*.md` numbers) and adding the branch's tooling lines.
     - Run the full gate on `main`.
  3. `bazel clean --expunge` in the branch worktree, `git worktree remove .claude/worktrees/advent-videos`, `git branch -d feature/advent-videos`. The tag stays.
  4. Delete this runway in the merge's docs commit, or shrink it to the videos after 5 if a second batch follows. Name the tag in the run log.
- If the batch finishes before any hash change, there is no fork: the runway is deleted and the tag `advent-batch-1` goes on `main`.

## Replays (main checkout `replays/`, snapshot 84)

All are scanned by `replay_info --highlights` and by probe `replay-highlights-5`, which gives for each midair of 20 m or more its weapon, fire time and round presence. Every client file below was recorded by agent 1.

| file | content | use |
|---|---|---|
| `20261202-211148-ubd_drop-client-low.ubreplay` | 5 exact midair kills (best 90.0 m disc, fire 210100, kill 210740); 25 candidates ≥ 20 m | V2 bullet cam (`PLAN-advent-02-gameplay-kills`) |
| `20261202-214646-ubd_drop-client-low.ubreplay` | 115.2 m impaler S kill (fire 102870, kill 104080), the longest of all; 19 candidates ≥ 20 m | V2 quick cut |
| `20261202-212413-ubd_drop-client-low.ubreplay` | 81.6 m disc candidate at 518050 (11/12 present); 30 candidates ≥ 20 m | spare |
| `20261202-204524-raindance_ta-client-low.ubreplay` | 47.3 m disc kill at 217390; 79.4 m candidate at 210170 | spare |
| `20261202-202000-arx_novena_ta-client-low.ubreplay` | two disc kills of about 22 m; 62–66 m candidates | spare |
| `20261202-203218-ubd_rabbit_hole-client-low.ubreplay` | two disc hits of 41.6 and 46.8 m; kills under 20 m | V2 gameplay before the redo |
| `20261202-214557-ubd_drop-client-low.ubreplay`, `20261201-150522-katabatic_t2-server-low.ubreplay`, `20261201-150704-arx_novena_ta-server-low.ubreplay` | no highlights (2.4 s, 102 s and 92 s long) | none |

Weapons among the ≥ 20 m rows: almost all disc launcher S. In the drop files there are a few others: the impaler S, impaler XS, imploder M (six candidates in drop 214646), grenade launcher M, and the rubber impact grenade.

`replay_info --highlights FILE` lists midairs (exact kills and rebuilt candidates), captures, multi-kills and long passes. A kill's weapon is in the kill feed (`MatchEventData::detail`, `unbound/game/match_event.hpp`) but is printed by `replay_info --kills FILE` (piece T1).

## Done

- V1: logo animation (`tools/logo/make_logo_anim.py`, 11.0 s, `generated/logo_anim/unbound_logo_anim.mp4`).
- Title cards: `tools/logo/make_title.py` (lowercase a–z, `.`, space; tagline "in unbound").
- Tools:
  - `scene_replay --route-agent`;
  - captures with camera tracks, speed keys and `chase`;
  - `clip_edit` with image clips and black fades;
  - replay highlights and timeline markers;
  - first-person view of a followed agent;
  - fly-to at 139 m/s.
- V2 feature "Grab a flag" (8.00 s) and gameplay "Midair a friend" (7.00 s): `tools/capture/advent/02/` (README lists every capture line).
- Open issues from V2, filed, not planned: 26-12-06-01 (first capture frame misses the match strip), -03 (HUD `no` keeps the spectator strip), -04 (carried flag pure white), -05 (slowed capture draws discs at whole ticks, no blast), -06 (follow camera inside walls). A piece that hits one names it.

## Pieces

Order: T1 and V2-asm first (V2 is late), then V3, V4, V5. Status column: open / plan ready / merged.

| id | piece | waits for | status |
|---|---|---|---|
| T1 | `replay_info --kills`: one line per kill with time, killer, victim, weapon, distance and both speeds, so lance, rail and turret scenes can be found | nothing | merged |
| T2 | logo still in a given colour: a `--color <hex>` option (glow and outline) on the frame renderer, 1920×1080 PNG for `clip_edit` image clips; Pair low | nothing | open |
| V2-sh | V2 shenanigans: tumi swinging imot round on drop with the grapple | developer: replay file and time marks | open |
| V2-game-2 | V2 gameplay redone from the best midair of all snapshot-84 replays (developer: "the midair for video 2 may come from any of these") | nothing | plan ready (`PLAN-advent-02-gameplay-kills.md`) |
| V2-asm | V2 assembly | T2, V2-sh, V2-game-2, ad text | open |
| V3-feat | "Stop a capper", three scripted defences on the V2 routes | probes (below) | open |
| V3-game | "Lance a friend", a high-speed lance duel from a playtest | T1 | open |
| V3-sh | imot doing grapple donuts round the orb on drop | developer marks | open |
| V4-feat | "Spot an enemy": wrist-laser spot and marker-turret spot, heavy POV | probes (below) | open |
| V4-game | "Rail a friend", a railgun kill | T1 | open |
| V4-sh | friendly no-damage mortar catapult | developer marks | open |
| V5-feat | "Protect yourself", pistol against buckler, then the impaler kill | probes (below) | open |
| V5-game | protector turret intercepts a round and its owner wins the duel | probe: is an intercept visible in a replay? | open |
| V5-sh | triple grapple merry-go-round | developer marks | open |
| V3..5-asm | one assembly plan per video, the V2 one as template | that video's sections | open |

### T1 `replay_info --kills` (Pair low)

- Replay module only, next to `--highlights`. It reads `k_match_event` kills (`detail` = weapon byte, or `k_kill_detail_melee` / `k_kill_detail_environment`) and matches positions and velocities from the world at the kill, as `findHighlights` does.
- Output: one `kill time_ms= killer= victim= weapon=<token> distance_mm= killer_mps= victim_mps= midair=yes|no` line per kill.
- With it, V3-game is the kill with weapon `speed_lance` and the highest closing speed, and V4-game the longest `railgun` kill.
- The planner runs it over every replay in the table before writing V3-game and V4-game. If a file has no such kill, ask the developer for marks.

### V2-asm and the series timing

- Blueprint: logo, title, feature, title, gameplay, title, shenanigans, ad still; fades through black (`clip_edit` `transition: black`).
- **Logo (developer, decided):** each video opens with the still logo, not the 11 s animation of video 1.
  - Colour changes are allowed to keep it interesting: each video gets its own logo colour (piece T2).
  - Today the still comes only in the shipped colours: `make_logo_anim.py --frame <T>` renders one 1920×1080 frame of the animation, its last frame being the finished logo, and `make_logo.py` takes no options besides `--check`.
  - The accepted alternative: animate one letter, a different one per video. It is not planned; it comes back as its own piece if the developer asks for it.
  - The still's length is the assembly plan's choice, inside the about-30 s budget.
- Same template for every video:
  - `tools/capture/advent/NN/assembly.json`, a `clip_edit` list;
  - titles from `make_title.py` ("grab a flag", "midair a friend", "... and shenanigans");
  - the ad still as an image clip of a fixed length;
  - output to `generated/advent/final/NN.mp4`.

### V3–V5 features: what the planner must probe first

None of these has a probe yet. Each feature plan is its own plan with its own probes (`prober`, scene_replay on the branch's kernel).
- **Common:** `scene_replay` refuses `--deployables`, so mines and turrets must be thrown by an agent's `--do throw` and land where the scene needs them. Probe landing points before anything else.
- **V3:**
  - dangerous crossing: the heavy in the stand's niche, the boom blaster on the grab, the splatter against the opposite edge (the capper's starting armour as the lever, `--agent armor=`);
  - raindance: the mortar's flight time against the capper's arrival on the stand;
  - katabatic: a floating shock mine that blocks the grab, and a ground mine on the exit.
  - The capper is the V2 route bot, so its times are those in `feature.sh`.
- **V4:**
  - a medium's wrist laser spotting the light in mid-field;
  - a marker turret thrown on the light's side route;
  - the heavy's POV showing the ping and the relayed information.
  - Probe first whether a replay POV shows the spotted marker as the heavy saw it (POV knowledge is drawn by the POV agent's knowledge, `PLAN-replay-pov-knowledge` behaviour).
  - The light's side route is a new route (route search, its own run time).
- **V5:**
  - arx novena flag house, light left and medium right at low health;
  - sight line across the house;
  - one pistol magazine (16 rounds) against the raised buckler, the light's reload (650 ms), the medium's switch to the impaler M, the kill.
  - The buckler drops on a pistol magazine change (`game/buckler.hpp`): check that the block lasts through the whole magazine.

## Open decisions for the developer

- Ad text (V2-asm and every later assembly).
- Time marks and replay files for every shenanigans piece and for V5-game if T1 cannot find it.
