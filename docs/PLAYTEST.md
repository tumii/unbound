# Playtest checklist

What a human must confirm, and how. Everything here landed with unit tests
green but touches something tests cannot see — feel, layout, or two real
machines on a real link. Written to be worked through top to bottom without
reading any other document.

Setup unless a step says otherwise: build with `bazel build //...`, materialize
the maps with `bazel build //...`,
and run from the repo root. Server settings live in `configs/default.server.cfg`
(restart to apply; the `--configure` browser panel edits the same file).

Report anything that fails with the step number and what you saw instead.
Compacted 2026-09-15: confirmed steps removed, section preambles trimmed;
step numbers are stable (gaps are confirmed steps).

---

## A. Known broken — do NOT re-report

These are open, root-caused-or-tabled, and already written up in ISSUES.md.
Seeing them is expected; they are not new findings.

- **A2. Spectating on the 2D backend has no camera.** No fly, no follow — the
  side camera parks at the last live ego position. Run the 3D backend to
  spectate.
- **A3. Bots do not act.** They stand where they land: no AI, no fire input.

---

## D. Duel actually being playable

The headless test covers the mechanism; this covers it with real people.

12. **Two players, both get bodies.** `game_mode = duel`, `bots = 0`. Host on
    one machine, join from another. Both walk team → loadout → spawn. Expect
    **both** to end up with a body and the round to go live. (Before this fix
    the second player never got one and warmup never ended.)
13. **A promotion spawns the promoted player.** With a third player queued,
    let a round end. Expect the promoted challenger to receive a body at the
    spot it last picked — not at the map origin, and not with a suit it did
    not choose.
14. **A queued spectator is not teleported.** A player already standing when
    the ladder promotes it must not be moved or re-suited at that moment.

## AK. Minimap and map overview (PLAN-add-minimap, merged 2026-09-04 `5ff0f5b`, not yet playtested; game-only — the viewer draws no HUD)

Settings: `./play` (local), map `rolling_hills_1600x1600`, default `hud`
config (fresh checkout or delete the personal hud file so the 15-line
default seeds).

197. **Scale.** HUD tab, line 15 `size=360,360`: symbols roughly double, the
    map fills the box; `size=90,90`: symbols shrink to their floor and stay
    legible. Over-corrected: symbols bigger than the box.
198. **Range.** `range=200` on the line: 200 m across, centred on you; ski to
    the map edge — the world scrolls under you, outside shows as background,
    no jump. `range=0`: whole map again.
200. **Spectator.** F8 while alive → watching: the minimap stays, your white
    ring vanishes; follow a bot: it gets the white ring and the view centres
    on it when `range>0`. Wrong: minimap gone when you have no body.

## AO. Classic maps: real T2 missions, Tribes 1 and Tribes: Ascend (PLAN-classic-maps-t1-ta, merged 2026-09-04 `f891fed`; viewer-checked, not yet played)

216. **T1/T:A orientation.** For each of `raindance_t1`, `dangerous_crossing_t1`,
    `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta`: original,
    mirrored or transposed? The fix is `--flip-rows` in that map's README
    command — a regenerate, not code.
217. **Relief scale.** Same maps plus `arx_novena_ta`, `drydock_ta`: hills too
    tall/flat? Suggest a `--height-range-m` pair per map. Over-corrected:
    Arx a pancake; DX's chasm a cliff you cannot jet out of.
218. **Travel time.** Base to base without dash on each of the eleven: near
    the CSV's 30 s; note the numbers (T:A 4 m cells are a guess — a
    consistently long time means `--cell-m 3` or `3.5` for the `_ta` maps).

## AT. Spawn funnel: one-click pick, reservations, spawn-in-the-orb (PLAN-spawn-funnel, merged 2026-09-05 `2fb12bc`; not yet playtested)

250. **Duel promotion after a re-pick.** Mode `duel`, host alive: press M, pick a new point, release; then die and get promoted from the queue: you spawn at the NEW point (host and joiner alike). Wrong: the old point.

## AZ. Out-of-bounds grid (PLAN-out-of-bounds-grid, merged 2026-09-07 `e905a5b`; viewer steps done by the orchestrator: fade-in band, terrain occlusion, corner join, overview rectangle, grazing-angle thinning all confirmed on tutorial/testbed)

