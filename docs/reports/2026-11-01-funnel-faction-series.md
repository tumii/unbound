# Run log: spawn funnel and faction series (2026-11-01)

Next: D30, O16

Plans, in run order: spawn-funnel 1, 3, 2, 4, 5, then faction style-axis, skins, skins-merc-core, helmet-core, helmet-merc, armour-merc, armour-core, armour-core-domes, arms-core, arms-deep, thrusters.

## Decisions taken without the developer

- D1: The two plan branches were merged into `main` first, so coders branch with the plans in place.
- D2: Funnel plan 3: no art-critic pass and no scene comparison of the Tab scoreboard yet; plan 4 shoots the board. The one-line round 1 fix was read by me against the finding and not re-reviewed.
- D3: The plan 3 coder tried `git commit --amend` after the hook rewrapped a comment; the permission system refused and nothing changed. Told it not to amend.
- D4: Funnel plan 1: the `auto_close_spawn_screen` live-apply line landed with plan 1 instead of plan 4, because `ConfigMenuFieldAppliesLiveTest` cannot stay green without it. Plan 4's step 1 is therefore done.
- D5: Funnel plan 1 closed confirmed contract gaps in a comment-only round (not counted, checked by suite and gate, not re-reviewed).
- D6: `PLAN-spawn-funnel-1-model` stays with `Status: done` until the series ends, because plans 2, 4 and 5 quote the developer's request from it.
- D7: The `STATUS.md` rewrite of the funnel waits for plan 4, when the behaviour is reachable by a player; the bullet is out of date between plans 2 and 4.
- D8: Funnel plan 4: the compact board had to fit its rect, which the plan did not design. I chose "+N more" per team, absent rows folded first, top scorers kept. My round 2 brief also asked for full KILLS and DEATHS headers, against the plan's "name, K, D, SCORE" (see O2).
- D9: The local player's row is not pinned on the compact board, because that needs new wire data; filed as 26-11-01-04.
- D10: The plan 5 coder ended its comment round without a report; I checked its commit on the branch and relied on the merge gate.
- D11: Faction plans run one at a time in the series' order, though the series allows chain 7-9 beside chain 2-6: the merges touching `entity_effects` serialise anyway, and each plan's art review runs in its own worktree.
- D12: `PLAN-faction-style-axis` stays with `Status: done` until the series ends (it holds the series list and the brief). No art-critic pass on it: nothing visible changes; I ran `faction_a_lineup.sh` and looked at the front shot, nine suits differing by colour only. The STATUS clause its step 5 names waits for one faction bullet at the end of the series, because STATUS sits at its cap.
- D13: Skins-merc-core went past the plan's design: the hex lattice needed a baked per-vertex ring and chains (`EntityVertex` 28 to 44 bytes, about 57 % more vertex data). Both rounds were art blockers; the plan's shader-only design could not hold hexagons round a limb. Plan constants changed too (`k_hex_fade_*`, `k_skin_fade_*`, far share 0.05).
- D14: A tester was stranded when I left its worktree mid-run; a resumed background agent's shell follows the main session. I now stay in the worktree until it finishes, and spawned a fresh tester and reviewer for the last pass.
- D15: Helmet-core: the plan's shell clearance cannot hold (today's helmet already passes `head_reach`), so the chin enters chest and yoke by 10/21/38 mm. Accepted after the critic saw it clean at rest and at -60 degrees; the header holds a narrower bound instead.
- D16: Helmet-core socket walls are `k_undersuit`, against the plan's `k_primary` only, for the even dark ring.
- D17: Helmet-core merged with a 58k to 110k triangle head rather than a third round, filed high (26-11-01-08): tests and verdicts were green, and the remedy is a mesher decision (O8).
- D18: Helmet-merc: inside `head_reach` the blades did not read at all, so I let them pass it (1.75 reach, tip azimuth 150, root 100), overriding the plan's Out. The arm layout was not re-searched; filed 26-11-02-00.
- D19: Armour-merc left the plan's shape well behind: flat fitted planes with skirts instead of cast plates, single slab shells instead of double, glow weight 0.1 instead of 0.3, radial end normals, shoulder and chin as fitted planes. Each came from an art blocker. Third round taken with your approval.
- D20: Arms-core ran beside the armour chain. Its coder branched from the armour tip because a spawn inherits my worktree, so it merges after armour-merc.
- D21: Arms-core overrode the plan on stripes (dark shade, thinner, centre on the surface, mitred, peak 0.75 instead of `k_glow_tube_stripe`) and on the interior tangent rule (weighted to the short span, the plan had it as decided), on the critic's and reviewer's findings. Later plans inherit `addStripedTube` as changed.
- D22: Arms-deep overrode the plan on ring colour (`eyeOrbColor(body_color)` with `k_glow_peak_telescope_ring`, because `body_color` plus the stripe glow clips to white) and added a ring half-width floor of 6 mm, because aux rings broke up at 5 m.
- D23: Arms-deep merged with the acceptance line "compress to stacked rings" replaced by "spacing follows path length"; see O11. The scene header and P-ARM-37 say so.
- D24: Armour-core left the plan's field and table: finer cell, smooth union, ±x masses, a muscle window ending at limb and abdomen planes, thigh and shin not joined, 31 rows, fullness 0.55 / 0.8 / 1.0, a rough fade on faces along the axis, hamstring narrowed rather than bulge lowered. All from critic blockers and reviewer causes, within the two rounds.
- D25: Armour-core merged with its acceptance line "no crease where a muscle meets the skin" unmet at the waist, on the critic's call that no other blocker remains; filed as 26-11-02-04. See O12.
- D26: Thrusters overrode the plan: effect colour through `eyeOrbColor` with the arms' peaks, 2 sleeves, `thrusterAntenna` ring cap, `thrusterTentaclePath` and a plain neck. All from critic blockers.
- D27: Thrusters merged with discs covered past about 90 degrees from rest, on the critic's call that it reads fine at 720p; headers state it.
- D28: Domes overrode the plan: 12 x 48 grid, stretched heights over floors settled by first-order distance, a 12 mm opaque rim band in the `armor` layer at 0.7 seam glow instead of a thin translucent rim, alpha 0.55, no band on the chin. From critic blockers. Heavy about 84000 triangles; the skin budget counts anatomy bases only.
- D29: Domes merged with raised-arm and first-person clearance unproven; P-ARM-43 and 26-11-02-08 (f) carry them.

