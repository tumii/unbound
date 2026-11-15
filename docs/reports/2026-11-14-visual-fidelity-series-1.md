Next: D29, O17

# Visual fidelity series, part 1 (VF-00, VF-01, VF-10, VF-20)

Run by the orchestrator on 2026-11-14 with the developer present. All four plans merged; every agent's last verdict was mergeable; no tie-breaker.

## Decisions taken without the developer (D)

- D1 VF-00 and VF-01 ran in parallel although both touch `entity_renderer.cpp` and `renderer3d_impl.cpp`; each brief named the other lane. No conflict arose.
- D2 VF-01's fix round 1 was documentation only (softCapScale regimes, `k_suit_lighting` relation restated at lambert 0.65 instead of declaring the key light in a header); the orchestrator read the diff instead of re-running the reviewer.
- D3 VF-00 critic blocker (3 m body wireframes read as solid silhouettes) fixed by adding 1.2 m front and side wireframe shots to the fidelity sheet, after an extra batch showed limbs separate at 1.2 m; the 3 m shots stay as silhouettes, stated in P-REN-79.
- D4 VF-00 wireframe now also skips the contact-shadow disc (`addContactShadow` early return via a new `EntityRenderer::meshView()` getter), beyond the plan's view table; the coder edited the plan's P-REN-79 text on the orchestrator's brief.
- D5 VF-00 fix-round pictures judged by the orchestrator instead of a second critic run.
- D6 VF-00 dependency rules are per render target, not per package as the plan said (the check requires it); accepted.
- D7 VF-10 critic briefed mid-run that the scene script's "Wrong" line (jet-up pose at 410 ms) is itself wrong; the verdict did not change.
- D8 VF-20 (no intended visual change) got no art critic; the orchestrator checked katabatic_ta horizon and straight-down and rabbit_hole tunnel shots (`generated/sv/terrain-chunk-cull/`): no missing chunk.
- D9 Terrain-refine single-layer and ground-lean ran as parallel lanes (disjoint files); multi-layer started after single-layer merged, with the landed Doxygen and generator-script drift as a binding addendum.
- D10 Terrain-refine single-layer fix round 1 was Doxygen only (limitedCubic tolerance, bakeMap mm-before-cast sentence and refine precondition); the reviewer was not rerun, the tester was.
- D11 The art critic's request for a valid before/after pair was met after its mergeable verdict with a batch from main's viewer (`generated/sv/terrain-refine-single-layer/before` vs `after2`), judged by the orchestrator: all nine pairs differ, the refined valley reads somewhat smoother, the sky slabs in `rh_back` are already on main. A first "before" batch was invalid (the worktree viewer loads maps from its own runfiles, not `maps/`).
- D12 Terrain-refine multi-layer: the coder widened the skatepark seam smoke to 2 in 100; accepted after the reviewer measured that the rule changes nothing on skatepark and the misses are the T-junctions of ISSUE 26-11-09-12 multiplied by the finer grid (216 of 19 495 vs 28 of 8 114); the test links that issue.
- D13 Terrain-refine multi-layer fix round 1 was Doxygen only (bakeMap's grown range above layer 0, the float cast's half-ulp slack); reviewer not rerun, tester rerun.
- D14 `PLAN-terrain-refine-multi-layer.md` was kept after its first landing because it carried the developer's uncommitted edits (the addendum); deleted after the addendum merged.
- D15 Multi-layer addendum, tutorial step reverted although `tutorial_map_test` failed only the allowed volcano test: `terrain_shipped_faces_test` failed on the refined tutorial (a visible face not drawn), and the plan's "keep" presumes a green tree; reviewer agreed.
- D16 Multi-layer addendum, rabbit_hole's refine 2 dropped (the plan's fallback) after the critic blocked a 1 m zigzag at the cavern rim; the cause is the plan's cubic at V-shaped creases, which no fix inside the plan removes. Only cave_stress landed.
- D17 The addendum's last round (the rabbit_hole revert, restoring main's tests) was judged by the orchestrator from the diff, without rerunning tester, reviewer or critic.
- D18 Ground-lean `k_ground_lean_push_gain` 1 -> 3 (measured: the sim reaches top speed with a ~110 ms time constant, so gain 1 gave no visible start lean); reviewer_high accepted it as a recorded deviation.
- D19 From here the run is unattended with one subagent at a time (the developer's instruction, to leave room for the planner's probes).
- D20 Ground-lean round 2 (landing blend, diagonal promise) was not shown to the art critic again: its round-1 verdict was mergeable and the round changed no pose a shot shows except the landing blend.
- D21 Core-head: ISSUE 26-11-02-16 rewritten as a mesher-only issue linked at `buildSurfaceNets` instead of closed (the plan closed it; its locus outlives the sockets). The critic's optional close-ups were not shot (they settle taste only).
- D22 Classic-maps: the four T2 flags were made `ground_relative` (offset kept from the old grid) although the plan forbade touching objects, because refinement otherwise buried katabatic_t2 team 1's stand (critic blocker); raindance_t2 team 2, already 74 mm inside on main, now sits on its pedestal.
- D23 Classic-maps fix round judged by the orchestrator from the flag table and a new flag shot, without a second critic run; no tester rerun (manifest data only, suite green).
- D24 Helmet-style-split: the plan's shared test header became a testonly library with five new dependency-rule lines, and an unused dep was dropped, both against the plan's "no new target, deps unchanged"; reviewer accepted. No art critic: mesh_stats output byte-identical.
- D25 MERC head: in its tuning round the brow lens's upper apex changed from a constant height (`k_merc_brow_apex_up_mm`) to a fixed inset under the dome (`k_merc_brow_apex_inset_mm` 11.5) so the heavy reached the light's proportions; this changes the plan's API sketch beyond tuning; critic and reviewer accepted it.
- D26 CORE beard: the heavy's beard is shortened below the developer's "about 200 mm" so its tips end above the heavy's translucent chest dome (critic blocker: tips under the shell turned milky); draping over the dome was outside the plan.
- D27 Round-suit-parts: the art critic's optional close-ups (shaded joint balls, sockets, feet, flag poles, an ultra pass) were not shot; its verdict was mergeable on 157 pairs and the gaps go to P-REN-84.
- D28 Round-suit-parts fix round (headers plus the CORE foot's ring count rounded up to a multiple of 8, unchanged meshes today) judged without a reviewer rerun; the tester pinned every new clause.

## Open points for the developer (O)

- O1 Decide: on a thrust reversal every flame and the backfire dome vanish in one frame and the suit thrusts about 200 ms with no flame (flames only on aimed pods). Reads as a stall and hides an opponent's direction change, worst in competitive mode. ISSUE 26-11-14-17 (a), P-REN-80.
- O2 Decide: suit-owned held items (gun, pack, head box) take the suit exposure gain, about 1.2-1.4x brighter. ISSUE 26-11-14-15 (b).
- O3 DEEP's undersuit still draws about half the plate brightness (near-black), against deep.md's "a shade darker". ISSUE 26-11-14-15 (a); a candidate follow-up plan (undersuit tone scale).
- O4 DEEP barely separates from dark flat ground after exposure; the runway's lighting pieces (VF-30 to VF-32) are the place. P-REN-78.
- O5 The thruster slew barely reads: pods are spheres behind hip and pack, trunks unreadable from the side at 3 m. The slew may pay off only once pods have a directional shape. ISSUE 26-11-14-17 (b).
- O6 Pre-existing art defects the critics found (not caused by this series), filed in ISSUE 26-11-14-15 (c)-(e): CORE heavy polished glare on chest and knees; cyan thruster glows and MERC lattice on every faction against the three-colour rule; DEEP chevrons and heavy shell outlines pure white instead of orange. Also seen, not filed: placeholder weapon boxes (already nit-26-11-14-12); jet-up backfire dome hides legs at 3 m; MERC shoulder flames run close past the crest spikes on jet down; MERC medium/light base head sits low in a large helmet; a thin straight line from the heavy's right hand to the frame edge in side views (sight line or stray tube, unknown).
- O7 Inspection-view gaps, ISSUE 26-11-14-16: CORE heavy shell inspectable in no view; wireframe has no hidden-line removal; MERC visor optics coplanar with the shell (z-fighting visible in clay); clay highlight burns a flat facet near white.
- O8 Planner-facing plan inaccuracies: VF-01 plan's softCapScale sentence was false for white <= 1 and its key-light relation was untestable; VF-00 plan expected per-package render edges and no intra-render rules, its "Out: hands, arms" conflicts with its own row definition, its smoke items are unit tests; VF-10 plan's snap-limit test case is untestable (rate x limit > pi), its 250 ms smoke bound implicitly pins the rate to >= about 720 deg/s, its scene "Wrong" sentence fails a correct result; VF-20 plan asked for a `:camera3d` dep the code does not need and did not list the new dependency rules.
- O9 Refined maps make replays and bench baselines on the nine maps stale; and `./play` needs `cp -f bazel-bin/maps/*.fpsmap maps/` after pulling. P-MAP-55.
- O10 Ground-lean: the steady forward lean (about 3-4 degrees at 8.3 m/s) barely reads at 4 m and not at 20 m (art critic, taste); and the backward lean is capped at 1 degree until the hold tables are fixed.
- O11 Tutorial and rabbit_hole stay unrefined; refining them needs a crease-preserving refinement (ISSUE 26-11-14-18 (e), (f)): a backlog item if wanted.
- O12 `dangerous_crossing_t2` and `riverdance_t2` stay at 4 m: their spawn zones (written by `--rezone`) reach the old grid's edge, 4 m outside the 8 m extent. Re-run `--rezone` after unsampling, or keep them.
- O13 Core-head taste for P-REN-82: egg-shaped eye outline, the light's domes visible from directly behind, no dark contact line in clay; the domes are grey, not glowing (ISSUE 26-11-04-03).
- O14 T1 flag stands are buried 9-25 m inside their pedestals on main as well (ISSUE 26-11-15-01): decide whether they become `ground_relative` at 1000 mm.
- O15 MERC ears: P-REN-86's "at 15 m the ears still break the silhouette" cannot be met inside `head_reach + 10 mm` (they stand 2-4 px beyond the dome at 3 m, under 1 px at 15 m); drop that line, widen the bound, or move the ears to the side (`k_merc_ear_azimuth_deg`).
- O16 CORE beard looking up: the strands stand out as a straight bundle leaning forward (about 25 degrees from plumb at 30 up, 45 at full up), because the rest direction is fixed to the chest; hanging toward world-down needs a drape-rule change now or the swing plan. Also P-REN-85 says stripes in the player colour; the design uses the effect colour.

## Per plan

### VF-01 suit exposure (`PLAN-suit-exposure`)
Suit-lit draws get an exposure gain of 2 with a soft cap at 2; CORE and DEEP plates draw at about 0.92-0.97 of their palette colour on lit faces, MERC brightens without clipping, scale-mail shade is 0.85. One documentation-only fix round. Leftovers in ISSUE 26-11-14-15.
MERGED 98792b2, 704 unit + 2 smoke.
- STATUS touched: mesh suit bullet (`k_suit_lighting`, `softCapScale`). Issues touched: 26-11-14-15 filed with code link. PLAYTEST touched: P-REN-78. KEYS unchanged: no bindings. MAP unchanged: no new module. Plan deleted. Worktree and branch removed. Journals: none.

### VF-00 mesh inspection (`PLAN-mesh-inspection`)
`--mesh-view shaded|wireframe|clay` in the scene viewer, `tools/mesh_stats` triangle and vertex counts per part, and `fidelity_sheet.sh` (114 shots: every faction and suit, three views, 1.2 m wireframe close-ups). One fix round (critic blocker, shadow disc, contract and test gaps). Leftovers in ISSUE 26-11-14-16.
MERGED 6626639, 706 unit + 2 smoke.
- STATUS touched: scene viewer bullet. Issues touched: 26-11-14-16 filed with code link. PLAYTEST touched: P-REN-79. KEYS unchanged: viewer flags only. MAP touched: render `mesh_view`, `mesh_view_uniforms`; `tools/mesh_stats`. Plan deleted. Worktree and branch removed. Journals: none.

### VF-10 thruster slew (`PLAN-thruster-slew`)
Pods and trunks turn to their firing axis at a bounded rate in their bone frame (`animation/thruster_slew.hpp`) and a flame lights only on an aimed pod; ISSUE 26-11-02-10 closed. No fix round; all findings were nits. Leftovers in ISSUE 26-11-14-17.
MERGED c8b8aa3, 708 unit + 2 smoke.
- STATUS touched: pose rules bullet. Issues touched: 26-11-14-17 filed with code link; 26-11-02-10 deleted by the coder, its mention removed from P-REN-53. PLAYTEST touched: P-REN-80, P-REN-53. KEYS unchanged. MAP touched: animation thrusters (`thruster_slew`). Plan deleted. Worktree and branch removed. Journals: none.

### VF-20 terrain chunk cull (`PLAN-terrain-chunk-cull`, pair low)
Terrain chunks whose bounding sphere lies outside the frame's view frustum are skipped in the three terrain passes; walls always draw. No fix round; nits added to ISSUE 26-07-19-01 (e). Not measured for frame time; not shown on a GPU beyond four orchestrator shots.
MERGED 42f8439, 709 unit + 2 smoke.
- STATUS touched: render conventions bullet (culling). Issues touched: 26-07-19-01 item (a) reworded by the coder, (e) added. PLAYTEST touched: P-REN-81. KEYS unchanged. MAP touched: `terrain_renderer` / `terrain_chunk_cull`. Plan deleted. Worktree and branch removed. Journals: none.

## Points of attention

- Scene scripts written by coders default their output to `/tmp/unbound_sv/...`; the repo rule is `generated/`. Worth a line in the coder contract.
- Coders cannot shoot (no display), so every scene script lands unrun; scripts' Correct/Wrong text was wrong twice (VF-00 3 m wireframes, VF-10 410 ms). The planner could give the expected look per shot time from the rate, not by intuition.
- A reviewer told "do not run bazel" during a shoot skips the suite and unused-deps gates; better to let it build and shoot with the already-built binary meanwhile.
- `coder_low` reported the exit code of `tail` instead of the suite; the orchestrator should keep re-running the gate after low-pair coders.
- Two sandboxed `cd` slips: a `cd docs/issues` left a stray `docs/issues/.claude/` that tripped `check_docs_refs`; keep the shell at the repo root.

### VF-22 terrain refine, single layer (`PLAN-terrain-refine-single-layer`)
A manifest key `refine` bakes single-layer terrain at `cell_size_mm / N` through a slope-limited cubic that keeps every authored sample and never overshoots; the nine single-layer maps bake at 1 m. Reviewer and critic: mergeable, no blockers; one Doxygen-only round. Leftovers in ISSUE 26-11-14-18.
MERGED 04bfdcd, 713 unit + 2 smoke.
- STATUS touched: maps bullet (`refine`). Issues touched: 26-11-14-18 filed with code links. PLAYTEST touched: P-MAP-55. KEYS unchanged: no bindings. MAP touched: world `terrain_refine`. Plan deleted. Worktree and branch removed. Journals: none.

### VF-23 terrain refine, multi layer (`PLAN-terrain-refine-multi-layer`)
Every layer of a multi-layer map is refined, then `restoreLayerOrder` keeps touching layers touching and ordered layers uncrossed; cave and skatepark bake at refine 4, testbed at 2. Reviewer and critic: mergeable, no blockers (25 before/after pairs incl. the cave rim, shaft mouths and skatepark ceiling rims up close); one Doxygen-only round.
MERGED 46521c7, 714 unit + 2 smoke.
- STATUS touched: maps bullet. Issues touched: 26-11-09-12 counts and test link, 26-10-31-07 one item. PLAYTEST touched: P-MAP-56. KEYS unchanged: no bindings. MAP touched: world `terrain_refine` (`restoreLayerOrder`). Plan not deleted (D14). Worktree and branch removed. Journals: none.

### VF-23 addendum (`PLAN-terrain-refine-multi-layer`, developer's addendum)
cave_stress bakes at refine 4 (1 m); the tutorial (a dropped visible face) and rabbit_hole (a zigzag at the cavern rim crease) stay unrefined, both filed. Reviewer: mergeable; critic: blocker on rabbit_hole, resolved by the fallback; one fix round.
MERGED 2b359f5, 714 unit + 2 smoke.
- STATUS unchanged: the maps bullet already says maps whose manifest sets `refine`. Issues touched: 26-11-14-18 (e)-(g). PLAYTEST unchanged: P-MAP-56 covers cave, skatepark, testbed. KEYS unchanged. MAP unchanged: no module. Plan deleted. Worktree and branch removed. Journals: none.

### VF-03 CORE head mesh quality (`PLAN-core-head-mesh-quality`)
The CORE helmet is a socketless shell at a 16 mm cell (1,876 / 2,652 / 3,704 triangles light / medium / heavy at high) with larger domes; `render::MeshQuality` (high, ultra) threads through the suit mesh builders, the game builds high. Reviewer and art-critic-ultra: mergeable, no fix round.
MERGED 2a191e4, 716 unit + 2 smoke.
- STATUS touched: mesh suit bullet. Issues touched: 26-11-01-08 closed by the coder, 26-11-02-16 rewritten and linked, 26-11-02-08 (h). PLAYTEST touched: P-REN-82 added, P-REN-45 stale sentence removed. KEYS unchanged. MAP touched: render `mesh_quality`, `mesh_stats --quality`. Plan deleted. Worktree and branch removed. Journals: none.

### VF-11 ground lean (`PLAN-ground-lean`)
On foot the body leans into the run (about 3.4 degrees steady at top speed), harder into starts, stops and reversals (up to 8, push gain 3), backward at most 1 degree; feet stay level, the first-person eye does not move. coder_high and reviewer_high; two fix rounds (start peak, landing feet, diagonals), no tie-breaker.
MERGED 0383829, 717 unit + 2 smoke.
- STATUS touched: pose rules bullet. Issues touched: 26-11-14-19 filed with code link, 26-09-19-08 (d). PLAYTEST touched: P-ARM-52. KEYS unchanged. MAP unchanged: no new module. Plan deleted. Worktree and branch removed. Journals: none.

### VF-22b classic maps unsample (`PLAN-classic-maps-unsample`)
katabatic_t2, raindance_t2, raindance_t1 and dangerous_crossing_t1 store their 8 m source samples and refine by 8 (`ter_to_source.py --unsample`); dangerous_crossing_t2 and riverdance_t2 stay at 4 m (O12). No 8 m zigzag on diagonal ridges; one fix round for buried flag stands (D22).
MERGED 58eb330, 717 unit + 2 smoke.
- STATUS touched: maps bullet. Issues touched: 26-11-15-01 filed with code link. PLAYTEST touched: P-MAP-57. KEYS unchanged. MAP unchanged: tool mode only. Plan deleted. Worktree and branch removed. Journals: none.

### helmet style split (`PLAN-helmet-style-split`)
The CORE and MERC helmets live in their own private sources behind the unchanged `helmet_style_mesh.hpp`; the helmet tests are split per style over a shared testonly header. Byte-identical meshes. Pair low; one round for the shared header (D24).
MERGED e2de830, 719 unit + 2 smoke.
- STATUS unchanged: no behaviour change. Issues unchanged. PLAYTEST unchanged. KEYS unchanged. MAP touched: render `helmet_style_mesh` sources and test header. Plan deleted. Worktree and branch removed. Journals: none.

### mesh quality key (`PLAN-mesh-quality-key`)
Graphics key `mesh_quality` (high default, ultra; on relaunch) reaches the suit mesh build; scene viewer `--mesh-quality`. Pair low, no fix round; the orchestrator confirmed in the viewer that ultra draws a denser CORE head (no critic: nothing changes at the default).
MERGED 8518e1a, 719 unit + 2 smoke.
- STATUS touched: mesh suit bullet. Issues unchanged. PLAYTEST touched: P-REN-83 (in-game part only). KEYS unchanged: config keys are not listed there. MAP unchanged: no module. Plan deleted. Worktree and branch removed. Journals: none.

### MERC head brow (`PLAN-merc-head-brow`)
The MERC blades are gone; the helmet is a finer faceted dome with a brow lens whose rim runs back into ear stumps, stitches 18 mm. art-coder-ultra with art-critic-ultra; two picture rounds (apex 40 -> 64, then a per-suit inset, D25); the critic's final: mergeable on all suits. Ears do not break the silhouette at 15 m (O15).
MERGED 3bef363, 719 unit + 2 smoke.
- STATUS touched: mesh suit bullet. Issues touched: 26-11-02-00 closed by the coder (links checked in PLAYTEST). PLAYTEST touched: P-REN-38/39 and the blade line rewritten, P-REN-86 added. KEYS unchanged. MAP unchanged: no module. Plan deleted. Worktree and branch removed. Journals: none.

### CORE mouth tentacles (`PLAN-core-mouth-tentacles`)
A beard of 4 / 8 / 14 striped tentacles round the CORE jaw, draped at rest over the head's pitch range, mesh model only. art-coder-ultra with art-critic-ultra; one picture round (heavy shortened to clear the chest dome, D26; thicker strands, roots ringing the jaw); critic's final: mergeable. Strands do not hang looking up (O16).
MERGED 2b2fc4e, 720 unit + 2 smoke.
- STATUS touched: mesh suit bullet. Issues touched: 26-11-15-02 filed with code link. PLAYTEST touched: P-REN-85. KEYS unchanged. MAP touched: render `core_beard`. Plan deleted. Worktree and branch removed. Journals: none.

### round suit parts (`PLAN-round-suit-parts`)
Round parts of every faction take their segment counts from a turn-and-facet rule at the mesh quality (48 around at high on most parts); hard-edged parts unchanged; suits 82k-119k triangles at high, 106k-152k at ultra. Reviewer and art-critic-ultra: mergeable; one header round (D28).
MERGED a590fc2, 721 unit + 2 smoke.
- STATUS touched: mesh suit bullet. Issues touched: 26-11-15-03 filed with code link. PLAYTEST touched: P-REN-84. KEYS unchanged. MAP touched: render `mesh_quality`. Plan deleted. Worktree and branch removed. Journals: none.

## Points of attention

- Plans: several plans' "do not touch" rules collided with their own outcomes (classic maps forbade moving objects yet refinement buried a flag; the tutorial keep rule looked only at its own suite; MERC brow tuning needed a formula change, not a constant). A keep/fallback rule should name the whole tree and the formula a tuning round may change.
- Plans: picture plans should name the decisive close shots (crest raking light, tunnel mouths, flag stands, heavy from the right) up front; most critic second batches asked for exactly those.
- Tools: the scene viewer loads maps from its own runfiles, not `maps/`, so a valid before set needs main's viewer (the first terrain before set was invalid). Left-side free cameras on the heavy are blocked by its overhead weapon. The fidelity sheet's 1.2 m wireframes do not contain the head.
- Tools: a reviewer's debug build re-points the worktree's `bazel-bin`; use the configuration's own output path for later shots.
- Agents: the coder and tester reports were reliable; reviewers resumed for a short recheck after a picture round worked well and cheaply. One subagent at a time (from D19) made each plan take serial tester, reviewer, critic, which was the main cost of the unattended part.