288. **Projectiles pass.** Fire the disc launcher into the wall from 5 m: the round passes through and explodes on the far terrain, no impact flash on the grid. Wrong: detonates on the wall.
289. **Inset bounds.** In a local copy of `maps/testbed_source/testbed.json` add `"play_bounds": { "x_mm": [-20000, 20000], "y_mm": [-20000, 20000] }`, rebuild maps: terrain beyond ±20 m still drawn; you cannot cross ±20 m; map-select shows the yellow rectangle inside the terrain and refuses a click outside with "OUTSIDE THE PLAY AREA". Revert afterwards.
290. **Styled.** Same copy, add `"color": [0.2, 0.9, 1.0, 0.8], "grid_spacing_mm": 2000`: cyan 2 m grid. Wrong: still yellow.
291. **2D slice view.** `render_mode = 2d`, side view along x, ski toward the edge: a vertical yellow line with 1 m ticks fades in at the crossing; you stop at it. Bird's-eye/map select shows the yellow rectangle. (Not viewer-checkable.)
292. **Spectator.** Spectate a bot near the edge: the grid fades relative to the followed bot, not the camera.
293. **Jetting high at an edge.** Jet 50+ m up next to a boundary: does the wall top fade out against the sky or stay a bright column? (The viewer's agent never gained altitude.)
294. **3D side view ego** — second fix 2026-09-07 (the wire angles were the frozen slice direction; the ego's parts/arm/thrusters now aim at the mouse's world point like the 2D backend): RE-TEST. Was: `render_mode = 3d`, X for the side view: your own model's weapon parts, arm and thrusters follow your aim and animate (throw, jet). Wrong: frozen at the slice direction.

## BA. Deployables — ground mines and the protector turret (PLAN-deployables, merged 2026-09-07 `f440adf`; viewer: shapes, scale, HUD rows and the unburied turret confirmed; not yet playtested)

295. **Place a protector.** Heavy, arm = Protector (loadout screen or `loadout_N_arm_item = protector`). Spawn on `testbed`, hold F 0.5 s, release: a blue-grey tower with a dome and a barrel appears ~2 m ahead on the ground; the arm plays the throw; the HUD F row shows one bar refilling over 50 s. Wrong: floating, embedded, at your feet.
296. **It shoots down slow rounds** — fixed 2026-09-07 (rounds now draw a tracer; yaw is rate/accel-limited): RE-TEST, and try the balance ask — one player lobbing from one side should never get through, two players from opposite sides should. A bot with a disc or grenade launcher (or a second client) lobbing at the turret from 15 m: the turret fires chaingun rounds when the projectile is within 10 m; discs explode mid-air; some grenades get through (lead on a curved path). Over-corrected: nothing ever reaches it.
297. **Its rounds hurt whoever stands in them.** Stand between turret and incoming shot: an enemy standee takes chaingun hits; a teammate does not with friendly fire off.
298. **Second protector replaces the first**, no blast.
299. **Ground mine** — fixed 2026-09-07 (team-owned; the placer and teammates never trigger it, an enemy does): RE-TEST. Light, grenade chassis = ground_mine, F: an orange disc ~0.7 m ahead. Walk in, then back out: it detonates the moment you step back, not while approaching. Stand on it: detonates on contact. Shoot one with the pistol: detonates. Two mines 1 m apart: one blast chains the other in the same tick.
300. **Hover mine.** Chassis = mine: it arcs, hangs after 1 s as the same disc; jet past and away: explodes as you leave. Thrown over the yellow bounds grid: vanishes on settling, no blast.
301. **Chaingun a bouncing grenade in flight**: it detonates on the hit.
302. **Networked.** Join a hosted session as a second client: the host's turret is visible with its barrel tracking your shots; its rounds and the mine blasts are audible and visible on the client.
303. **2D slice view** (`render_mode = 2d`): the mine is a low box cross-section, the turret a 1 m box — acceptable.
304. **At range.** From 40 m+: is the mine visible (it is a bright orange dash at 22 m — too visible for a trap?) and does the turret read as a turret or a lump (ISSUES "Deployables leftovers" (a)/(b))?


## BC. Findings pass 2 — mines, arm, barrels, tracers (PLAN-protector-arm-mines-findings, merged 2026-09-07/08; viewer: arm keyframes, elbow, throw timing, chaingun M barrels, railgun beam on `rolling_hills` confirmed)

318. **Map-edge crossings.** Fire any weapon toward a map edge from close by: rounds stop at the edge along their own line (no sideways bend); replays recorded before 2026-09-08 that crossed an edge will not resimulate identically (one-way determinism change, dev formats unversioned).

## BF. Browser map editor and `.unbmap` bundles (PLAN-map-editor-web, merged 2026-09-12 `ed1d143`; the editor has never run in a browser — everything below is the first execution)

Setup: `python3 maps/tools/map_pack.py pack maps/testbed_source -o $TMPDIR/testbed.unbmap`; open `maps/tools/editor/index.html` in Firefox and in Chromium via `file://`. Report a step's failure with the browser's console output.

337. **Open.** (After the 2026-09-12 fix round: the page is a 2×2 grid — plan view top-left, x-section right, y-section below, controls bottom-right; and clicks must land exactly where the cursor is at every position on the canvas.) Open `testbed.unbmap`. Correct: the plan view shows the testbed's three layers selectable, layer 0's grey shading with the two circle regions (blue), the two wall regions (orange), five circle spawn zones in team colours (1 red-ish, 2 blue-ish per `team_palette.hpp`), the status line `testbed: 3 layers, WxH`. Wrong: a banner about `DecompressionStream`, a blank canvas, or shapes mirrored (the north shore must be at the TOP).
338. **Observer and sections.** Press X, click the plan centre. Correct: two section canvases appear; each shows three profiles (layer 0 hilly, layers 1/2 the slab), the wall region at x = 15000 appears in the x-section as a box spanning the layer gap, tinted amber where it touches terrain; the z scale fits the terrain range with a margin. Drag the observer: the sections follow live.
339. **Box handles.** Press B, click near (0, 0); drag a corner handle, then an edge-midpoint handle (eight handles plus the rotate circle); in the x-section drag its top edge. Correct: the panel shows `half_mm` changing live, the box sinks/rises with `center_mm[2]`, tint goes red when fully below layer 0. Press Delete: gone. Ctrl+Z twice: back with its last size.
340. **Brushes.** Press R, radius 12, strength 2000, paint three strokes; press S, smooth the same spot. Correct: the shading brightens under the strokes and the x-section profile shows a bump; smoothing rounds it. Over-corrected: a bump that clips to white (saturated at 65535) — the status line must say `clamped at 65535` for that stroke.
341. **Resize.** Map panel → Resize 64×64 resample, then 96×96 crop/pad. Correct: the shapes stay at their world positions (mm), only the terrain edge moves. Wrong: structures drift relative to the terrain.
342. **Zones, objective, bounds, Check.** Press 5, drag a rectangle; set team 3. Press 6, click four vertices, Enter; double-click an edge (a vertex is inserted), drag that vertex, press Delete with it grabbed (removed). Press F, click. Press O, drag the bounds so one spawn-zone anchor is outside; press Check. Correct: one finding `spawn_zone N anchor outside play_bounds`. Move the bounds back; Check is clean. Space+drag pans; middle-drag pans; the wheel zooms about the cursor.
343. **Colours and the round trip.** Layer 1 → set `fill_color` via the picker + alpha 0.5; set the bounds colour. Save. `python3 maps/tools/map_pack.py check ~/Downloads/testbed.unbmap` → ok. `unpack -o $TMPDIR/testbed_source`; `diff` its manifest against `maps/testbed_source/testbed.json`: only the intended additions (the box removed in 339 absent; the zones, objective, colours, `editor.json` present; no default-valued keys such as `yaw_deg: 0` or `thickness_mm: 300`). Copy over `maps/testbed_source/` (revert with git after) and `bazel build //maps:testbed_fpsmap`: succeeds. `./play` on `testbed`: the fill colour shows on the slab, the new spawn zone is selectable in the spawn screen. A grammar mismatch here is an editor bug, not a fixture bug.
344. **Regions.** Press 1, click; set `extent layer_offset`, `z_min 0`, `z_max 3000`, `sign solid`; in the y-section drag its top. Correct: `z_max` follows. Press 3, four clicks, Enter; set `base_layer 1`. Save + bake: succeeds (a concave polygon may render oddly — known, ISSUES "Polygon region clipping").
345. **Windows box.** Steps 337–339 in Edge from `file://` — nothing to build.

## BH. Per-weapon crosshairs in a crosshair file (PLAN-hud-crosshair-file, merged 2026-09-12 `a527e72`; viewer: default pixel-identical, cascade and offset confirmed; the browser panel is unexecuted)

Setup: `bazel build //...`; `./play` and `./play --configure`.

365. **Bad line.** Add `type=panel group=default anchor=center offset=0,0 size=4,4`, save. Correct: status lists `line N: crosshair lines must be type line, circle or text`, the game log prints the same, the rest keeps drawing.
366. **Gating and empty default.** Follow another player (or the 2D backend): the crosshair follows the `aim_hud` rule (own body only). Delete every `default` row, save: with mortar equipped nothing draws; no crash.

## BI. The flag (PLAN-flag, merged 2026-09-13 `ba2ba9a`; viewer: stand, home flag, held pose in first/third person and on the light suit confirmed after two critic rounds; the tunnelled bases and the 2D backend are unphotographed)

378. **Capture and standoff.** `game_mode = ctf`, `score_limit = 2`. Carry team 1's flag to team 2's stand while team 2's flag is home. Correct: the flag returns to team 1's stand the moment you touch your stand, the match HUD's team-2 score reads 1, the second capture ends the match (intermission). Then have team 2's flag taken away (a second client) and repeat: touching your stand does nothing until your flag is back — then it captures immediately without re-touching. Wrong: a score with your own flag away; a score in tdm (step 369 config).

## BL. Map editor v2 and map zones (PLAN-map-editor-v2, merged 2026-09-13 `fd373f4`; nothing in-game changed on checked-in maps; the editor is unexecuted in a browser)

Setup as §BF (pack `maps/testbed_source`, open `index.html` in Firefox and Chromium).

398. **Toolbar.** Open/Save/New/Undo/Redo/Check and the status line sit in a strip above the whole grid; the 2×2 grid below is unchanged. Wrong: the strip pushes the plan view off-screen.
399. **Typing.** Select a box; click into `half x`, select all, type `3500`, Enter: the box widens and the field shows 3500; move the mouse over the plan while the field has focus and keep typing — the field keeps focus and its text. Map panel: set `mirror` to `e`, tick `flip_x`, set `rotate_quarter_turns` 1, skybox `equirect` to `skybox/x.png`; Save → unpack → the manifest has those keys.
400. **Drafts.** Press 6, click three points: a yellow polyline follows the mouse; Enter closes it into a team-0 spawn zone. Press 5, drag: a dashed rectangle follows. Press 2, click once: a dashed segment follows to the second click. Esc mid-polygon cancels; Ctrl+Z mid-polygon removes the last point.
401. **Sections.** Place the observer; in the x-section click a structure's rect: it is outlined yellow with edge handles and the panel shows it; drag its interior right: `center x` grows; drag its left edge: `half x` changes and the right edge stays; drag a circle zone's edge: `radius_mm` changes; click empty space: deselected.
402. **Nudges.** Select a box: Right ×3 → `center x` +3 cells; Shift+Up ×2 → `half y` +1 cell; Ctrl+Up → `center z` +1 cell; Ctrl+Shift+Down → `half z` −½ cell; Alt+Right → +1/10 cell; each is one Ctrl+Z step; a wall region with Shift+Right shows `cannot resize this shape with keys`.
403. **Zones.** Press 7, drag a rectangle over the north shore: a dashed zone named `zone 1`, owner 0; set `name = north`, `owner = 2` (blue dashed); set `shape = circle` (it becomes a circle), back to polygon. Select spawn zone 0, set `zone = 0: north` and `team = 0`: its fill turns blue and a dotted line joins it to the zone; set `team = 1`: the fill turns team 1's colour, the line stays. Check: clean. Set owner 5: Check reports `zone 0: owner must be in [0, 4]`. Set a second zone's name to `north`: `zone 1: duplicate name "north"`.
404. **Round trip.** Save; `map_pack.py check` ok; unpack, `diff`: `zones` and `zone` present, `team` absent/0 on the linked spawn zone; copy over `maps/testbed_source/` (revert after), `bazel build //maps:testbed_fpsmap` succeeds; `./play --map testbed`, F2: the linked zone draws at full strength for team 2, dimmed for team 1, and a pick inside it is accepted for team 2 and refused for team 1.

## BM. Slice wars and `slice_valley` (PLAN-slice-wars, merged 2026-09-13 `475eccc`; viewer: the map screen, the valley and the levelled plateau confirmed; the live dimming, the front readout, the protector and the stand on the plateau need a real match)

Setup: `bazel build //... && bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`. Host: `configs/default.server.cfg` `game_mode = slice_wars`, `map_path = maps/slice_valley.fpsmap`, `bots = 0`, `intermission_s = 5`; `./play --host`; second client `./play --connect <ip>`. Both join through the funnel (F1/F2 or Auto).

405. **Map.** Press M on either client. Correct: a 120 m × 300 m north–south valley, floor rising to 20 m at the east and west rims, a hill in the NW and one in the SE corner with a flag pennant on each; ten spawn circles, only the two in the middle band drawn at full strength (west = team 1, east = team 2), the other eight dimmed for both clients. Wrong: all ten bright; a hill under the wrong flag.
406. **First round.** Warmup ends when both have spawned; the HUD panel shows `front: slice 3/5` and the scores. Both bodies are in the middle band, team 1 west, team 2 east. Wrong: a body in another band.
407. **The front moves.** Team 1 kills team 2. Correct: the banner "round won/lost", scores 1:0, both players lose their bodies immediately, and within a second both are back — in the band south of the previous one (`front: slice 4/5`), team 1 still west, team 2 east; the picker (if opened) accepts only that band's circle. Over-corrected: the winner keeps standing where he was; the loser alone respawns.
408. **Draw.** Set `time_limit_s = 20` on the host and let a round time out. Correct: "draw" banner, front unchanged, both respawn in the same band.
409. **Last slice defence.** Push the front to `5/5` (team 2's end). Correct: a protector turret stands about 3 m from the SE flag stand on the valley side, coloured/behaving for team 2 (it shoots team 1's discs/grenades down, never team 2's); a kill by team 2 moves the front back to 4/5 and the turret is gone next round; a kill by team 1 restarts 5/5 with a fresh turret.
410. **Capture.** As team 1 at front 5/5, grab team 2's flag on the SE hill (grenade arm), carry it 80 m west into the team-1 circle. Correct: the moment you are inside the circle the "match won" banner shows, the ladder rotates (the loser goes to the back, the winner stays), warmup restarts with `front: slice 3/5` and the flag is home. Wrong: touching your own far stand or the circle edge from outside counts; nothing happens inside the circle.
411. **Drop and return.** Carry the flag, get killed: it drops; the defender touching it returns it; the round otherwise continues.
412. **Refusal.** `map_path = maps/testbed.fpsmap` with `game_mode = slice_wars`, `./play --host`: exits with `slice_wars needs a slice-wars map: ...`.
413. **Other modes untouched.** `game_mode = duel` on `slice_valley`: every spawn circle is bright for its own team, no turret, no front label.

## BN. Grapple physics (PLAN-grapple-physics, merged 2026-09-13 `461f37d`; viewer: cord persistence, endpoints, the pull to contact, the cut and the first-person width confirmed; the swing, the hard stop under jet and the 2D slice view need a human)

Setup: `bazel build //...`; `loadout_N_arm_item = grapple`. Known before you start: the cast lands ~10° below the crosshair (ISSUES "Grapple leftovers" (a)) — aim high.

Settings: `./play --serve` or local; loadout arm = Grapple (`loadout_N_arm_item = grapple`), light suit, map `testbed`, third person for the swing.

430. **Swing.** Stand 20 m from a tall structure, aim at it, tap F, then ski/jet past it sideways at speed. Correct: the pink cord stays attached, the body swings round the structure on a steady circle and keeps its speed; releasing with a second F tap sends you off on the tangent. Wrong: the cord vanishes after 1 s, you are dragged straight in, or the circle shrinks visibly every tick. Over-corrected: a rubber-ball bounce back and forth along the cord.
431. **Pull a heavy, be pulled by a heavy.** Two clients: light hooks a heavy standing still. Correct: the light is reeled toward the heavy; the heavy barely moves (about 1/7 of the light's travel). Swap roles: the heavy hooks the light → the light comes flying. Wrong: both move equally.
432. **Flag.** On a CTF map, throw the flag away, hook it from 10 m. Correct: the flag scoots toward you along the ground and can be hooked mid-air; it is never grabbed by the pull (you need the normal arm). Home flag: a cast at the stand goes through and shows the miss line.
433. **Cut and cooldown.** Hooked: tap F → cord gone, arm row's reload sweep runs 1.5 s; hold F for 2 s after a cut and release → a new cast. Wrong: the cut costs a pip; the tap re-casts.
434. **Death.** Hook a bot, kill it → the cord disappears the next tick. Die while hooked → after respawn no cord.
435. **2D slice view.** The cord draws to the hooked agent's centre and follows it.

## BP. CTF HUD (PLAN-ctf-hud, merged 2026-09-15 `77cd644`; viewer: score bar, compass ticks and arrows, team borders, keycaps, announce feed, dropped state and CAPTURE/RETURN markers confirmed by the art critic over three rounds; the scoreboard columns, the browser HUD editor and the spectator gating are unphotographed)

449. **Keycaps** (bottom right): Up/Down alone on the left, Left/Forward/Back/Right in the middle, Jet/Attach on the right with visible gaps; every label whole (no "R..."); with only a `bind_up_jump_jet` composite bound both Up and Jet show that key. The ATT cap is empty with the default config (ISSUES (e)).
450. **Spectate** (no body): score bar and announcements still show; compass hidden while free-flying, shown while following a player (turning with that player).
451. **HUD editor in the browser** (`./play --configure`): the three new elements appear as labelled boxes, can be moved, `team_border` toggles; a saved layout round-trips.
452. **Contrast.** On `dangerous_crossing_t2` against the white sky the score digits, clock and carrier name stay readable (1 px dark halo). Wrong: grey-on-grey.

## BQ. `./run_map_editor` (PLAN-map-editor-launcher, merged 2026-09-15 `caccab3`; the server is unit-tested and was smoke-run with curl; the browser side has never been executed)

Setup: `bazel build //src/unbound/world:map_compile` once (so the first bake is quick), then `./run_map_editor`. Firefox and Chromium. Report a step's failure with the browser console output.

453. **Launch.** The terminal prints `map editor at http://127.0.0.1:8765/ (maps: …/maps)` and the default browser opens the editor. Correct: the toolbar reads Open · [dropdown "open a map…"] · Bake · Save · New · Undo · Redo · Check · status. Wrong: no browser (open the printed URL by hand and report what `xdg-open` did), or the select/Bake missing while the address bar says `http://`.
454. **Dropdown.** 17 names, alphabetical, `arx_novena_ta` first, `tutorial` last, no `classic_import`. Choose `testbed`: the plan view shows the testbed (three layers, north shore at the top) and the status ends with `(maps/testbed_source)`. Choose `katabatic_ta`: the view switches within ~2 s.
455. **Save in place.** On `testbed` press B, place a box near (0,0), Save. Correct: status `saved maps/testbed_source (N files) — Bake to rebuild`; `git status` shows only `maps/testbed_source/testbed.json` modified (the new box in `git diff`), PNGs byte-identical, `gen_testbed.py` untouched; nothing in `~/Downloads`. Wrong: a download, or a diff in a PNG you did not paint.
456. **Bake and play.** Press Bake. Correct: status `baking //maps:testbed_fpsmap_gen…`, Bake greyed, then within a minute `bake ok: … — restart ./play to load it`. `./play` on `testbed`: the box is there. `git checkout maps/testbed_source`, Bake again: the box is gone in a fresh `./play`.
457. **Bake failure.** New → name `scratch` in the map panel, Save (status names `maps/scratch_source`, the dropdown lists `scratch`), Bake. Correct: `bake failed (exit N): …no such target…`, the full Bazel text in the browser console. Delete `maps/scratch_source` afterwards.
458. **Bad name.** New → empty name → Save: status `save failed: map name must match [a-z0-9_]+ …`, no request in the network tab.
459. **file:// unchanged.** Open `maps/tools/editor/index.html` directly: no select, no Bake, Save downloads as in §BF; the network tab shows zero requests.
460. **Two bakes and exit.** Press Bake twice quickly: the second says `bake already running`. Ctrl-C the terminal: the server exits cleanly.

## BR. Grapple rope: bends and misses (PLAN-grapple-rope, merged 2026-09-15 `e6f7c27`; viewer: the sky fly-off with fade, the ground retract and the straight attach confirmed; the wrap, the pull from the bend and the third-bend cut are pinned by replay tests only and need a human)

Settings: `./play` on `dangerous_crossing_t2`, loadout arm = Grapple (`loadout_N_arm_item = grapple`), light suit, third person.

436. **Sky miss.** Fire F into the sky. Correct: the pink cord detaches from you and flies away along your aim, fading out within about a second. Wrong: a static line for 1 s (old behaviour), or a cord that stays full-bright and pops out.
437. **Ground miss.** Fire at open ground. Correct: a short cord runs out to the ground and the hook end comes straight back to your hand within half a second; you do not move. Wrong: the cord stays, or you get pulled.
438. **Wrap and unwrap.** Hook a base wall, jet sideways so a pillar or box gets between you and the anchor. Correct: the cord folds at the pillar's edge and you are pulled toward that edge (you swing around it); move back into line and the fold vanishes. Wrong: cord through the pillar, or a fold that never releases. Over-corrected: a fold appearing on a clear line, or the fold jittering on and off every tick.
439. **Third fold cuts.** Weave past three separate structures while hooked. Correct: at the third fold the cord drops exactly as if you pressed F (same 1.5 s cooldown). Wrong: a third fold that holds, or a cut without cooldown.

## BS. Scoreboard SCORE column and the event log (PLAN-scoreboard-event-log, merged 2026-09-15 `5345754`; viewer: the event log with player-coloured names at 1080p and 720p and the announce feed confirmed; the Tab board, kill lines from real play and the connect/disconnect lines need a human)

Settings: `./play --host` plus a second machine `--connect`, tdm with 2 bots; then ctf on `dangerous_crossing_t2`.

440. **tdm columns.** Tab: columns K D DMG TAKEN TOP SCORE, no CAP/RET. A kill adds 100 plus damage/100 (250 damage → +2). Wrong: CAP/RET shown; SCORE not right-most; the score changing on the client before the host's stats cadence.
441. **ctf columns.** Switch to ctf: CAP and RET appear left of SCORE; a capture adds 1000, a return 100, a kill 10.
442. **Kill and grab lines.** Right side, below the announce band: "You killed bot_medium with disc" with the names in the players' own colours even on a green/red line; a grab shows "… grabbed the enemy flag with 143 km/h"; a self-kill or fall reads "k.o.'d out". Wrong: names in the tone colour; a kill line without a weapon; the log covering the minimap or the speed column (ISSUES "Event-log leftovers" (a)); the log overprinting the announce feed at 1280 wide.
443. **Connect, team, disconnect.** The joiner connecting shows "<name> connected" on the host; picking a team shows "<name> joined blue"; closing the client shows "<name> disconnected" within a few seconds. Both ends see the same lines.

## BY. Scene trajectories (PLAN-scene-trajectories, merged 2026-09-16 `949a4dd`; orchestrator: three scenes byte-identical vs main, the two-agent trace and `--verify-determinism` run; the whole scene set was not re-shot)

461. `bazel build //tools/scene_viewer`, then `for s in tools/scene_viewer/scenes/*.sh; do bash "$s" /tmp/unbound_sv/all/$(basename "$s" .sh); done` on this commit and on `f615ffe` (before the merge): every PNG byte-identical (`cmp`). Wrong: any differing PNG in a single-agent scene.
462. `bash tools/scene_viewer/scenes/trace_a_two_agents.sh`: the first invocation prints `event damage 0 1 …` lines, the second exits 0.

## CS. Fired grenades kinetic (PLAN-night1-launcher-kinetic, merged 2026-09-20 `ca30532`; tables, push cap and the thrown-only flag-drop gate unit and stepWorld tested; nothing visible changed, never felt in play)

Settings: local for 543, `./play --host` CTF with a second client for 544.

543. **Thumper and launcher feel.** Rate of fire doubled, damage per round halved; a hit pushes clearly but never launches a light further than a disc does. Wrong: push weaker than before. Over-corrected: mid-air juggling locks a player.

## DD. UPnP port mapping (PLAN-win3-upnp-port-mapping, merged 2026-09-21 `b5c82be`; address classes, the message per status, the disabled no-op and the no-gateway path tested; run live on the developer's LAN: refused with 403 before the Fritz!Box allowed 192.168.178.7 to share ports, mapped and released by the manual test after (developer, 2026-09-21, who also connected to himself over the public address); the host's own line, the router entry going away on a window close, renewal, double NAT and every Windows arm have not been seen; the Windows rows are PLAN-win6)

Settings: Linux box on the home LAN; the router lets 192.168.178.7 open ports itself since 2026-09-21 (Fritz!Box: Internet, Permit Access, Port Sharing, the device, "Permit independent port sharing").

578. **Off and refused.** `upnp = 0` in the server config: no UPnP line at all, no router entry. With the router permission taken away again: one line that says to forward udp/<port> by hand, with `403` in it.

## DG. Rejoin, scoreboard names, remote blast colour (PLAN-prenet-identity-and-blast, merged 2026-09-21 `101b51a`; the fold rules including quit-rejoin-quit-rejoin, names and presence, both codecs, the row order and layout, the payload from the sim to `RemoteExplosionFeed`, and a loopback smoke of the stale takeover with its `k_player_left` tested; nothing here has a picture, the viewer cannot show a scoreboard or a joined client)

Settings: two machines, or two instances with DIFFERENT player configs (`UNBOUND_CONFIG_DIR=/tmp/ub2 ./play --connect ...`); two instances sharing one config share a uid, which is the two-live-claimants case, not a rejoin.

585. **Rejoin keeps the row.** `./play --host` on `cave` with bots; the client joins, scores a kill, quits with the window's close button and rejoins within 3 s. Correct: one row with the kill on both screens, and one "left" line in the feed for the old connection (at once when it had been silent for a second, else at its 5 s timeout). Wrong: a zero row, or two rows. Repeat waiting 10 s before rejoining, then quit and rejoin a second time: still one row with everything.
586. **Departed rows.** While the client is away for more than 5 s: its row shows its real name in grey, under the present players of its team and above the team total, and the total still counts it. Wrong: "agent N", the row vanishes, or it sorts among present rows. Judge the grey (120) on the board's panel: readable but clearly absent; over-corrected would be unreadable.
587. **Late joiner.** A third client joining during 586 sees the same grey named row. Bots read `bot_<suit>` for every viewer, also bots that died before the viewer joined.
588. **Blast colour on the joined client.** Fire the grenade launcher and the thumper at a wall (orange blast), throw a shock grenade (cyan) and an explosive grenade (red), fire the mortar (unchanged green-family blast); the host's screen shows identical colours. Wrong: every grenade-kind blast red on the client. Note the colour of the host's thrown grenade BODY as the client sees it (ISSUES "Prenet-identity-and-blast leftovers" (c)).
589. **Same config twice.** Two instances with the SAME config join one host: both play, both keep their own row while connected, neither is kicked; when one leaves, its numbers fold into the other's row.


## DH. Tutorial course from map zones, name dialog, popups (PLAN-tutorial-course-zones, merged 2026-09-22 `b1a105a`; zone kind and span through compiler, `.fpsmap` and export, the band rule, `resolveCourseMap` on the baked map, every target phase inside and outside its zone, blocker groups, popups and grants, the config set loader, the shell's dialog and popup rules, the input gate, the 2D radius floor and the boss's in-front shotgun volley tested; nothing here has a picture, the scene viewer has no 2D view, no tutorial director and no dialog mode)

Settings: move personal files out of `configs/` (keep `default.*.cfg`), then `./play --tutorial`. Run once at 1280×720 windowed and once at 1920×1080.

593. **SHIELDS.** The pistol is in hand at the fire task; the 3 plain blocks at entrance 1 fall to it. The first hit on the shielded block at entrance 2 opens SHIELDS: you cannot move, and Enter or a click within the first second does nothing. "Got it" closes it and the disc launcher is in hand. The text says 3 s regen. Wrong: popup dismissable at once, or no disc launcher.
595. **Boss shotgun in 2D.** In the arena, stand in front of the boss for three of its cycles. You see the six-pellet volley as dots or short streaks after its disc and grenade shots. Wrong: no pellets. Over-corrected: pellets drawn as bars wider than the disc. (Closes the old shotgun reports.)
597. **Map maker check.** In `./run_map_editor` open `tutorial`: a zone shows a kind select (capture/course) and z-span fields; a spawn zone has a span too. Move the `building` zone 10 m right and its linked spawn zone with it, save and bake, then play: the task ticks at the new place with no code change. Wrong: the editor errors, the span is lost after save and reload, or the task stays at the old place.

## DL. Scoreboard presence (PLAN-scoreboard-reconnect-presence, merged 2026-09-23 `dd520a0`; restart matrix of timing x identity order x old body in roam and tdm, duel promotion, tdm team switch, roam spectate, slice-wars round reset and the listen-host ego tested in process over `LoopbackLink`; never run over real UDP)

Settings: `./play --host` and `./play --connect 127.0.0.1` with a named config (two terminals or two machines), Tab on both screens.

607. **What mode was it?** Tell the orchestrator which mode the 2026-09-22 grey row happened in and whether the player had switched team or spectated. If it was plain roam/tdm with neither, the old cause may not be this one (ISSUES "Scoreboard-presence leftovers" (a)).
608. **Restart rejoin.** Roam. The client gets a kill, closes its window and within ~3 s runs the same `./play --connect` and spawns. Correct: one row for that player, normal colour, with the kill. Repeat waiting more than 5 s: the row is grey while gone, then one normal row with the kill. Wrong: grey while playing, or two rows.
609. **Host's own row and team switch.** Tdm. Before this fix the host's own row could be grey from the start. Correct: the host row is normal; the client switches team, respawns: its row stays normal. Wrong: any grey row for a playing player.
610. **Duel.** Duel mode, the client joins and is promoted to duelist. Correct: both rows normal on both screens; after a round ends and the next starts, still normal. Also watch whether a match stalls in intermission after one duelist quits mid-match (ISSUES (b)).

## DM. Physical damage (PLAN-physical-damage, merged 2026-09-23 `f6901d0`; formulas, every surface class per suit, crash pairs, tunnelling, friendly fire, spawn hold, the "rammed" line and a server ram-kill smoke tested; never felt in play; the "rammed" kill line has no picture, the scene viewer's feed is scripted)

Settings: `./play`, local game, map `testbed` unless stated, HUD speed readout on. Reference numbers are in the plan's Design table (git history of `docs/plans/PLAN-physical-damage.md`); they are guides, not pass/fail lines.

617. **Teammate crash.** Tdm, same team, friendly fire off: crash hard into a teammate. Correct: both bounce, neither loses armor. Wrong: armor loss, or passing through each other.

## DN. Blast push from the weapon table (PLAN-weapon-common-cleanup, merged 2026-09-26 `0363c91`; push and payload per exploding round and per mine payload tested through `stepWorld`; no feel change intended)

Settings: `./play`, local game, map `testbed`, heavy suit, a bot standing still 5 m away.

618. **Arm grenade push order.** Loadout arm set to an impulse grenade, then an explosive one, then a shock one; throw each so it lands just short of the bot. Correct: impulse throws the bot visibly furthest, shock least, same as before. Wrong: all three push the same, or the order changed. Over-corrected: the impulse grenade launches the bot far beyond what it did before.
619. **Mine push order.** Same three payloads as hover mines, set off under the bot with a chaingun round. Correct: the same order as 618. Wrong: a mine that does not explode or pushes like another payload.

## DO. Projectile weapon identity (PLAN-projectile-weapon-identity, merged 2026-09-26 `4667a24`; helpers, wire checks, arm weapon at spawn, flag release and a sticky-shock smoke tested; no picture: the scene viewer builds its world directly and cannot show the host-session snapshot path)

Settings: `./play --host` with a second client joined, map `testbed`, heavy suit.

620. **Nothing changed in flight.** Cycle the arm through every grenade (impact, bouncy, sticky × explosive, impulse, shock), a hover mine, a ground mine, the protector; fire the shotgun, thumper, grenade launcher, impaler and ex-tip impaler. Correct: everything looks and behaves as before on both screens. Wrong: a grenade changing colour or behavior mid-flight, a thrown mine dropping like a grenade instead of gliding and settling, different loadout-screen options, or the joined client seeing a different projectile than the shooter.
621. **Flag release restores the arm.** With a mine loadout, grab the enemy flag and throw it. Correct: the HUD arm row shows the mine again and the pouch refills toward the mine count. Wrong: a grenade or an empty arm.
622. **Host explosion colour.** On the host's own screen, watch a disc, a grenade of each payload and a mine explode. Correct: each blast keeps its weapon's colour through the fade, as the joined client already saw it. Previously they could fade in white on the host (source weapon lost in snapshots). Wrong: white blasts on the host only.

## DP. Impact behaviors everywhere (PLAN-weapon-behavior-everywhere, merged 2026-09-26 `1552ca3`; contact rule, attach and carry, loose rounds, crossing hits, wire bounds and the reconstructor tested; stills of a riding ex-tip bolt, a floor-stuck bolt and a sticky on the ego under `/tmp/unbound_sv/wbe/` and `wbe_critic/`; nothing of the joined client photographed)

Settings: `./play --host`, a second client joins with `--connect 127.0.0.1`; practice map; bots on.

623. Medium suit, medium ex-tip impaler: shoot a wall → the bolt stays about half a second, then a small blast at the wall. Shoot a walking bot → hit marker, the bolt rides on the bot, the blast follows it half a second later. Wrong: blast at the original hit point after the bot walked away, or an immediate blast.
624. Same on the joined client's screen, shooting the host's body: the bolt rides on the target there too. Wrong: the bolt flies on through the target and a blast appears somewhere else.
625. Arm: sticky explosive grenade. Throw at a bot → it rides on the bot and explodes after about 2 s. Kill the bot while the grenade rides on it → the grenade drops and explodes on the ground at the 2 s mark. Wrong: the grenade stays in mid-air, teleports, or never explodes.
626. Heavy suit, mortar: the shell bounces around for about 2 s before any contact sets it off (was 0.5 s). Over-corrected: it never explodes on contact.
627. Thumper fired straight up at high angle into open sky: it explodes in the air after about 5 s. Wrong: it vanishes without a blast.
628. Plain impaler at a wall: the bolt vanishes on contact (as before). Stuck bolts drawn with a wrong orientation (ex-tip) are the known polish item, not a defect.
629. A sticky grenade already stuck on a wall: walking into it no longer sets it off; it explodes on its timer.
630. Kill a bot carrying three or more ex-tip bolts (medium ex-tip impaler, hold fire). Correct: the loose bolts drop off the body and each explodes on its own timer, in the air or on the floor. Wrong: bolts hanging in mid-air, or one launched into the sky.

## DQ. Flag as projectile (PLAN-flag-as-projectile, merged 2026-09-26 `e1e1de1`; flag round contact rule, landing, wall slide, unearth, forced drops, grapple drag, protectors and mines tested through stepWorld; stills of throw, landing and wall slide under `/tmp/unbound_sv/fap/`; joined client not photographed)



631. Grab the enemy flag, throw it standing at 45°: it lands about half as far as before (roughly 8 m, was about 16 m) and plants upright. Throw it at a base wall from 5 m: it hits, drops along the wall and plants at the foot. Wrong: it passes through the wall, sticks to the wall in mid-air, or keeps bouncing.
632. Carry the flag and jet, once as light and once as heavy: the carrier feels noticeably heavier than before (nearly twice the load) on both suits.
633. Throw the flag and hit it in flight with a disc: it is thrown far (tens of metres). Chaingun it in flight: it drifts along the stream. Wrong: nothing happens, or the flag disappears.
634. Let a flag plant, then fire a disc at the ground right next to it: it pops out and flies. A disc 6 m away does nothing. A direct shot at the planted pole does nothing.
635. Kill a carrier with a shock grenade and with a kinetic grenade: the flag drops in place / flies off a few metres as before.
636. On the joined client: the thrown flag flies, bounces off walls and plants in the same places as on the host.
637. Grapple a dropped enemy-held flag and drag it along the ground while a defender runs onto it. Correct: the flag jerks along (moves every other tick) and the defender returns it on touch. Wrong: the defender cannot return it while the rope is taut, or it hangs in the air.
638. Throw the flag onto your own team's mine and an enemy protector. Correct: the mine does not explode, the protector neither takes damage nor shoots at the flying flag. Wrong: a mine detonates, or the protector fires at the flag.
Correct overall: the flag behaves like a heavy, dead-bouncing object in the world. Over-corrected: it behaves like a grenade (bounces off floors, explodes, damages players).

## DR. Grapple and protector numbers moved (PLAN-arm-item-extensions, merged 2026-09-26 `fdace24`; values bit-identical, no feel change intended; relations tested)

639. `./play`, practice map. Grapple (any suit): hook a wall 20 m away, swing, release; hook a dropped flag; miss into the sky and watch the cord fly off. Heavy suit with protector: place it, let a bot fire discs at you nearby. Correct: range, pull, turn rate, the turret's shots and every refill time feel exactly as before. Wrong: anything different.

## DS. Suit table, no CRTP (PLAN-suit-common-table, merged 2026-09-26 `b39900b`; kernel output verified identical to the CRTP kernel by the coder (uncommitted replay hash over 8554 signatures, three suits); table, free functions, wire boundaries tested; no behaviour change intended)


No behaviour should change. Run `./play`, local game, testbed map.

640. Spawn as each of light, medium and heavy in turn (loadout screen, N).
   - Correct: the HUD armor and energy bars start full at the same size as on `main`. The loadout screen shows "Light", "Medium" and "Heavy" with the same stats (mass, armor, energy, thrusters, weapon slots). The heavy can still equip mortar and large weapons; the light cannot.
   - Wrong: any stat that differs from a `main` build, or a heavy restricted to two weapon positions.
641. For each suit, jet straight up from standstill for one second, then double-tap to dash.
   - Correct: the light rises fastest. The heavy dash is the long lunge with the ~3.2 s regen pause.
   - Wrong: all three suits feel identical, which would mean the kernel is reading one suit for everyone.
642. Host with one bot per suit (`\bot spawn` or the default fill) and open the minimap.
   - Correct: dot and bar glyphs per suit as before, with bot names `bot_light` / `bot_medium` / `bot_heavy`.
643. `./play --configure`, loadout tab.
   - Correct: the suit dropdown lists light / medium / heavy. Switching the suit filters the weapon positions as before.


## DT. Client-authored actions (PLAN-client-actions, merged 2026-09-26 `845d09c`; equivalence, late apply, codecs, server late path, client replay and a lossy-link smoke tested in process; never run between two machines)


Run from the repo root after the phase lands. Every step in both the 2D and the 3D backend unless it says otherwise, at 1080p and 720p (`graphics` domain, windowed).

Phase 1:
645. `./play`, local, each suit in turn: switch weapons with the number keys and the cycle keys. Correct: the swap animation plays as before (old weapon lowers, new one rises, same duration). Wrong: no animation, or the weapon pops. Over-corrected: animation replays on every snapshot.
646. Double-tap jet to dash, each suit. Correct: the brighter dash flame shows for the same short time as before. Wrong: never shows, or stays on.
647. `./play --host` on one machine, `./play --connect <ip>` on another, joiner picks a heavy loadout with a disc launcher in slot 1. The host sees the joiner's held weapon correctly within a moment of the spawn; the joiner sees the host's. Wrong: remote players hold the melee blade or nothing until the next life.

Phase 2 (host + joiner as in 3; also `./play` local, which runs the 60 ms simulated-ping client path):
648. Joiner with a disc launcher: stand on a slope, fire discs at a wall mark while the host shoots discs at the joiner's feet (splash pushes the joiner). Correct: every disc leaves from exactly where the joiner saw it leave, on the host's screen too (the host sees the same impact marks); no disc visibly jumps after leaving the barrel. Wrong: discs start from a slightly different place on the host, or a disc vanishes.
649. Joiner: die, respawn, immediately press a different slot key. Correct: the selection sticks. Wrong: the weapon flips back to the spawn default or to the old slot.
650. Joiner on Wi-Fi (or with the host under load): spam jump + dash on uneven ground for 30 s. Correct: no dash or jump the joiner saw is undone; at most an occasional tiny position nudge. Wrong: a visible dash "rubber-bands" back.
651. Chaingun (automatic): hold fire for 5 s while strafing. Correct: the host sees the same stream of rounds, same count, no gaps. Wrong: gaps or doubled rounds.

Phase 3:
652. Host + joiner, 2 minutes of mixed combat. Remote projectiles, explosions and their sounds on the joiner behave exactly as before. Wrong: missing remote rounds or explosions, or sounds that play twice.

653. Tutorial: accept a weapon grant, then switch weapons at once. Correct: the selection sticks. Wrong: it snaps back.
654. Host changes the map with `/map <other map>` while the joiner fires. Correct: no stray rounds or explosions from the old map appear on the new one, and remote events keep arriving. Wrong: phantom rounds, or no remote events after the change. (Known hole: `/map` to the same map, ISSUES "Client-actions leftovers" (a).)

## DU. HUD findings (PLAN-hud-findings, merged 2026-09-26 `5fd677c`; pictures `/tmp/unbound_sv/hud*/`; bar values moved to the caption row (D3); the rail shot in flight and the spectator strip were never photographed)

Settings: `./play`, 1080p and 720p, both backends unless stated.

655. CTF on `rolling_hills` with bots: take, return and capture flags. Correct: "the flag was taken by X" with "flag" in the flag team's colour, green or red line tone as before. The score bar says "has the flag" with the tinted word.
656. Grapple arm: pips pink like the rope. Protector and grenade arms unchanged.
657. Fire rail and mortar side by side: two clearly different greens (rail minty). Check both 3D and the browser watch view.
658. Minimap in 3D first person: a faint wedge between the FOV lines, lines bright at the ego and fading outward, still far stronger than the wedge.
659. Each suit: energy bar markers (light 3, medium 2, heavy 1). Dash exactly as energy passes a marker: it works at the marker, not before.
660. TDM/CTF as a player: no dark box under the score. As a spectator: the queue strip still shows there.
661. Kill a bot with the pistol: the kill feed reads "Pistol" (landed on main, confirm only).
662. Every HUD bar: the value now sits right-aligned on the caption row (vertical speed bar: inside, above km/h). Correct: readable at a glance, never covering the energy markers. Wrong: numbers overlapping the bar name on a narrow custom bar, or the speed number drifting away from km/h.

## DV. Dash gravity loss (PLAN-dash-gravity-loss, merged 2026-09-26 `1f388b8`; dashImpulse classes, straight-up, 45 deg and late upward dashes tested through stepWorld; no picture)

663. Each suit, hovering in the air, double-tap up. Correct: a small hop up; light the most, heavy barely. Wrong: the heavy still rockets tens of metres. Over-corrected: no suit gains any height.
664. Each suit, horizontal dash: unchanged (641 still holds).
665. Tutorial "Dash over the wall" with the light suit: can you still clear it with an up-forward dash? If not, report it; the wall height is a map-editor change (ISSUES "Dash-energy leftovers" (c)).

## DW. Projectile pair contacts (PLAN-projectile-pair-contacts, merged 2026-09-26 `69913b5`; every pair class, tick-start overlaps, fast head-on pairs, the protector stream and disc-on-flag tested through stepWorld; no picture)

666. Local CTF on `rolling_hills`, a protector placed near you. Fire the ball launcher over the protector. Correct: every ball keeps flying and falls in an arc, nudged by the bullets. Wrong: a ball hangs in the air.
667. Fire a mortar and hit it with an ex-tip impaler bolt. Correct: the bolt explodes on the shell, and the shell flies on (pushed) and explodes by its own fuse or contact. Wrong: the shell stops mid-air.
668. Throw the flag and hit it in flight with a disc. Correct: the disc explodes on the flag. Wrong: the disc bounces off.
669. Throw two grenades into each other inside their bounce window. Correct: they bounce apart. Wrong: they pass through each other or stick together.

## DX. Flag hit volume and mass (PLAN-flag-hit-volume-and-mass, merged 2026-09-26 `07181d0`; hit volume, scaled pushes, obstacle rebound, flag pairs tested through stepWorld; no picture)

670. Local CTF on `rolling_hills`, flag dropped in the field (kill a carrier bot). Fire one disc at the ground a metre beside it. Correct: the flag hops a few metres and plants again. Wrong (still too strong): it sails tens of metres. Over-corrected: a disc landing right beside it does not move it at all.
671. Mortar next to a dropped flag: a bigger hop, still well under the old catapult.
672. Throw the flag standing: noticeably further than now (roughly √2 faster), about the pre-refactor distance.
673. Shoot a disc straight at the flag's cloth, standing and while it flies. Correct: it explodes on the cloth. Also the pole: hittable, but only with care.
674. Chaingun a flying flag: it drifts slightly, no big shove.
675. Carry the flag in each suit: the carry drag is lighter than today (half the added mass).
676. Throw a grenade and fire the ball launcher at a planted flag's cloth. Correct: both bounce off and fly away. Wrong: a round hangs beside the flag.

## DY. Loadout weapon cards (PLAN-loadout-weapon-cards, merged 2026-09-26 `f23b625`; card model, lines vs weaponStats for every offered weapon, preview and deltas tested; static cards photographed in `/tmp/unbound_sv/loadout*/`; hover, preview and deltas never photographed: the scene viewer gives menus no input)

677. N, heavy loadout with four weapons plus a railgun arm: the right column lists Melee, 1-4 and Arm cards; at 720p it scrolls. Magazine and reload are separate lines.
678. Open position 2's list and hover a larger disc: the card title turns amber with " (preview)", dps shows "+x" in green and reload "+y" in red. Hover the current weapon: no deltas. Hover "none": that card disappears while hovered.
679. Hover a closed combo: its card gets a full-width highlight and scrolls into view if it was below the fold. Wrong: a highlight on a card you cannot see.
680. Colour-blind check: can you tell a better delta from a worse one without the red/green? (The sign alone carries it.)

## DZ. Server view policy (PLAN-server-view-policy, merged 2026-09-26 `4563c69`; flag codec, host stamping, clamped ⇒ allowed, view predicates tested; the client view path is untested by plan)

681. In `configs/default.server.cfg` set `server_clamp = no_slice`, then `./play --host`; join from a second client started in 2D. Correct: after joining, the client is in third person on the 3D backend, X does nothing, Z flips first/third. Wrong: the slice view appears, or X still cycles side views. Over-corrected: Z is blocked too, or the client is stuck in first person.
682. The same with `server_clamp = none`: X still reaches the slice view. With `y0`: the forced slice as before, Z blocked.
683. Leave the no-slice server and play locally: X works again. Wrong: X stays inert after leaving (the latch did not clear).

## EA. Projectile map edge (PLAN-projectile-map-edge, merged 2026-09-27 `58069d1`; edge crossing, stamp, expiry, fade curve, rolling/resting/slope crossings, crossing-tick agent hit and codec tested; 3D fade photographed in `/tmp/unbound_sv/mapedge*/` (mortar from the player's eye: `mapedge3/B_mortar_first`); never photographed: the 2D slice view and the railgun past the edge)

684. Local, `rolling_hills`, walk to a map edge. Fire a disc, a mortar, the chaingun and a grenade over the edge. Correct: each flies on through the boundary wall, fades within about a second, and never explodes. Wrong: a flash or blast at the edge. Over-corrected: the round vanishes at the wall instead of fading.
685. Fire a disc at the ground right at the edge: it still explodes on the ground inside the map.
686. Throw the flag at the edge: it stays in.
687. 2D slice view, same test along the slice: rounds leave and fade (head and trail).
688. Roll a bouncy grenade along the ground toward the edge (and down a slope that crosses it): it leaves and fades. Wrong: it sits at the edge and explodes at its fuse.
689. Stand about 10 m from an edge, have a bot or a second client stand right at the edge, and hit it with the chaingun firing outward: the hits land. Wrong: rounds pass through a player standing at the edge.
690. Railgun at 10 m from an edge, fired level and then slightly down over it: the beam leaves through the wall and runs on. Wrong: it seems to enter the ground at the edge, or a bright line hangs in the void under the terrain.

## EB. Client session fixes (PLAN-client-session-fixes, merged 2026-09-27 `f0f87f1`; spawnRequestFor, the real runClientThread-to-GameHost path with a grapple and a sticky-shock arm, and wantsRelativeMouse tested; Escape handling and cursor capture live in the SDL/ImGui loop and are playtest-only)

691. Two machines (or `--host` plus `--connect 127.0.0.1`). The joiner picks a loadout with a sticky shock grenade, then one with the grapple, then the protector (medium or heavy). Correct: each spawn has that arm (arm row, throw). Wrong: bouncy explosive every time.
692. Host changes the map from chat (`/map <name>`). The joiner lands on the spawn screen with a visible cursor that can pick a spawn; after spawning in third person the mouse looks around again. Repeat locally. Wrong: no cursor on the spawn screen, or a dead mouse after spawning.
693. Press N, open a weapon combo, press Esc: only the list closes. Esc again: the screen closes and no settings menu opens. Esc once more: the settings menu opens. Wrong: Esc does nothing with the list open (the plan's ImGui assumption; fixed in round 1).
694. Press N, click into the loadout name field, press Esc: only the field is left, the screen stays. Then hold Esc down: the screen closes and the settings menu does NOT open from the key repeat.

## EC. Tracer visibility (PLAN-tracer-visibility, merged 2026-09-27 `e9f1157`; RoundLedger, ended-round merge, round epoch, pixel floor and boss volley tested; 3 px floor and first-person pellets photographed in `/tmp/unbound_sv/tracer/b3_*`, `b4_*`; never photographed: rounds that end between frames (the scene viewer fills no ledger), chaingun at 50 m+, the 2D slice view)

695. Tutorial boss phase: stand right behind the boss (within 3 m). Correct: every shotgun volley draws its pellets as short streaks from the barrel to you. Wrong: you take damage with nothing drawn.
696. Stand in front: the boss fires mortar, disc and grenade only (no shotgun).
697. 3D, `rolling_hills`: chaingun at a target 50 m away. Correct: a thin but clearly visible line all the way. Wrong: the trail vanishes after ~20 m. Over-corrected: fat ropes that hide the target. Also look at it over a grey structure (the art critic found the olive tracer nearly invisible there).
698. Same in the 2D slice view: bullet trails are as wide as in 3D at comparable zoom and do not flicker between 1 and 2 pixels.
699. 720p and 1080p both.
700. Respawn (local) while bots are firing, and change map with `/map`: no old trails reappear or hang in the air after the respawn. Wrong: streaks from before the respawn, or new streaks starting from an old muzzle.
701. Joiner (`--host` plus `--connect 127.0.0.1`): the host fires the chaingun past the joiner at a target. On the joiner's screen the streak ends at the target. Wrong: it runs on past the target. Expected gap (filed): a remote shot that lands within about one round trip, e.g. the host's point-blank shotgun, is still not drawn on the joiner.

## ED. Modelling firing positions and switch gate (PLAN-modelling-firing-positions, merged 2026-09-28 `792bf57`; firing points, box alignment, switch gate incl. late and same-tick switches, throw clearance and a fire smoke tested through stepWorld; photographed in `/tmp/unbound_sv/modelling-firing-positions/`; never photographed: the crosshair-hit check (scene viewer aims at the feet), the not-ready pip, network, the 2D slice view. Known and accepted until PLAN-suit-body-model: capsule and first-person clipping, see ISSUES "Modelling-firing-positions leftovers" (a))

702. **Hand weapons, every suit.** `./play`, local game on `testbed`. Loadout screen (N): Light, then Medium, then Heavy, each with the default loadout. Equip the small weapon, first person. Correct: the weapon sits lower right, close to screen centre; the muzzle is visible; tracers start at the muzzle; a target 5–10 m away under the crosshair is hit where the crosshair is. Wrong: tracers start off-screen or visibly beside the box; the heavy's box is far ahead. Over-corrected: the box covers the crosshair. Known: chaingun bodies clip the camera (ISSUES (a)).
703. **Heavy in third person.** Same heavy, `V` to third person, fire the medium weapon. Correct: the held box is at arm's reach in front of the chest, not ~1 m out. Clipping into the capsule is expected and accepted.
704. **Large weapon over the shoulder.** Heavy, equip the large slot (mortar or chaingun L). Correct: first person, the muzzle is top-left just beside the head, and the shot leaves there; third person, the box rests on the left shoulder next to the head and reaches back over it. Wrong: the shot leaves from far left or behind the camera.
705. **Arm railgun and grapple.** Loadout with arm item railgun, then grapple. Correct: the beam or cast leaves just right of the head, slightly above eye level; the utility arm reaches the launcher (arm clipping into the capsule accepted). Wrong: the beam starts far out to the right, as before.
706. **Switch gate.** Any suit; tap weapon keys quickly and fire immediately after each switch. Correct: the new weapon fires as soon as its box has arrived, about 0.15 s; the HUD pip of the new weapon briefly shows not-ready. Wrong: a shot leaves mid-swing from the idle position, or switching feels sluggish (well above 0.2 s). Over-corrected: every switch costs a noticeable pause before firing. Also: melee (E) and grenades (G) right after a switch are not delayed.
707. **Idle weapons.** Third person, all suits. Correct: sidearm upright at the right hip, melee at the left hip, small/medium in the back stack above the back jet, heavy's large weapon tilted behind the left shoulder. Wrong: anything clipping the back jet flame badly (compare `stack_a_back_clearance_jet.sh`). Known: hip items sit in the shoulder-jet columns (ISSUES (b)).
708. **Network.** `./play --host` on one machine, `./play --connect IP` on the other. Each player fires every weapon class. Correct: the other player's tracers start at that player's muzzle as seen; no shots refused as implausible.
709. **2D slice view.** Toggle the slice view; fire hand and shoulder weapons. Correct: shots start at the suit's silhouette, with no visible jump on the first frame.

## EE. Suit body model (PLAN-suit-body-model, merged 2026-09-28 `98bdca8`; body data, derived attachments, bodyPartPoses, tokens, config and a stepWorld smoke tested; photographed in `/tmp/unbound_sv/suit-body-model/`; never photographed: the 2D slice view, performance, engagement range on a real map. Known: flames through own limbs, held gun above the hands, grey enemy visors, see ISSUES "Suit-body-model leftovers")

710. **Default look.** `./play`, local, `testbed`, `view_mode = third`. Spawn as Light, Medium, Heavy in turn; orbit with the mouse. Correct: a head with a coloured visor facing forward, neck, chest and abdomen blocks, a backpack ridge, two-segment arms in a ready pose with forearms forward, two-segment legs on block feet; the three suits read clearly different in bulk; thrusters at the backpack bottom, behind the shoulders and (medium/heavy) on the shins; the utility arm starts at the top of the backpack. Wrong: parts floating apart, left and right swapped, the visor facing backward, feet below the ground, the body turning with pitch.
711. **Low-fidelity toggle.** Settings (Esc) → graphics → `suit_model` = capsule, then back to body, without restarting. Correct: switches on the next frame; capsule mode looks like before, except that thrusters and back weapons are partly hidden inside the capsule (accepted). Wrong: needs a restart; the capsule or the body is missing in one mode.
712. **Effects.** Take damage (shield flash), overcharge with a dash, respawn (spawn shell), ski. Correct: these still draw as capsule shells or glows around the body in both modes.
713. **Weapons and arm on the body.** Cycle all slots; throw a grenade; equip the railgun and the grapple. Correct: idle weapons at the hips, in the back stack behind the backpack, and stowed behind the left shoulder; the held weapon floats in front of (known: above) the ready-pose hands; the arm's throw still reaches over the shoulder. Wrong: a back-stack weapon buried in the backpack, or side weapons inside the thighs.
714. **2D slice view.** `render_mode = 2d`, or toggle the slice view in 3D. Walk both directions along the slice. Correct: the far-side arm and leg draw darker and behind the torso, the near side in front; flipping direction swaps them. Also look at body boxes seen edge-on (thin slivers are accepted by the plan).
715. **Performance.** Local game with 8 bots, third person. Correct: frame rate within a few percent of `suit_model = capsule`. Report both numbers.


## EF. Weapon muzzle alignment (PLAN-weapon-muzzle-alignment, merged 2026-09-28 `b5a2f53`; aim model, muzzle table, alternation, launch bases, wire v49 and a stepWorld smoke tested; clearance tested on every legal suit/weapon pair at pitch 0…+45°; photographed in `/tmp/unbound_sv/weapon-muzzle-alignment/r1/`; never photographed: a remote peer, the side-view peer, the carried flag and remote thrusters following the aim frame, the third-person frame turn toward a near point, the 2D slice view)

Settings for all steps: `./play --host`, default config, 1920×1080 and 1280×720 windows. Loadouts in the loadout screen (N); weapons 1–4; Z toggles first/third person, X the side view.

716. **Chaingun L alternation, first person, heavy.** Fire at a wall ~3 m away, then at a distant hill. Correct: tracers alternate between the upper-left and upper-right barrel ring and land on the crosshair centre at both ranges. Wrong: all from one side, from between the clusters, or impacts off-centre. Over-corrected: the whole gun twitches sideways every shot (the box must not move between shots).
717. **Shotgun, first person, each suit.** Fire 4 times at a wall 5 m away. Correct: successive blasts come from the left and the right barrel alternately; the centre pellet hits the crosshair. The pattern's slight up-right bias is known (ISSUES "Held-weapon audit" (7)).
718. **No clipping at level and up, third person (Z), each suit.** Weapons the suit may carry among pistol, shotgun, chaingun S/M/L, grenade launcher M, impaler S/M, disc launcher M, mortar, arm railgun, grapple. Look level, then up to ~45°; orbit the camera or use a second client to see the front and the side. Correct: no weapon enters the chest, arms, shoulder or helmet. Accepted: clipping when looking down. Over-corrected: guns hover visibly far in front of the hands (chaingun M sits 130 mm, chaingun L 110 mm further forward than before; the art critic read them as shouldered, not floating).
719. **Near target, third person.** Crosshair on a wall 2 m away, then on the sky. Correct: the gun turns a few degrees toward the wall point and rounds hit the crosshair. Developer judgement: is the turn distracting when the crosshair sweeps across a near edge? If yes, open a follow-up; no smoothing in this plan.
720. **Side view (X) with a second client** (`./play --connect 127.0.0.1` on the same machine). The host circles the cursor around the suit, also while carrying a flag. On the host: the gun follows the cursor, rounds leave the drawn muzzle through the cursor. On the second client: the host's gun, body, thrusters and carried flag point the same way (before this plan the gun stayed level). Wrong: thrusters on the body's front, the flag pole away from the hand.
721. **First person, heavy, chaingun L.** Correct per the plan: barrels no longer surround the eye. Known (ISSUES "Weapon-muzzle-alignment leftovers" (a)): the gun now covers ~45% of the view at 1080p and reaches ~40 px from the crosshair. Judge: acceptable until a first-person placement plan, or urgent?

## EG. Server commands (PLAN-server-commands, merged 2026-09-28 `cf7e1cc`; parser, player resolution, codecs, GameHost kick/force/addBot/reset, funnel rules and a GameHost smoke tested; not tested: the session-thread executor and the client's same-map Welcome rule, so steps 723, 724, 728 are their only check)

Setup for 722–727: `bazel build //...`. Host `./play --host` with `game_mode = roam`, `bots = 2`; a second instance `./play --connect <ip>` (same machine: 127.0.0.1). Chat with Y.

722. `/mode` lists the current mode and all nine. `/mode td` answers "changing mode to tdm": both screens return to CHOOSE YOUR TEAM, the HUD reads tdm, the scoreboard is zeroed, the two bots stand on the field. Then `/mode tdm` again (same mode): both screens return to the team step again. Wrong: a player keeps a body, a spawn picker that ignores clicks, or the joiner freezes. Over-corrected: the joiner is disconnected.
723. Both pick teams and play; kill once. `/restart`: both are back on the spawn picker with teams kept and scores at zero; the joiner spawns without reconnecting (no re-Hello loop in the joiner's `[net]` console lines).
724. `/bot spawn 2 3 h`: three heavies on team 2. `/restart`, then `/map <other map>`: the heavies are still there each time. Then `/mode roam`, `/mode tdm`: the heavies are back on team 2 (orchestrator decision: the roster keeps the requested team).
725. `/team 1 <part of the joiner's name>`: the joiner's body vanishes, its screen shows the loadout step with team 1 and the line "you were moved to team 1". `/spec <joiner>`: spectator cameras, F6/F7 cycle. F2 rejoins team 2.
726. `/kick bot_heavy` three times removes the three heavies, newest first. `/kick <joiner>`: the joiner's game ends with "kicked by the server" on its console, the host's feed shows it left. `/kick <host name>` answers "cannot kick the host".
727. Dedicated server (`./play --serve`): repeat 722 and 726 from a joiner.
728. Local play (`./play`, `bots = 3`): `/kick bot_light`, `/bot spawn 0 2`, `/restart`. The bots match the roster after each respawn (K). Also type `/bot spawn 0 16` twice quickly: at most 32 bots, the second answer names the limit.

## EH. Trajectory tube and marker laser (PLAN-trajectory-preview, merged 2026-09-28 `c70d6c4`; prediction, inferred controls, laser cast, hold/toggle, overlays and cache, config, scene flags and a scene-runner smoke tested; photographed in `/tmp/unbound_sv/trajectory-preview/r1/`; never photographed: hold/toggle, chat typing, a crossing target at 30–100 m, the 2D backend (draws neither by design))

Setup for 729–734: `bazel build //...`, `./play` (local) with `render_mode = 3d`, `bots = 3`, `game_mode = roam`, `map_path = maps/rolling_hills_1600x1600.fpsmap`; 1280×720 and 1920×1080.

729. Hold C standing still: a faint sphere at your middle. Ski down a slope holding C: the tube runs ahead along the valley; keep keys unchanged for 2 s and you travel inside it. Wrong: the tube starts at your feet or head, or lags a tick behind your body. Over-corrected: an opaque tube that hides the terrain.
730. Jet up holding C: the tube curves up. Release jet: it bends down within one frame.
731. Hold V: a thin continuous beam in your effect colour from your left side to the crosshair's point, first person (Z) and third person, each suit (loadouts 1–3), both window sizes. Wrong: the beam from the right hand, dashed or broken at distance, wider than the crosshair lines, or not reaching the crosshair. Known: in third person a target straight ahead hides the beam behind your own body (ISSUES "Trajectory-preview leftovers" (a)).
732. Put the beam on a bot 30–100 m away while it crosses your view: its path tube appears and reads as where it is going; move off it and the tube vanishes the same frame. Judge whether your colour on the target's body (tube start) is acceptable.
733. Settings menu: `trajectory_preview_toggle = true` and `marker_laser_toggle = true`: C and V now toggle (one press on, next press off).
734. Open chat (Y) and type "c v": no tube or beam flickers.
735. Scene viewer, the wall-debugging case the draft names: `bazel run //tools/scene_viewer -- --out $TMPDIR/predict --map $PWD/bazel-bin/maps/rolling_hills_1600x1600.fpsmap --camera side --agent suit=heavy,x=4000,y=0 --predict 1 --do 1:ski:2000@0,1:move:f:2000@0 --at 0,500,1000`; compare the tube in `0.png` with the agent's position in `1000.png`; repeat with `--camera top` and `--camera front`.

## EI. Held weapon poses (PLAN-held-weapon-poses, merged 2026-09-28 `89b8fdd`; carrier classes, sidearm mount, shoulder pivot, clearance, reach, two-bone IK, hand holds, posed body and melee blade tested, plus a stepWorld smoke; photographed in `/tmp/unbound_sv/held-weapon-poses/r1/`; never photographed: a remote agent's posed arms on a second client, the 2D view)

Settings for all steps: `./play --host`, `graphics suit_model = body`, flat or testbed map; third person with Z, side view with X.

736. Light, default loadout, `1` (pistol). Correct: right arm nearly straight forward, pistol in the right hand ahead of and below the right eye; left arm in the ready pose. Look fully up and down: arm and pistol swing about the shoulder, the pistol never enters the body. Wrong: pistol away from the hand, elbow bent backward or up. Over-corrected: arm locked dead straight with the hand past the grip.
737. Same, `2` (disc launcher S), first person. Correct: forearms and hands under the launcher, right hand under its rear, left hand under its left edge further forward; nothing shows through the gun's top face. Known: two-handed chainguns and impalers show no hands in first person (grips below the frame, ISSUES "Held-weapon-poses leftovers" (b)).
738. Heavy, default loadout, `4` (mortar), side view. Correct: mortar on the left shoulder, left arm stretched along the aim at every pitch, right arm ready.
739. Heavy loadout `melee, shotgun, chaingun_s, chaingun_m, disc_launcher_m` (loadout screen), `4`. Correct: the disc launcher M sits on the left shoulder like a large weapon and its discs leave from there. Wrong: held in the hands. Also `3` (chaingun M): known, the heavy's left hand stays in the ready pose (ISSUES (a)); judge whether that is acceptable.
740. Medium, any gun, melee (E) in third person. Correct: the left hand carries the sword through the arc and the blade tip reaches as far as before. Wrong: the blade starting at the chest centre with no hand on it.
741. Any suit, chaingun M or impaler M, look fully down. Accepted: the gun's rear dips into the chest at steep downward aims, less deep than before. Report which suit/weapon still clips at −20°.
742. Medium or heavy, impaler M, third person front and side. Judge the gap between the hands and the impaler's spine (ISSUES (c)).

## EJ. Carrier arms (partly superseded 2026-09-29 by §EO: the utility arm, rests and pair behaviour changed; steps 743, 744, 746, 747, 749 now read against §EO) (PLAN-weapon-carrier-arms, merged 2026-09-28 `b26d6ba`; carrier geometry, rests, reach, hand-over, fold, torso clearance, forearm rests, utility-arm derivation, idle railgun cap and a stepWorld smoke tested; photographed in `/tmp/unbound_sv/weapon-carrier-arms/r2/`; never photographed: a remote agent's carrier arms on a second client, a running stride, a flag carry)

Settings for all steps: `./play --host`, `graphics suit_model = body`, third person (Z), side view (X).

743. Heavy, default loadout, stand still, back view. Correct: chaingun S upright behind the pack on the right, disc launcher M upright on the left, their top faces turned toward each other, each held by a thin arm pair at its bottom and muzzle end; the mortar lying back over the left shoulder on a short thick arm; the utility arm on the pack's top right; the shotgun strapped on the right forearm, the sword on the left forearm pointing back. Wrong: weapons floating with nothing touching them, boxes inside each other. Judge the back's readability (ISSUES "Weapon-carrier-arms leftovers" (a)).
744. Same, press 2 (chaingun S) and watch the switch. Correct: the small pair carries the gun to the hands, lets go once the hands hold it, and folds against the pack while you fire. Known: the gun passes through the torso during the blend (the path around the torso is a follow-up) and the folded pair fans backward (ISSUES (b), (d)).
745. Press 4 (mortar). Correct: the short arm keeps the mortar on the left shoulder; the left human arm points along the aim.
746. Light, default loadout: throw a grenade (F, hold and release). Correct: the utility arm is about as long as the suit's own arm and the grenade leaves beside the head, lower than before (18 cm light, 40 cm medium, 60 cm heavy).
747. Heavy: carry the flag. Correct: the flag is held by the utility arm on the right of the pack without clipping the large arm or the mortar.
748. Any suit steadying a two-handed gun, front view and first person: judge the strapped sword across the chest and at the lower left of the screen (ISSUES (c)).
749. Light with the arm railgun (loadout screen, arm item weapon): run and jet. Correct: the idle railgun stays at or below head height and does not pass through the right leg (ISSUES (h)).

## EK. Folding weapons (PLAN-folding-weapons, merged 2026-09-28 `fbc98e0`; part tables, fold math, folded and grip envelopes, open fraction, rests, spine grip, blade extension and a stepWorld reload smoke tested; photographed in `/tmp/unbound_sv/folding-weapons/`; never photographed: the 2D view, a remote agent)

Settings for all steps: `./play --host`, `graphics suit_model = body`, third person (Z).

750. Medium with impaler S and impaler M. Back view at rest: both impalers lie as thin rods along their spines, no limbs across. Press the impaler S slot: its limbs open while it comes to the hands, and the impaler M folds on its way back to the rest. Wrong: limbs sticking out at rest, or popping open in one frame.
751. Hold fire with the impaler S until the magazine is empty, side view. Correct: the limbs fold in at the start of the reload, stay folded, and open again just before it ends. The right hand sits on the thin spine. Heavy with impaler L: the hands float about 25 cm below the spine (known, ISSUES "Held-weapon-poses leftovers" (c)).
752. Light, draw the sword and swing. Correct: a short stub on the left forearm before the swing, the blade at full length early in the swing. Known: the cyan trail reaches full range while the blade is still short, and first person shows nothing until the full blade appears. The stub's look is accepted for now (developer 2026-09-28).
753. 2D (X twice), impaler S in hand, fire out the magazine. Correct: nothing changes compared with before; the 2D view shows the limbs as small stubs, open or folded (limb length was never shown in 2D). Wrong: a flickering or jumping limb stub during the reload.

## EL. Third-person ports, ski dish, crosshairs (PLAN-ego-view-polish, merged 2026-09-28 `5422e54`; view cycle, camera placement and centre ray per suit and port, config round trip, ski_axis on the step and the wire, dish pose, profile and terrain lift, crosshair groups tested; photographed in `/tmp/unbound_sv/ego-view-polish/` (+ `r1/`, `r2/`); never photographed: the settings menu, a spectator, a structure face or slab, the 2D view, a joined client)

Settings for all steps: `./play`, map `raindance_t2`, third person (Z).

754. Default port 1: the body sits in the lower middle of the screen. Aim at a hill ahead: the crosshair is above the head, not on the visor. Wrong: the visor under the crosshair, or the camera inside terrain. Look up 45°: the body leaves the frame (known, ISSUES "Ego-view-polish leftovers" (c)). Judge whether that is wanted.
755. Z → port 2: the body right of centre, the camera over its left shoulder. Z → port 3: mirrored. Z → first person. Heavy suit: the shoulder ports still leave the centre clear; judge the body under the HUD corner panels.
756. Settings → graphics: set `third_2_enabled` off. Z now skips port 2. Bind `bind_view_third_2` (settings → input): it still enters port 2. Edit `third_1_distance_m`: it applies on the next frame.
757. Spectate (`/spec`) and follow a bot: Z cycles the same views. Press Escape to the menu and back (spectate reset), then F6 follow: the view mode and the camera agree (the wheel dollies in third person, it zooms FOV only in first person).
758. Ski down a slope without a direction key: a round translucent dish under the feet, on the slope. Hold forward + ski: an ellipse, long along the travel line. Ride a pipe wall with ski: the dish lies on the wall. Stand on a slab above terrain and ski: the dish lies level. Over-corrected: a dish so opaque it hides the feet, one that stays after ski is released, or one floating visibly above the ground. Since `3854e1d`: ski down bumpy terrain, and the dish must not blink on landings or short hops; release ski, and the dish must be gone within about 0.15 s. Watch a remote skier too (2D and 3D).
759. 2D (X twice) while skiing: a shallow cup under the feet, wider when you ski along the slice.
760. Cycle weapons, first person: disc (horizontal box), shuriken (box + dot), impaler (vertical box + centre line), impaler EX (vertical box), grenade launcher / thumper (ladder), mortar (longer, thicker ladder), railgun (ring + dot), chaingun (default cross). Two players (`--host` and `--connect`): the joiner sees the host's ski ellipse along its steer axis.

## EM. Grapple aim and marker turret (PLAN-arm-aim-aids, merged 2026-09-28 `f6414c0`; laser cast, grapple aim against the real release, marker rules, turn limits, placement, pouch and respawn trim, flag handling, wire v51, preview overlays, loadout data and a stepWorld smoke tested; photographed in `/tmp/unbound_sv/arm-aim-aids/` (+ `r1/`); never photographed: a hill between marker and target, the enemy client's view, a joined client)

761. Local, grapple loadout (`loadout_1_arm_item = grapple`), `rolling_hills_1600x1600`, first and third person, hold F. Correct: a faint pink tint on what lies beyond 40 m; aimed at a rock or structure within reach, a pink orb on it, and on release the hook grabs exactly there; aimed at the ground, a grey orb and the release retracts; aimed at the sky, no orb. Wrong: orb and grab point differ, or near objects tinted.
762. Loadout `arm_item = marker` on each suit: the HUD shows 1 (light) / 2 (medium, heavy) pips. Place one: a mast appears, the pip is crossed out and does not refill while the mast stands. Die and respawn: the pip stays crossed out while the mast stands (same for mines, run log O4).
763. `game_mode = tdm`, `bots = 3`, `bot_team = 2`, you on team 1. Place a marker overlooking open ground. Correct: the beam swings (not snaps) onto the closest bot in view and follows it; while the bot moves, a translucent team-colour path tube runs ahead of it, starting outside its body; move a hill between marker and bot, and the beam drops it and picks the next visible one; bots beyond 100 m are never marked; a bot fresh out of spawn hold in the beam is not marked until the hold ends. Judge the beam-end shimmer on a far target (ISSUES "Arm-aim-aids leftovers" (a)).
764. Two clients, opposite teams: the enemy sees your marker's beam on them but no tube; your teammate sees the tube.
765. Shoot the marker: it dies to a disc volley on the shield plus 100 hitpoints; its pip refills 20 s later. With the marker arm, grab, return and capture a flag.

## EN. CTF overtime (PLAN-ctf-overtime, merged 2026-09-28 `5ae87a1`; verdict rules, the GameServer state machine through real grabs, captures and carrier kills, config, wire, banner and score text tested; never photographed: the scene viewer cannot show an overtime state)

Settings: local, `configs/<you>.server.cfg`: `game_mode = ctf`, `time_limit_s = 60`, `ctf_overtime_min = 1`, `bots = 0`, map `dangerous_crossing_t2`. `./play`, join team 1.

766. Do nothing for 60 s. The score row goes `0:59` … `0:00`, then the "OVERTIME" banner appears and the row reads `overtime 0:59`, counting down; after it, intermission. Check that `overtime 0:59` fits the score box at 720p and 1080p. Wrong: intermission straight at 0:00, or the banner without the row change.
767. Restart. Grab the enemy flag and hold it when the clock hits 0:00 at 0:0. Sudden death starts (clock). Capture: intermission at once, score 1:0.
768. `ctf_overtime_min = -1`: at 0:0 the row reads `overtime` with no clock and stays until a capture.
769. Two clients (`--host` + `--connect`): score 1:0 for team 1, and the team-2 player carries team 1's flag when the clock ends. Both screens show "OVERTIME" and `overtime` (no clock); the joiner's row may lag the banner by up to 2 s. The capture leads to sudden death with a clock; a kill on the carrier instead ends the match.
770. `ctf_overtime_min = 0`: a tie at 0:00 goes straight to intermission. Over-corrected: overtime in tdm, or overtime while the leading team carries a flag.

## EO. Keyframed utility arm, hanging weapon arms, carrier pairs (PLAN-utility-arm-rig, merged 2026-09-29 `110137f`; keyframes and FK, chain solver, throw on the spawn tick via stepWorld, flag reach and pull-in, held placeable, hanging and firing grips, hand-over, pair clearance, rests and computed lengths tested; photographed in `/tmp/unbound_sv/utility-arm-rig/` (+ `r1/`); never photographed: the 2D slice view, a running stride, a remote agent). Scenes: `tools/scene_viewer/scenes/rig_*.sh` after `bazel build //tools/scene_viewer`.

771. `rig_a_idle_{light,medium,heavy}` (back and side): the arm rises from the pack top and hangs its long segment down-back; guns upright and central behind the pack; short 5-segment pairs at the pack's sides; the heavy's mortar hangs from a short two-segment arm. Wrong: any arm or gun through another gun or the body. Known: a small claw of the medium pair on the chaingun (O6); the heavy's right-shoulder cluster (taste).
772. `rig_b_throw_light` (side and first): pull-back up behind the right shoulder, then the swing to the release. At 660 ms the grenade and its trail sit at the forearm tip, then the arm follows through and returns. Wrong: the grenade appearing away from the tip; the arm through the head.
773. `rig_c_railgun_medium` (level, up, down): the railgun hangs down-back, swings up over the right shoulder, and the arm grips it along its underside. Known: at −45° the arm ends short of the rail (O5).
774. `rig_d_large_heavy`: the mortar hangs, then rises to firing with the arm on it.
775. `rig_e_handover_{light,medium}` (side and front, 470/480): the gun leaves its rest on the pair, reaches the right flank where the hand takes it, rises to firing while the pair folds. Known: the outgoing pistol crosses the incoming gun near the flank (ISSUES "Utility-arm-rig leftovers" (e)).
776. `rig_f_flag_reach` (reach, grab, first): the arm leans toward the flag; on the grab the flag lifts from its stand with no jump, is carried behind the head upright, and nothing of it shows in first person after the pull-in. Known: while reaching, the arm and pole cross the first-person view (O8).
777. `rig_g_place` (heavy protector, light mine; first and side): the arm lifts the item, held by its top-rear edge, into the top of the view; on release it is placed ahead. Known: the protector covers about 2/3 of the heavy's view (O7).
778. Live match on every suit: throw, place, grab and return flags, switch weapons; watch other players from third person for pops, and a grenade thrown under a low ceiling (ISSUES (g)).

## EQ. Grenade dps and side-arm draw (PLAN-grenade-dps-and-sidearm-swap, merged 2026-09-29 `9156158`; payload factor, target dps, grenade/disc ratio, slotSwitchDuration per carrier, the switch gate through step and slotSwitchProgress tested; no pictures: timing only)

All steps: `./play`, local, 3D.

787. **Side-arm draw.** Medium with a pistol: from the small gun press the pistol's key and fire at once. Correct: the pistol fires almost instantly (about 0.02 s) and the swap animation is just as quick. Back to the small gun: the usual short delay (0.15 s). Wrong: the pistol waits as long as before, or the animation lags the first shot.
788. **Grenade launcher L.** Heavy with a grenade launcher L, hold fire. Correct: about 2.5 shots per second (was 5); the knockback still moves targets usefully. Wrong: still 5 per second.
789. **Thumper.** About 1.25 shots per second (was 2.5).

## ER. Steady aim frame (PLAN-steady-aim-frame, merged 2026-09-29 `8096fea`; three fix rounds; steep-band blend, 89° cap, continuity sweeps, criterion-1 yaw sweep, heading-rolled near-vertical basis at every yaw, rigid aim-target shift and an uphill smoke tested; photographed in `/tmp/unbound_sv/steady-aim-frame/` (+ `r2/`); never photographed: a third-person target off the view ray, side view, motion)

All steps: `./play`, local, 3D, first person, then third person port 1, then side view.

790. **Straight down.** Look straight down and walk in circles, turning. Correct: arms and gun stay put relative to the view at every heading (the gun's roll no longer turns with the world yaw); the body does not turn around. Wrong: the gun or body swings, flips, or rolls as you turn. Known: the heavy's gun sits inside the chest at -78° to -89° (ISSUES (d)).
791. **Uphill.** Walk and ski uphill on a slope, looking slightly down, in third person watching a bot do the same. Correct: the bot's weapon sits still on its body. Your own first-person viewmodel may still shiver (not reached by this plan; run log O2): report whether it does.
792. **Third person, steep down.** Third person port 1, jet up high and look straight down. Correct: the gun points down in front of you, not backwards. Wrong: it turns to face behind.
793. **Side view, steep (known regression).** Side view, cursor steeply above or below you on the side behind the slice direction. Expected until the follow-up: the gun's heading swings out of the slice around 75°-85°. Report how bad it looks; the follow-up threads the side-view slice into the aim frame.
794. **Crosshair.** Fire at a wall at 10 m, level and 45° down: rounds hit the crosshair as before.

## ES. Grenade pouch persists (PLAN-grenade-pouch-persists, merged 2026-09-29 `e585cea`; carriedArmPouch input classes, the server record through ticks, death, resetAgent, removeAgent and resetWorld, the live-placed trim and a local respawn smoke tested; no pictures: state only)

All steps: `./play`, local, medium suit with grenades (4).

795. **Immediate respawn.** Throw all 4 grenades (F), press K, respawn at once. Correct: the arm row shows 0 ready and a refill in progress. Wrong: 4 ready.
796. **Waiting dead.** Throw all, press K, wait on the map screen about three refill times (30 s), respawn. Correct: about 3 ready.
797. **Item change.** While short, change the arm item in the loadout screen (N) to mines, respawn. Correct: the count carries over, clamped to the mine capacity.
798. **Restart.** `/restart`: everyone starts full.
799. **Rounds.** In duel or slice wars, spend grenades and lose (or win) a round. Correct: both players start the next round with a full pouch (`a7b60c4`).
799a. **Flag carrier.** CTF: throw your grenades, grab the enemy flag, press K while carrying, respawn at once. Correct: 0 ready and a refill running, not the pouch from before the grab.

## ET. HUD ring split (PLAN-hud-ring-split, merged 2026-09-29 `efef403`; ring layout, both vertex alphas, the outer edge along the arc, the arc's reach tested; photographed in `/tmp/unbound_sv/hud-ring-split/` (left, right, behind, front, overcharge only, hurt only, 720p and 1080p); never photographed: the 2D slice view)

800. **Two rings.** `./play`, local, 3D, bots on. Get overcharged (a shock grenade from a bot, or your own at close range), then take a hit. Correct: a steady glow in the overcharge colour just inside a circle around the crosshair, and a red flash just outside it, much stronger and reaching further out on the side the hit came from. Wrong: the two colours mix in one band, or the flash is not red while overcharged. Over-corrected: the red arc covers the crosshair region. Known: a hit from the front puts the red haze under the centre messages (ISSUES "Hud-ring-split leftovers" (a)); say whether the overcharge ring feels too heavy in the aim zone.

## EU. Flag blast push (PLAN-flag-blast-push, merged 2026-09-29 `1f0ac04`; nearest point incl. the tie rule, the push and both fallbacks, the radius boundary, the flag round in applyExplosionForce and a stepWorld smoke tested; no pictures: motion)

All steps: `./play`, local, CTF map, any suit with a disc launcher.

801. **Thrown flag, side hit.** Throw the flag (F while carrying) high, shoot a disc at its patch from the side. Correct: the flag is knocked sideways, away from you. Wrong: it drops straight down. Then shoot below a flying flag: it goes up.
~~802.~~ (superseded by 885-889, PLAN-numpad-loadouts-and-flag-unearth `fb511fc`) **Planted flag, floor blast (decision D13).** Shoot a disc at the floor right beside a planted flag's pole, then one under its patch. Current behaviour: the floor blast only nudges it sideways, the one under the patch pops it out. Say whether a floor splash should still pop a planted flag out.

## EW. Suit pack and arms (PLAN-suit-pack-and-arms, merged 2026-09-29 `68b7444`; pack taper and landmarks, nozzle rows/columns on every suit, arm roots and lengths, release offset and throw spawn clearance, head clearance of every throw phase, pair clearance against the drawn pack, grip ranges, the wedge mesh tested; photographed in `/tmp/unbound_sv/suit-pack/` (+ `extra/`))

All steps: `./play`, local, 3D, third person port 1 (Z), each suit in turn via the loadout screen (N), default loadout.

804. **Pack shape.** Orbit to the back. Correct: a flat pack clearly thinner than the torso, broader at the shoulders than at the waist, nozzles along its bottom edge (light 2, medium 4, heavy 4) and in both top corners (heavy: 2 stacked). Wrong: a thick crate, shoulder nozzles outside the shoulders, nozzles floating off the pack. Over-corrected: the pack wider than the chest. Known: nozzles still look like balls, the heavy's back is busy (ISSUES "Suit-pack-and-arms leftovers" (a)).
805. **Jetting.** Jet straight up, then sideways. Correct: every back nozzle flames; the shoulder nozzle toward the thrust goes out, the other flames. Wrong: flames from the old shoulder positions.
806. **Arms.** At rest: segments run into the joint balls without a notch; the utility arm is visibly shorter (its hanging segment ends around the lower back); carrier arms thinner; the heavy's two arm roots sit on top of the pack, clear of the shoulder nozzles.
807. **Throw.** Throw a grenade (hold F, release) looking level, then 45° down, on every suit. Correct: the grenade leaves the hand at the end of the swing, closer to the body than before, and the arm never passes through the head. Wrong: the grenade appears away from the hand or inside the head.
808. **Arm railgun.** Railgun in the arm slot, aim level then 45° down. Known: below 0° (medium/heavy) or -30° (light) the hand leaves the gun (stretch fallback, D15); say whether it looks broken.
809. **2D.** Side view (X): the pack draws as a thin box behind the torso; arms and nozzles show without gaps at the joints.

## EX. Weapon models (PLAN-weapon-models, merged 2026-09-29 `a803970`; round sizes, bore/grip/class rule, family contract, trigger box, fist grip point, rear block, held throwables and placeables, grip ranges tested; photographed in `/tmp/unbound_sv/weapon-models/` (+ `r1/`))

All steps: `./play`, local, 3D. Loadout screen (N) to switch loadouts.

810. **Class look.** Heavy with chaingun S, disc M, mortar, third person from the side. Correct: one class, one length; each gun clearly holds its round (watch a disc leave the flat disc launcher); the mortar is a fat tube. Wrong: a gun thinner than its round.
811. **Chainguns.** Medium chaingun M, then heavy chaingun L in first person. Correct: a tight barrel cluster joined to its rear block; chaingun L covers less of the view than before. Over-corrected: barrels thinner than the tracers.
812. **Grip.** Any suit with a pistol, then a small weapon, third person front and side at level aim. Correct: the fist sits right under the rear of the gun, nothing pink shows on or through the gun (also the shotgun in first person). Wrong: the fist floats below or rises into the gun.
813. **Held deployables.** Heavy with the protector, hold F; then the marker and ground mines. Correct: the placed model hangs from the hand at full size (developer's choice; it covers much of the view). Wrong: a grey cube or a floating model.
814. **Grenade in hand.** Hold F and release. Correct: the grenade is in the hand through windup and swing and flies from exactly there, no jump, no second grenade.
815. **Aim.** Fire every weapon at a wall at 10 m: rounds leave the drawn muzzle as before. Known: the heavy's large arm lets go of flat L launchers when aiming below level (ISSUES "Weapon-models leftovers" (a)).

## EY. Glow (PLAN-add-glow, merged 2026-09-29 `f4dd0a2`; glow levels, glowForAlpha, glowStrength, bloomMipChain, config key, --glow-percent and a glow smoke run tested; photographed in `/tmp/unbound_sv/add-glow/` (+ r1, r2) and `add-glow2/`; never photographed: the dash flash, far tracer trails)

All steps: `./play`, local, `render_mode = 3d`, bots on; 1280x720 and again 1920x1080; toggle `glow_percent` 0/100/200 in the config menu (live).

816. **Thrusters.** Third person, stand, jet up and sideways, then dash, for each suit. Correct: firing flames and outlets glow in your effect colour; the dash flame flashes brighter. Wrong: no halo at 100; halo offset or mirrored; HUD text glowing. Over-corrected: the jetting heavy's flames wash out the screen centre at 100.
817. **Projectiles.** Fire every weapon of a loadout at a wall ~30 m away, first and third person. Correct: heads and tracers glow along their path and fade with the trail; the railgun beam glows; explosions are a coloured burst with a small hot centre, the struck suit still readable. Wrong: the glow outlives the trail. Over-corrected: your own first-person beam or tracer covers the quadrant near the camera.
818. **Shield and overcharge.** Take a shield-blocked hit, then get overcharged and look at a bot in the same state. Correct: a light ring around the body; the suit keeps its colour inside (also on a blue suit). Wrong: a dark flash or a white suit.
819. **Glow off.** `glow_percent = 0`: every effect looks exactly as before the glow plan (no halo, no brightening). 200: bigger halos; say whether anything becomes unreadable.
820. **Performance.** Windows, 1920x1080: compare FPS at glow 0 and 100 in a busy fight; report both numbers.

## EZ. Weapon stows and equips (PLAN-weapon-stow-and-equip, merged 2026-09-29 `9aa7d6b`; swing keys, stows, hand-over reach, catch schedule, holder of the outgoing gun every frame, rail grip, tilt and pair-length minimality, draw clearance, flat fold tested; photographed in `/tmp/unbound_sv/stow/` (+ r2, r3), `stow2/`, `stow3/`)

All steps: `./play`, local, 3D, third person (Z), slow motion Keypad - to 10 % (a switch then takes 1.5 s).

821. **Stows.** Medium, default loadout, from behind. Correct: the small gun across the lower back, the medium gun across the upper back, both flat on the pack; nozzles under the pack and on its sides; empty pairs lie flat along the pack's edges; the utility arm hangs behind, leaning back. Wrong: a gun through a nozzle or an arm, rods sticking up beside the head.
822. **Small equip.** Select the small slot. Correct: the gun swings down past the right hip, forward beside the right flank, the right hand closes on it and brings it up. Wrong: the gun passes through the leg or appears in the hand.
823. **Medium equip.** Select the medium slot. Correct: down past the left hip, the left hand catches it beside the left flank and passes it across the chest to the right hand. Wrong: the right arm crosses the body to fetch it.
824. **Direct switch.** Switch small <-> medium back and forth. Correct: the outgoing gun is always in a hand or a carrier and goes back beside its own side while the incoming one comes up on the other; the two never meet. Known: swinging melee during a switch can leave the outgoing gun unheld (ISSUES "Weapon-stow-and-equip leftovers" (a)).
825. **Heavy weapon.** Heavy, large slot. Correct: the gun hangs muzzle up behind the pack held at its top; drawing it arcs up and to the left over the shoulder into the hands without cutting the head. Then fire at a wall at 10 m, level and 30° down (normal speed, Keypad *): rounds land at the crosshair. Known: below 0°/-15°/-30° (per weapon) the large arm's hand leaves the gun.
826. **Light.** Light suit: the small gun stows low; jetting shows flames from under the pack.

## FA. Reloads and flag reach (PLAN-reload-and-flag-reach, merged 2026-09-30 `d0a197c`; reloadMotion, the magazine schedule and fist offset, the shotgun break, the k_reload hand, the flag pull-in path, side blend and constant speed tested; photographed in `/tmp/unbound_sv/reload/`, `reload2/`, `reload3/`)

All steps: `./play`, local, 3D, third person (Z), slow motion Keypad - to 10 %.

827. **Pistol reload.** Medium, pistol, fire the magazine empty (12 shots). Correct: the left hand comes to the gun, a white magazine sticks out of the left fist, drops away, a new one comes up and the hand returns; the gun keeps pointing where you aim. Wrong: no magazine visible, the left arm snaps or crosses through the chest. Over-corrected: the magazine floats away from the hand.
828. **Shotgun break.** Shotgun, fire once. Correct: both barrels tilt down at the front about the rear, the left hand goes to the breech, the barrels close before the next shot is allowed. Wrong: barrels open after they may fire again, or only one barrel moves.
829. **Flag reach.** Walk toward a dropped flag. Correct: the utility arm starts reaching about 3 m out (2 m earlier than the grab) and is fully extended at the grab. Wrong: the reach starts at the grab.
830. **Flag swing.** Grab a flag lying to your left, then one to your right, then one straight behind you. Correct: the pole swings round the side nearer the flag to the carry grip behind the back, never through the body; straight behind it moves smoothly without flipping sides. Wrong: the pole passes through the torso or jumps from one side to the other.

## FB. Wrist laser (PLAN-wrist-laser, merged 2026-09-30 `097803d`; codecs, step, laserShown, the laser arm and switch blend, wristLaserBox on the forearm and its covariance, agent_beams, wristAnchoredBeam, anyLaserShown, the cache and a two-joiner net smoke tested; photographed in `/tmp/unbound_sv/wrist-laser/`, 3D only)

831. **Remote beam.** `./play --host` on one machine, `./play --connect <ip>` on another (or two local clients). Player A holds V and runs/jets. Correct, on B's screen: A's left arm points where A aims, a small box on A's left wrist, and a beam leaving that box, staying on it while A moves. Wrong: no beam on B, the beam starts at A's chest or runs ahead of the wrist.
832. **Heavy large weapon.** A as a heavy selects the large weapon without V. Correct on both screens: the beam is on from the left wrist while the large weapon is drawn; it goes off when A switches away.
833. **Gun hand.** A with a small or medium gun holds V. Correct: the right hand keeps the gun, the left arm leaves it and points; release V: the left hand returns to steady the gun. A reload or melee while V is held takes the left hand for its duration.
834. **Box everywhere.** Local play with bots: the box is on every suit's left wrist, in 3D and in the 2D side view (2D shows no beams, by design for now).

## FC. Replay recording (PLAN-replay-recording R1, merged 2026-09-30 `dee45bc`; codec, chain decoder, recorder cadence and keyframe groups, ring cut, summary, recording session, /record, the GameHost feed and a host-plus-joiner recording smoke tested; nothing photographed)

835. **Auto-record.** `./play --host` with server config `bots = 4`. Correct: "REC low" in red under the time-label position within a second; after 60 s, `replays/<date>-<map>-server-low.ubreplay` exists and grows. Wrong: no label, or no file.
836. **F9.** Press F9. Correct: "SAVED <name>" in amber for about 3 s, then no label; the file stops growing. F9 again: "REC low" and a new file with a later timestamp.
837. **/record.** In chat: `/record` → "recording (low)"; `/record stop` → "stopping the recording", then "saved <name>"; `/record start high` → "starting a high recording", then "recording to <name>" and "REC high"; `/record start` → "already recording (high)"; `/record fast` → the usage line.
838. **Size.** `bazel run //src/unbound/replay:replay_info -- $PWD/replays/<file>` for a low and a high file of about 60 s each with 4 bots plus you. Report `bytes_per_min` for both (estimate ≈ 2 and 5–6 MB/min at 8 players). Wrong: an error, `truncated: yes` on a cleanly stopped file, or `orphan_deltas` > 0.
839. **Client file.** Second instance with player config `client_record_replays = true`, `./play --connect <host>`, play 60 s, quit. Correct: a `-client-low` file; `replay_info` shows `world_key`/`world_delta`, `viewer`, and `message 16` after you hit someone.
840. **Ring.** Player config `replay_ring = true`; host, play at least 90 s, F10. Correct: "SAVED …-server-high-ring.ubreplay"; `replay_info` duration 60-65 s. With `replay_ring = false`, F10 prints "replay ring is off" and writes nothing.
841. **Crash.** `./play --serve` (auto-record on); join, play 30 s; Ctrl-C the server. Correct: `replay_info` reads the file, duration within 1 s of the recorded time (`truncated` either).
842. **Map roll.** `/map <another map>` while recording: a new file with the new map's stem starts; `/restart` keeps writing the same file.
843. **Label and local play.** Check the label at 1280×720 and 1920×1080, alone and with a TIME label from the time-scale keys: both readable, neither overlapping the score or announce line. In local play, `/record start` answers exactly one line, "local play does not record".

## FD. Replay playback (PLAN-replay-playback R2, merged 2026-09-30 `30e8841`; reader, interpolation, clock, retimeTone, applyViewMessage, playbackLabel, --replay parsing and a replay-thread smoke with sounds, loops, round epoch, prev_position and view rebuild tested; nothing photographed)

844. **Basic.** Record 2 minutes on `./play --host` with 4 bots (low). Then `./play --replay replays/<file>` (also with `render_mode = 2d`: it must open in 3D). Correct: your own first-person view replays with your recorded look; bots move smoothly; the label reads "REPLAY 0:00 / 2:0x  100 %" at the time-label position, readable at 1280×720 and 1920×1080.
845. **Speed.** Keypad − repeatedly to 5 %: motion stays smooth (no 20 Hz stepping); sounds lower and longer. Keep pressing: after 5 % comes −5 %, the scene runs backward with reversed sounds. Keypad / pauses: silence, frozen. Keypad * returns to 100 % playing.
846. **Jumps.** Right ×3, Shift+Left, Home, End: the position jumps as labelled; the event log and chat show the last 30 s of the new position; after Home the scoreboard shows only what the file had at its start.
847. **Cameras.** F6 (free fly), F7 (next agent), Z (view cycle): as for a live spectator. Following someone other than the viewer in first person uses their recorded look.
848. **Client file.** A client file (`client_record_replays = true` on a joiner): first person shows your predicted view including your own shots and the reconstructed remote rounds.
849. **High file.** At 5 % every tick shows exactly (compare a ski bounce with the low file).
850. **Errors.** `./play --replay missing.ubreplay` and a file whose map is missing: a clear message and exit code 1. Also: the config menu's "Open loadout screen" does nothing during a replay.

## FE. Spectator cameras (PLAN-spectator-cameras R3, merged 2026-09-30 `38b7f01`; FreeFly ramp and latch, FlyTo caps and closing speed, the SpectatorCamera mode machine incl. awaiting, nextInTeam, pickAgentAlongRay, topViewPose corners, followCameraPose and the mouse rule tested; nothing photographed)

851. **Cursor.** Join a server with bots as spectator (F8). Correct: the cursor is visible; holding RMB looks around, release gives the cursor back.
852. **Free fly.** F6: WASD at a calm 15 m/s, Shift 60 m/s; starts and stops smoothly (within half a second even after Shift). The wheel changes the base speed. F5 as a player feels the same. Also: F5 off and on again with W held: the start is as smooth as the first time (known: may be abrupt, ISSUES "Spectator-cameras leftovers" (a)).
853. **Team keys.** Keypad 1 / 2 / 4 / 5 step through each team's players instantly. Shift+Keypad 1 glides there and never whips around faster than you can follow; gliding onto a jetpacking player reaches them and hands over without a cut. On Windows with NumLock on, check Shift+Keypad works at all.
854. **Views.** Keypad . / 3 / 6 while following: first person shows exactly where they look; third person sits behind their aim; freelook orbits with RMB.
855. **Top view.** Keypad 0: the whole map from above, all four corners visible (also on the biggest map). Click a player: the camera glides down into their eyes.
856. **Death.** Follow someone until they die: the camera glides up to the overview; on respawn it glides back into them, same view as before. Report whether the trip is too long on big maps.
857. **Replay.** In a replay (R2): the same keys and behaviour; the replay starts in the recorded player's eyes.
858. **Tuning.** Too slow, too fast, too twitchy? Tune the five `spectator_*` graphics settings live in the config menu (fly speed range 5–60) and report the values you like.

## FF. Spectator HUD (PLAN-spectator-hud R4, merged 2026-09-30 `04000a0`; grammar, rows, geometry, capacity and overflow, hit test, seek, default layout overlap at 720p/1080p tested; photographed in `/tmp/unbound_sv/spectator-hud/` (+ `r2/`) with the scene viewer's fixture rows, not a real match)

859. **Lists.** Spectate a 4v4 bot match (F8). Correct: left and right lists per team with a team-coloured border; names, suit glyphs, bars moving with damage, weapon badges, speed changing as they ski; a skull while dead; a coloured flag on the carrier; the score at the top also in free fly.
860. **Click.** Click a player row: the camera glides into their first person, and the bottom bars show their health, shield and energy (never photographed).
861. **Replay controls.** In a replay: timeline at the bottom with the times, buttons above. Click the middle of the timeline: jumps to half time. Drag the handle: scrubs. Play/pause, ±5 s, ±30 s, speed −/label/+.
862. **Fit.** At 720p and 1080p nothing overlaps; with 8 per team every row is readable; with more than 8 the title shows "+N" and the followed player stays listed.
863. **Browser.** In the browser HUD tab switch to "spectator HUD", move the timeline, save: the game shows it moved within a second; a broken spectator line is reported on save. (The in-game settings tab still says "0 errors" for spectator lines: known.)
864. **Badges.** Are the weapon badges readable enough, or do you want icons (note "SHO" is both shock lance and shotgun)?

## FG. Replay browser (PLAN-replay-browser R5, merged 2026-09-30 `86703ba`; scanReplay, the routes incl. bad names, client/high files and the scan/reader caches tested; page driven headless by the orchestrator: no JS errors, list, preview, end-of-slider play, `/tmp/unbound_sv/replay-browser/`)

865. **List.** Record two matches (§FC). `./play --configure`, replays tab: both listed newest first with map, duration and size.
866. **Preview.** Click a row: the minimap shows the start. Drag the slider: players move, shots and flags appear; ▶ plays at normal speed; at the end ▶ restarts from the start.
867. **Watch.** Click Watch: the game opens that replay (from the absolute path); the panel keeps working.
868. **Broken.** Put a random file renamed `x.ubreplay` in `replays/`: listed as a red broken row; the rest still work. A replay whose map is missing from `maps/` previews "map '<stem>' not found".

## FH. Live spooling (PLAN-live-spooling R6, merged 2026-09-30 `d34e9a1`; append/setEnd, the live buffer, the LIVE label, every `nextSpoolState` row, SpoolPublisher and a host-fed live-spooling smoke tested; nothing photographed)

869. **Live.** Join a bot match (`--connect` or `--host`), F8 to watch. Correct: the label reads "LIVE"; the timeline shows the match so far.
870. **Rewind.** Keypad /: frozen, label "LIVE -0:0x  100 %  PAUSED" counting up. Keypad −: plays at 95 %; further down into reverse. Left ×3: 15 s back (note: Left also strafes the camera). Keypad + to 200 %: it catches up and shows "LIVE" again without a visible jump.
871. **Seek.** Click the timeline halfway: that moment; End: straight back to live.
872. **Leave.** While rewound, join a team (F1 or team keys): back to live, the controls go away. `/map` another map: the timeline starts over.
873. **Host cost.** As a listen host with 3 joined clients, watch and scrub the timeline hard for 10 s: do the clients see stutter or the host's tick time spike?
874. **Memory.** After 20 minutes with 8 players, note the client's memory (task manager) for STATUS.
875. **Off.** Player setting `spectator_rewind_buffer = false`: no timeline, no controls while watching.

## FI. Kill-cam (PLAN-kill-cam R7, merged 2026-09-30 `c394be9`; the hold-until-release sim rule and serialization, the spawn request/release wire, GameServer/GameHost release, app:killcam rules, kill-cam rows of nextSpoolState and a host-fed kill-cam smoke tested; nothing photographed)

876. (Superseded in part by §GQ: the kill-cam now ends into play, not the spawn screen.) **Basic.** `./play --host`, `bots = 4`, get killed by a bot. Correct: the 2 s before your death from the bot's eyes, you visible; "KILLCAM · bot_…" label. Left alone it switches to the spawn screen 0.5 s after the death; "spawning in …" counts down (only one countdown), then SPAWN NOW.
877. (SPAWN NOW in the kill-cam replaced by the K/M prompt, §HC.) **Interact.** Die again; Keypad − during the kill-cam: slow motion, reverse, Left rewinds; it stays up. SPAWN NOW appears after 3 s (inside the kill-cam); click it: you are in play at your last spawn at once.
878. (Superseded by §GQ and §HC: K respawns, only M opens the spawn screen.) **Skip and re-pick.** Die again; press a letter: straight to the spawn screen; pick another spot or another loadout (1-9): you are held there, the countdown restarts from 3 s; Enter (SPAWN NOW) once ready. K on the spawn screen while held: a fresh 3 s, no death on the scoreboard.
879. (Superseded by §GQ step 3.) **No kill-cam.** Jump off the map or into your own mine: no kill-cam, spawn screen with the countdown.
880. **Client.** Second instance joined: the same, with the killer's aim as your client saw it. Is the smoothing noticeable? (Decides an exact server-side killer track follow-up.)
881. **Duel.** Round-based: get eliminated: the kill-cam, then the usual queue/spectator view; no SPAWN NOW and no stuck "Spawning...". Slice wars: at a round end you get a held body during intermission — acceptable?
882. **Tutorial and off.** Tutorial deaths still respawn after 1 s, no kill-cam. `kill_cam = false`: no kill-cam, spawn screen with countdown and SPAWN NOW. `respawn_delay_s = 0`: you spawn live at once, no SPAWN NOW.
883. (SPAWN NOW now shows only on the spawn screen; the K/M prompt is §HC 1109.) **Layout.** 720p and 1080p: the KILLCAM label and the SPAWN NOW button are clear of the HUD.
884. **Local play (O1).** Local play: when you die, do the bots jump/reset at the moment of death? Decide whether that is acceptable.

## FJ. Numpad loadouts and flag unearth (PLAN-numpad-loadouts-and-flag-unearth, merged 2026-09-30 `fb511fc`; plantedFlagBlastVelocityDelta, the S/M/L disc cases, the chaingun, a stepWorld disc-beside-flag smoke, the notice text/fade and the bindings tested; nothing photographed)

All flag steps: `./play`, CTF map, local; drop your flag on open flat ground (carry, throw, let it plant).

885. **Disc.** Fire a small disc launcher at the floor ~0.5 m, then ~1 m beside the pole. Correct: it pops up and away from the blast, clearly off the ground. Wrong: stays planted or only jitters. Over-corrected: rockets out of sight (expect roughly a disc-jumped light suit's height).
886. **Grenades and chaingun.** An explosive hand grenade at the pole base pops it out, lower; a shock grenade only just at ~1 m; a chaingun on the pole base never moves it; a disc at the patch (above 2 m) does not pop it out.
887. **Numpad pick.** In play and alive, Keypad 2: "Loadout <row 2 name> selected" in amber, ~2 s, gone by ~3 s; your current body unchanged. K and spawn: row 2. On the map screen (team picked), Keypad 5 selects row 5 and its row lights up. Before a team is picked: no notice.
888. **Keypad owners.** While watching (F8) Keypad 1/2/4/5 step the spectator camera and no notice appears (Keypad 7-9 do nothing); in a replay and in the kill-cam likewise. With chat (Y) open, numpad digits select nothing. NumLock on and off both work.
889. **Layout.** 1280×720 and 1920×1080: the notice is centred and overlaps neither the score box, the time-scale label (Keypad + in local play), nor the REC label.

## FK. Playtest fixups 2026-09-30 (merged `33a6adf`; arm root, speed snap/bar, set-speed spool rows, release classification and the flag launch tested; heavy arm and speed bar photographed in `/tmp/unbound_sv/fixups/`)

890. **Heavy arm.** Heavy suit from behind: the utility arm sits as far out as the large-weapon arm, mirrored. Throw a grenade: it leaves the hand without clipping.
891. **Any-key release.** Die (host with bots), let the held body count down; press W (or any movement key) before it is ready: you are released the moment it is ready. With no input you stay held. During the kill-cam a letter key skips into play on the held body. The spawn screen keeps its own keys.
892. **Spectator crosshair.** First copy `spectator_element_13` from `configs/default.hud.cfg` into your personal hud config. Spectate (F8), follow a player in first person: the crosshair shows; also in a replay.
893. **Speed bar.** In a replay or while rewinding live, drag the bar under the speed dial: the speed follows in 5 % steps (0 skipped); live, speeds of 100 % or more are ignored.
~~894.~~ (superseded by 903-905) **Flag unearth.** Drop your flag, disc the floor ~1 m beside it: it lifts moderately (push minus threshold); a weak blast does nothing; a strong one lifts it higher but not out of sight.

## FL. Drop map (PLAN-drop-map merged 2026-09-30 `64cc07e`; circle bounds, whole-mm clamp, chord clamp, frustum/sphere collision and meshes, manifest/bake, spawn and the baked map tested; photographed in `/tmp/unbound_sv/drop-map/` (+ `r1/`, `r2/`))

895. **Round wall.** `./play --map drop`, roam, 3D. Ski and jet into the wall at shallow and steep angles all around, including due west (x < 0). Correct: you stop at the yellow grid wall and glide along it; square cells, no seam. Wrong: bumps at intervals, a visible inward push, a seam. Over-corrected: sticky wall.
896. **2D view.** `render_mode = 2d`: two vertical yellow crossing lines with ticks where the slice meets the circle, and you stop there; frustum sections are trapezoids (triangles above the top radius), spheres circles. Also switch to side view while skiing along the wall looking along it: you stay inside.
897. **Towers.** Stand on a 1.5 m ring tower top with each suit, then on a corner tower top; ski down a corner tower's side and grab it with ski held. Correct: solid flat tops, skiable sides. Wrong: falling through, jitter, stuck.
898. **Spheres.** Jet onto the 3 m sphere over the peak, stand at the pole, walk outward: you slide off where the flank gets steep; no sinking, no catching on facets. Bump the small spheres.
899. **Look.** Blue ripples, towers (grey rather than bone from the ground — known), red rims; towers plunge into the terrain; outer ring rises toward E/W, inner toward N/S; the wall cutting the corner tower tops — does it read right?
900. **Spawns.** `./play --host --map drop`, `game_mode = tdm`, `bots = 5`: team 1 on the south corner tower tops, team 2 on the north ones, never at the foot; light and heavy.
901. **Editor.** `./run_map_editor`, open drop: dashed circle bounds, circles for towers and spheres; the frustum/sphere inspector shows their own fields; move a small sphere, save, undo: `python3 maps/tools/map_pack.py check` clean, `play_bounds` and structure keys unchanged. Revert the source afterwards.
902. **Drop rescale (`2252be2`).** `./play --map drop`: the 200 m circle — does the map feel too sparse with the same 45 structures (ring towers now ~47 m apart)? The muted ground: grid lines still readable? Ring heights now span 5..30 m above rest (the lowest ring tops sit 15 m below the corner tops) — right, or should the whole ring range rise by 10 m (15..30 m)?

## FM. Flag unearth cost (PLAN-flag-unearth-cost merged 2026-09-30 `846b59e`; the scaled excess, the strict threshold incl. an exact-T blast, weak weapons alone vs in pairs, flying/held/home flags and a disc-hop smoke tested; supersedes step 894)

903. **Disc.** ctf, drop the enemy flag on flat ground, step back 10 m, disc launcher S at the ground 1 m beside the pole. Correct: the flag hops less than a body height and lands within a few metres. Wrong: it flies above head height or does not move. Over-corrected: even a disc at the pole base does nothing.
904. **Grenade and thumper.** One explosive arm grenade at the base: the flag stays planted. A thumper round touching the pole may make it twitch; anywhere else it stays planted.
905. **Mortar.** Mortar beside the pole: thrown clearly farther than by a disc but not out of sight (about 26 m/s at the centre); report if still too much (a cap is the follow-up).

## FN. Running-target prediction (PLAN-ground-target-prediction merged 2026-09-30 `5e7433c`; sectors, threshold, clamped slices and per-suit runner tubes tested)

906. **Lasered runner.** Local play with a moving bot (or a second client), heavy on the large weapon or V: laser an enemy running across open ground. Correct: a translucent tube leads along its running direction for ~2 s. Wrong: no tube, or it points the wrong way. A standing bot shows none by design.
907. **Marker.** Team mode, place a marker turret; an enemy runs through its view: its tube shows ahead of the enemy. A jetting enemy: arc as before.

## FO. Loadout Deployable category (PLAN-loadout-deployable-category merged 2026-09-30 `68e722d`; helpers and a heavy-row round trip tested; closed menu photographed)

908. **Heavy.** N, heavy row: Arm shows Utility; the Utility line's first combo ends with Deployable. Pick it: the second combo shows Marker; pick Protector. Select, spawn, F places a protector.
909. **Light.** Light row → Deployable: the second combo lists "Protector (heavy)" greyed and Marker.
910. **Back to a grenade.** Pick chassis Sticky again: the payload combo returns, the arm line on the right reads a grenade count.
911. **Persist.** Save, reopen the game: the row still shows the deployable. Wrong anywhere: Protector or Marker listed in the Arm combo; an INVALID tag after a pick.

## FP. Compact marker (PLAN-marker-compact merged 2026-09-30 `ab0e66b`; half extents, emitter point, shell enclosure and marking from the lower origin tested; photographed in `/tmp/unbound_sv/marker-compact/` + `marker-compact2/`)

912. **Shape and legibility.** Any suit, arm item marker, place one on flat ground, look from 4 m and 20 m. Correct: a low flat box with a small team-coloured ball on it; when shot, the square shield shell encloses the ball. Wrong: the ball sticks out of the shell, or a barrel is drawn. Over-corrected: the turret is hard to find at 20 m (the art critic expects this: the ball is lost beyond ~5 m); report, the fix would be an emissive ball, not a bigger box. Also compare a team-1 and a team-2 marker side by side (not photographable).
913. **Line of sight from 25 cm.** `game_mode = tdm`, enemy bots, marker on rolling terrain (e.g. katabatic): watch how often the low emitter loses sight behind terrain bumps compared with before. Correct: it still marks bots in the open. Wrong: it rarely marks anyone past a gentle bump.
914. **Toughness.** Shoot a placed marker. Correct: it dies as fast as before. Wrong: noticeably harder or easier to kill.

## FQ. Laser beam glow (PLAN-laser-beam-glow merged 2026-09-30 `abb8ae7`; offset rule, wrist anchoring, box geometry and the pointed-arm fist clearance tested; photographed in `/tmp/unbound_sv/laser-glow2/`, `laser-glow3/`)

~~915.~~ (confirmed 2026-09-30: beam leaves the box, clears the fist) **Heavy first person.** Heavy with the large weapon equipped (laser always on), first person, 1080p and 720p, `glow_percent = 100`. Correct: the beam leaves the small box on top of the left fist and has a visible coloured halo along its whole length, still readable at 100 m against the grid. Wrong: a gap between box and beam, the beam cutting through the fist, or a flat line without a halo. Over-corrected: the halo washes out the crosshair area or the target's silhouette; then lower `k_glow_marker_beam` to `k_bright`. Also judge the mount: is a box on the knuckles acceptable, or should it read as wrist-mounted (D23)?
916. **Third person, light suit, V held.** Correct: the beam starts at the box on the fist; the box is visibly smaller than the hand and does not meet the stowed sword. Wrong: the box overlaps the sword.
917. **Marker turret beam.** Place a marker turret with enemy bots around, `glow_percent = 100`. Correct: its beam glows and keeps its team colour. Wrong (critic expects this): the core reads white with only a thin coloured fringe.
918. **Glow off.** `glow_percent = 0`: every beam is visible, with no halo.

## FR. Side-arm models (PLAN-sidearm-models merged 2026-09-30 `76c398d`; class target, grip floor, thumper exception, ball-launcher cone, muzzle points and a light-suit smoke tested; photographed in `/tmp/unbound_sv/sidearm/`, `sidearm2/`)

919. **Pistol and ball launcher in the fist.** Each suit, pistol then ball launcher in the side-arm slot, first person 720p and third person. Correct: the pistol reads as a gun in the fist with the fist under it; the ball launcher is a short cone with a muzzle just smaller than its ball. Wrong: hand through the gun, gun through the chest at level aim. Over-corrected: the gun hides the crosshair area (critic: the light suit's cone comes close at 720p). Also: does the cone read as a launcher or as a megaphone?
920. **Shotgun and thumper at rest.** Hold melee with shotgun or thumper in the side-arm slot, third person, all suits. Correct: the side arm rests on the forearm without cutting into the body. Tell me whether the 130 mm thumper next to a 156 mm pistol looks odd (coder's open question).
921. **Ball launcher as the arm weapon**, chase camera, light and medium. Correct: the stowed cone does not hide the suit's silhouette. Wrong (critic expects this): a traffic cone behind the head.
922. **Fire each side arm.** Correct: rounds leave from the muzzle as before.

## FS. Laser ballistic aim (PLAN-laser-ballistic-aim merged 2026-09-30 `d9f38ea`; flight model, low-arc solve, out-of-reach pick, which weapons apply, agent entry point, world landings within 1.5 m / 5 % and an authored-replay round trip tested)

~~923.~~ (confirmed 2026-09-30) **Mortar onto the beam.** Local play, first or third person, heavy, mortar in the large slot. Aim the beam at open ground 50 m away, fire. Correct: the shell lands on the beam's end (within a couple of metres). Wrong: it lands far short as before. Over-corrected: it overshoots or takes the high arc.
924. **Out of reach.** Aim at ground 200 m+ away: the shell flies its longest low arc toward the mark.
925. **Manual lob.** Aim into the sky above a hill: the shell leaves along the crosshair as before.
926. **Moving shooter.** Ski at speed toward and away from the mark and fire: still lands near it along the bearing (sideways drift is not compensated).
927. **Other large weapons.** Grenade launcher L and impaler L as in 923; chaingun L feels unchanged at short range. A grenade launcher L mark near 200 m may burst in the air short of it (fuse not modelled).
928. **Side view.** Switch to the side view: shots go to the cursor as before.
~~929.~~ (superseded by 931-933, laser-tilt fixup) **Drawn barrel.** Fire at a near mark and watch the shoulder weapon: the barrel points along the crosshair while the round leaves steeper; report how much it bothers (the drawn elevation is a follow-up).
930. **Networked.** `--host` plus one joiner as the heavy: the joiner's shells land on its marks, no rubber-banded rounds. Also watch the frame time with several bot heavies lobbing at far marks.

## FT. Laser tilt, dumb fire, crosshair at launch height (playtest fixup merged 2026-09-30 `cb66e03`; latch rule, snapshot bit, launch/mark functions, tilt cache and reuse, crosshair offset and owner, panel label tested; photographed in `/tmp/unbound_sv/laser-tilt/`)

931. **Tilt.** Heavy, mortar, laser on open ground at 20 m, 60 m and 100 m, third person and the side of a second player. Correct: the mortar pitches up more the farther the mark; moving/skiing it stays steady. Wrong: level barrel, or a barrel that jitters each tick while moving. Also say whether the cube reads as a raised barrel.
932. **Crosshair at launch height.** Same, first person. Correct: the crosshair ladder sits above screen centre by the barrel's elevation (far mark: well above; near mark: slightly), and drops back to centre when the laser hits nothing. Wrong: it stays centred or jumps. Say whether it reads as "where the gun points" and whether you want a mark at the laser's landing point.
933. **Dumb fire.** Tap V with the mortar out. Correct: beam gone for you and other players, left arm down, barrel level, crosshair centred, panel row "Mortar (dumb fire)", shots leave along the crosshair; tap V again: laser back. Switch weapons and back: still latched; die and respawn: laser on again. Wrong: other players still see your beam, or the shell still lobs onto the old mark.
934. **Many heavies.** Several bot heavies lasering far marks while moving: frame time stays smooth (the client solves each moving heavy every tick).

## FU. Animation split (PLAN-animation-split merged 2026-09-30 `693a301`; a package rename and two function moves, 280 tests green; not photographed, nothing drawn changes)

935. **Nothing differs.** `./play`, local game, medium suit, default loadout, third person (Z). Switch through all weapon slots, fire each, throw a grenade, fire a disc launcher. Correct: weapons hand over, arms pose and the disc flies flat exactly as before. Wrong: any weapon, arm or disc drawn differently, or a disc drawn as a sphere.

## FV. Skeleton joint tree (PLAN-skeleton-joint-tree merged 2026-09-30 `a712e3d`; bone tree, rest and posed frames, part placement and a three-suit smoke tested; 48 scene-viewer pictures byte-identical before and after; reload, melee swing and first person not photographed)

936. **Bodies unchanged.** `./play`, local game, third person (Z). For each of the three suits: stand, turn, look up and down, switch through every weapon slot, reload the pistol and the shotgun, swing the melee weapon, turn the laser on (V). Correct: bodies, arms and hands look and move exactly as before. Wrong: any body part detached, doubled, rotated or offset; a box (chest, pack, foot, visor) tilted; an arm segment not meeting its joint sphere.
937. **First person.** Same suits, first person. Correct: the forearm, hand and wrist laser box sit where they did.

## FW. Human proportions (PLAN-human-proportions merged 2026-09-30 `511f321`; proportion relations, across-suit ordering, full-reach solve and a light smoke tested; photographed in `/tmp/unbound_sv/human-proportions/`: standing, line-ups at 9 and 50 m, mid-switch, grip, mortar draw at -45; not photographed: a full hand-over per carrier pair in motion, the light's switch, the throw release, firing the large weapon, the bot duel)

938. **Silhouettes.** `./play`, local game, third person (Z), each suit with its default loadout. Correct: a person-shaped figure; the heavy clearly bulkier than the medium and the medium than the light, by limb thickness and pack, not by shoulder width alone; arms beside the chest, hands near hip height. Wrong: arms inside the chest, thighs merged, a gap between shoulder ball and chest, the pack floating behind the back. Over-corrected: the heavy reads as a tall medium. Also: a lone heavy head-on at about 50 m, does it read as a heavy (the critic says only marginally)?
939. **Hand-overs.** Switch through every slot on each suit and watch one full hand-over per carrier pair. Correct: the carrier arms reach the gun at every moment, the hand takes it without stretching past its reach. Wrong: a hand closing on air, a gun hanging with no holder.
940. **Heavy large weapon.** Heavy, mortar, look well down and draw it, then fire. Correct: the round leaves from the muzzle; the drawn weapon never touches the head (the rule holds by 1 mm there). Wrong: the box through the helmet or the shoulder ball.
941. **Throw.** Throw a grenade on each suit. Correct: the round leaves from the utility arm's hand.
942. **Hits beside the body.** Duel a bot as heavy. Hits beside the visible body, inside the capsule, still count; this is expected. Judge whether it feels wrong and note the suit and distance.
943. **First person.** Each suit. Correct: forearm and hand on the gun; the viewmodel does not block more of the screen than before (the heavy's left arm now sits further toward the centre, same area).

## FX. Palette move (PLAN-move-projectile-palette-narrow-overcharge merged 2026-09-30 `687613d`; nothing drawn changes, 21 scene renders byte-identical; optional sanity check)

944. **Overcharge and hurt rings.** `./play`, light suit, dash (double-tap jet with a direction held). Correct: for 1.6 s (since PLAN-landing-and-dash-balance) the crosshair shows the cyan overcharge ring inside the border and the arm row pulses cyan; the suit border blinks cyan in the 2D view. Then take a hit: the red hurt ring flashes outside the border, brighter toward the attacker. Wrong: any of these in another colour (yellow, white) or missing.

## FY. Human hands (PLAN-human-hands merged 2026-09-30 `0d89b5b`; hand geometry, curls, targets, grips, cradle, inner-reach turn, laser clearance and a per-suit smoke tested; photographed: holds per suit, laser, melee, reload, first person, close-ups, the heavy's unequip at 45 degrees up; not photographed: every weapon on every suit in first person, the pistol reload at full speed)

945. **Holds, first person.** `./play`, first person, each suit with its default loadout; draw each hand-held gun. Correct: a hand closes around the grip under the gun, thumb on top; the left palm lies flat under the fore-end with the thumb up along the gun's left side. Wrong: a hand above or inside the gun, detached from the forearm, fingers on the outside of the grip, the hand flipping over during the draw. Over-corrected: the hands cover more of the view than the old balls did (note suit and gun).
946. **Laser.** Laser on (V), sweep up and down. Correct: the box sits on the back of the left hand, the beam starts at its front and never crosses the fingers.
947. **Hand-overs in slow motion.** Third person (Z), numpad minus to slow time: a small and a medium hand-over; then the heavy switching away from the disc launcher M while looking 45 degrees up. Correct: the hand is open or relaxed before the catch and closed after; no wrist bent backward through the forearm. Known: the heavy's elbow sweeps up to shoulder height and back within about 50 ms in that switch (ISSUES "Human-hands leftovers" (a)); say whether it reads as a twitch at full speed.
948. **Close contacts.** Heavy with a small gun, first person: the stowed melee blade stops short of the gun. Medium with the impaler ex M held, fire: the raised left thumb is not cut by the spinning limbs.
949. **Reloads and melee.** Pistol and shotgun reload at full speed: the left hand carries the magazine in front of its fist and works the breech. Melee swing: the left fist is on the sword's hilt.

## FZ. Guns clear the body at steep pitch (PLAN-steep-aim-standoff merged 2026-09-30 `a6a594f`; standoff formulas, clearance -89..+89, reach ranges, continuity and a straight-up/down firing smoke tested; photographed side view per suit, pistol and largest gun, -89 to +89; not photographed: front views, other weapons, networked play)

950. **Look straight down and up.** `./play`, third person (Z), each suit, pistol then its largest hand-held gun. Look slowly from straight down to straight up. Correct: the gun stays outside chest, hip, legs and head, swinging out in front as the look steepens; level looks as before. Expected until PLAN-body-motion (D9): beyond about -80 and (side-arm thumper) +52 / (small and medium guns) +76 the right hand stretches toward the grip and is off it; the heavy's left hand lets go of the chaingun M around +60 and grabs it again near +89. Wrong: the gun inside the body; a gun far from the body at +-30.
951. **Disc jump and straight-up shots.** Fire straight down (disc jump) and straight up. Correct: the round leaves from the muzzle in front of the body and the disc jump still lifts you as before. Note if the jump feels weaker or offset.
952. **Visor.** Light suit, grenade launcher S, look straight up in first person and third person from the front: the launcher does not block the view or sit in the visor.
953. **Networked.** `--host` plus one joiner: shots at steep pitch are accepted (no rejected client-authored shots, no rubber-banding of rounds).

## GA. Grippers (PLAN-robot-grippers merged 2026-09-30 `da822bf`; geometry relations, curls, grip table, carrier holding and a per-suit smoke tested; photographed per suit back and side at 1.8 m; the windup cradle is hidden by the round)

954. **Stowed guns.** `./play`, third person (Z), each suit, look at the back. Correct: every carrier arm ends in a small clamp closed on its gun; an empty carrier's clamps are open. Wrong: a gripper pointing back along its arm, digits through the hub.
955. **Throw.** Charge and throw a grenade. Correct: the round sits between the utility arm's fingers, the hand opens as it leaves.
956. **Flag and deployable.** Grab and carry a flag: the fingers close around the pole. Charge a deployable: it hangs from closed fingers.
957. **Heavy large weapon.** Heavy with the mortar: the large arm's hand is closed on the weapon's rail at rest and drawn (known: the hand currently sits inside the mortar, ISSUES "Robot-grippers leftovers" (a); say how it reads).

## GB. Movable rig (PLAN-movable-rig merged 2026-09-30 `07ef98a`; torso skeleton, body motion, the relations of every pose under motion and a smoke tested; 224 scene-viewer pictures byte-identical to before; nothing to see until PLAN-body-motion)

958. **Nothing differs.** `./play`, each suit, third and first person: stand, turn, switch through every slot, throw, carry a flag, reload, jet. Correct: everything looks and moves exactly as before. Wrong: any attachment (thruster, stowed gun, carrier arm, utility arm) displaced, doubled or lagging.

## GC. The body moves (PLAN-body-motion merged 2026-10-01 `37a7a34`; promises A-D, drop and leg rule, waist, target, smoothing, hold, reach and steadying ranges, config tested; photographed standing -89..+89, skiing, forward and sideways flight, at 20 m; with motion off pixel-identical to before)

959. **Looking up and down.** `./play`, third person (Z), each suit. Look slowly from straight down to straight up. Correct: the head follows, further than the torso; the upper body bends at the waist toward the look both ways (a little); the gun never enters the body; the right hand stays on the grip at every pitch; the waist stays closed. Known: the heavy's left hand lets go at steep upward looks on several guns. Wrong: the head snapping, the visor pointing away from the look, a gap at the waist. Over-corrected: a stoop or a bow.
960. **Flight.** Jet up and fly forward, then strafe in the air, then land. Correct: the body leans into the flight with the legs behind, rolls toward a strafe, returns upright within a moment of landing. Wrong: pack, stowed guns or thrusters left behind; the body pivoting about the feet; a pop on landing. Over-corrected: lying flat or swinging on every small velocity change (the light banks ~20 degrees on a strafe: is that noise?).
961. **Ski.** Ski down a slope: knees bent, feet on the dish, gun level in the hands.
962. **First person.** The view does not move with any of it; the arms shift slightly when the body crouches or leans. Note any shiver of the arms or the gun.
963. **Setting and time.** Set `body_motion` to off in the graphics settings while playing: bodies go rigid at once; on again, they move. Slow time (numpad minus): the motion slows with it; stopped time freezes it.
964. **Heavy large weapon.** Heavy with the mortar, skiing and flying: the large arm stays on the weapon's trigger; note the pitch and state if it visibly lets go.

## GD. Death debris (PLAN-death-debris merged 2026-10-01 `6b5e2a3`; spawn, step, rest rule, fade, field and a stepWorld smoke tested; photographed a disc kill on the flat floor from the front, side and top; not photographed: a death against a wall or structure, first person, the piece cap, 2D, 60 m and beyond)

965. **Disc kill.** `./play`, local game with bots. Kill a bot with a disc at its feet. Correct: the body bursts into its parts away from the blast; they drop, lie still, fade and are gone within five seconds. Wrong: pieces sinking through the ground or a roof, hanging in the air or on a wall, a second burst, pieces at a respawn. Over-corrected: parts flying tens of metres, or the field filling with parts in a busy fight. Also: do upright leg pieces ever read as a standing suit?
966. **Other deaths.** A chaingun kill (no blast) crumples in place with its momentum; a fast-flying bot's pieces carry on along its flight; `/kick` a bot and `/spec` yourself: the body crumples without being thrown; kill a bot against a wall and under a roof: nothing sticks to the wall or ceiling.
967. **No false bursts.** `/restart` and a map change with suits standing: nobody falls apart.
968. **Time, setting, replay.** Slow time during a death: the pieces fall in slow motion, stopped time freezes them. `death_debris` off: no pieces; on again: standing suits stay whole. Watch a death in the kill cam and in a replay: the debris appears there too; seeking the replay clears it.
969. **Distance and view.** A kill at 60-150 m on a real map: the pile is visible for its 3 s. Your own death in first person: note how the pieces around the camera look.

## GE. Mortar arming (PLAN-mortar-arming merged 2026-10-01 `690ce09`; fuse table, contact rule, unarmed bounce off agents, floor window and a stepWorld smoke tested)

970. **At your feet and at a wall.** Local, `testbed`, heavy with mortar. Fire straight down at your feet: no blast on you; the shell hops away and goes off after bouncing for about a second (it may hit you once on the rebound - that deals its direct-hit damage, accepted). Wrong: it explodes at once. Fire at a wall 3 m away: it bounces back and explodes on the next contact after 1 s.
971. **At a bot.** Fire at a bot standing 3 m away: the bot is hit and nudged, the shell bounces off and explodes a moment later where it lands.
972. **Long lob.** Onto flat ground: it hops noticeably lower than before and goes off within about a second of landing. Over-corrected: it barely leaves the ground and rolls.

## GF. Suit meshes (PLAN-suit-mesh-pipeline merged 2026-10-01 `8220c8c`; loft and faceted builders, the 26 meshes per suit, part and debris frames, the 96-byte uniform layout, the `mesh` token and a per-suit smoke that every mesh stays inside its posed part tested; photographed with `mesh` and with `body` for every suit, front, side and back, mid-stride, looking up, first person level, looking down at -60 degrees and with the blade, death; `body` and `capsule` pictures byte-identical to before. The undersuit is darker in mesh mode than the body colour; that is filed in ISSUES)

973. **Figure.** Graphics settings `suit_model = mesh`, third person (Z), each suit. Correct: a dark, smooth figure with a hard-edged pack and visor, thicker at shoulders and hips than at the waist, limbs tapering toward wrists and ankles. Wrong: a gap or step at a joint, a limb that twists while it moves, a part lit from the inside (inside-out), pack or visor in the undersuit's dark tone.
974. **Motion.** With `mesh`: look up and down, fly, ski, walk, switch guns, reload. Correct: the meshes follow exactly as the boxes did with `body`, including the waist bend and the forearms. Wrong: a mesh lagging, detached or rotating about its bone.
975. **Friend or foe at 50 m.** With `mesh` on a real map, against bots of both teams. Note whether the darker body makes the teams harder to tell apart than with `body`; a "yes" goes to the colour plan.
976. **First person.** With `mesh`, each suit, small gun, then look down to about -60 degrees and switch to the blade. Correct: forearms, wrists and hands attached and in place. Wrong: a forearm floating, missing, or clipping through the gun body. The elbow silhouette is faceted (taste, not a defect).
977. **Debris.** With `mesh`, kill a bot: the pieces are the body's own mesh parts and turn with them. Wrong: boxes, or pieces in a different shape from the body they came from.
978. **Switching.** Switch `suit_model` between `capsule`, `body` and `mesh` while playing. Correct: each switches at once; `body` and `capsule` look exactly as before. Also unchanged in every mode: spawn zones, projectiles, explosions, shield shells, the ski dish.

## GG. Feet step (PLAN-stride-and-surface-lean merged 2026-10-01 `8931a30`; leg rule, side step, look taper, walking drop and its minimality, attached rider, walking promises A and D tested; photographed forward and sideways for every suit, profile on flat ground, 20 m, walking at -80 and +60 look; not photographed: 50 m (the viewer's far camera clamps), a true side profile, slopes, a wall ride)

979. **Walk.** `./play`, third person (Z), each suit on flat ground: walk forward slowly, then full speed, backward, sideways. Correct: the feet step in the direction of travel and do not slide while down; sideways the leading foot steps out and the trailing one closes up, the legs never cross. Wrong: moon-walking, both feet in the air or down through a whole cycle, knees bending backward, crossing legs. Over-corrected: a blur of legs at running speed (note suit and speed).
980. **Stop.** Stop from a run: the legs settle under the body without a snap.
981. **Slope.** Walk across a slope: the feet float or sink on it (known, follow-up); note how bad it looks.
982. **Faces.** Ride a wall or a pipe: the body leans with its feet toward the face; leaving the face brings it upright. Also walk across a roof or a platform: the legs step as on terrain (since `3ba1e3e`). Wrong: rigid legs on a roof.
983. **Steep look while walking.** Walk forward, then look up quickly past 60 degrees and back, then down past 85. Correct: the step shortens and stops smoothly. Wrong: the legs flutter fast for a moment. Expected since `3ba1e3e`: the cadence stays that of a level walk and the feet slide forward with the body as the step shortens. Also `body_motion` off: legs rigid and body upright everywhere.

## GH. Marker turret fixes (PLAN-marker-turret-fixes merged 2026-10-01 `f5cc1a0`; landing rule, tracked agent and its wire byte, placement refusal and refund for every kind, lean-snapshot adoption and a joiner reproduction with full snapshots withheld tested; photographed beam on a standing enemy (side, top, front), no target no beam, overlap refused then a sidestepped second turret, `/tmp/unbound_sv/marker/r2_*`, `r3_c_top`, `final_*`; not photographed: range exit, network, protector)

984. **Beam rests.** Host `drop` or `testbed`, a bot on the other team, `marker` arm item. Place a marker 10-20 m from a standing enemy. Correct: the beam end rests still on the enemy (no shimmer). Wrong: it crawls or flickers by centimetres. Over-corrected: the turret visibly lags a walking target more than before. Note: for about a second after acquiring, the beam is drawn full length while the turret turns (critic taste).
985. **Beam goes.** Walk the enemy past 100 m or behind a wall. Correct: the beam vanishes the moment they are out of range or sight. Wrong: a frozen beam stays.
986. **Overlap.** Place two markers at the same spot (aim unchanged, wait for the pouch). Correct: the second does not appear and the pouch pip is not spent; no feedback is shown (accepted by the plan). Repeat with a mine on a protector and a protector on a marker.
987. **Joiner.** Two machines: the joiner stands, dies and waits in the kill-cam, sits on the spawn screen, and spectates while the host places a marker each time. Correct: the joiner sees it within about a second every time. The kill-cam case is checked by reading only (D30); the others by a test with full snapshots withheld.
988. **Protector.** Throw a disc past a placed protector. Correct: the turret settles on its bearing without the old overshoot sweep and still hits as often as before.

## GI. Browser config panel (PLAN-config-panel-fixes merged 2026-10-01 `b607824`; `deployable_choice`, the `/loadout_tables` fields and the page ids tested; the JavaScript is unexecuted and unphotographed (the viewer cannot show the browser): these steps are its only check)

989. **HUD drag.** `./play --configure`, hud tab, player HUD, browser window about 700 px tall so the page scrolls. Drag the health bar and the crosshair marker. Correct: they follow the mouse, the page does not move. Wrong: the page jumps to the rows. Click an element without moving: its row lights up and the rows box (its own scroll box) scrolls to it; the preview and the window stay put. Click empty canvas: deselects. Repeat on spectator HUD.
990. **Kinds.** Switch player HUD -> spectator HUD -> crosshairs -> player HUD. Correct: crosshairs shows only the three kind buttons and the crosshair panel (its file bar, help, preview, selectors, rows), with no HUD file bar, HUD help, HUD preview, undo or HUD rows; each HUD kind shows its file bar, help, preview, undo and rows, and no crosshair panel; the active button is disabled. Edit a crosshair line and save: the preview and the file update.
991. **Loadouts.** Card 1, light: Arm Utility, chassis Deployable. Correct: Marker is selected; "Protector (heavy)" is greyed out. Switch to heavy: Protector becomes pickable; pick it, switch back to light: the item falls back to Marker. Pick a throwable chassis: the payload select returns. Weapon or Grapple -> Utility gives a grenade with the remembered chassis and payload. Save heavy + Protector, start a game, press N: the in-game screen shows Utility / Deployable / Protector. Note: a file loaded with protector on a light shows the disabled option selected until a suit change (the game repairs it on load).

## GJ. FOV-scaled look and the spawn key (PLAN-fov-sensitivity-and-spawn-key merged 2026-10-01 `1b5c282`; `fovSensitivityScale`, the config field, the leftover-key warning, the kill-cam rules and the hint tested; the main.cpp wiring is untested and unphotographed)

992. **Zoomed look.** First person, `fov_deg = 90`, `fov_min_deg = 45`, `mouse_fov_scaling` on (a new checkbox in the input settings and the browser's input tab). Put the crosshair on a distant object, hold the zoom key (Mouse Middle) and sweep the mouse the same hand distance as unzoomed. Correct: the view turns about 40 % as far, so the object crosses the same share of the screen. Wrong: the same angle as unzoomed. Over-corrected: zoomed turning feels sluggish beyond that. Turn the option off: zoomed turning is as fast as unzoomed again. Also check the F5 fly camera and the spectator camera.
993. (In the kill-cam and the capsule the K/M prompt replaces the button, §HC.) **Spawn key.** Die against a bot (kill-cam on, `respawn_delay_s = 3`). Press W during the kill-cam: it skips into play and the body releases once ready. On the spawn screen with a held body: the button reads `[Enter]` and Enter releases once ready. In play while held: the button reads `[any key]`. A config with a leftover `bind_spawn_now` line loads with an unknown-key warning.

## GK. Suit shading (PLAN-suit-shading merged 2026-10-01 `b77a209`; lighting sets, `entityLitColor`, the uniform layout, `contactShadow` and a jump smoke tested; photographed mesh and body on light and dark terrain, flying at 0/3/7 m, first person, a fight, spawn zones, a 50 m first-person view and a close orbit, `/tmp/unbound_sv/suit-shading/` (`after/`, `extra/after_r1/` are the merged state); open developer points O5-O7)

994. **Lit and shaded.** `suit_model = mesh`. Walk around each suit: a lit side and a shaded side, upward faces lighter than downward ones, the undersuit matte; the thruster housings shade like the leg or pack they sit on, only the cyan outlet bright. Wrong: a part that stays flat beside the rest (hand, gun, carrier arm, housing); a highlight on the undersuit; a white-hot glare. Over-corrected: the shaded side so dark that a dark-grey enemy against the night sky is hard to see (the critic measured legs at 32 against a sky of 20, main 50) - say at what distance (O5).
995. **Highlight.** Orbit a suit at 3-4 m: does the pack, helmet or visor catch a soft highlight that moves with you? In the pictures it is invisible on the body and shows only on the first-person gun barrel (O7).
996. **Fight unchanged.** Projectiles, explosions, trails, shields, the ski dish and spawn zones look exactly as before.
997. **Contact patch.** Stand, jump, fly: the dark patch sits under the feet, fades and widens as you rise, is gone above about 6 m and marks where you will land. Note: it has a hard edge (a translucent disc, taste) and the heavy's is wide. On a steep slope it cuts into the hill on the uphill side and sits downhill of the feet (known limit); note how bad it looks.
998. **Other models.** Switch to `body` and `capsule`: everything as before, no patch. First person in mesh: arms and gun lit like the third-person suit, no patch under you.

## GL. Advanced options tick (PLAN-advanced-options merged 2026-10-01 `43c729a`; the 25-key set, the schema mark, `fieldShownInMenu` and the page text tested; ImGui and the browser JavaScript unexecuted; the viewer cannot set the tick, so nothing is photographed)

999. **In game.** Esc. Correct: no glow %, no third-person distance/height/side, no FOV step/transition, no spectator speeds, no tutorial_completed, no raw hud/loadout lines; the hud section still has "Edit in browser", loadouts "Open loadout screen"; a section whose fields are all advanced says "(advanced fields hidden)". Tick "advanced options": all appear. Close and reopen the menu: still ticked. No config file changes from ticking.
1000. **Browser.** `./play --configure`: the same fields hidden per tab. Tick: they show. Reload: still ticked. Untick, play tab with `tutorial_completed = 0`: the Play buttons are still locked. With browser storage disabled the page still loads (tick off).

## GM. Ski dish blend and disc glow (PLAN-ski-dish-and-disc-glow merged 2026-10-01 `0785930`; shape blend, halo pose tested; photographed steer swing and release in `/tmp/unbound_sv/ski-dish/extra/top/`, discs and shurikens in `disc_r2/`; omni-to-directional growth never caught on camera)

1001. **Dish.** Local, 3D third person. Ski, toggle omni/directional, steer hard. Correct: the dish morphs and swings over a blink, crisp but continuous. Wrong: it snaps. Over-corrected: it lags like a rubber band. Check especially omni to directional (unphotographed) and landing after a short hop (it may reappear at the target shape).
1002. **Discs.** Fire disc S/M/L and shurikens past you and at a wall, `glow_percent` 100 then 200. Correct: a flat plate with a glowing rim, edge-on a bright line, the trail faint behind it. Wrong: a round glowing ball (the white shuriken face-on still reads so, filed). Also at 30-50 m on an open map: is the edge-on line still visible?

## GN. Read-only default config (PLAN-config-default-guard merged 2026-10-01 `e8e89a4`; protected name, `domainDiffers`, `ensureNamedConfigFiles`, save verdicts, the save-as prompt and the server's 403/409 tested; dialogs, the page JS and main.cpp paths are not: these steps are their check. On a fresh checkout the first launch still mints a `player_uid` into `default.player.cfg` (filed); ignore that one change)

1003. **--config.** `./play --config foo`: the console prints that it created the missing domain files; Esc: every domain shows `foo`; change `glow_percent`, Save: `configs/foo.graphics.cfg` changed, no `configs/default.*` change in `git status`.
1004. **Save on default.** Delete `configs/active.cfg`, `./play`, Esc, change mouse cm/360, Save: a "Save as new config" prompt names `input`. Type `me`, OK: `configs/me.input.cfg` exists and the input combo shows `me`; Cancel instead: nothing written.
1005. **Loadouts and F11.** N on `default`: change loadout 1, Save -> prompt; name it, OK: `<name>.loadouts.cfg` written, `default.loadouts.cfg` unchanged. F11 while graphics is `default`: the mode switches, the console says it was not saved.
1006. **Browser.** `./play --configure` after 1003: every bar shows `foo`; edit and Save change `foo` files. Select `default` in the hud bar, edit a line, Save: a prompt asks for a name. Edit a field on default and press a Start button, then Cancel the prompt: nothing launches and the status keeps "not saved"; an empty name does the same; `foo` saves and launches with the edit.
1007. **HUD follows.** In game on `default` hud: save-as the hud domain to `myhud`, "Edit in browser", drag an element, Save in the browser: the running game's HUD updates within a second or two.

## GO. (Superseded for light and medium by §GV.) The Deep's armour (PLAN-deep-plates merged 2026-10-01 `a8c4ae0`; layout relations, plate band, chevron, nozzle, faceted loft and the per-suit meshes tested; two art rounds, pictures `/tmp/unbound_sv/deep-plates/r2/` (merged state), `after/`, `r1/`; frame time unmeasured; the shoulder-thruster placement is open point O8)

1008. **Walk around.** `./play` with default settings (now `mesh`), third person (Z), each suit. Correct: the light a slim dark figure with a few plates; the medium plated all over with the chevron chest; the heavy the medium's kit on a bulkier body. Wrong: plates floating off the body, plates inside each other so they flicker, a band turning around an arm as it moves, the optics missing or facing backward, undersuit poking through a plate. Over-corrected: so many small plates that the suit reads as noise at 10 m (say which part).
1009. **Against the artwork.** Compare with `docs/art/deep/deep_medium_suit_draft.png`: note the three largest silhouette differences (the next art round). Known: the pack reads as a flat box (its 70-130 mm depth leaves no room for the ridge), the shin's rear is bare, the chevrons stop short of the flank, the heavy's shoulder cap reads as a mushroom.
1010. **At 50 m.** On open ground, tell light, medium and heavy apart at a glance.
1011. **Frame rate.** A full fight with bots: note any drop against `suit_model = body` (criterion 8 is unmeasured; ~4.9k/11.4k/11.6k vertices per suit).
1012. **First person.** The forearm plates are visible and sit on the outside of the arm.
1013. **Debris.** Kill a bot: the pieces are the armoured parts.
1014. **Thrusters.** Jet, dash and ski with each suit; look at the back and the shins: glow and flames come out of recessed nozzles, no ball. The shoulder nozzles open sideways and their flame runs down through the pack wall; the heavy's two overlap. Decide where they go (O8).
1015. **The pack as a whole.** Does the pack, with its ridge, nozzles, stowed guns and arms, read as one piece of equipment that belongs to the suit? Name what looks bolted on.

## GP. 2D capsule world (PLAN-2d-capsule-world merged 2026-10-01 `a9cc4e4`; the compass/minimap slice gate tested; nothing photographed, the scene viewer is 3D only)

1016. **Capsules.** `render_mode = 2d`, host with bots, `suit_model = mesh`, then `body`, then `capsule`. Correct: every suit is a capsule in all three, with weapon boxes and the utility arm drawn; throwing a grenade and grappling still show the arm. Wrong: a stick body or hands in 2D. Over-corrected: weapon boxes or the utility arm gone too.
1017. **Death.** Die in 2D with `death_debris = on`. Correct: the capsule disappears, no pieces. Then switch to 3D (X) and die: pieces as before. Wrong: pieces in 2D, or none in 3D.
1018. **Compass.** In 2D: no compass bar at the bottom. In 3D first and third person: the compass as before. In the 3D backend's side view (if the session allows it): no compass. Wrong: a compass in any slice frame, or missing in 3D first/third person.
1019. **Weapons float.** In 2D, switch weapons and reload. Correct: weapon boxes move through their poses with no arms holding them; nothing looks broken beyond "floating". Wrong: boxes jumping, stuck at the origin, or drawn twice.

## GQ. Respawn flow (PLAN-respawn-flow merged 2026-10-01 `9336f41`; tie-breaker used; killCamSkipDelay, k_gated, afterDeathView, the follow announcement and its centre, and a host-fed gate smoke tested; main.cpp wiring untested; nothing photographed)

Settings: host with bots, `render_mode = 3d`, `kill_cam = true`, `respawn_delay_s = 3` unless stated.

1020. **Gate.** Get killed by a bot and immediately mash W and Escape. Correct: nothing for about 1 s, then W leaves into play on your old spot (countdown) and Escape opens the menu. Wrong: an instant skip. Over-corrected: still stuck after 1.5 s. With `respawn_delay_s = 1.5` the lock is about ½ s; with 1 none.
1021. ("then SPAWN NOW" is now the K/M prompt, §HC.) **Default respawn.** Die and do nothing. Correct: after the kill-cam you are in play on your old spot and loadout with "spawning in …", then SPAWN NOW; any key releases. Wrong: the map screen. Press M on that held body: the map screen opens (pick a new spot, confirm). Press N: the loadout screen.
1022. **No kill-cam.** Jump off the map, and separately die to your own mine; then set `kill_cam = false` and die to a bot. Correct: straight into play on the held body with the countdown, no map flash.
1023. **First join.** Fresh join: the spawn screen as before. Duel elimination still goes to the queue/spectator view.
1024. **Name.** F8 to watch, F7 through the players, click one on the player list, use the number keys; start a replay; get killed (kill-cam). Correct: each switch shows the player's name big and white between the crosshair and the score bar for about 2 s, fading out. Wrong: the name over the score bar or over the KILLCAM label. Over-corrected: so large it covers the target in first person (say at which resolution). Check at 1280x720 and 1920x1080 and take a screenshot (PrintScreen) of the kill-cam and of F8 watching at each: criterion 7's four pictures, never taken.
1025. **Client, held body first.** Repeat 1020-1021 on a joined client; once, touch a camera key (Keypad −) during the kill-cam, then press W after 1 s. Correct: you leave into play on the held body. Wrong: the kill-cam cannot be left (the tie-breaker's case).
1026. (Superseded by §HC: K never opens the spawn screen now.) **K right after a death.** Die, and within the first fraction of a second (before the held body appears) press K after the gate (`respawn_delay_s = 1` makes the gate 0). Correct: the spawn screen with a fresh held re-spawn, no second death on the scoreboard. In play, K during the short grace after a death also opens the spawn screen now (tie-breaker side effect; say if that is wrong).

## GR. Weapon warm-up (PLAN-weapon-warmup merged 2026-10-01 `a77aeea`; spin rule, fire gate, authored gate, laser warm-up, wire round trip and a joined-client spin parity test tested; photographed spin-up/coast/switch at 720p and 1080p, laser tap and hold, heavy mortar draw, `/tmp/unbound_sv/weapon-warmup/`; 2D and a joined client unphotographed)

Settings: host with bots, `render_mode = 3d`, third person, `suit_model = mesh`; repeat 1027-1029 in 2D (`render_mode = 2d`).

1027. **Spin-up per size.** Light with chaingun S, medium with M, heavy with L. Hold fire at a wall. Correct: barrels start turning at once and visibly accelerate; the first tracer leaves after about ¼, ½ and ¾ s; the weapon-row bar fills over that time. Wrong: an instant first shot, or barrels already at full speed. Over-corrected: L feels sluggish enough that you would never pick it (note it; the number is the CSV's).
1028. **Feathering.** At full spin, release for about ¼ s and press again. Correct: fire resumes after about ¼ s, and the bar drops and refills by that much. Then release fully: barrels coast to a stop, the bar empties, then shows full (O2: is a full bar for a cold gun acceptable?).
1029. **Switch.** At full spin switch to another slot and back. Correct: full spin-up again.
1030. **Laser tap.** Medium with a small weapon. Tap V as fast as you can. Correct: no beam, no pointing arm. Hold V: the beam appears after a barely noticeable delay. Wrong: a one-frame flash on a tap. Note whether the arm snapping up reads as a pop.
1031. **Heavy large weapon.** Switch to chaingun L or the mortar. Correct: the laser appears just after the gun is in position; a mortar shot fired during the draw flies dumb (no lob onto the mark), one fired after lobs onto the mark. V still toggles dumb fire.
1032. **Joined client.** Two machines. The joiner holds fire with a chaingun and taps and holds V. Correct: the host sees the joiner's barrels spin up and the beam appear after the delay; no rubber-banding or refused first rounds of the joiner (reviewer_high: a late press-edge datagram can refuse the first in-time round; note how often).

## GS. Large weapons on a rail (PLAN-large-weapon-rail merged 2026-10-01 `2b12a6a`; rail, claw geometry and pose, rest/drawn anchors, clearance with the rail tested; photographed every large weapon at rest, mid-draw, drawn, left profile and −30°, `/tmp/unbound_sv/large-weapon-rail/`; no underside view possible in the viewer)

Settings: 3D, third person, `suit_model = mesh`, heavy.

1033. **Rail and claws.** With each large weapon, orbit (F5 fly) the suit at rest and drawn. Correct: a flat rail under the gun; the arm ends in a broad fixed clamp around it. Wrong: a pistol grip under a large weapon; the hand gripper on a large weapon; claws floating off the rail at level aim. Judge (art critic): the rail does not read as its own part (gun tone, 20 mm) and the claws read narrow — is that acceptable?
1034. **Draw.** Switch to and from the large weapon slowly (`time_scale` 25 %). Correct: the gun slides back through the clamp as it comes forward; the clamp does not open or curl. Over-corrected: the clamp jitters or turns against the gun.
1035. **Hands.** Drawn large weapon with the laser on: the left arm points, the right rests. V (dumb fire): both rest. Neither hand reaches for the gun.
1036. **Medium on the large carrier.** Heavy with chaingun M in the large slot: the hand gripper and the trigger box as before.
1037. **Aim down.** Drawn disc launcher L or ex-tip impaler L, aim 30° down: the claws stand a few cm behind the rail's end (accepted by the plan's reach clause). Does it bother you in play?

## GT. (Aim rule superseded by §GX: per-pod clearance table, 60° cone.) Thruster pods (PLAN-thruster-pods merged 2026-10-01 `6d37528`; layout formulas, aim classes and worked cases, axis clearance over every suit/pod/direction, pod and socket meshes and a stepWorld jet smoke tested; photographed all suits in six jet cases at 720p/1080p plus zooms and first person, `/tmp/unbound_sv/thruster-pods/r3/`)

Settings: `./play`, `suit_model = mesh` (default), `body_motion` default; third person (Z) on port 1; a local roam map; each suit in turn.

1038. **Idle, standing.** Pods glow faintly at rest: mains down; light/medium shoulder pods sideways; heavy top pods up, flank pods sideways; shin pods down and slightly back; ankle pods down. Wrong: a pod inside the pack or floating off it; a collar with no pod. Over-corrected: pods so proud they read as bolted-on balls. Note: pods are flat-lit (lighter than the suit) — acceptable?
1039. **Jet straight up** (right mouse, no direction). Mains, light/medium shoulder pods, heavy flank pods and boot pods fire down; heavy top pods dark. Wrong: a flame through the pack, legs or another pod; a top pod firing. Over-corrected: shin flames nearly horizontal.
1040. **Jet + A, then jet + D.** Only the pods on the side away from travel fire; mains out and down. Wrong: both sides, or a flame crossing under the pack.
1041. **Jet + S** (back and up). Shoulder pods (heavy: top pods) fire forward over the shoulders; mains down. Wrong: shoulder flames through the shoulder caps or helmet (fixed in round 2 for the light — confirm); mains firing forward. Side-on, does the chin-height flame read as a shot?
1042. **Jet + W.** Every pod fires backward. Wrong: a lower main's flame through a raised main (heavy).
1043. **Ski + jet down.** Mains and boots dark; shoulder pods (all heavy shoulder pods) fire up.
1044. **Snap.** Change direction keys quickly while jetting: pods jump between aims (accepted; slew follow-up). Note how distracting.
1045. **Weapon handling (record, do not fail).** Cycle every weapon slot and throw once per suit; note every pod overlapping a carrier arm, the utility or large arm, or a stowed weapon (arm/weapon-stop follow-up).
1046. **At range.** Watch a jetting bot at 50, 100 and 150 m: can you still tell it is jetting? (Flames are now outlet-wide, ~36 mm.) Also the dash: the flash is no longer wider than the normal flame — enough?

## GU. Damage from momentum (PLAN-unify-force-damage merged 2026-10-01 `1e63f1b`, steps 1–5 and 7; κ/P helpers, blast falloff and damage, direct-hit impulse and push, melee, surface impact and crash relations, and a stepWorld force-damage smoke tested; nothing photographed; the loadout-panel step follows as its own section)

Settings: `./play`, local game, map `testbed`, `game_mode = roam`, HUD speed readout on, 1280×720 and 1920×1080. Add bots with `/bot spawn 0 1 l` and `/bot spawn 0 1 h`.

1047. **Chaingun shove.** Hold chaingun L on the light bot from 20 m.
   - Correct: it drifts away noticeably (several m/s after a second of fire) but can still jet back toward you; the heavy barely moves.
   - Wrong: no visible push, or the light is pinned or flung beyond 15 m/s.
   - Over-corrected: you cannot track the light because it leaves your crosshair after a short burst.
1048. **Shuriken and impaler hits.** Hit each bot once with shuriken L, then with an impaler burst.
   - Correct: the light visibly jolts (a few m/s per hit), the heavy flinches.
   - Wrong: no jolt, or the heavy reacts like the light.
1049. **Disc jump.** As the light, disc-jump at your feet with disc S, M and L, then the same as the heavy.
   - Correct: launch height for disc S equals before this plan (push unchanged), and M and L launch the same height but cost more armor.
   - Wrong: a different launch height across sizes.
   - Then fire a disc 2 m beside you (inside half the radius). Correct: full push, unlike the weaker push before.
1050. **Grenade launcher and conc grenade.** Fire grenade launcher S, M and L next to the heavy bot, and throw an impulse grenade at a light carrying nothing.
   - Correct: GL S pushes less than before, GL L slightly more, and the conc still clearly displaces a light.
   - Wrong: the conc no longer moves a light off its line.
1051. **Mortar jump** (heavy). Correct: still lifts you, with a fifth less launch speed than before (about a third less height). Wrong: no lift.
1052. **Falls and walls.** For each suit, ski into a wall head-on at 30, 45 and 55 m/s, then land from a high jet onto flat ground and onto a slope you match.
   - Correct: 30 m/s hurts about 40 % of the armor, 45 m/s about 80 %, and 55 m/s and above kills; at the same speed every suit loses the same share. A matched slope landing is free, and a landing about 30° off the slope at 50 m/s hurts noticeably more than before (by design: the normal impulse counts linearly).
   - Over-corrected: ordinary skiing transitions cost armor.
1053. **Crash.** Ram the heavy bot with the light at 40 m/s. Correct: the light loses clearly more armor than the heavy. Wrong: equal loss, or the heavy loses more.
1054. **Melee.** Blade the light, then the heavy.
   - Correct: same armor loss, shield untouched, the light is knocked about 2 m/s and the heavy barely moves.
   - Shock lance: overcharge plus some armor loss (new), small knock.
1055. **Loadout panels.** At 1280×720 and 1920×1080, open the loadout screen (native) and the browser loadouts tab (`./play --configure`). Compare chaingun L, shuriken L, disc S, grenade launcher L and mortar cards, hover a different weapon into a slot, and switch melee between blade and shock lance and the grenade between explosive, impulse and shock.
   - Correct:
     - each card shows "knockback … N·s" after "per hit", and the preview shows a coloured +/- delta on it;
     - the blade card shows "per hit 200 (armor)" and a knockback line, and the lance adds its shock lines;
     - the grenade block shows "Blast … hp, knockback … N·s, splash … m"; impulse shows half the explosive's hp and twice its knockback, and shock shows "+ shock";
     - both panels read identically.
   - Wrong: a missing or clipped line, the browser and native panels disagreeing, or a blast line that does not change with the payload.
   Also unphotographed: the browser panel and the native preview deltas on the knockback line. Taste (art critic): the "·" draws as a heavy bullet; knockback repeats "per hit" on most cards; the blast line sits as prose after the grenade description.

## GV. (Superseded by §GX for the plates; the helmet, colour and shin-lap steps stand.) Plate redesign (PLAN-plate-redesign-first-pass merged 2026-10-01 `80ed862`; layout relations, chevron, tube shell, keep-outs, overshoot, colours and per-part clauses tested; pictures `/tmp/unbound_sv/plate-redesign/r2/`, `r3/`; known open visual items in ISSUES "Plate-redesign leftovers")

1056. `./play` with default settings in `roam` (team 0), third person (Z), each suit in turn. Walk around it, crouch, stride.
   - Correct: light: scale mail on breast and upper arms, slim bare thighs and waist, small joints, a forearm hull with an elbow point, three shin chevrons over the knee, boots. Medium: chevrons from neck to groin, a four-chevron pauldron, four shin chevrons, shins full width from the side. Plates dull in your own colour; thin glowing lines under each chevron lap; eyes bright.
   - Wrong: undersuit poking through a chevron or the tube, a knee sphere showing through the shin guard, a guard spinning around the leg, the pod intersecting a plate, the grille still there.
   - Over-corrected: the scale mail reads as noise at 10 m, or the glow lines dominate the silhouette; say which part.
1057. A `tdm` match (STATUS "Testing a team mode (tdm) by hand", `game_mode = tdm`), one player per team, plus a teammate if possible: plates in the team colours, every player's own colour in the glowing seams and eyes. Tell friend from foe at 30 m by plate colour alone.
1058. Compare the helmet with `docs/art/deep/deep_medium_suit_draft.png`: name the three largest differences.
1059. Jet and dash with the medium and the heavy and look at the shins from behind: flames leave the boot pods freely; nothing of the tube is burnt through or hidden in the flame.
1060. Hold a small gun and bend the arm (hand-over): the elbow tip stays on the outside of the bend.
1061. A full bot fight: note any frame-rate drop against before this plan.

## GW. Ski field and wall lock (PLAN-ski-and-attach-remodel merged 2026-10-01 `1fb45e5`; ski field functions, step rules incl. hover band, heading, edge, lock, energy, jump, keymap side mode, a bit-identical re-simulation and a lock smoke tested; photographed hover, crouch, round/elliptical/tilted dish; the attach arrow and wall lock never photographed)

Settings: `./play`, local, `game_mode = roam`, map `maps/rolling_hills_1600x1600.fpsmap` (NW speed park: ramp, half-pipe, six yaw-stepped walls, pipe run), `render_mode = 3d`, free heading, HUD speed readout, 1280×720 and 1920×1080. Do every step as light and as heavy.

1062. **Hover and crouch.** Ski on flat ground and on the big ramp.
   - Correct: the skier rides visibly a hand's width above the ground, crouched less than before, the dish under the feet, with no shimmer.
   - Wrong: jitter, sinking into the ground, or a float higher than ~15 cm.
1063. **Downhill and crests.** Omni ski over rolling hills.
   - Correct: you follow the fall line and stay on the ground over small crests instead of popping off; big jumps still fly.
   - Over-corrected: you can never leave the ground at speed.
1064. **Three modes.** At ~20 m/s on flat ground:
   - forward: on rails, a slight bump does not deflect you;
   - forward+side: an arc, little speed lost;
   - side: a braking slide (turns less than forward+side by design, loses the most speed).
   - Wrong: forward turns as much as the side modes.
1065. **Heading rate.** Flick the view 180° while holding forward. Correct: the dish and your path swing round over about 1.5 s, not instantly.
1066. **Half-pipe.** Omni or forward ski through the half-pipe and the pipe run.
   - Correct: you go up and around on momentum, never stick horizontally, and take no damage on the curve.
   - Wrong: locking or sticking without pressing the side key.
1067. **Wall-run.** Approach each of the six walls, ski held, and press the side key toward the wall.
   - Correct: you lock and run horizontally. Slow, the energy bar drains; fast (above ~10 m/s), it barely drains. Pressing the away key drops you off.
   - With the pool empty: you slide down the wall.
   - The arrow shows when near, and also while locked.
1068. **Wall to wall.** Lock on one wall, jump. Correct: you leave perpendicular to the wall toward the opposite one. Judge whether the 1.4 s jump cooldown is too long for rhythm (a known limit, outside this plan).
1069. **More than half pipe.** Locked, carry speed up the pipe's curve. Correct: you are not held back from going over the top.
1070. **Mapper modes.** Set `attach_mode = hold`, then `toggle`, and confirm both still work with the attach and ski bindings as before.
1071. **Lock edge cases.** Locked on a wall at rest, press and release S, and swing the view along the wall: does the slide during the heading turn bother you (decision kept 2026-10-01)? Drain the pool while locked: you slide and cannot jet out (no regen while the lock holds). Ski beside a wall at ground level: the arrow appears only within ~10 cm (the floor hides the wall).

## GX. (Cups replaced by housings and the pods' heading fixed in §HE; judge pods there.) Plate second pass and orb thrusters (PLAN-plate-redesign-second-pass merged 2026-10-03 `6a4dd0f`; scale-mail run and lap clauses, surface chevrons, faceted chevrons, cushion pack, clearance cells/table/aim incl. mirror and criteria 6-8 tested; pictures `generated/sv/plate-redesign-second-pass/r2/`; known visual leftovers in ISSUES "Plate-second-pass leftovers")

Settings: `./play`, defaults (`suit_model = mesh`), `roam` (team 0), third person (Z), each suit in turn, unless stated.

1072. **On top, not thinner.** Stand, walk, crouch and stride with each suit. Correct: legs, arms and shins as thick as in `suit_model = body` or thicker, plates sitting on them; the light has bare upper arms and thighs, a 2-chevron shoulder cap, straps over the shoulders into a band across the upper breast, a bare waist; the medium and heavy are covered in small lapping chevron scales from neck to ankle (not joints, hands, feet, helmet) under the chest cascade, 4-chevron pauldron, forearm hull and shin chevrons; on every stack the lower chevron sits further out with a thin glow on its upper edge. Wrong: undersuit poking through scales or plates, an upper chevron outside the lower, plates flickering inside each other, a hip ball smaller than the thigh, the black open shin back (ISSUES (a)). Over-corrected: medium/heavy limbs look inflated (say which part, how much), or the scales read as noise at 10 m.
1073. **Round things are round.** First person, look down at the forearms; third person, the helmet from front and side at 2 m, then joints and pods. Correct: smooth silhouettes and shading on the dome, joints and orbs; plates crisp-edged. Wrong: visible facets on the dome or the orbs; slivers at the heavy's elbow end.
1074. **Pack and straps.** From behind and three-quarter, also from your normal chase camera height. Correct: the pack reads as part of the suit (curved shell, a chevron spine, straps over the shoulders, pods in cups on its corners), not a box strapped on. Wrong: a flat slab; the spine invisible from the chase camera (ISSUES (f)); straps reading as whiskers at the neck from the side (ISSUES (c)).
1075. **Thrusters.** Jet straight up, then jet while moving W, A, S, D, dash, thrust down. Correct: every orb turns its glowing cut-out away from the thrust and the flame leaves the cut-out; in the up case mains and shoulder pods (heavy: flank pods) fire straight down past pack and legs, mirrored left and right (the heavy's raised mains about 9° back is known); jet + back: mains down-forward, shoulder pods forward-down, all firing (60° cone, developer); a pod that cannot point within 60° of the wanted direction stays dark at rest; a flame brushing an edge or limb is accepted. Wrong: a flame through pack, torso or head standing; a flame not from the cut-out; a shoulder pod firing into the pack on a sideways jet. Over-corrected: so many pods dark that a jetting suit does not read as jetting at 30 m; the heavy's sideways fan of crossing flames reads as noise (taste call).
1076. **Clipping in motion.** Hand-over, steep aim up/down, ski crouch. Some clipping in extreme poses is accepted; note any visible in normal play.
1077. **Friend or foe.** A `tdm` match, a teammate and an enemy at 30 m and 50 m: tell them apart.
1078. **Frame rate and start-up.** Host with 16 bots, all heavy if the loadout allows. Note the frame rate against `suit_model = body`, and whether start-up to the first 3D frame is noticeably slower (the heavy is ≈ 50 k vertices; the clearance tables take ~36 ms at start).

## GY. Sound engine (PLAN-sound-design-pass merged 2026-10-03 `e6c51b4`; spatial/Doppler math, synthesis, cue table, voice budget, mixer epochs and tape, bounce events, k_damage_taken, host record feed and a busy-world mixer smoke tested; nothing heard by an agent)

All with headphones, `master_volume_percent` default, 3D view.

1079. **Placement (host).** server config `bots = 6`, `game_mode = tdm`, `./play --host`. Correct: bots' shots and explosions get quieter with distance and come from their side; your own shots stay centred; a disc you fire far away explodes faint. Wrong: everything equally loud and centred (the old defect).
1080. **Doppler.** Ski at > 60 m/s past a bot that fires a chaingun at you, and stand still while a disc flies past. Correct: pitch drops noticeably as sources pass; never a squeal or a click. Over-corrected: a siren-like octave jump on slow passes (report; tuning `k_doppler_exaggeration`).
1081. **Chaingun.** Heavy suit, large chaingun, hold fire 3 s, release, repeat; then medium suit with chaingun M and light with S. Correct: the spin sound rises exactly as the barrels spin up in the sim (~0.75 s L, ~0.5 s M, ~0.25 s S), the first shot falls where the spin sound reaches full, it holds while firing and winds down as the sim spins down; on L two slightly beating rotors; the per-shot sound reads as a fast minigun rattle, not a smear. Also on a joiner watching another heavy fire: same wind-up.
1082. **Many rounds.** `bots = 7`, `max_players = 8`, plus a joined second player holding fire with a large chaingun past you; stand in the crossfire. Correct: whiz-bys from several directions, explosions and your hit sounds stay audible over the rattle; no crackle or dropouts.
1083. **Hit duo.** `./play --host` on one machine, `./play --connect <ip>` on another with 50-150 ms ping. On the joiner, hit a bot with a disc and with a chaingun. Correct: thump at once, pling one round-trip later, and the gap grows audibly when the ping is raised (e.g. a server further away); a chaingun stream gives a thump train and a pling train offset by the ping, each hit a clean onset, not a smear; a predicted hit the host rejects gives a lone thump. On the host: thump and pling together, heard as one chord, never as a clash.
1084. **Getting hit.** Take a chaingun graze, a direct disc and a near-lethal mortar; fall from a height onto flat ground; ski into another player. Correct: louder, longer, harsher with severity; fall and crash give an "oomph", not the hit sound; same on the joiner.
1085. **Bounces.** Bouncy grenades onto rock and onto a structure, a thrown flag against a wall, a hover mine before it settles. Correct: one tock per bounce, louder for harder bounces, silent once rolling. On a joiner: your own grenade's bounces with no delay; another player's grenade bounces where it visibly bounces.
1086. **Loops.** Ski on a long slope, ride an attach face (structure map), dash into overcharge (and get shocked). Correct: low warm ski hum, steady attach hum without breaks over 10 s, a low electric buzz while overcharged; jet noise as before.
1087. **Flags.** `game_mode = ctf` on a map with flag stands: grab, drop (die carrying), throw, capture. Correct: rising swoosh, falling swoosh (also for a throw), fanfare; centred.
1088. **Replay tape.** Record 2 minutes with fights (`./play --host`, F9), `./play --replay replays/<file>`. Keypad − to 50 %, 25 %, 5 %: lower and slower, a sound already playing bends with the key press. Keep pressing into −5 %… −100 %: explosions swell backwards and end as the fireball collapses, fire rattles reversed. Keypad / mid-explosion: silence; again: the explosion continues. Right (jump): instant silence, no stuck sounds. Keypad + to 400 %: high, short, no pile-up. Wrong: doubled sounds after a direction change, sounds that keep playing after a jump.
1089. **Spooling.** Join with `spectator_rewind_buffer = true`, watch, Left to rewind, End to go live: the switch cuts old sounds cleanly both ways.
1090. **Windows.** Steps 1079, 1081 and 1088 on the Windows portable build (`WINDOWS.md`): same result, no extra latency.

## GZ. Ski board visuals and the lock line (PLAN-ski-board-visuals merged 2026-10-03 `c720a28`; ski_preparing/ski_lock_assisting, lean and sole frame, lens/lift/fit/blend, steadying demand, tilt, config, lock clearance and 11b incl. terrain plane and terrain half pipe, a stepWorld smoke tested; pictures `generated/sv/ski-board-visuals/r3/`)

Settings: `./play`, map with a vertical wall (any map with a structure wall or a trough), each suit in turn, `graphics` `body_motion = on`, `first_person_tilt_percent = 33`.

1091. **Lens on flat ground.** Ski (hold ski) across flat ground in third person, then look at the board from the side and from above.
   - Correct: a thin translucent lens between the soles and the ground, round when no key is held and a long board along the heading with a direction key held. The soles are visible on top of it.
   - Wrong: the soles are hidden in a bowl ("ankle-deep"), the lens floats a hand above the ground, or it is opaque.
   - Over-corrected: the lens is so thin it disappears edge-on.
1092. **Landing preparation.** Jump or jet up about 5 m, hold ski while falling.
   - Correct: the body drops into its crouch and straightens out of the flight lean just before touchdown (about 1 m), so it lands already crouched.
   - Wrong: the crouch only after landing, or crouching while still high above the ground or while rising.
1093. (Lean direction superseded by §HB 1105; the capsule, jets-not-into-the-wall and hands checks stand.) **Wall lock lean, third person.** Ski at a steep wall, attach (side key toward the wall), run along it.
   - Correct: the body leans slightly (10°) into the wall and stays over its hit capsule. The feet roll much further onto a board tilted 45° toward the wall, long along the wall. The pack and shin jets fire down and away from the wall (orthogonal to the board), visibly pressing the suit up and into the wall while holding height. They go out when you jet manually (the normal jet flames take over) or when energy runs out.
   - Wrong: an upright body, a board flat against the wall, no jets, jets pointing into the wall, or any part of the suit inside the wall.
   - Also wrong: the drawn legs or board visibly beside the hit capsule. Check by shooting the legs from another client: hits must land where the legs are drawn.
   - Judge: do the rolled ankles under a nearly upright body read as carving, or as broken ankles? Is the snap of the board back to the wall cushion when the lock ends acceptable?
1094. **Hands while locked (P1).** Same as 3 with the pistol, then the chaingun.
   - Expected and accepted: the hands may leave the grip or the gun may touch the body while locked.
   - Report it if it looks broken rather than strained.
1095. (Roll direction superseded by §HB 1106: it now rolls away from the wall.) **First-person tilt.** First person, lock on a wall looking along it.
   - Correct at 33 %: the horizon rolls about 15° toward the wall, smoothly over about a third of a second, and back when the lock ends.
   - Turn to look at the wall: the roll fades to 0.
   - Set `first_person_tilt_percent = 0` live in the settings: no roll. At 100: a 45° roll (the board's).
   - Strafing in the air never rolls the view.
   - Wrong: roll in third person, roll while flying, a jump in roll, or the crosshair leaving the centre.
1096. **Remote view.** Host plus a joined client: on the other screen, a remote skier's landing crouch, lock lean and steadying jets show the same as on the owner's screen.
1097. **Lock line and half pipes (D13/D14).** Ski at a structure wall low over the floor: the lock only forms once the 45° board's low edge fits above the ground; ride along a wall where the floor rises: the lock line rises with it, no snap. Then ride a terrain half pipe and a structure pipe: both still lock from the floor. Wrong: no lock on a half pipe; the board's low edge through the floor; a sudden jump when passing from a terrain face onto a wall.
1098. **Board over dips.** Ski through a trough and over small dips: the board stays whole above the ground, the knees bend deeper and recover smoothly; note any dip where the board still clips (the knee range is 25 % of the leg; deeper dips belong to a later "physics of skiing" pass).

## HA. Landings and dashes (PLAN-landing-and-dash-balance merged 2026-10-03 `93cf2f0`; kept-energy curve, landing hitpoints, the two resolvers, same share per suit through `stepWorld`, angle order, 4/5 dash cost and suit order (static_asserts), dash while overcharged tested; nothing drawn changes)

1099. **Shallow landing at speed.** `./play --host`, `rolling_hills_1600x1600`, light suit. Ski down a long slope to over 200 km/h, jet up, land on a down-slope at a shallow angle.
   - Correct: speed kept, armor drops at most a sliver.
   - Wrong: a chunk of armor gone.
1100. **Straight fall.** Fly straight up 150 m and fall without jets.
   - Correct: you crater or nearly so.
   - Over-corrected: you survive a 150 m straight fall unharmed.
1101. **Same share per suit.** Repeat 1099 and 1100 with the heavy. Correct: the share of armor lost matches the light's for the same landing.
1102. **Everyday movement.** Standing hops, walking off a 2 m ledge, a 10 m drop.
   - Correct: no visible armor change for hops and the ledge. The 10 m drop lands at about 14 m/s and costs about 0.6 % (heavy about 21 hp); judge whether that is visible and acceptable.
   - Also note: running head-on into a wall or the map edge at run speed now costs 1 hp (medium) to 4 hp (heavy) per bump, since there is no dead zone.
1103. **One dash per bar.** Each suit, full energy, dash (double-tap jet with a direction).
   - Correct: one dash empties the bar to about a fifth; the light's bar is ready again in about 3.2 s (1.6 s overcharge plus 1.6 s regen), the heavy needs about 6.4 s; the light dashes visibly more often, each weaker than the heavy's.
   - Wrong: two dashes from one full bar.
1104. **Dash consequences (developer to judge, run log O1).** (a) Heavy, dash head-on into a wall: it costs about 13-19 % armor in one hit. Fair, or should dashes be exempt? (b) After every dash the arm is inert for the overcharge (1.6 / 2.1 / 3.2 s): no throw, grapple or arm-slot fire, and a flag carrier with `dash_while_carrying = true` drops the flag. Acceptable?

## HB. Mirrored lock lean and the 1 km laser (PLAN-ski-lock-lean-and-laser-range merged 2026-10-03 `8101184`; lean away from the face, sole on the face side, roll sign, promise G with its +1° failure, exhaust, outer-edge clearance, a 700 m ballistic mark and a wall-lock determinism smoke tested; pictures `generated/sv/ski-lock-lean/r0/` (wall lock, every suit, 720p/1080p), `r1/` top views; the laser at range never photographed)

1105. **Lock lean, third person.** `./play --host`, testbed map, each suit. Ski into a structure wall (hold attach) and ride it in third person (`bind_toggle_view`).
   - Correct: the board lies against the wall with its sole facing it; the body hangs slightly (about 7°) out from the wall; the jets fire down and away from the wall; no part of the board inside the wall.
   - Wrong: the head toward the wall (old direction); the board inside the wall.
   - Over-corrected: the body visibly tilted far from the wall, or the feet outside the capsule.
   - Judge (art critic, taste): from the open floor the board now shows its full glowing top face (the heavy's about twice the suit's width over the shins), and a second, larger translucent teal lobe of the lens sits on the open side. Acceptable, or should the board read smaller from the open side?
1106. **First-person roll.** `first_person_tilt_percent` 33, lock on a wall looking along it. Correct: the horizon rolls about 15° away from the wall (the other way than before). Confirm it feels right.
1107. **Laser at 1 km.** Heavy with chaingun L on `rolling_hills_1600x1600`. Stand still, aim the laser near level at terrain or a structure 600-900 m away, fire a 2 s burst.
   - Correct: the beam reaches it, the dot sits there and the tracers converge on the dot.
   - Wrong: the beam ends in the air at 500 m, or the rounds pass beside the dot.

## HC. Spawn loop and death cameras (PLAN-spawn-loop-and-death-camera merged 2026-10-03 `39a81b7`; K/M classifier and release rules, kill-cam lead, death causes and viewer, zoom poses, prompt text and blink, spawn-screen exit rule, nag blink, drag arrow geometry, local-death tracker, pending kill-cam rule and a host/joiner smoke tested; main.cpp wiring untested; photographed only the Settings button)

Settings: `./play --host`, then a second client `./play --connect 127.0.0.1`, testbed, `respawn_delay_s = 3`, `kill_cam = true`, `spectator_rewind_buffer = true`.

1108. **Join.** Join on the second client.
   - Correct: the spawn screen; Escape and M only nag (blinking own zones, "SELECT A SPAWN POSITION" after team and loadout); the Settings button opens the menu.
   - Then pick team, loadout and spot. Correct: an arrow (not dots) follows the drag, in 3D and in 2D (`render_mode = 2d`); judge its contrast on bright terrain and dark zone fills.
   - Judge (art critic, taste): the Settings button has the same fill as F1/F8 and no key hint inside a panel titled "Loadout"; does it read as the game menu?
1109. **Killed.** Get killed by the host.
   - Correct: 2 s of the host's view, the K/M prompt with "spawning in …" counting down then "ready" (never "spawning in 0.0 s"), then the held body. Judge: are the keycaps and countdown readable over a busy kill-cam frame?
   - Press K before the timer ends. Correct: the release when ready, no spawn screen.
1110. **Rewind.** Rewind in a kill-cam with the playback keys. Correct: the K/M prompt blinks.
1111. **Crater.** Fall to death (fly high, cut jets). Correct: your own last 2 s, then the camera looks down at the impact point and glides up to the map top view over ~4 s; any key (after 1 s) or K puts you back on your spot.
1112. **K alive.** Press K while alive. Correct: an immediate zoom-out from where you stood, no spawn screen; M opens the spawn screen at any point.
1113. **M while dead.** On the spawn screen while dead with a spot: M and Escape return to the capsule without restarting the countdown. Press M within the first 0.3 s after a death: the spawn screen stays up (a late kill-cam does not throw you out).
1114. **Short delay.** `respawn_delay_s = 1` (host). Correct: no replays; crater and K zoom at once; any key releases at once.
1115. **Local play.** `./play`: falls and K zoom out; kills by bots land in play at once (no buffer).

## HD. Weapon readiness (PLAN-weapon-readiness merged 2026-10-03 `fe5adb6`; arm-slot draw and grapple spin-up through the sim and authored gates, stow progress, every pose reader on the stow, the side-arm aft-member carry, grapple ready weight, launcher endpoints and clearance sweep, the row fill and readiness functions tested; pictures `generated/sv/weapon-readiness/r2/` (merged state), the grey drawn on screen only by picture)

Settings: `./play --host`, testbed.

1116. **Chaingun spin-up.** Heavy with chaingun L current, standing. Correct: its row is fully grey; holding fire clears the grey left to right over 0.75 s; releasing brings it back from the right; the yellow bar flickers while firing (accepted). Wrong: grey on a holstered chaingun's row.
1117. **Arm-slot deploy.** Light with a railgun in the arm slot: switch to it. Correct: the arm row greys and clears over 0.5 s, the railgun's own colour left of the grey edge and no white bar; the utility arm swings the railgun out over the same 0.5 s while the hand gun is on the back after ~0.15 s; the first shot only once the grey is gone. Wrong: the hand gun lingering for 0.5 s. Repeat with a pistol in the arm slot: no bar outside the row.
1118. **Side-arm draw.** Any suit with a small or medium gun drawn: switch to the side arm. Correct: the side arm is in the hand at once; the gun goes to the back along its flank and hip on one robotic arm over ~0.15 s with no hand on it; no frame shows it hovering without a holder at normal speed. Wrong: the gun snapping onto the back in 20 ms. Note whether it looks half-unfolded on the way (ISSUES "Weapon-readiness leftovers" (a)).
1119. **Grapple.** Tap the arm key. Correct: the launcher swings up around the shoulder (behind, then above) and fires after 0.5 s; while attached it stays up; after a miss it sinks back the same way over the last 0.4 s of the line; cutting an attached cord drops it to the hang at once (accepted). Wrong: firing before 0.5 s; the launcher through the head. Note whether the cord end stays in the air while the launcher sinks (ISSUES (b)).
1120. **Grenade charge.** The arm row greys and clears over 0.5 s; no white charge bar.

## HE. Thruster housings (PLAN-thruster-housings merged 2026-10-04 `e38e08b`; rigid ride of every pod on its part for any aim and motion, housing solid, own-housing clearance, surface nets, housing meshes and shin keep-outs tested; pictures `/tmp/unbound_sv/thruster-housings/` (`r1_close_d/`, `r1_pods_a/` merged state); medium and heavy yokes, a remote agent and a mouse sweep never photographed)

Settings: `./play --host`, `configs/default.graphics.cfg` defaults (`suit_model = mesh`, `body_motion = on`), 1920×1080.

1121. **Pods stay attached.** For light, then medium, then heavy (loadout screen), press Z for third person. Strafe in a circle while sweeping the mouse left and right, then jet up and fly sideways. Correct: every pod stays fixed to the pack and shins like the pack itself; the glowing cut-outs turn with the thrust. Wrong: pods slide around the body or lag the torso when you turn or the aim point changes distance. Over-corrected: pods glued facing one way and never swivelling.
1122. **Housings close up.** Same suits, standing, orbit the third-person camera close (wheel to dolly in). Correct: mains sit half sunk in one pan under the pack; boot pods sit in nacelles on the shins (heavy also at the outer ankles), the shin plates meeting the collar all round; shoulder pods hang in a fork whose arms grow out of the pack (look hardest at the medium's and heavy's yokes, never photographed). Housings in the armour colour, orbs darker. Wrong: an orb floating in front of its housing, housing surface showing through an orb, a gap or dark slit between housing and pack or shin armour. Over-corrected: orbs buried so deep the cut-out hides. Note whether the heavy's pan reads as one pan or as stepped boxes.
1123. **Jetting.** Jet straight up, then jet forward at full speed. Correct: the inner mains fire straight down, the shoulder pods fire down, the suit reads as jetting; going forward the mains tilt back less than before and no flame starts inside a housing. Wrong: whole groups dark in the up case. Over-corrected: flames passing through housings. Also judge run log 2026-10-04 O1: in forward flight the light and medium shoulder pods stay dark; does the light still read as driving forward?
1124. **Remote suits.** Spectate another player (Keypad 3, third person) doing the same. Pods stay attached on remote suits too.

## HF. Weapon arms on rails (PLAN-weapon-arm-rails merged 2026-10-04 `80092c6`; rail engagement by carrier, rail-arm rule through the draw, rest reach, promised no-snap cases, steady roll, grapple and impaler rails, and a heavy draw smoke through `stepWorld` tested; pictures `/tmp/unbound_sv/weapon-arm-rails/` (`r1/a_front`, `r1/f_front`, `r3/c_front` front views); first person never photographed)

Settings: `./play --host`, graphics `body_motion = on` (default), third person (Z). Loadout screen: arm item "weapon" with the arm weapon named in each step, or "grapple". Draw the arm slot with F; switch back with 1–4. Accepted until the modelling redesign pass (ISSUES "Weapon-arm-rails leftovers"): the arm cuts into the gun mid-draw, small arm-slot guns hang out of the claws' reach when drawn at level aim.

1125. **Light railgun.** Press F, then 1, several times; look from the side, behind and front. Correct: the railgun swings from the back to over the right shoulder as before and rolls steadily (no half-turn flip in one frame); the arm rises outside the helmet; the claws end under the rail. Wrong: the elbow snaps across in one frame; the gun flips its roll; the claws inside the head. Over-corrected: the arm loops wide beyond the right shoulder.
1126. **Medium pistol, then chaingun S.** The same. The arm-slot pistol shows a broad flat rail and no trigger grip; the side-arm pistol (key 1) keeps its trigger grip. Judge (run log O3): does the drawn pistol hanging above its open claws read acceptably until the redesign, or should it be reopened? Does the rail read as a mounting plate?
1127. **Heavy railgun and mortar.** Draw each at level aim, then looking 30° down and 30° up. Correct: both arms follow mirrored rules (large arm on the left); the mortar's motion is as before; the large arm rises outside the helmet to the mortar's underside; at +30° the railgun's rail sits in the claws. Wrong: the mortar path changed; an elbow jumps; a fast swing at the end of the draw (heavy railgun is a named 10.9° case, report if visible).
1128. **Heavy, chaingun M and disc launcher M.** Equip the one on the large carrier (disc launcher M): it rides the large arm's claws on a rail, no trigger grip. Looking slightly up, the claws close on it; at level aim they stop just short.
1129. **Grapple, any suit.** Hold F, cast, release. Correct: the launcher swings on its three legs as before but rolls steadily, shows a rail, and the claws ride it without the elbow snapping. Known: the arm cuts into the launcher mid-swing (up to 39 mm on the light); on medium and heavy the drawn launcher is out of reach at level aim.
1130. **First person.** Each suit with the arm railgun: draw it. The claws and arm cover no more of the view than the old hand gripper did.

## HG. Mannequin skeleton (PLAN-mannequin-skeleton merged 2026-10-05 `6b21e70`; parts, solids, layers, overlap search, eye orbs, mesh cell and budget, a three-suit stepWorld smoke tested; pictures `/tmp/unbound_sv/mannequin-skeleton/r3/` (720p, scene viewer bots in grey); a coloured player in game, first person and a blue/green player colour never photographed)

Settings: `./play --host`, graphics `suit_model = body`, third person (Z). Accepted until step 4 (ISSUES "Mannequin-skeleton leftovers"): helmet and jaw shape, heavy neck, ball hands, mesh-mode eye orbs in front of the helmet.

1131. **Joint colour.** Walk past a medium and a heavy bot at 2-5 m, side and front. Correct: the joints show only a narrow ring of the player colour where the ball meets the limb. Wrong: pink hip and shoulder pads, jagged blotches at the knee in stride. Over-corrected: no player colour anywhere on the body.
1132. **Eye orbs.** Set a blue, then a green player colour; look at your own suit and a bot at 2 m and at 10 m. Correct: four orbs in the player's hue, a little brighter than the helmet. Wrong: white dots at 10 m. Over-corrected: dark orbs that do not glow.
1133. **Proportions in play.** Line up the three suits (bots) and walk, ski and look +-89 deg. Correct: lean light, muscular medium, massive heavy; feet on the ground; slimmer limbs than the helmet suggests is fine. Wrong: feet sunk or floating, a limb passing through the body while walking or skiing.
1134. **Throw spawn (run log O1).** Throw a grenade standing and skiing with each suit. Correct: it leaves from the pack as before. Wrong: it spawns inside the body or visibly lower than the hand.
1135. **Rest arms (PLAN-joint-limits, `b955e4a`).** Stand each suit (bots and own suit in third person) with the default loadout. Correct: the arms hang relaxed with the hands just clear of the hips and belt; a thin player-colour ring at each elbow, steady while walking. Wrong: hands sunk in the hips; elbow speckle or flicker. Over-corrected: a stiff A-pose with the arms flared out at the shoulder. Judge (ISSUES "Joint-limits leftovers" (f)): is the elbow hint thin enough, or should it go thinner once the mesh allows it?
1136. **Thruster orbs at rest (PLAN-thruster-orbs, `f1f4cc6`).** Each suit, `suit_model = body`, third person, standing. Correct: free orbs on the back, hips (heavy) and ankles, no housings; the dishes glow faintly teal, readable at 2 m, calm at 8 m; the pack a slim slab on the back. Wrong: bright cyan sparkles at 8 m; orbs floating far from the body; the pack hovering or sunk. Over-corrected: dishes invisible up close.
1137. **Jetting in every direction.** Fly with each suit (Space plus WASD, look up/down). Correct: the orbs facing away from the thrust light up and the flames point away from the movement; no flame passes through the body. Known (ISSUES "Thruster-orbs leftovers" (b)): jetting back while rising on medium/heavy lights only the ankle orbs; a medium ankle flame may rise up-back while striding. Report how it reads.
1138. **Medium from behind with the default loadout.** Correct: the upper main orbs are visible and fire clear. Known wrong (b): the stowed gun covers them and flames come out of the gun. Judge whether this needs a fix before PLAN-thruster-layout.
1139. **Grenades straight down.** Each suit, look fully down and throw a grenade, then at about −45°. Correct at −45°: it leaves the hand and falls clear. Known (d), pre-existing: thrown steeper than about −62° (heavy) / −71° (medium) / −78° (light) the round can hit its own thrower when the grace ends. Report whether that is noticeable.
1140. **Thruster layout (PLAN-thruster-layout, `7d3eb97`).** Each suit, jet in every direction incl. diagonals down-back-inward, and hover while leaning forward. Correct: no flame through another orb or the body; the light still fires when hovering leaned forward; the orb cluster sits close to the back. Wrong: a flame through a hip orb on the heavy (down-back-inward); the light dark while hovering leaned. Judge: the heavy's hip orbs in profile (ISSUES "Thruster-layout leftovers" (a), they float behind the waist until step 4's struts) and the light shoulder orbs 22 mm outside the shoulder line.

## HH. Utility-arm layout (PLAN-utility-arm-layout merged 2026-10-06 `26420d7`; layout model, violation predicates, reproducible search, hand-over clearance and a stepWorld draw smoke tested; pictures `/tmp/unbound_sv/utility-arm-layout/r3/`, `r4/`, `extra/`; the draw motion is plan 3b)

Settings: `./play --host`, map `testbed`, `suit_model = body`, third person, a second client watching, 1280×720. Loadouts: light `melee,pistol,chaingun_s,none,none,railgun`; medium `melee,pistol,chaingun_s,disc_launcher_m,none,railgun`; heavy `melee,shotgun,chaingun_s,disc_launcher_m,mortar,railgun`. Known (ISSUES "Utility-arm-layout leftovers" (a)): the arm clips the head at steep pitches (light worst at +70/+80); the light's elbow snaps near −88.

1141. **Stowed arm gun.** Stand still, orbit the camera. Correct: the arm gun stands muzzle up behind the pack, clear of stows, head, orbs and (heavy) the other hanging gun; the railgun visibly shorter. Wrong: a gun or arm inside the pack, a stow, an orb or the helmet; a gun off the claws. Over-corrected: it hangs so far back or high it reads detached. Judge the idle arm silhouette above the head (medium, heavy).
1142. **Drawn arm gun across pitch.** Draw (arm slot; heavy also the large slot) and look slowly from straight down to straight up. Correct: the claws on the rail at every pitch, the gun points down in front at straight down. Known wrong: arm through the helmet at steep up on the light, an elbow jump near straight down. Report how often a player would see it.
1143. **Hand-over at the right hip.** Switch to the small gun, then the medium gun (medium, heavy); watch the right hip mid-switch. Correct: the gun hangs muzzle down beside the right hip, grip back, slightly ahead, outside the thigh. Wrong: inside the thigh or hip; the medium gun still going to the left flank.
1144. **Heavy firing at steep aims.** Fire the chaingun M and the impaler L steeply up and down. Correct: no gun part enters the torso.
1145. **Arm-gun ready and stow (PLAN-arm-weapon-ready, `697ffa3`).** Same settings as §HH. Draw and stow the arm gun (and the heavy's large slot) at level, +89 and −89, from the side and behind. Correct: one smooth 400 ms glide on the rail, up behind the head and forward over the top, no snap, no sideways swing; at −89 the gun tips over and points down in front of the shoulder. Wrong: a jump, the gun lying across the shoulders at −89, the gun or arm through the helmet. Known (ISSUES "Arm-weapon-ready leftovers" (a)): the medium's railgun through the helmet crown at −89; arm against the light's head mid-draw.
1146. **Heavy lockstep switch.** Switch directly between the mortar and the railgun at level and −89. Correct: one stows while the other draws, no contact. Judge the side view (looks tangled; ~0.5 m apart from behind).
1147. **Light first motion.** Light with the chaingun stowed, draw the railgun from the hang. Judge whether the graze against the stowed chaingun (zero-margin hang) is visible at play distance.
1148. **Mesh mode anatomy (PLAN-anatomy-mesh, `e1c005d`).** `suit_model = mesh`, third person, each suit; toggle `mesh_armor` off and on. Correct: armour off shows a dark muscled undersuit (pecs, glutes, calves at 2-3 m) and hands; armour on is unchanged elsewhere. Judge: do muscles read at play distance; does the pelvis still read as trunks; is the medium V-taper visible.
1149. **Helmet.** Look at each suit's head from front, side and back at 1.5-3 m. Correct: a team-colour helmet with a chin guard, a secondary-tone brow over the optics row, cheek plates and a crest; 6 optics on the light, 8 on medium and heavy, sitting on the helmet. Wrong: a bare egg, optics floating in front, a black helmet. Judge the crest (faint) and the colour of the crest and chin plates (ISSUES "Anatomy-mesh leftovers" (b)).
1150. **Hands in first person.** Mesh mode, each slot. Correct: a blocky gloved hand on the grip, fingers visible on the off-hand. Never photographed.
1151. **Mesh-mode robot arms (PLAN-utility-arm-mesh, `74e7ef0`).** `suit_model = mesh`, each suit; draw and stow the arm gun, throw a grenade, place a marker and a protector, carry a flag; heavy also the large slot. Correct: the arms are armour-coloured sleeves with thin glowing lips and dark joint balls, the gripper closes on each item, claws on the rail; nothing detaches or flickers. Wrong: grey cylinders or boxes (fallback), lips crawling in motion, a gripper floating off an item. The protector was never photographed.
1152. **Body proportions (PLAN-body-proportions, `3c97737`).** Each suit in body and mesh mode (armour off too), front, side, back at 2-3 m; look fully down and up. Correct: light lean, medium a clear V, heavy broad-shouldered and thick-waisted with shoulders wider than hips; no groove at the waist from the side. Judge (ISSUES "Body-proportions leftovers" (a)): the pelvis leotard read, the waist band, the heavy's thin legs.
1153. **Look pitch (PLAN-look-pitch, `afcd8e3`).** Each suit, first person, look slowly from straight up to straight down, standing, walking, skiing. Correct: the view comes from the head (no pack, no inside of the body or helmet), the crosshair stays where the shots land, the camera moves with the head without lag. Known (ISSUES "Look-pitch leftovers" (a)): below about −60° the arms and some guns cover the lower view and on light/medium the left forearm covers the crosshair; below −74° the head stops following. Also third person: the bend reads as looking down, the lean as looking up. Replays recorded before `afcd8e3` no longer play.
1154. **Compact pods (PLAN-compact-pods, `0890a65`).** Each suit in third person, mesh model, jet in every direction standing, then lean back (look +89) and jet backward. Correct: each shoulder orb rests on its shoulder on a strut into the back, the fork turns with the orb, mains sit in pans low on the pack, ankle pans on the heels, no flame from a stowed gun on light/medium; leaning back the forward flame goes dark and the mains fire down-forward (by design, O21). Wrong: floating orbs, a flame through its own strut or yoke, a strut visibly crossing to the other side. Over-corrected: orbs sunk into the shoulder. Known (ISSUES "Compact-pods leftovers"): the struts cross behind the neck (hidden by the carrier tube), forks hard to see, heavy flames through its stowed guns.

## HI. Midair (PLAN-add-midair merged 2026-10-07 `06f50d1`; rule, struck_agent, juggling triggers, kill attribution, stats, codec, hitConfirmFor, cue relations and a GameServer smoke tested; audio and the feed line never heard or seen in game)

Settings for all: server `map_path = maps/rolling_hills.fpsmap`, `game_mode = roam`, `bots = 2`, `friendly_fire = 0`; loadout medium suit, disc launcher M, chaingun M, railgun in the arm slot; 1920x1080; headphones.

1155. **Juggle, local.** `./play`. Disc at a standing bot's feet, then a second disc at the ground under it while it flies, then a direct disc while it is airborne. Correct: pling, pling, then thump + a distinct bright "ka-tching" (click, then ring), no pling. A direct disc on a standing bot, and chaingun or railgun on a flying bot: pling only. Wrong: ka-tching on a ground splash, on a standing or ski-hovering target, or on chaingun/railgun; pling and ka-tching together; the ka-tching placed in a direction (it must be centred). Over-corrected: so loud or long it masks the next shot or the hurt cue.
1156. **Kill line.** Kill a flying bot with a direct disc, or with the blast of a disc that struck it. Correct: "guy midaired bot_light with Disc Launcher M", same colours as the killed line. A ground splash that kills a flying bot, and a kill of a standing bot, read "killed"; a fall reads "k-ed out". Repeat at 1280x720: the midaired line fits like the killed line (the right-edge clip of long lines is ISSUES "Event-log leftovers" (a)).
1157. **Joined client.** `./play --host` plus `./play --connect 127.0.0.1` (or 50-150 ms ping), same loadout. Host's direct disc on the jetting joiner: thump and ka-tching at once. Joiner's direct hit on a juggled bot: thump at once, ka-tching one round trip later instead of the pling; a rejected prediction gives a lone thump. The joiner's feed shows midaired lines. Wrong: a ka-tching when the host saw the target grounded; a pling for a confirmed midair.
1158. **Not airborne, grappled.** Joiner skiing down a slope (ski held, within 0.5 m) hit by a direct disc: pling. Joiner wall-locked (ski + side key into a structure wall): pling. Joiner swinging on a grapple cord in the air: ka-tching.
1159. **Team-mates.** `game_mode = tdm`, `friendly_fire = 1`, joiner on the host's team, jetting. A direct disc gives the plain duo, never a ka-tching; a kill reads "killed".
1160. **Replay.** `record_replays = 1`, get a midair kill, then `./play --replay replays/<file>`. The feed and the kill-cam read "midaired"; no hit cues play in replay (unchanged).