## Open points for the developer

- O2: Compact board headers read KILLS, DEATHS, SCORE, not the agreed K, D, SCORE; my brief, not the coder's choice. They cost about 130 px of name column. Say if you want K and D back.
- O3: Critic items that follow your numbers or the plan, for your call: the veil is a grey wash that lifts blacks, not an 80 % dim (terrain falls to about 44 %, the page rises); the done SELECT TEAM title, the only way back to the team, is the faintest thing on screen (about 1.9:1) with no hover cue; SELECT SPAWN shrinks when it becomes the active step; CORE and DEEP buttons share one default blue, and DEEP in blue contradicts `deep.md`; the CORE header on the board is about 2.9:1.
- O4: Taste: 3D zones have no outline while 2D has; stars show through the column on large maps; the map is 424 px tall of 720 in 3D (640 in 2D).
- O5: DEEP, the faction whose look is meant to be final, still needs your eye: near-black rather than dull grey, mail gone by 5 m, hip patches as glossy balls (26-11-01-06). Shape and colour are out of the skins plan.
- O6: CORE reads as regular chainmail at 1.5 m rather than organic pebbles (26-11-01-07 a); the plan names "grid or rows" as wrong. Not a blocker for the critic.
- O7: The lattice breaks at bent knees and elbows; arms are not joined. Say if that is acceptable.
- O8: The CORE head costs 58k to 110k triangles against about 1k. Choose: leave until a frame-time reading, a uniform 6 mm cell (cheap, may bring creases back), or an adaptive mesher around the sockets (5k to 8k, real work).
- O9: MERC blades read as elf ears from the back and a rear spike from the side, near the plan's "horns" line; the art lays them closer along the head. Your call whether the shape stays.
- O10: The critic flags CORE and DEEP boots as changed against its first armour round. That baseline carried a shadowing bug; the coder verified DEEP armour against `main` by hash, and a later tester rerun passed. No action.
- O11: "Ring next to ring" on a folded DEEP tube cannot happen with the plan's equal spacing: a rest tube is at least 156 mm long, so rings stand at least 31 mm apart, and the utility arm's length is fixed by its joints (spacing about 133 mm). The large arm and the aux tubes do read tighter when short. If you want true stacking, the spacing rule has to change (rings bunched towards the root at rest), which is a new plan.
- O12: The CORE waist still has a hard crease and the chest still reads as a vest (26-11-02-04). Merged as filed work; your call whether that stands after a look. Fixing it means the torso outline, not more muscle rows.
- O13: At 50 m the CORE light and medium both measure 4 px of leg; they read by height only. No muscle tuning moves that. Accept it, move the test to 25-30 m, or widen the medium's frame. Separately, the cyan body stripes went with the plates, the largest loss of faction read at range.
- O14: Thrusters: DEEP's antennae have two sleeves and one ring instead of three, CORE's stripes stop short of the nozzle so the disc shows, and on a strong fold the disc is buried (26-11-02-07). Flames from cold effect colours render pale cyan-white, in the open flame issue 26-09-05-00. Also `deep.md` says secondary-coloured nozzles, the disc is effect-coloured.
- O15: Domes: the rims now carry the "shelled" read and are clean ellipses, not grown forms; the chin dome has no ring because a ring gave the head a mouth (filed 26-11-02-08). Your call in play, along with whether the heavy needs to read shelled from behind.
- O1: `ui::reopenWithSpot` is true for a live player without a confirmed loadout (reachable through a suit-full refusal). With auto-close on, such a reopen closes on a loadout pick and returns to the body, instead of unlocking SELECT SPAWN. The plan's test contract asks for this, so it stays; say if you want otherwise.

