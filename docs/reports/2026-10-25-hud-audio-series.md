Next: D8, O5

# HUD scale and audio series (unattended)

Plans, in order: `PLAN-hud-scale-and-overlaps`, then `PLAN-audio-events-and-thread`.

## Decisions

- D1: "PLAN-sound..." read as `PLAN-audio-events-and-thread.md`, the only new untracked plan (ready, Pair normal); no plan named `PLAN-sound*` exists.
- D2: both planner-written plans were untracked on `main`; committed them there before the coder spawned so its worktree carries the plan.
- D3: audio runs after the HUD plan, as the developer said, although the audio plan's "Parallel work" allows running both at once.
- D4: the HUD plan assumed `defaultHudLines()` is `configs/default.hud.cfg`; it is the GameConfig schema seed. Widening the seed's compass to make it a fit fixed point overlapped the keymap. Decided: the seed keeps its 320 px compass and stays outside the overlap guarantee (plan "Out"), `defaultHudLines()` drops the fixed-point promise; the guarantee names `configs/default.hud.cfg`.
- D5: the art critic judges HUD shots taken with `--hud configs/default.hud.cfg` (the shipped player layout), since `--hud default` draws the schema seed.
- D6: `fps`/`ping` now hide on the map screen and under modals (gated on `world_hud`) to stop them showing beside and through the map-select Loadout panel; the alternative was moving them clear of the dialog column.
- D7: the audio plan's test contract asked that a target exactly on the melee thickness bound is hit; `resolveMeleeHits` compares in double-precision metres, so whole-millimetre bounds round either way. The header now documents the rounding and the test checks 1 mm inside and outside, rather than changing the sim.

## Open points

- O1: the scene viewer's `--hud default` and every `GameConfig{}` fallback draw the schema seed (18 elements, one speed bar, keys bottom-right), not the shipped `configs/default.hud.cfg`; two "default" layouts exist. Worth a backlog item to make them one.
- O2: taste items from the art critic for the developer: 10 px values and keycap sublabels softer in the vector font at 720p; at 1152x864 (scale 0.75) HUD text is illegible though overlap-free; the right speed bar's km/h ends ~6 px above the heavy weapons panel; spectator vitals' captions sit ~5 px under the unplated score clock; enemy nameplates behind the unplated announcement lines are unreadable while a line shows. Nits not filed: `drawJoinPrompt` keeps an unused `window_height`; the setup range text repeats the bounds by hand.
- O3: on a ski-locked plumb wall, turning the view against the run leaves the attach-work hum at 0 (the edge hold is one-sided, so a reversed lock line does not slow the run); "carving harder raises the hum" may not hold for direction reversals. Design question for the planner; filed as an issue and in P-AUD-08.
- O4: STATUS is at 46,074 bytes, at the 45 KiB cap; the next merge needs a trim pass first (candidates: suit, thruster and arm bullets).

## Per plan

### PLAN-hud-scale-and-overlaps

One UI scale from a 1280x720 logical viewport with the vector font, background-list layering, a fit guarantee for `configs/default.hud.cfg` at any aspect, setup minimum 1280x720 and prompts in the right column landed after two rounds (round 1: reviewer F1 seed overlap from a plan self-contradiction (D4), 2D own name, doc gaps; round 2: art-critic font tofu, elided keycap, ms/fps over the panel, team-step button); no tie-breaker. Tester contract gaps on keycap fit and the font remap accepted as screenshot-only; the join-prompt button rule filed untested.
MERGED c5bb1d5, 458 tests + 2 smoke.
Update: STATUS touched (HUD, menus, UI; join funnel; first start; scene viewer; trimmed other bullets to stay under 45 KB); issues touched (26-09-30-06 (b)(d) settled parts removed; filed 26-10-25-00..02 with links); PLAYTEST touched (P-HUD-05, -08, P-REP-06, -08, P-CFG-10, -11 rewritten; P-HUD-16..20 and P-CFG-18 added; the plan's P-HUD-11..15 IDs were taken); KEYS unchanged (no binding); MAP touched (render `ui_scale`, `imgui_ui_scale`; ui `feed_timing`; `serve -> render:ui_scale`); plan deleted; worktree, baseline worktree, branch and the 27 old worktree directories removed; no journals.

### PLAN-audio-events-and-thread

Kill and death cues on every path, melee swings on the wire (`k_melee_swing`, snapshot 65, new kernel hash), joiner explosion lead without doubles, a live-spool sound gate, the attach hum from sim work and the death-zoom listener landed after one doc-and-test round (not counted: restored a deleted `\brief`, documented swing-ignore and the melee bounds' double rounding (D7)); no tie-breaker, no art critic (nothing visible). Nits for the planner: the plan's "exactly at the bound" contract cannot hold in double metres; steps 2 and 3 were never built at their own commits; `FormatVersionIsSixtyFive` pins the literal; the "never a remote swing" test cannot fail.
MERGED 1c835c1, 458 tests + 2 smoke.
Update: STATUS touched (Current versions; Audio); issues touched (six closed by the coder, no dangling links; filed 26-10-25-03 with link); PLAYTEST touched (P-AUD-08, -10 extended; P-AUD-12..15, P-COLOR-09 added); KEYS unchanged (no binding); MAP unchanged (no header added, moved or deleted); plan deleted; worktree and branch removed; no journals. `docs/backlog/FIX2-fix-audio-events-and-thread.md` still links the six closed issues (human-owned).

## Points of attention

- Plans: both "Current state" sections had a wrong fact the coder had to route around (`defaultHudLines()` is the seed, not the shipped file; no version list in `serialization.hpp`). A planner check of each "Current state" claim against the code would have saved the HUD plan's round-1 contradiction.
- Test contracts that ask for exact float boundaries ("exactly at the bound is hit") produce red suites that are test over-reach; planners should phrase bounds as 1 unit inside/outside unless the path is fixed-point.
- The scene viewer's `--hud default` is the schema seed, not the shipped layout; art-critic shots of the HUD need `--hud configs/default.hud.cfg` until O1 is resolved.
- The plan's playtest IDs collided with existing ones (P-HUD-11..15); planners should take the next free ID from PLAYTEST.md.
- Coders split a multi-step tree into commits after the fact (audio steps 1-4); the per-step build rule needs the coder to build at each commit, or the plan should allow one combined commit.
- A stale read-only `.git/config.lock` (empty, from the sandbox) made `git branch -d` warn; harmless so far.
