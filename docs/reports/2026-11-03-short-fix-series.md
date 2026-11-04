# Run log: short fix series (2026-11-03)

Next: D24, O6

Plans, in run order: wrist-laser-reload beside match-rules-1-scores-and-local-respawn, then match-rules-2-spawn-gate-and-flags; continued with decisions-closeout alone, then sim-rule-fixes beside oob-query-token, then the flag-events chain (1-origin; 2-wording beside 3-catch; 4a-longest-pass-stat; 4b-longest-pass-award), then beam-screen-edge, laser-hit-dot, grapple-aim-flight and info-page-graph-marks-and-suit-toggles.

## Decisions taken without the developer

- D1: "The just landed short fix series" read as the three `Status: ready` plans; `PLAN-runway.md` is not run. All four plan files were committed to `main` before the run (aee2109); your uncommitted `docs/backlog/` edits stay untouched.
- D2: Wrist-laser-reload and match-rules-1 run in parallel (disjoint files: kinematics/animation against rules/server/app).
- D3: Match-rules-2 starts after match-rules-1 merges, as its status line says.
- D4: Match-rules-1 round 1 keeps the plan's tie rule (O1) but fixes agent id 0 (the ego) colliding with subject 0 ("nobody"), which handed an ego win at the kill limit to the top scorer.
- D5: The wrist-laser coder committed its `.handover/` report to the branch (gitignored); the file was dropped inside the merge commit instead of a fix round. Merges went around your uncommitted `docs/backlog/` edits and the planner's uncommitted `PLAN-runway.md` and `PLAN-oob-query-token.md`; no merge touches them.
- D6: Match-rules-2 ran no art critic: nothing it changes is visible to the scene viewer (spawn refusals are chat, flag resets happen at go-live); P-MOD-33/50/51 cover it.
- D7: Your issue cleanup (`claude/hopeful-heisenberg-82zkf0`, one commit cut from this morning's main) was merged with `--no-ff` after the series as asked (e571309): issues 26-08-04-12 and 26-09-02-00, which it edited, stay closed as on main; 26-10-21-14 keeps main's newer text (its (b) was settled on main, the branch only reworded the old (a)). No code link dangles; 544 unit + 2 smoke green.
- D8: The series continues with the three plans the planner made ready during the run, committed to `main` first; decisions-closeout runs alone (its blast radius), then sim-rule-fixes and oob-query-token in parallel (no shared file, as both plans state).
- D9: Decisions-closeout ran no tester (comment-only, no contract change). The planner added a seventh issue (26-07-09-01, bots on the scoreboard: "the names are the mark") to the plan after the coder had started; I removed its two `\todo` lines (`server/bot_roster.hpp`, `ui/scoreboard_layout.hpp`) and its file myself in the doc commit instead of a second coder run. 26-09-19-04 was already closed by your triage merge.
- D10: Flag-events-1-origin (made ready by the planner during the run) waits for sim-rule-fixes instead of running beside it: both may change the kernel identity hash, and part 1 edits the widely included `state/events.hpp`. Both flag-events plans were committed to `main` before their run.
- D11: The flag-events chain runs in its stated order with at most two coders: after part 1, part 2 (UI wording, low) beside part 3 (sim catch rule), then 4a, then 4b. Plans 3, 4a and 4b were committed to `main` before their run.
- D12: Flag-events-4a runs beside part 3 (match-stats fold against the sim's flag touch pass). Four more plans the planner made ready mid-run (the render chain beam-screen-edge, laser-hit-dot, grapple-aim-flight in that order, and info-page-graph-marks-and-suit-toggles) were committed and queue behind the flag chain, at most two coders at a time.
- D13: On your word the series stops after flag-events-3 and 4a; flag-events-4b, beam-screen-edge, laser-hit-dot, grapple-aim-flight and info-page-graph-marks-and-suit-toggles stay committed and `Status: ready` for a fresh orchestrator session.

- D14: A fresh session continues the series from D13: flag-events-4b beside beam-screen-edge, then laser-hit-dot and grapple-aim-flight in that order, with info-page-graph-marks-and-suit-toggles and bend-arc-length-steps (made ready since, committed on `main`) in the second slot. Flag-events-4b also carries issue 26-11-03-24 (its `GameServer` smoke), as that issue says.

- D15: Flag-events-4b ran no art critic: the scene viewer cannot show the match summary; P-MOD-54 covers the line.
- D16: Both branches merged back to back and the merge gates ran once on the result (disjoint packages, nothing between their bases but a log commit). The beam round 1 (BUILD comment and rule-block placement, a Doxygen field name) changed no contract; I read its diff instead of rerunning tester and reviewer. I shot the critic's optional extra batch (steep pitches, a yaw sweep, testbed) and judged it myself.

- D17: Bend-arc-length-steps merged with the critic's one new defect deferred: the bowl's apex cell now shows a hatched grid patch where the old 15° steps showed a kinked seam. The plan named that cause (the bowl grid's interpolation across the centre line) as out of scope and to be filed, so it is issue 26-11-03-25 rather than a blocker. I shot the critic's missing corner-to-straight joins myself (clean).

- D18: Laser-hit-dot round 1 fixed the buried dot on the presentation side only: the preview cast `castMarkerLaser` now bisects a terrain or structure hit back to the surface (within 10 mm), so the wrist beam's end moved too; the sim's `castLaserRay` (turret beams, issue 26-09-28-20) is unchanged. The plan had put "any change to the laser's cast" out of scope; I read that as the sim cast.
- D19: Laser-hit-dot round 2 was Doxygen only (three sentences that claimed more than the code does); I read the diff and ran neither tester nor reviewer again. Its one new claim (`assembleOverlays` copies `frame_part` beams unchanged) is untested.
- D20: The info page ran no art critic: I photographed the graph with headless Chromium (injected copies of the page with boxes set) and judged it myself; the narrow window and zooming are unphotographed and in P-CFG-34.

- D21: Flag-physics-2 started from an older `main`; I merged `main` into its branch before the review (the reviewer ran the suite on the merged tree). It ran no art critic (physics tuning; P-WPN-54).

- D23: Nits-spawn-zones ran no art critic: I shot the spawn screen before and after (`generated/sv/spawn-zones/`) and judged the plain shape change myself.

## Open points for the developer

- O1: Arena tie at the kill limit: when two players reach `score_limit` in the same step with equal tallies, the match ends and the summary names the damage-weighted top scorer, who can be one of the tied players or someone below the limit. This is what match-rules-1 specifies; say if a tie should name nobody or go to sudden death instead. Answered: "sudden death"; filed as ISSUE 26-11-03-20 for a plan.
- O2: `.git/config.lock` (empty, read-only, dated 28 October) is still there; every `git config` write fails ("could not lock config file"), which so far only cost the branch-config cleanup on `git branch -d`. Remove it when no git process runs (your watch item `watch-git-lock-and-worktrees.md`).

- O3: Two ready plans claim the same playtest IDs: `PLAN-flag-physics-2-push-shares` and `PLAN-nits-sidearm-lengths` both name P-WPN-54 (the sidearm plan also P-WPN-55). I gave the laser dot P-WPN-56; the planner should renumber one of the two.

- O4: Nits-sidearm-lengths stopped under its stop rule: with 23 cm side arms and 13 cm crossbow half-limbs, the light suit's open crossbow bar crosses the first-person view ray at pitch -72 to -36 degrees (`look_pitch_view_test`). Answered: "Shorter crossbow limbs"; the coder probes the largest half-limb length that clears.

- O5: Nits-sidearm-lengths: at the longest passing half span (44 mm, half-limbs 88 mm) the light suit's open crossbow bar still reaches the crosshair at pitch -36 and -72 (clears the test by ~2 px; main had 39 mm). Answered: "Keep 44 mm"; filed as 26-11-04-04 (a).

## Plans

### wrist-laser-reload
The wrist laser is off while the left hand is busy (lance out, swing, draw, pistol magazine change, shotgun break), every carrier included, and comes back after a fresh warm-up. One review round with no defect: the only must-fix was the committed journal (D5); the tester's smoke needed one unused-deps allowlist line. The art critic passed all 30 shots; its taste items (first-person reload hand out of frame, swing trail over the returned beam, shotgun and pistol alike at 720p, a white sliver beside the first-person forearm) and the mortar occluder are in the merge summary and issue 26-09-07-00 (d).
MERGED 9dc5367, 543 unit + 2 smoke.
Checklist: STATUS touched (Weapons: wrist laser bullet); issues touched (26-11-03-10 closed by the coder, no dangling link; 26-09-07-00 gains (d)); PLAYTEST touched (P-WPN-53 added); KEYS unchanged (no binding); MAP touched (kinematics `left_hand.hpp` entry, animation `weapon_progress.hpp` line); plan deleted; worktree and branch removed; journal dropped in the merge.

### match-rules-1-scores-and-local-respawn
An arena match now ends when one player's kills reach the limit and names that player, the ego included; teamless lives never end a match; local play respawns only the ego, in place, so the clock and lives go on. Round 1 fixed one plan-level defect (agent id 0 = ego doubled as "no subject", handing an ego win to the top scorer) plus two stale comments; the tie rule stays as planned (O1). Nits left: the 300 threshold literal in two server tests, a slice test that checks only x/y, teamless non-kill scoring no longer ending by score limit (no preset reaches it).
MERGED f4076e6, 544 unit + 2 smoke.
Checklist: STATUS touched (Game modes: teamless kills and lives; Server: local respawn); issues touched (26-10-28-12, 26-10-29-01, 26-10-29-00, 26-08-04-12 closed by the coder, no dangling link; 26-11-03-18 bots never respawn filed and linked in `session.cpp`); PLAYTEST touched (P-MOD-29 arena leg, P-MOD-31 local, P-MOD-49 added); KEYS unchanged (no binding); MAP touched (app `local_respawn.hpp`); plan deleted; worktree and branch removed; no journals.

### match-rules-2-spawn-gate-and-flags
A team at 0 lives gets no body in live, first spawns included; in a mode with teams nobody gets a body before a team pick (joiners hear "pick a team first", the host starts bodiless); going live from warmup sends flags home in every mode and frees each carrier's arm. One round, header text only (two `game_host.hpp` sentences the new gate made false, plus the tick step order as a confirmed contract gap), so it does not count against the budget. Nit left: an unused `peer_now_ticks` local in `game_host_test.cc`; the host still records its spawn marker while spectating, harmless today because the funnel never asks before a team pick.
MERGED 9bcbc53, 544 unit + 2 smoke.
Checklist: STATUS touched (Game modes: go-live flag reset; Server: spawn gate and team pick first); issues touched (26-10-29-02, 26-10-29-03, 26-10-28-13, 26-10-28-14, 26-10-29-08 closed by the coder, no dangling code link; your backlog draft and the planner's runway still name them; 26-11-03-19 filed and linked in `game_server.cpp`); PLAYTEST touched (P-MOD-33 extended, P-MOD-34 note dropped, P-MOD-50/51 added); KEYS unchanged (no binding); MAP unchanged (headers modified only, nothing in MAP named the renamed `clearStatsMemoryWindows`); plan deleted; worktree and branch removed; no journals.

## Points of attention

- Plans: match-rules-1 carried a design defect into review (agent id 0, the ego, doubled as "no subject"); the planner's ready check could ask of every sentinel value whether it collides with a valid id. Match-rules-2's test contract built a `k_no_lives` case that cannot exist (a lone ego at 0 lives makes its team out and ends live), and wrist-laser's acceptance criterion asked for more suits than its test contract.
- Agent files: a coder committed its `.handover/` report to the branch, though `.handover/` is gitignored (it used `git add -f` or similar); the coder contract could say journals are never committed. The tester's guard keeps it from reading `tests/stress/`, so test-support rewrites there need the reviewer to audit them.
- Tools: entering a worktree with `EnterWorktree` while an agent is live in another worktree takes that other worktree's write access away for the agent (a tester stopped once, another committed outside the sandbox); a worktree also drops out of the writable paths when its coder finishes, and entering and leaving it once restores it. Only step in when no other agent is live, or not at all for read-only agents. Earlier in the run: entering one coder's worktree with `EnterWorktree` while another worktree's agent was live made the other worktree read-only for that agent (a tester committed outside the sandbox once); and from inside a worktree the main checkout's `generated/` is read-only for the sandbox, so scene viewer output and its script copy had to go through unsandboxed commands. Running reviewers without entering their worktree worked.

### decisions-closeout
The code links and files of the seven issues closed in your open-decisions review are gone (five by the coder, 26-07-09-01 by me, 26-09-19-04 already by the triage merge); the railgun idle scene no longer calls the tip above the helmet wrong. One review round, no defect.
MERGED dbe5e48, 544 unit + 2 smoke.
Checklist: STATUS unchanged (no behaviour); issues touched (seven closed, no dangling link; your `open-decisions-review.md` backlog draft still links them); PLAYTEST touched (the optics step and P-REN-44 no longer name 26-10-21-14; the one-band reading is accepted); KEYS unchanged; MAP unchanged (comment-only); plan deleted; worktree and branch removed; no journals.

### oob-query-token
Out-of-band queries (browser panel server info, overview, terrain) now need the sender's address-bound token, so the server no longer answers spoofed sources with large replies; panel queries resend until answered and take two round trips. One round, header text only (the challenge tag 0x00 reserved against responder replies, no trailer on replies: two confirmed contract gaps), so it does not count against the budget. Nit left: the real terrain request byte is never tested with a responder on the channel level.
MERGED 4909cc1, 544 unit + 2 smoke.
Checklist: STATUS touched (Netcode: `UdpChannel` bullet); issues touched (26-10-26-01 closed by the coder, no dangling link; 26-11-03-21 panel two round trips filed and linked in `config_server.cpp`); PLAYTEST touched (P-NET-23 added); KEYS unchanged (no binding); MAP unchanged (headers modified only); plan deleted; worktree and branch removed; no journals.

### sim-rule-fixes
An overcharge that cancels a committed throw mid-swing now refunds the item and clears the arm cooldown; a round's direct hits keep the team it was fired for, even after the firer switches or leaves; the placer of a mine gets no grace (documented). One review round, no defect. The kernel identity hash did not change (its scenario reaches neither rule), against the plan's expectation; the reviewer judged AC6 met.
MERGED 3a37899, 544 unit + 2 smoke.
Checklist: STATUS touched (Movement: overcharge refund and round allegiance); issues touched (26-09-07-18 and 26-10-07-00 closed by the coder, no dangling code link; your `open-decisions-review.md` still links them; 26-11-03-22 refund leftovers filed and linked); PLAYTEST touched (P-WPN-02 mine step rewritten to the no-grace rule, refund step in P-WPN-01); KEYS unchanged; MAP unchanged (headers modified only; `teamOfAgent` was not in MAP); plan deleted; worktree and branch removed; no journals.

### flag-events-1-origin
Flag events now say where a flag came from (stand, ground, air, timer), and only a timer return means "no agent", so the ego's (agent 0's) grabs, drops, throws and returns are announced and credited; the match-event detail byte carries the origin. One round, header text only (a stale `state/stats.hpp` sentence still reading agent 0 as nobody), so it does not count against the budget; I checked that two-sentence fix myself instead of a reviewer rerun. Kernel hash unchanged.
MERGED d609863, 544 unit + 2 smoke.
Checklist: STATUS touched (Weapons and flags: flag event origin); issues touched (26-11-03-23 agent 0 as nobody filed and linked in `render/visuals.hpp`); PLAYTEST unchanged (no visible change until part 2); KEYS unchanged; MAP unchanged (types added inside existing headers); plan deleted; worktree and branch removed; no journals.

### flag-events-2-wording
The event log and flag announcements now say "picked up" for a flag from the ground, "caught" and "intercepted" for flags taken in flight (part 3 emits those), name the timed return without a player, and show the host's own drops and throws. One review round, no defect, nits only. No art critic: the scene viewer cannot show the event log; P-MOD-52 covers it.
MERGED f8e9bc8, 544 unit + 2 smoke.
Checklist: STATUS touched (flag event origin bullet: the wording); issues touched (26-09-20-21 closed by the coder, no dangling code link; your `open-decisions-review.md` still links it; 26-11-03-23 no longer names `event_log.hpp`); PLAYTEST touched (P-MOD-52 added); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journals.

### flag-events-4a-longest-pass-stat
The match stats now record each player's longest completed flag pass (a throw caught in the air by the thrower or a teammate, as hang time) in the match and map tables; it is not on the wire yet. One review round, no defect. The plan's `GameServer` smoke was deferred until the catch rule lands and no plan carried it, so it is filed (26-11-03-24) for the award plan.
MERGED 9d3f0c9, 544 unit + 2 smoke.
Checklist: STATUS touched (Match end and stats: longest pass); issues touched (26-11-03-24 filed and linked at `foldPass`); PLAYTEST unchanged (the award plan's step covers it); KEYS unchanged; MAP unchanged (types inside existing headers); plan deleted; worktree and branch removed; no journals.

### flag-events-3-catch
A thrown flag is now caught in the air by an enemy who touches it, intercepted home by its own team, and its launcher waits 250 ms before it can take it back. One round, header text only (the return timer's value, a confirmed contract gap, plus the projectile passes' pass-through sentence), so it does not count against the budget; I checked that diff myself. The kernel hash changed as planned. The tester's first run stopped without writing: my entering the 4a worktree took its write access away (see points of attention).
MERGED 598516a, 545 unit + 2 smoke.
Checklist: STATUS touched (flags: catch and intercept); issues touched (26-11-03-24 updated: the server smoke can run now); PLAYTEST touched (P-MOD-53 added); KEYS unchanged; MAP unchanged (constant inside an existing header; the new `server/flag_catch_smoke_test` is a test); plan deleted; worktree and branch removed; no journals.

### beam-screen-edge
Where no wrist is drawn (self_view none, low, capsule levels) the own first-person wrist beam now enters from the screen border along its line, at 720p and 1080p alike; med and high with limbs and third person are unchanged. One round, layout only (a BUILD comment above the wrong target, a dependency rule inside another block, a stale field name in Doxygen). The critic passed all 54 shots (no gap at the near plane); taste items: at low the extended beam runs along the held weapon box and can read as a gun sight; the beam's faint glow ends a few pixels above the border.
MERGED 655890d, 547 unit + 2 smoke (with 4b).
Checklist: STATUS touched (Rendering: cameras bullet); issues touched (26-10-24-06 closed by the coder, no dangling code link; your `open-decisions-review.md` and the runway still name it); PLAYTEST touched (P-REN-28 known-issue clause replaced by the beam check); KEYS unchanged; MAP touched (`:backend_3d` lists `screen_edge_beam`); plan deleted; worktree and branch removed; no journals.

### flag-events-4b-longest-pass-award
The CTF match summary names the longest completed pass as the "Longest pass" award (hang time, seconds and tenths); the highlight is on the wire (eight per row), replay format 4. The `GameServer` air-catch smoke of issue 26-11-03-24 landed with it. One review round, no defect. Nits: a test pins award byte 12 instead of `k_award_kind_count`; the branch has three commits where the plan said one, and its first carries only the issue deletion under the whole award's message.
MERGED 5953d50, 547 unit + 2 smoke.
Checklist: STATUS touched (replay version; Match end and stats: longest pass on the wire); issues touched (26-11-03-24 closed by the coder, no dangling link); PLAYTEST touched (P-MOD-54 added); KEYS unchanged; MAP unchanged (types inside existing headers; the smoke is a test); plan deleted; worktree and branch removed; no journals.

### bend-arc-length-steps
A bend's revolution step now keeps both the angle (15°) and the outer arc length (the outer shell's segment chord) small, so U, L and bowl silhouettes and rims are smooth at 10 to 40 m. No fix round: reviewer mergeable with nits, critic mergeable after the bowl decision (D17). Taste: the bowl's outside still shows one shading band per cross-section segment (out of scope).
MERGED 94c41ff, 547 unit + 2 smoke.
Checklist: STATUS unchanged (no bullet describes bend tessellation); issues touched (26-10-11-12 closed by the coder, no dangling code link; your `open-decisions-review.md` still links it; 26-11-03-25 bowl apex grid patch and 26-11-03-26 dashed rim lines filed and linked in `structure_mesh.cpp`/`.hpp`); PLAYTEST touched (P-MAP-18 gains the riding and frame-time check); KEYS unchanged; MAP unchanged (header modified only); plan deleted; worktree and branch removed; no journals.

### flag-physics-1-plant-normal
A flag that comes to rest now records the normal of the surface it landed on (wedge tops included) and carries it in the snapshot; nothing visible changes until part 2. No fix round; reviewer mergeable with nits ("rounded to the grid" does not say nearest; the `stepWorld` smoke is a unit test, not a `//:smoke` case). Snapshot 75, kernel hash re-pinned; old replays no longer load.
MERGED 16d72af, 547 unit + 2 smoke.
Checklist: STATUS touched (version block: snapshot 75 and the kernel hash, which also had gone stale; Deployables bullet: plant normal); issues unchanged (none closed or filed); PLAYTEST unchanged (part 2's P-WPN-54 exercises it); KEYS unchanged; MAP unchanged (fields inside existing headers); plan deleted; worktree and branch removed; no journals.

### info-page-graph-marks-and-suit-toggles
On the info page's damage graph, a weapon that shares colour and line style with an earlier one (the shotgun against the pistol) carries hollow o marks on its line and swatch, and three suit boxes show or hide each suit's dashed line and kill verticals. No fix round; reviewer mergeable (read the untested page script by hand). Nits: the colour legend's second `.swatch` rule overrides the graph swatch's display (the o still lines up in the shots); `render_stats` has no docstring.
MERGED 60db235, 547 unit + 2 smoke (with laser-hit-dot).
Checklist: STATUS unchanged (no bullet describes the graph); issues touched (26-10-31-00 closed by the coder, no dangling code link; your `open-decisions-review.md` still names it); PLAYTEST touched (P-CFG-34 added); KEYS unchanged; MAP unchanged (Python tool, no header); plan deleted; worktree and branch removed; no journals.

### laser-hit-dot
A wrist laser that hits terrain, a structure or a player now ends in a dot of its colour, about 6 px across at any distance and resolution; open sky and turret beams draw none. Round 1 fixed a buried dot (D18) and four header gaps; round 2 was Doxygen only (D19). Critic taste items: a half-disc on shallow ground views, white stars beside an open-sky beam end look like dots; pre-existing: a beam on a player ends in front of the suit (filed).
MERGED 8d69bfb, 547 unit + 2 smoke.
Checklist: STATUS touched (Wrist laser bullet: preview end on the surface, hit dot); issues touched (26-10-30-04 closed by the coder, no dangling link; 26-11-04-00 laser ends before the suit filed and linked at `castMarkerLaser`; 26-09-28-20 stays open for the sim cast); PLAYTEST touched (P-WPN-56 added); KEYS unchanged; MAP unchanged (headers modified only); plan deleted; worktree and branch removed; no journals.

### grapple-aim-flight
While a grapple charges, the aim help now draws the hook's predicted flight as a thin rope-coloured line ending in the orb (opaque hold, grey ground, none on a miss); the reach shell is gone. No fix round; reviewer and critic mergeable. Taste: the line starts in mid-air beside the head; the near-flat line stair-steps in side views; with the heavy's laser on, both aims meet at the crosshair.
MERGED ecc2eaa, 547 unit + 2 smoke.
Checklist: STATUS touched (previews bullet: grapple aim flight); issues touched (26-10-25-11 closed by the coder, no dangling link; 26-09-28-04 loses the reach tint and gains the dim ground orb, both link titles trimmed); PLAYTEST touched (P-WPN-57 added); KEYS unchanged; MAP unchanged (headers modified only); plan deleted; worktree and branch removed; no journals.

### flag-physics-2-push-shares
A planted flag now launches when the tick's summed push (blasts aimed at the cloth's centre plus shockwave pushes, at half the flying share) points more than 10° above its plant surface, with the whole push; the threshold, excess share and lift gate are gone. Flying flags take a 0.2 push share, the centre of mass sits at the cloth's centre, and the flag's drag is ten times a grenade's. No fix round; reviewer mergeable with nits (a test name still says "lift", an identity helper, a zero plant normal from a corrupt snapshot would launch any push). Kernel hash re-pinned.
MERGED 031c4f2, 547 unit + 2 smoke.
Checklist: STATUS touched (kernel hash; Deployables bullet: planted cone rule and shares); issues touched (26-09-13-07 loses (e); 26-11-03-06 loses (b) and the deleted test, re-linked in `physics_world_test.cc`); PLAYTEST touched (P-WPN-54 added); KEYS unchanged; MAP unchanged (functions inside existing headers); plan deleted; worktree and branch removed; no journals.

### nits-canyon-edge-clip
Terrain cells that a single region edge crosses, with no region vertex inside, are now clipped along that edge, so the skatepark canyon's ceiling ends cleanly along both rims instead of in cell-sized teeth. No fix round; reviewer and critic mergeable. I shot the critic's two close-ups myself: the orange lip shows only where the wall faces the camera (viewing angle, not a depth tie), so P-REN-65 says so. Nits filed: two tests disagree on the degenerate-triangle threshold.
MERGED e25f564, 547 unit + 2 smoke.
Checklist: STATUS touched (Maps bullet: region-edge clipping); issues touched (26-11-04-01 sliver threshold filed and linked in `terrain_mesh_test.cc`); PLAYTEST touched (P-REN-65 added); KEYS unchanged; MAP unchanged (header modified only); plan deleted; worktree and branch removed; no journals.

### flag-faction-models
Each faction's flag pole and T-bar is now one rigid mesh in its material language (MERC faceted hex prisms with edge strips and a ball, CORE a grown tube splitting into two arms at the top, DEEP a ringed rod with chevron plates), in the team palette. Round 1 fixed a critic blocker: the plan's round 20 mm CORE arms sat wholly inside the 20 mm-thick cloth, so the bar looked detached from the pole; the arms are now elliptical (19 mm across, 28 mm deep, centred at 21 mm so the roots stay inside the pole), and the DEEP standoff (plan: H-40..H) now reaches its plate (H-100..H); both differ from the plan's numbers. Header gaps closed in the same round. Taste: the over-bright cloth flattens every joint at 5-6 m; MERC's pole reads as two white lines against a dark sky.
MERGED f97592c, 548 unit + 2 smoke.
Checklist: STATUS touched (Rendering: faction flag meshes); issues touched (26-11-04-02 test leftovers filed and linked in `flag_mesh_test.cc`; 26-09-15-00 stays open, its link kept); PLAYTEST touched (P-REN-63 added); KEYS unchanged; MAP touched (`:backend_3d` lists `flag_mesh`); plan deleted; worktree and branch removed; no journals.

### nits-heavy-faces
The DEEP and MERC heavies' chin plates and the CORE heavy's chin dome are gone, so every heavy head shows only helmet and eyes, like its medium. No fix round; reviewer and critic mergeable (pixel diff: only the chin area changed). Taste: heavy and medium heads now match from the front; `deep.md`'s chin and lower-face plates wait for a later rebuild. Pre-existing, filed: CORE's eyes unlit and DEEP's chin guard not reading in the head shots.
MERGED 007430e, 548 unit + 2 smoke.
Checklist: STATUS unchanged (no bullet named the chin parts); issues touched (26-10-18-13 loses (c); 26-11-04-03 filed and linked in `helmet_style_mesh.hpp`); PLAYTEST touched (P-REN-64 added, P-REN-04's chin-guard clause dropped); KEYS unchanged; MAP unchanged (headers modified only); plan deleted; worktree and branch removed; no journals.

### nits-sidearm-lengths
Side arms (pistol, shotgun, ball launcher, both wrist crossbows) are 23 cm long, and the wrist crossbow's half-limbs 88 mm hinge to tip (open bar 17.6 cm). The plan's 13 cm half-limbs failed `look_pitch_view_test` (the light suit's open bar in the view ray); on your word (O4, O5) the coder took the longest half span that passes. Its stop-rule probe and reading held: no fold overhang, hold rows unchanged with heavy residuals relisted, kernel hash unchanged (the sim spawn does not read the held muzzle). One must-fix in a new test (it pinned the plan's superseded box formula), fixed by the tester. Critic: side arms read well in hand, holstered and drawing; leftovers filed.
MERGED e9f7a26, 548 unit + 2 smoke.
Checklist: STATUS touched (Weapons bullet: side-arm and crossbow lengths and their cap); issues touched (26-11-04-04 side-arm look leftovers filed and linked at `k_wrist_crossbow_limb_half_span`); PLAYTEST touched (P-WPN-55 added); KEYS unchanged; MAP unchanged (constant inside an existing header); plan deleted; worktree and branch removed; no journals.

### nits-spawn-zones
Skatepark's four spawn zones are now 160 m x 200 m corner rectangles with 40 m rounded corners (from the generator), and dangerous_crossing_t2's zones span the map's full width from behind each base to the edge; the classic-maps test keeps only the 50 m behind-the-flag rule. No fix round; reviewer mergeable, no defects.
MERGED 835b47b, 548 unit + 2 smoke.
Checklist: STATUS unchanged (no bullet describes these zones); issues unchanged; PLAYTEST touched (P-MAP-34 added); KEYS unchanged; MAP unchanged (map data and a generator); plan deleted; worktree and branch removed; no journals.

### nits-gtest-system-includes
On Linux, external repositories' include paths are passed as `-isystem`, so googletest's headers no longer raise warnings in our test builds; ran alone (it invalidates the build cache once). No fallback needed; no tester (no interface); reviewer mergeable. Nit: the old warning was not reproduced before the change, only its absence after.
MERGED 405d500, 548 unit + 2 smoke.
Checklist: STATUS touched (Toolchain bullet); issues unchanged; PLAYTEST unchanged; KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journals.

## Points of attention (continuation)

- Plans: three plans shipped numbers the pictures or tests refuted: the CORE flag arms were as thick as the cloth (buried), the DEEP standoff never reached its plate, and the side-arm plan's 13 cm crossbow limbs and fold overhang did not survive the light suit's view ray; flag-physics-2 and sidearm-lengths both expected a kernel-hash change that did not happen (the sim does not read the held muzzle). The laser-hit-dot plan put the cast out of scope while its goal depended on where the cast ends. Two plans claimed the same playtest IDs (O3). The planner's ready check could ask, for every visual number, which other part's dimension it must clear, and could probe the first relation test before marking a geometry plan ready.
- Testers: when a render function has no recording renderer, the dot, flag and arm checks fall to the critic; headers with vacuous promises ("at mid-pole" over vertices that lie elsewhere) passed the first tester round. The reviewer caught a new test pinning a plan formula over the header's.
- Tools: the main checkout's Bazel server was killed twice mid-gate by another session building there ("Socket closed"); rerunning alone fixed it. Big scene scripts (`faction_b_heads.sh`, the side-arm set: 880 PNGs) exceed the 10-minute foreground limit; run them in the background. Headless Chromium with injected copies of the info page works as its "scene viewer" (graph, toggles), which also answers "no JS engine" for screenshots. Isolated coders kept working through every worktree switch; only non-isolated agents needed the one-at-a-time rule.