## Plans

### spawn-funnel-3-render

`drawScoreboardIn` and the shared scoreboard body. Round 1 fixed a sizing-policy test that changed the Tab scoreboard's columns; the Tab board's output is still not compared by eye.
MERGED 9e33544, 520 + 2.
Checklist: STATUS, PLAYTEST, KEYS, MAP unchanged (nothing player-facing yet, no header added); issues none; plan deleted; worktree and branch removed.

### spawn-funnel-1-model

`ui::funnel_panels` pure rules and the `auto_close_spawn_screen` setting, not yet read by anything.
MERGED 22c6c40, 521 + 2.
Checklist: MAP touched (`ui` leaf list); STATUS, PLAYTEST, KEYS unchanged (not wired until plans 2 and 4); issues none; plan kept as done (D6); worktree and branch removed.

### spawn-funnel-2-shell

Panel state, auto-close and map gating in the shell. Round 1 fixed an auto-closing held loadout pick that never re-spawned and SPECTATE on an M-opened screen; two comment-only edits followed.
MERGED 5b4cea0, 521 + 2.
Checklist: issues touched (26-11-01-00, kill-cam M, code link); STATUS deferred (D7); PLAYTEST carried by plan 4; KEYS, MAP unchanged (no header added); plan deleted; worktree and branch removed.

### spawn-funnel-4-column

The spawn screen is the three-panel column with the compact board. Two rounds: the board clipped a two-team roster, then its stat columns locked narrow and showed wrong digits; both closed, plus the backdrop that did not dim. Critic mergeable, reviewer mergeable; the states in P-FUNNEL-11 and 12 are unphotographed.
MERGED 3a910d8, 521 + 2.
Checklist: STATUS touched (Join funnel); issues touched (26-11-01-01 to 04, code links); PLAYTEST touched (new FUNNEL section, P-HUD-19 deleted); MAP touched (`shell_panels`, `scene_fixtures`); KEYS unchanged (no binding changed); plan deleted; worktree and branch removed.

### spawn-funnel-5-cleanup

Join prompt, exit-refusal prompt, dialog layout rule and the panel confirm action deleted; two test targets went with them. One comment-only round.
MERGED 606d97f, 519 + 2.
Checklist: issues touched (26-09-02-00 and 26-10-25-01 deleted by the coder, 26-11-01-05 new, 26-09-30-05 reworded); PLAYTEST touched (P-HUD-17, P-CFG-25); MAP touched (`ui` list); STATUS, KEYS unchanged; plans 1 and 5 deleted; worktree and branch removed.

### faction-style-axis

`render/faction_style`: one mesh table per faction, every suit and debris draw reads its own. No visible change. One comment-only round.
MERGED eb8fed1, 520 + 2.
Checklist: MAP touched (`faction_style`); STATUS deferred (D12); issues, PLAYTEST, KEYS unchanged; plan kept as done; worktree and branch removed.

### faction-skins

Per-draw `SkinPattern` selector and DEEP plate mail with a rounded lower edge. No fix rounds; reviewer and critic mergeable, the critic's pre-existing notes filed. Reviewer nits (shader comment wording, rules comment) not fixed.
MERGED c25cef9, 520 + 2.
Checklist: issues touched (26-11-01-06); PLAYTEST touched (P-REN-05 Mail); MAP touched (`mail_pattern`); STATUS deferred (D12); KEYS unchanged; plan deleted; worktree and branch removed.

### faction-skins-merc-core

MERC hex lattice, CORE rough skin, full-colour undersuits. Two counted rounds on art blockers (lattice distortion, wrap line, dots at 5 m, cuts, lost pebbles), plus one contract round whose arm change only shifts row phase. Critic and reviewer mergeable; motion unverified.
MERGED 4f1602b, 520 + 2.
Checklist: issues touched (26-11-01-06 e, 26-11-01-07 with link); PLAYTEST touched (P-REN-02, 07, new step); MAP touched (`mail_pattern`); STATUS deferred (D12); KEYS unchanged; plan deleted; worktree and branch removed.

### faction-helmet-core

CORE twin dome eyes and longer chin, per-style helmet leaf. Two rounds: socket rim creases, scene script, then a weapon row of mine that was wrong, plus contract fixes. Critic and reviewer mergeable; the last round's script change was not rerun.
MERGED 987451c, 521 + 2.
Checklist: issues touched (26-11-01-08, 26-11-01-09, links); PLAYTEST touched (two new steps); MAP touched (`surface_hit`, `helmet_style_mesh`, vertex size); STATUS deferred (D12); KEYS unchanged; plan deleted; worktree and branch removed.

### faction-helmet-merc

MERC faceted helmet, slit visor, stitches 1/2/4, back blades, about 1k triangles a head. One round: the blades did not read, then lengthened past head reach. Critic and reviewer mergeable.
MERGED 5648dc3, 521 + 2.
Checklist: issues touched (26-11-02-00, link); PLAYTEST touched; MAP touched; STATUS deferred (D12); KEYS unchanged; plan deleted; worktree and branch removed.

### faction-armour-merc

MERC's bone-white faceted plates per class, self-glow bit on forearm and shin. Three rounds (the third approved) on a shadowed variable that also moved DEEP's boots, rims, floating plates and chin. Critic and reviewer mergeable; leftovers filed.
MERGED e1575e5, 522 + 2.
Checklist: issues touched (26-11-02-01, link); PLAYTEST touched; MAP touched (`merc_armour_mesh`); STATUS deferred (D12); KEYS unchanged; plan deleted; worktree and branch removed.

### faction-arms-core

CORE tentacle arms with three stripes and the old gripper, new `tube_path` leaf. Two rounds: stripes clipped white and stood proud, then dashed at grazing angles; fixed by mitred points and a lower peak. Critic and reviewer mergeable. Each utility arm is about 6x today's triangles.
MERGED 23ab41d, 523 + 2.
Checklist: issues touched (26-11-02-02, link; 26-10-19-03 note); PLAYTEST touched (P-ARM-34 to 36); MAP touched (`tube_path`); STATUS deferred (D12); KEYS unchanged; plan deleted; worktree and branch removed.

### faction-arms-deep

DEEP's arms and aux tubes as telescopes, new `telescopeTube`. One round: a 12 mm ring width floor cleared the 5 m break-up; contract and wording fixes rode along. Critic and reviewer mergeable.
MERGED c3e03d8, 523 + 2.
Checklist: issues touched (26-11-02-03, link; 26-10-19-02 note); PLAYTEST touched (P-ARM-37 to 39); MAP touched (`tube_path`); STATUS deferred (D12); KEYS unchanged; plan deleted; worktree and branch removed.

### faction-armour-core

CORE's plates replaced by a grown muscle skin, new `core_muscle` leaf. Two rounds, one contract-only pass and a merge of `main`; the knee step is gone by proof, the waist is filed (D25). Heavy mesh 65808 triangles against a budget of 72000.
MERGED 5e7a1dc, 524 + 2.
Checklist: issues touched (26-11-02-04, 05, 06, links); PLAYTEST touched (P-ARM-40, 41); MAP touched (`core_muscle`); STATUS deferred (D12); KEYS unchanged; plan deleted; worktree and branch removed.

### faction-thrusters

CORE striped trunks and DEEP ringed antennae in the orbs' places, new `thruster_stalk` leaf; flames unchanged. Two rounds and a contract pass: shattered rings on a fold went with the third sleeve, CORE's hidden disc with a neck. Critic and reviewer mergeable, fold filed.
MERGED 0278344, 525 + 2.
Checklist: issues touched (26-11-02-07, link); PLAYTEST touched (P-REN steps); MAP touched (`thruster_stalk`); STATUS deferred (D12); KEYS unchanged; plan deleted; worktree and branch removed.

### faction-armour-core-domes

Eight translucent dome shells on the CORE heavy with a rim band, new `dome_shell_mesh` leaf. Two rounds and a contract pass. Critic and reviewer mergeable.
MERGED 39ec418, 526 + 2.
Checklist: issues touched (26-11-02-08, link); PLAYTEST touched (P-ARM-42 to 44); MAP touched (`dome_shell_mesh`); STATUS touched (factions bullet, one for the series per D12); KEYS unchanged; plan deleted; worktree and branch removed.

## Points of attention

- Plans: every art plan's numbers met 720p and lost. Anything thinner than about 12 mm breaks at 5 m. A plan with a visible line should state its width at 5 m, 720p, and name the fall-back up front.
- Plans: a surface built by a distance function must name the cell against the relief. Armour-core lost a whole round to relief under cell size.
- Plans: series plans sharing one style table conflict on every merge. Give each row one line per field, or have the coder merge `main` as a last step in the brief.
- Agents: asking the reviewer for causes from code, not repeats of the pictures, ended the art impasses: the muscle window, the true-distance settle. Do this from round 1 on any art plan.
- Agents: a coder cannot render, so "green" says nothing about the look; expect at least one round on every visible plan.
- Tools: a resumed agent follows my working directory, not its spawn directory; a spawn from a worktree branches from its tip. Only move once nothing spawned there runs.
- Tools: `--body-color` does not move the effect colour; use `--effect-color` for stalks, flames and rims. Default ego shots are white; judge hue on a bot or with a set colour.
- Tools: the tester guard misses a `grep` after `cd`, seen once.
- Tools: `.git/config.lock`, empty, read-only, dated 28 Oct, makes `git branch -d` warn. Left alone.
- Me: a gate piped through `tail` hid a conflicted merge once; read the merge result first.
