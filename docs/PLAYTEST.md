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

11. **A camper cannot lock you in a respawn loop.** In `duel`, have the winner
    stand still **on the loser's spawn zone** and keep firing. Expect the loser
    to respawn clear of him — pushed to the far side of the zone if need be —
    and the round to proceed. This is the loop you hit: spawn separation used
    to be 2 m while splash radii are 3-6 m, so a stationary player killed each
    respawn without aiming. Worth trying with the mortar (6 m, the widest).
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

## N. Two real machines

The transport only became LAN-capable after the INADDR_ANY fix; earlier
"two-machine" tests were same-host, so this whole section is genuinely
unconfirmed.

19. **Prediction-buffer netcode** (needs a real `--host` + `--connect` pair,
    not simulated ping): agents glide sub-tick in both render paths with no
    capsule/nameplate/effect decoupling; remote projectiles render at full rate
    with correct trajectories and endings (no ghosts, no double own-shots); own
    predicted shots do not flicker between lean and full snapshots; every
    remote shot and blast produces a sound (~RTT delay is inherent, not a bug);
    reconnect/rejoin still converges.
20. **Chat**: Y/U open the field with mouselook released and nothing leaking
    into movement or firing; Enter sends; Escape cancels without sending; lines
    fade at a readable pace; a team line never reaches the other team; a
    spectator still sees all-chat.
21. **Multi-joiner hosting** with `max_players` enforced at admission, against
    real strangers on a real link.
54. **Join and reconnect still work over a real link.** The UDP transport now
    requires an address-bound admission token, handled entirely inside the
    transport with one extra round trip absorbed by the existing Hello retry.
    It is unit-tested, but confirm on real machines that a first join, a
    reconnect after dropping out, and a rejoin after the host restarts all
    still succeed. A silent failure to join is the symptom to watch for.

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
201. **Spawn screen.** M: the map screen's shading looks like before
    (slightly coarser cells acceptable), zones/markers unchanged; the HUD
    minimap is NOT drawn over it. K, respawn: minimap returns.
202. **Browser watch.** `./play --configure` in one terminal, `./play --serve`
    in another: Play tab → address `127.0.0.1` → query shows online → tick
    "watch": within a second the canvas shows the shaded map and a disc per
    player (team hue ring/fill; grey for team 0); blasts as coloured rings,
    shots as white dots; untick: polling stops.

## AO. Classic maps: real T2 missions, Tribes 1 and Tribes: Ascend (PLAN-classic-maps-t1-ta, merged 2026-09-04 `f891fed`; viewer-checked, not yet played)

Settings: `render_mode = 3d`, `game_mode = tdm`, `team_count = 2`; rebake
first (`bazel build //...`);
`map_path = maps/<name>.fpsmap`. Viewer 2026-09-04: all eleven load and
render with their skies; `katabatic_ta` needed its `.r16` axes swapped (done).

Developer 2026-09-04: a T:A map was not smooth — fixed `aefdef9` (×2 upsampling;
viewer shows rolling hills). Katabatic's north-edge plateau and Drydock's flat
edge bands are genuine source data: say in 217 whether they read as features.
214. **T2 with real bases.** `katabatic_t2`, team 1: you spawn in the strip at
    your edge; the flag pedestal and a bunker/pad/tower cluster are visible at
    the base; remote towers on the mid hills. Ski base to base: smooth hills,
    heights read like Katabatic. Wrong: boxes floating or buried; flags far
    from the bases.
215. **Riverdance vs Raindance.** `riverdance_t2` (T2's own remake) and
    `raindance_t2` (Classic-mod port of T1) both load; say which reads closer
    to what you remember.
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

## AV. Tutorial unblocked (`7dcaef6`, not yet playtested)

263. **Jet + forward in 3D** (`7126c1c`). `render_mode = 3d`, free heading: hold jet and W only, no strafe: you accelerate forward and up along the thrust vector (as jet + strafe already did). In the 2D clamped slice the same keys still hover. Wrong: hovering in 3D with W held; free-falling in 2D with W held. Over-corrected: say if jet + W now feels stronger than jet + A/D.

## AZ. Out-of-bounds grid (PLAN-out-of-bounds-grid, merged 2026-09-07 `e905a5b`; viewer steps done by the orchestrator: fade-in band, terrain occlusion, corner join, overview rectangle, grazing-angle thinning all confirmed on tutorial/testbed)

287. **Default edge grid, 3D.** `./play` on `rolling_hills_1600x1600`, `render_mode = 3d`, third person. Ski toward any map edge: nothing until ~20 m, then a yellow 1 m grid fades in on a vertical wall, fully bright with a soft halo by ~10 m; you stop at the wall and can slide along it; jetting up it keeps it in view. Wrong: grid visible from spawn, grid offset from where you stop, flicker along a structure face at the edge. Over-corrected: pops in hard at 20 m. Known (ISSUES "Bounds grid leftovers" (a)): with the camera in the plane the grid paints over your own suit — say how bad it is in play.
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

## BB. Arm alternatives — railgun arm and the grapple dummy (PLAN-arm-alternatives, merged 2026-09-07 `9a70d34`; viewer: mount, pouch/HUD, grapple cord and endpoint confirmed; the rail shot's visibility is NOT confirmed — phase-2 fix in flight)

305. **Railgun equip.** Loadout: light, arm = Weapon, arm weapon = Railgun. Spawn on `testbed`: a cyan cylinder sits in the back stack right of the large slot. Press F: it swings up above the **right** shoulder (mirror of a mortar's top-left), the HUD arm row highlights "Railgun" with 3 pips. Correct: swap animation, key cap shows F.
306. **Railgun fire** (beam landed 2026-09-08). Fire at a wall 100 m away: a bright cyan beam from the right-shoulder muzzle to the wall at the fire tick, fading over ~1.5 s; one pip empties and refills over 30 s; the row's overlay refills over 1.5 s. Known: in first person the beam starts close to the camera and reads as a cone for its lifetime (ISSUES (a2)) — say how bad that is in play; from directly behind (third person) it is edge-on and may be invisible.
307. **Damage.** Hit a bot light: it should die on the fourth hit (≈ 250 each). Over-tuned if two kill it.
308. **Pouch.** Three shots 1.5 s apart, then the fourth press does nothing until a pip returns.
309. **Pistol in the arm slot.** F equips it above the right shoulder; the row shows a normal reload bar; unlimited ammo.
310. **Grapple.** Loadout: arm = Grapple. Aim at a structure 20 m away, tap F: a bright pink line from the arm's hand to the structure face for 1 s, the arm throws and returns. Aim at a bot: the line ends on its body. Aim at open ground: the line runs 40 m into the air and ends there. Three shots, then 30 s per shot. Wrong: a cast while F is still held; a line that starts inside the torso.
311. **Utility arm unchanged.** Throwing, placing and `bind_weapon_slot_arm` (bind it first) behave exactly as before; nothing launches on its own when you select or hold F with a weapon arm.
312. **Networked.** Join a hosted session: the host's railgun streaks, right-shoulder cylinder and pink cords are visible on the client; the client's own shots reach the host.
313. **2D slice view.** The railgun box and the grapple line show as a cylinder cross-section / a line where the slice crosses them.

## BC. Findings pass 2 — mines, arm, barrels, tracers (PLAN-protector-arm-mines-findings, merged 2026-09-07/08; viewer: arm keyframes, elbow, throw timing, chaingun M barrels, railgun beam on `rolling_hills` confirmed)

314. **Mines persist and are capped.** Light with ground mines: place all three; they stay until destroyed (wait a minute); the arm row shows three crossed-out pips and nothing regenerates; shoot one: its pip un-crosses and refills after the reload; die and respawn into a loadout without mines: every mine you placed detonates on the spawn, a teammate's do not.
315. **Trails from the muzzle.** Chaingun in first person: the tracer starts at the barrel cluster, not a bead floating at the muzzle; from a second client, a remote shooter's first segment is present.
316. **Throw timing.** Throw a grenade in third person: it leaves the hand as the arm reaches the top of the over-the-shoulder swing (~60 ms after the commit), not before; windup is a tall Z beside the pack (first segment straight up, forearm folded down); idle is first segment down, second up. Heavy: say whether the arm reads as a limb or as a chain of balls (ISSUES "Models v3 leftovers").
317. **Chaingun barrels.** Chaingun S/M/L from the side: barrels as thick as the rounds they fire; L still reads as a single blob (known).
318. **Map-edge crossings.** Fire any weapon toward a map edge from close by: rounds stop at the edge along their own line (no sideways bend); replays recorded before 2026-09-08 that crossed an edge will not resimulate identically (one-way determinism change, dev formats unversioned).

## BD. Windows build and tutorial (PLAN-organize-windows-test, merged 2026-09-09; nothing here is verifiable on Linux beyond stage A)

319. **Stage A (developer, Linux).** Read `WINDOWS.md` top to bottom: every quoted command is a single `winget`/`gh`/`powershell` line, a script under `tools/windows/` called by relative path, or the one `cd <your folder>` before the elevated `setup.ps1` (since PLAN-win4, 2026-09-21, the clone folder is the reader's choice and nothing names `C:\unbound`); `gh repo clone tumii/unbound-ai .` names the right remote; no step asks the reader to edit a file. Then `bazel build --announce_rc //src/unbound/app:main` still lists `-O2` and `-ffp-contract=off` under `build:linux` (the reviewer confirmed this on the branch; confirm once on `main`).
320. **Stage B1, get the code (Windows tester, clean Win 11 or 10 22H2 x64, 40 GB free, current GPU drivers, no dev tools).** After `WINDOWS.md` steps 1–3: `WINDOWS.md` exists in the folder the tester chose (short, no spaces, e.g. `D:\unbound`). Wrong: `winget` unknown (App Installer from the Store), or `gh auth login` opens no browser.
321. **Stage B2, `setup.ps1`.** Ends with `SETUP OK`; afterwards `winget list --id LLVM.LLVM` shows a **21.x**. Wrong and stop-worthy: a 22.x got installed — report before building.
322. **Stage B3, `build.ps1` — the mp-units/clang-cl gate.** `BUILD OK` after 30–90 min; report the wall-clock either way. On failure send `windows-build-log.txt`; the first failing translation unit and whether it is a compile, link or toolchain error is the whole message. Do **not** drop `-ffp-contract=off` or the optimisation level to make it build.
323. **Stage B4, local game (`play.ps1`).** A window on the default map, WASD moves, jetpack lifts, weapon fires, HUD legible. Wrong: the 3D view is mirrored or upside down (the D3D12 NDC risk) — screenshot, do not flip a camera. Also confirm HUD text reads left-to-right and the sky is up. A missing-DLL dialog means Bazel did not put `SDL3.dll` beside `main.exe`: copy it there by hand and report.
324. **Stage B5, browser launcher (`play.ps1 -Configure`).** The default browser opens on `127.0.0.1:<port>`, the page shows the settings, *start a local game* opens a new console window plus the game. Wrong: no browser, or the game starts with default settings / on the wrong map (argument quoting) — report the exact settings chosen.
325. **Stage B6, cross-play (`play.ps1 -Connect <linux address>`)** against `bazel-bin/src/unbound/app/server_main` on the Linux box, same LAN. Both players see each other move smoothly, shots register on both sides for ~30 s of movement; the Firewall prompt appeared and was allowed. Any rubber-banding or visible desync is the cross-toolchain determinism finding.
326. **Stage B7, `test.ps1`.** `TESTS OK` with `//maps/tools:ter_to_source_test` reported skipped/incompatible; send `windows-test-report.txt` either way.

## BE. Tutorial key setup, per-player config, full-slice zones (PLAN-tutorial-key-setup, merged 2026-09-10 `70dc5eb`; no viewer shots possible — the bank is under the plate from above and the panel has no viewer flag; the art critic waits on in-game screenshots)

Setup: `bazel build //... && bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`; move `configs/active.cfg` and any personal `*.cfg` aside so `default.player.cfg` (`tutorial_completed = 0`) loads; `./play`.

327. **Roof checkpoint cannot be missed.** At "Jet onto the building", sail over the house without landing: the task ticks as you cross the house's middle. Wrong: stays open until you land. Re-run (`./play --tutorial`) and land normally: ticks then too.
328. **Gap checkpoint and the closed pit.** Ski, kick, jet across: the task ticks ~2 m after touching the shore plate, not over the valley. Fail the jump deliberately: you hit the shore's wall face and drop into the valley; walking east along the floor stops at that wall and the task stays open; `K` returns you to the roof. PrintScreen the 2D slice view here (the bank should read as one solid mass under the plate, no gap) — that shot is the critic's evidence.
329. **Key setup appears.** After X, Z, Z the CONTROLS panel opens over the first-person view, the cursor is released, the checklist shows "Set up your keys", and no key moves the player. PrintScreen the panel. Wrong: no panel, or the character walks while you answer.
330. **Keep the recommended keys.** Click it: panel closes, terminal prints `[tutorial] keys saved -- config '<yourname>' is now active`, checklist reads "Part 1 complete". `configs/` has six `<yourname>.*.cfg`, `active.cfg` names it six times, `<yourname>.player.cfg` carries `player_uid`, `player_name`, `tutorial_completed = 1`; `default.player.cfg` unchanged (no uid, `tutorial_completed = 0`).
331. **Choose my own keys.** `./play --tutorial`, name `Tumi Test`. Click "Choose my own keys": one prompt per key with action, one-line explanation, current key, "3 / 12" progress. Press a key already used: the panel says it was taken from that action, which shows as unbound when you Backspace back to it. Escape keeps and moves on; Backspace goes back one.
332. **The rest.** After twelve prompts the panel offers the remaining thirteen; answer "Set them" once, "Keep the defaults" on another run — both end the walkthrough and write the config. Name written: `tumi-test`; a second run with the same name yields `tumi-test-2`, not an overwrite.
333. **New keys live immediately.** Right after the panel closes the new keys move, jet and fire without restart; the HUD `keys` caps show the new names.
334. **Second launch.** `./play` starts free play on your config: your name over the capsule, your bindings, no tutorial. `./play --configure` shows `<yourname>` selected in every domain.
335. **Uid hidden but present.** In `./play --configure` the Player tab has no `player_uid` row; edit another field, save, open the file: `player_uid` still there, same value. Same in the in-game settings menu (Escape → player): no row, Save keeps it.
336. **Boss shotgun (carried from AX).** Behind the boss in the arena: does the fourth shot of a volley (the shotgun, ~4 s after it lands) show anything in the slice view? See ISSUES "Investigate shotgun tracer visibility in the 2D view".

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

## BG. Tutorial part 2 (ON HOLD 2026-09-13: the developer wants a human map-maker pass before any more agent time; the station screenshots in 349 are owed by that pass, not by the orchestrator): bigger base and half-circle parcours (PLAN-tutorial-3d-parcours, merged 2026-09-12 `b4bbcc3`; viewer: filleted ramp trough and the arc rollers confirmed by the art critic; the four station pictures could not be taken — the viewer spawns at the origin)

Setup: `bazel build //... && bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`; move `configs/active.cfg` and personal configs aside; `./play` (or `./play --tutorial`). Report each step with the HUD speed where asked. Steps 346–349 are the merge's own check; 350–359 are the human map maker's checklist for the same map and can wait.

346. **The ramp is a curve.** From the house, ski the ramp: no visible kink at the bottom; the lip still launches. Jet + ski makes the shore; ski-only falls short (say the speed at the lip both times).
347. **The track reads as a route.** Leaving the base, the corridor ahead shows crests running across it, not a tiled bump pattern; the shoulders on both sides rise visibly. You should never be unsure which way the course goes. Wrong: a plain with no visible edges (ISSUES "Parcours geometry leftovers" (d)).
348. **The speed gate is honest.** From the pipe's end, ski the downhill without jet: the gate at the bottom ticks (say the speed if it does not; the retune knobs are the 135° knot down to −44 m, then `k_speed_gate_min_mm_s` to 20 000).
349. **Completion, and the four station screenshots.** One full run `k_p_leave` → `k_done` with the three special conditions (dash, ski-held grind, speed): "Part 2 complete" prints and free play unlocks; death at one station respawns at that station. PrintScreen four shots for the critic: (a) on the corridor centreline ~80 m before the dash wall looking along the route with the checkpoint cube on screen; (b) 60 m above the grind wall looking along its length (the junctions); (c) 60 m before the pipes looking along the route; (d) from the beacon looking back down the track. Copy them to `/tmp/unbound_sv/tutorial-retune/` or say where they are.
350. **The longer 2D chain.** The ramp is visibly longer and steeper than before and the valley wider. Ski it and take the kicker with jet: you should just make the shore; without jet you must fall short. If either fails after three or four honest attempts, note the HUD speed at the lip.
352. **The boss and the exit.** The boss sits at the far end of the longer arena; kill it, do the three view steps and the key setup as before.
353. **Leaving the base.** The first message points north; a blue cube hangs outside the arena's north side. Walking off the plate's north edge must be a step, not a fall (a drop over a metre is the exit-apron join and needs retuning).
354. **The seven stations.** (Cube drawing and ticking confirmed by the developer 2026-09-12; the per-station checks below remain.) Each in turn: only the *next* station's cube is drawn; passing through it ticks the task and the next cube appears. Ski: the first hills carry you downhill without jetting. Dash: the wall is too tall to jump or hop; double-tap direction + jet clears it; passing the cube without dashing must not tick. Grind: ski into the long wall with ski held and ride its face to the far end; releasing ski drops you. Pipe: you can ride up both sides (pipes aligned along the route since `84dfff3`; the pipe spawn now sits 3 m before pipe 0, the speed spawn 14 m past pipe 3). Speed: the downhill reaches 90 km/h by skiing alone, or say what you reached. Beacon: jetting straight up from underneath just reaches it; jumping does not.
355. **Out of bounds.** Try to leave the track sideways: the ground must rise steeply enough that the route is obvious, and you must not be able to cut the circle across the middle.
356. **Death and respawn.** `K` at three different stations: each puts you back at that station's start, still in the mouselook view with free heading, weapons intact. At grind and pipe you respawn on top of the previous obstacle — say whether that reads as odd.
357. **The side-view key is inert.** X at any station does nothing (heading not re-clamped); Z still works; once the course is complete X works again.
358. **Home.** The last cube sits beside your very first spawn; passing through it prints the completion line and unlocks free play. Look back down the valley: the whole 2D course should be visible from where you started.
359. **The spawn-view sliver.** From the very first spawn, before moving: is there a black speck on the west wall at the top of the entry slot (ISSUES (g))? Say whether it bothers you; the fix is closing the base's sides.

## BH. Per-weapon crosshairs in a crosshair file (PLAN-hud-crosshair-file, merged 2026-09-12 `a527e72`; viewer: default pixel-identical, cascade and offset confirmed; the browser panel is unexecuted)

Setup: `bazel build //...`; `./play` and `./play --configure`.

360. **Default unchanged.** Fresh config dir (move `configs/` aside, or delete `configs/default.hud.cfg` and `configs/default.crosshair.cfg` and let seeding recreate them). Spawn on `rolling_hills`, mouselook. Correct: the crosshair looks exactly as before (four 8 px arms, 3 px gap). Wrong: none, or offset from centre.
365. **Bad line.** Add `type=panel group=default anchor=center offset=0,0 size=4,4`, save. Correct: status lists `line N: crosshair lines must be type line, circle or text`, the game log prints the same, the rest keeps drawing.
366. **Gating and empty default.** Follow another player (or the 2D backend): the crosshair follows the `aim_hud` rule (own body only). Delete every `default` row, save: with mortar equipped nothing draws; no crash.
367. **Old layouts.** Select `configs/tester.hud.cfg` (old 17-line layout) as the hud file: the in-game HUD tab warns "looks older than the current default.hud.cfg"; the old four lines still draw.
368. **Legibility (ISSUES "Crosshair legibility").** On `tutorial` with the out-of-bounds grid behind the crosshair: can you see the vertical arms against a yellow grid line? Say yes/no; that decides whether the dark-halo item gets a plan.

## BI. The flag (PLAN-flag, merged 2026-09-13 `ba2ba9a`; viewer: stand, home flag, held pose in first/third person and on the light suit confirmed after two critic rounds; the tunnelled bases and the 2D backend are unphotographed)

Setup: `bazel build //... && bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`. PrintScreen at 369 (outside a tunnel mouth, and beside the stand inside) and at 372 in the 2D backend — the critic's owed pictures.

369. **Stand and tunnel.** `game_mode = tdm`, `map_path = maps/dangerous_crossing_t2.fpsmap`, `bots = 0`, `--host`, join team 1. Fly to your base building. Correct: a 5 m × 5 m tunnel runs through the building in the bridge's direction, a grey 3 m disc with a small socket sits at its centre on the ground, a pole with a T-bar and a 1 m square patch in team 1's colour stands in the socket; from the bridge deck the flag is not visible. Wrong: the flag on the roof, a pad step in the tunnel, the pole floating or sunk, an opening facing away from the bridge.
370. **Own flag is inert.** Walk onto your own stand with the grenade arm. Correct: nothing happens; the arm row still reads your grenade. Wrong: the flag moves or the arm row changes.
371. **Grab and carry (first person).** Switch to team 2 (F-keys), spawn, reach team 1's stand and walk into the pole. Correct: the flag snaps into a pose top-right of your view — the coloured patch occupies the upper-right quadrant without covering the crosshair; the arm row reads "Flag" with one full pip; grenades are gone. Over-corrected: the patch is a sliver at the screen edge or hangs in the middle of the view. Wrong: nothing happens, or the pickup works with a railgun/grapple arm (`loadout_N_arm_item = weapon|grapple` → step 375).
372. **Third person carry.** Press the camera key while carrying. Correct: the flag hangs from a point above your right shoulder, pole down to about your feet, patch in team 1's colour; it follows every jet and ski without lag.
373. **Throw.** Hold F ≥ 0.5 s and release aiming up the slope. Correct: the flag flies a grenade-like arc (no bounce), lands and stays upright where it stopped; your arm row returns to your grenade with 0 pips that refill one per 10 s. Wrong: the flag passes through the terrain, keeps sliding, or a grenade is thrown as well.
374. **Timed return.** Leave the thrown flag alone for `flag_return_s` (default 60 s since PLAN-flag-physics; set `flag_return_s = 10` for a quick check). Correct: it vanishes from the ground and is back in its socket. Wrong: it never returns, or returns while carried.
375. **No grab without the normal arm.** With `loadout_N_arm_item = grapple` (or `weapon`), run through the enemy flag. Correct: nothing happens. Wrong: any pickup.
376. **Return by touch.** With a second client (or `bots = 3`, `bot_team = 1` and a dropped flag near a bot's path), have a team-1 player with a grenade arm touch the dropped team-1 flag. Correct: instant return to the socket.
377. **Drop on death.** Carry the flag and suicide (or get killed). Correct: the flag drops at your death point, stays there and returns after the timer; your respawn has its normal grenades.
378. **Capture and standoff.** `game_mode = ctf`, `score_limit = 2`. Carry team 1's flag to team 2's stand while team 2's flag is home. Correct: the flag returns to team 1's stand the moment you touch your stand, the match HUD's team-2 score reads 1, the second capture ends the match (intermission). Then have team 2's flag taken away (a second client) and repeat: touching your stand does nothing until your flag is back — then it captures immediately without re-touching. Wrong: a score with your own flag away; a score in tdm (step 369 config).
379. **Network.** Two machines or `--connect`. Correct: the joined client sees the flag carried by the host's agent following it smoothly, its own pickup shows within a round trip, a thrown flag lands at the same spot on both screens.

## BJ. Per-structure colour, grid and outline (PLAN-structure-style, merged 2026-09-13 `b955180`; viewer: continuous outline at range, grid polarity, per-structure override confirmed; a whole wall could not be framed — the viewer's dolly clamps at 20 m)

Settings: `./play`, 3D backend, map `rolling_hills_1600x1600`, third person.

380. **The look.** Fly to the central pipe ring and the flat deck boxes. Correct: structures are a uniform bright grey (not shaded by height like the terrain), with faint darker lines every 1 m along world x and y only (on a wall vertical lines, none horizontal), and a crisp neon purple line on every box edge, both rims of every pipe and the pipe's sweep ends, continuous at any distance. Wrong: purple lines every ~7.5° around a pipe; a wall painted solid grey-on-grey; structures still tinted by height; dashed outlines far away. Over-corrected: outline so thick it fills small faces, or the grid invisible at 5 m.
381. **Map select.** Structures keep their colours and purple outline in the overview; no fog on them. Known: the thin arc rails dissolve into dots at that scale (ISSUES "Structure style leftovers" (a)).
382. **Defaults.** Load `tutorial` (no manifest colours; `cave`/`testbed` have no structures): the base walls are plain bright grey with the faint grid and no outline. Say whether a tall wall's height still reads without horizontal lines — that decides ISSUES (f).
383. **Editor round trip.** `maps/tools/editor/index.html`: open a packed `rolling_hills` bundle; the map panel shows three structure colour fields with the purple outline; select a box, set its fill to red, save, `map_pack.py unpack`, confirm `"fill_color": [1, 0, 0, 1]` on that structure only; bake and see one red box in game.
384. **Rails in the hillside.** Ski the rolling_hills rails: where a rail sinks into the terrain, is the purple fringe at the intersection distracting (ISSUES (c))?

### BI addenda (fix round `f29bcb4`, 2026-09-13)

385. **Held pose.** Carry the flag in first person: the patch's corner shows top-right, "barely but always"; in third person the pole rises from the right shoulder over the back. Say whether it is too much on screen on a medium/heavy suit (the viewer shows more than a sliver).
386. **Shooting the flag.** (Since `c2aa740` a direct hit works too — before, only explosions could move it.) Drop the flag (throw, or die with it): a chaingun burst into it sends it flying in the shot's direction; a grenade exploding within ~4 m kicks it up; nothing moves it while it is in the stand or in someone's hand; the return timer keeps counting through the kicks.
387. **The tunnel.** At either base: a 5 m × 5 m tunnel runs side to side through the 24 m block just under its top, the stand on the tunnel floor; from the bridge the flag is not visible; you can jet up and through from either side.

### BJ addenda (fix round `a03cacc`, 2026-09-13)

388. **Grid follows the structure.** On `rolling_hills` the decks' grid lines run along the deck edges (no diagonal crosses), pipes show rings and axis lines; on `tutorial` the base walls show a barely visible grid aligned to their edges in both directions. Say whether the default is now too faint to be useful at 5 m.

## BK. Minimap again: glyphs, structures, flags, zoom/pan, spawn-picker layout (PLAN-minimap-again, merged 2026-09-13 `a0c677c`; viewer: map-select pennants and glyphs, 180 px glyph legibility and tutorial structure rims confirmed; zoom/pan, the 2D bird's-eye, the team funnel panel, the column prompt and the browser canvas are unphotographed)

Setup: `bazel build //... && bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`. Steps 389–397 are the plan's own, renumbered.

389. `./play --map dangerous_crossing_t2` (3D). Press M. Expect: no grid lines and no contour lines on the terrain, structures still outlined; two stands (contour pennants in team colours) at the building centres. Wrong: grey grid visible, or contours; over-corrected: structure outlines gone too.
390. Same screen: wheel up 5 notches — the map grows about the screen centre, the Loadout column stays clear of it; right-drag — the map follows the cursor 1:1; drag past the edge — it stops at the map border; wheel down until it stops — the whole map is back, centred. Right-click alone does nothing. Escape returns to play. Press K: the screen opens at the whole-map fit again.
391. Zoomed 4× and panned: left-click a recognisable spot (a bridge end), drag, release; the spawn marker sits where the cursor was. Wrong: marker offset from the click.
392. Same with `--2d`. Additionally check north-up: the team-2 spawn zone (authored at +y) shows in the UPPER half, the minimap in play and the bird's-eye agree on where a bot stands, and clicking in the upper zone is accepted.
393. In play on `dangerous_crossing_t2` with bots (`--bots 4`), minimap: light bots show a triangle, medium a bar, heavy two bars, all inside their team-ringed disc; buildings appear as light-grey quads; both flags as filled pennants with a white rim on the stands. Grab the enemy flag: its filled pennant moves with you while the stand contour stays.
394. Funnel panel: on a team mode the Auto button is wide over both columns, F1/F2 stacked left, F8 spectate right. Teamless (`--map rolling_hills`): `F1: play` left, spectate right, no Auto.
395. Prompt placement: "CHOOSE YOUR TEAM" and "CHOOSE YOUR LOADOUT" sit centred just above the screen centre; "CHOOSE YOUR SPAWN POINT" sits in the column under the Loadout panel with the Spawn Here button inside it, disabled until a point is picked; there is no bottom-centre button. Alive + M: the column shows only the Set Spawn button.
396. Loadout highlight: make loadouts 4 and 5 identical in the loadout screen, pick 4 with the key — only row 4 is tinted; click row 5 — only row 5.
397. Browser (`./play --configure`, Play tab, watch a running host on `dangerous_crossing_t2`): two contour pennants at the stands, filled pennants when a flag is carried.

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

## BO. Flag physics (PLAN-flag-physics, merged 2026-09-15 `14d23e8`; viewer: hand anchor, yaw-only lean, pitch decoupling, windup, release off the hand and the 3D pole along its axis confirmed by the art critic; flight/landing/slide and the 2D pole are unphotographed)

Setup: `bazel build //...`; 3D backend, `--host` on `dangerous_crossing_t2`, team 1, grenade arm. The unheld return is now 60 s by default (`flag_return_s`).

436. **Held pose.** Grab the enemy flag. Level view: the patch is up-right; the pole visibly starts at the arm's hand. Look 45° down-left: the patch leaves the frame. Look up-right: more of it is in view. Wrong: the patch stays glued to the same screen spot regardless of pitch. Say whether the patch (about 11 % of the frame, 16 % on a heavy) is too much on screen — ISSUES "Flag-physics leftovers" (d).
437. **Windup.** Hold F: the pole moves back over ~0.5 s; release: the flag flies in the view direction. Wrong: no motion while holding, or the flag leaves from a point unrelated to the hand. Known: in first person the pullback reads as the patch growing toward the corner (ISSUES (c)) — say if that bothers you.
438. **Slide.** Throw the flag down a slope: it falls, lands and slides a metre or two before stopping (not an instant stop). Over-corrected: it slides for more than ~5 s on flat ground. PrintScreen a resting flag on the ground (is it upright, sunk, or hovering?) — the critic's owed picture.
439. **Shots.** Shoot the resting flag with the chaingun (5–10 rounds): it scoots a few metres per burst; it does not fly across the bridge. Shoot it with a disc: it flies visibly but lands within ~20 m. Wrong: one round launches it out of sight; a second hit mid-air freezes it.
440. **Blast.** Fire a grenade so it lands beside a dropped flag: the flag lifts and lands nearby. Wrong: no reaction, or a straight-up kick with no sideways component when the blast was to the side.
441. **Return.** Leave a flag dropped: it returns after 60 s (the PLAN-ctf-hud score bar shows the countdown once that lands).
442. **2D backend** (`--//src/unbound/render:backend=2d`): the carried pole draws as a leaning segment from the hand, not as a vertical box beside it. PrintScreen it.

## BP. CTF HUD (PLAN-ctf-hud, merged 2026-09-15 `77cd644`; viewer: score bar, compass ticks and arrows, team borders, keycaps, announce feed, dropped state and CAPTURE/RETURN markers confirmed by the art critic over three rounds; the scoreboard columns, the browser HUD editor and the spectator gating are unphotographed)

3D backend, 1280×720 and 1920×1080, `--host` on `dangerous_crossing_t2`, `game_mode = ctf`, at least one other client (or a bot on the other team).

443. **Score bar.** Top centre: a thick `0 : 0` in team colours with `warmup` under it; after warmup `mm:ss` counting down. Wrong: the old small `blue 0 | live 09:59` text; no clock. Say whether the side columns' second row sitting above the clock's baseline bothers you (ISSUES "CTF HUD leftovers" (c)).
444. **Team borders.** The border of the status box, weapons box, minimap, score bar and compass is your team's colour; switch team (F-keys) — all five change together. Say whether five borders at once is too much chrome and whether the borderless speed bar looks orphaned (ISSUES (d)).
445. **Compass.** Bottom centre. Face north (the minimap's up): the N tick is centred. Turn a little left: N drifts right. Both flags show as coloured ticks with a triangular head when in the FOV cone; turn away — an arrow appears at the edge nearer to them; turning that way brings the tick back at that edge. Wrong: arrows on the far side; ticks moving with the mouse the wrong way. Note: the bar is linear in angle while the screen is a tangent projection, so an object away from the centre sits a little further out on screen than its tick on the bar (~40 px at 1280 for a flag 32° off-centre) — that is correct, not a bug; only the centre and the FOV edges coincide.
446. **Grab.** Grab the enemy flag: "enemy flag was taken by <you>" appears centred at ~26 % of the screen height, fades ~2 s later; the enemy sees "your flag was taken by <you>" in red. Score bar: on the enemy flag's side your name and "has the <colour> flag". Your own stand shows corners + CAPTURE. Wrong: the feed line striking through a nameplate or a marker label.
447. **Throw.** Throw the flag: the flag on the ground shows corners + CAPTURE for you; the enemy sees RETURN. Score bar side shows "dropped / back in N s" counting down from 60. Say whether the marker box is far too wide for the flag (ISSUES (b)).
448. **Capture.** Announcement "enemy flag was captured by <you>"; score `1 : 0`; Tab scoreboard shows `caps 1` for you; a teammate touching your dropped flag shows `rets 1`; a timed return credits nobody.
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

## BT. Chat commands: `/map` (PLAN-chat-commands, merged 2026-09-15 `41111be`; unit/loopback-tested end to end incl. a real `runClientThread` rebuild; never run over real UDP between two machines)

Settings: host (`./play --host`) plus one joiner on a second machine.

444. **Private listing.** Joiner types `/map` (Y, then the line). Correct: only the joiner sees "server: maps: arx_novena_ta, cave, …" in light grey; the host sees nothing; a third player joining later does not see it in the replayed ring. Wrong: the line broadcast, or the "server" name in a team colour.
445. **Change.** Joiner types `/map arx`. Correct: within a second both screens drop to the spawn picker of Arx Novena; names and colours in the roster unchanged; Tab board zeroed; chat history still there; bots respawn as at start; both spawn and play. Wrong: a client stuck in "connecting"; the old map still rendered; bots missing.
446. **Matching.** `/map crossing` → "matches: dangerous_crossing_t1, dangerous_crossing_t2, dangerous_crossing_ta"; `/map crossing_t2` changes the map; `/map zzz` → "no map matches 'zzz'"; `/foo` → "unknown command /foo".
447. **Dedicated.** `./play --serve` + two joiners: a joiner's `/map cave` changes the server; both joiners land in the picker on `cave`.

## BU. Arm kinematics (PLAN-arm-kinematics, merged 2026-09-15 `51926be`; viewer: idle triangle, windup, release at the port and return confirmed on all three suits by the art critic; the feel of the swing at speed, the flag carry and the 2D view need a human)

Settings: `./play`, any map, third person (Z), grenade arm.

448. **Idle fold.** The arm is folded behind the back as a flat triangle; from directly behind the two lower joints sit left and right of the spine; no segment through the body. Wrong: a segment through the capsule, or the triangle sticking out sideways past the shoulders. Known: the chain crosses the back-stack weapon boxes mid-cycle (ISSUES "Arm-kinematics leftovers" (e)).
449. **Windup and throw.** Hold F for 0.5 s: the hand rises above and behind the right shoulder over the whole hold (still moving at 0.4 s), no pop at the start or the end. Release: the swing passes over the shoulder and the grenade leaves from the hand. Wrong: the hand teleports; the grenade appears far from the hand (a ~0.2–0.5 m height gap is known, leftovers (a), fixed by the weapon plan).
450. **Heavy.** Repeat on the Heavy: the same picture scaled up (segments longer and thicker with the suit), joints not much thicker than the segments, the hand reaching the port.
451. **Flag.** Carry a flag (`dangerous_crossing_t2`, ctf): the pole still starts at the hand; framing is judged in the weapon plan.

## BV. Weapon presentation (PLAN-weapon-presentation, merged 2026-09-16 `2b9dab2`; viewer: railgun stow/swing, grapple launcher and cord start, heavy stow, flag 5 % level / more up / gone down confirmed; the chaingun read at range, first-person railgun and the flag through the chase camera need a human)

Settings: `./play`, third person (Z) unless said otherwise.

452. **Chaingun.** Chaingun M: barrels thin, rounds leave from the top of the barrel ring; the trace is still visible at 50 m. Judge whether the barrels still read as a cluster at 20–30 m and whether the spin is visible while firing (ISSUES "Weapon-presentation leftovers" (a)) — this is a developer call on the draw radius.
453. **Railgun arm.** Loadout arm = weapon (railgun): idle — the railgun points up-back behind the right shoulder held by the arm, invisible in first person; press F — it swings to the right shoulder within ~0.2 s and the beam leaves its muzzle. Wrong: a railgun on the back stack, or the box detached from the hand mid-swing. Known: it crosses the nameplate from behind (leftovers (d)).
454. **Grapple arm.** The launcher (a magenta box) sits at the right shoulder in the hand; the cord starts at its muzzle in first and third person, also while attached and while retracting; the arm does not twitch on the cast.
455. **Heavy stow.** Heavy suit with a mortar (large): the mortar hangs behind the left shoulder tilted slightly, not standing on the back; draw it — it moves to the hand as before.
456. **Flag framing.** Carry the flag (medium, FOV 90, 1080p): level view — the patch peeks into the top-right corner, roughly a twentieth of the screen; look up — more of it; look down — it leaves. Charging a throw may push it out of view. Wrong: the patch over the crosshair or covering more than a tenth when level.

## BW. Structure outline union (PLAN-structure-outline-union, merged 2026-09-16 `48785ec`; unit fixtures only — no viewer picture exists, see ISSUES "Structure-outline leftovers" (a))

457. `./play` on `dangerous_crossing_t2`, 3D, with the map's outline colour enabled (`structure_outline_color` non-zero alpha): a base built from three boxes shows one outline around the combined shape; no line where the boxes meet on their shared top/side planes. Wrong: a seam across the roof; a missing outline at the tunnel mouth (those are real edges). Over-corrected: a concave step between a box and the deck it stands on losing its crease line.
458. `tutorial` map: the shore plate on its pylons keeps the plate's edges and the pylon/plate junction lines (concave crease); the two-pylon bank's flush faces show no seam.

## BX. Session view (PLAN-session-view, merged 2026-09-16 `052a2cd`; refactor with "behaviour unchanged" as the contract — unit and loopback-tested, never run in the real client)

459. `./play --tutorial`: the whole course — name prompt via chat, key walkthrough, completion written (`tutorial_completed = 1`). Wrong: the tutorial not reacting to chat, the key picker not opening, or opening twice.
460. `./play --host` + a joiner: HUD bars, scoreboard, chat (incl. the "server" line from `/map`), event log, team borders in the viewer's team colour, spectator F5/F6/F7 follow HUD (the mine pips follow the spectated agent), `/map` change — all as before. Wrong: any stale or frozen HUD element (a view member left unset), a one-frame flicker on respawn or map change.

## BY. Scene trajectories (PLAN-scene-trajectories, merged 2026-09-16 `949a4dd`; orchestrator: three scenes byte-identical vs main, the two-agent trace and `--verify-determinism` run; the whole scene set was not re-shot)

461. `bazel build //tools/scene_viewer`, then `for s in tools/scene_viewer/scenes/*.sh; do bash "$s" /tmp/unbound_sv/all/$(basename "$s" .sh); done` on this commit and on `f615ffe` (before the merge): every PNG byte-identical (`cmp`). Wrong: any differing PNG in a single-agent scene.
462. `bash tools/scene_viewer/scenes/trace_a_two_agents.sh`: the first invocation prints `event damage 0 1 …` lines, the second exits 0.

## BZ. Weapons rating baseline (PLAN-weapons-rating-baseline, merged 2026-09-16 `bbd046e`; the rule and every row are unit-pinned; feel and the tutorial need a human)

Settings: `./play` local, `roam`, `rolling_hills_1600x1600`, loadout 3 (heavy).

463. **Cadence.** Grenade launcher fires about every 0.4 s (was 0.67), the mortar every 1.8 s (was 1.5). Wrong: the old cadences.
464. **Kill-time ordering.** Against a standing bot: chaingun S kills faster than the pistol, the pistol faster than before (88 per hit at 60 %); the shotgun kills a light in about 4 point-blank volleys. Wrong: the pistol out-damaging the chaingun.
465. **Loadout screen.** The dps figure per slot equals the rating (disc S 750, chaingun S 495, pistol ≈ 371).
466. **Tutorial.** `./play --tutorial`: the boss's pistol now hits ~56 hp; the course must remain completable at the intended difficulty. Wrong: the fire phase becoming a wall (ISSUES "Rating-baseline leftovers" (a)).

## CA. Shuriken launcher (PLAN-shuriken-launcher, merged 2026-09-16 `dac98af`; viewer: flat white-blue disc head-on, separation from the blue disc at 30–45 m over rolling hills, silent vanish on a direct hit confirmed by the art critic; feel, the sky read and the 2D view need a human)

Settings: `./play` local, loadout with `shuriken_launcher_s` (light, small slot) or `_l` (heavy, large slot); a bot to shoot at.

467. **Look.** Fire at a hillside: a near-white disc with a blue tint, clearly not the blue disc, visible at 30 m. Then fire against the horizon/sky: say whether it still separates from cloud (ISSUES "Shuriken leftovers" (a)). Wrong: pure white, or indistinguishable from the disc.
468. **Contact.** Hit a bot: the bot loses ≈ the row's flat damage (S 498, L 748), no blast, no splash on neighbours; the disc vanishes silently. Miss into the ground: it vanishes without bouncing. Fire into the sky: gone after ~5 s.
469. **Straight flight.** Aimed level, the disc flies straight with no drop over 50 m.
470. **2D view.** In the slice view the round draws as a disc-sized capsule (90/115/140 mm by size), not a dot.

## CB. Impaler (PLAN-impaler, merged 2026-09-16 `9f156d4`; viewer: HUD "n/m" and reload fill frame-exact, bolt along its velocity, red vs white-red distinct at 12 m confirmed; the limb spin is NOT confirmed (ISSUES "Impaler leftovers" (b)); feel and the reload key need a human)

Settings: `./play` local, loadout with `impaler_m` (medium slot) and `impaler_ex_s` (small slot); a bot to shoot at.

471. **Burst and reload.** Hold fire: 4 bolts leave in quick succession, the row reads "Impaler M 4/4 → 0/4", then a reload fill sweeps across the bar for the row's reload time and fire resumes. Wrong: firing through the reload, or the count not resetting.
472. **Manual reload.** With 2/4 left press R: the reload starts (fill sweeps), the count returns to 4/4. Press R at 4/4: nothing happens. Switch away with an empty magazine and wait: it refills at half rate; switch back full.
473. **Bolts.** Aimed at a bot 20 m away with a slight arc: the white-red bolt drops visibly over distance and takes ~the row's flat damage on a direct hit, with no blast; the ex-tip bolt is red and its hit bursts (400 hp peak, 3 m radius) with splash on neighbours. Say whether both bolts are visible in flight over terrain.
474. **Crossbow.** Third person: a long box with limbs perpendicular; say whether you can see the limbs step per shot and freeze during the reload (the critic could not: leftovers (b)).

## CC. Shock payload and forced flag drops (PLAN-shock-payload-flag-drop, merged 2026-09-19 `fe4f8da`; unit, stepWorld and scene-trace tested; never seen in play)

Settings: `./play --host` + a joiner (or bots), ctf on `dangerous_crossing_t2`; loadout grenade = impact chassis with the kinetic, then the shock payload (loadout screen N).

475. **Shock damage and overcharge.** Hit a full-energy light directly: it loses about 250 hp (a quarter of its energy) and its energy bar stops refilling for ~2 s — on the victim's HUD the energy text reads "… OC" for that time; jetting still drains normally. Hit the same target again at low energy: much less damage, the overcharge still restarts. Wrong: regen continuing, or the jet blocked.
476. **Kinetic conc.** Direct-hit a flag carrier with a kinetic grenade: the flag flies out of their hand along the hit (several metres) and they keep their arm item. Wrong: the flag staying carried, or dropping at their feet.
477. **Shock drop.** Direct-hit a carrier with a shock grenade, also one whose energy is empty: the flag drops where they stand without being flung. Note whether the standing carrier simply picks it up again at once (ISSUES "Shock-payload leftovers" (d)).
478. **Must not drop.** A splash (near miss), a teammate's grenade with friendly fire off, your own grenade, or a hit on a player still inside the spawn shell: the flag stays carried.

## CD. Mine behaviour (PLAN-mine-behaviour, merged 2026-09-19 `370b755`; viewer: the arm flash, the 4 Hz alert blink at 9 m, the hover mine hanging in mid-air confirmed; a headless trace confirms an enemy's retreat detonating the mine; sounds, feel and the 2D view need a human)

Settings: `./play --host` + a joiner or bots; loadout grenade chassis = ground mine, then (hover) mine; explosive payload.

479. **Arming.** Place a ground mine and walk 6 m away at once: it lies dark brown and silent for 3 s, then flashes red once with one beep and goes quiet brown. Wrong: armed at once; no beep; a beep for mines that were already armed when you joined.
480. **No friend-or-foe.** Walk back within ~5 m of your own armed mine: it blinks red at 4 Hz with a double beep; touch it and it detonates; step back out after the blink started and it detonates too. A teammate gets the same treatment. Say whether your own mine blinking at you is acceptable, and note that both throws land inside the radius (ISSUES "Mine-behaviour leftovers" (e)).
481. **Enemy.** An enemy walking up to an armed mine sees it blink; turning back inside the radius detonates it; walking on until contact detonates it; shooting it detonates it. With you standing nearer to the mine than the enemy, the enemy's retreat may not register ((f)).
482. **Hover mine.** Throw it upward: it flies without dropping, slows hard within about a second, stops in mid-air 3–5 m out (it may bounce off a wall first) and stays there; then it arms and behaves like the ground mine. Wrong: it arcs down like a grenade, or drifts.
483. **Findability.** Say whether you can find your own dark brown mine on real terrain at 10–20 m, and whether an enemy could ((a)).

## CE. Loadout free slots (PLAN-loadout-free-slots, merged 2026-09-19 `9fd9a93`; viewer: the "slot n" labels and a heavy with the mortar in slot 1 / pistol in slot 4 on keys 1 and 4 seen; the config aliases unit-pinned; feel and the browser panel need a human)

Settings: `./play` local, loadout screen (N), heavy row.

484. **Free placement.** Put the mortar in slot 1 and a pistol in slot 4: key 1 draws the mortar, key 4 the pistol; in third person the mortar mounts like a large weapon (stowed behind the left shoulder when idle), the pistol like a sidearm. Wrong: mounts following the slot number.
485. **Capacity.** On a heavy, two medium weapons are allowed (one rides the large share) but two mortars are not — the second slot's list simply does not offer it. On a medium, a large weapon is offered nowhere; three pistols are allowed. On a light, a medium weapon is offered nowhere.
486. **Old config.** Start with a personal `.loadouts.cfg` that still uses `loadout_3_sidearm = …` style keys: your picks are kept (no "unknown key" warnings in the console), and after Save the file contains only `loadout_3_weapon_1..4`.
487. **Browser panel.** `./play --configure`: the loadouts group shows `loadout_N_weapon_1..4`, grouped as before.


## CF. Loadout screen v2 (PLAN-loadout-screen-v2, merged 2026-09-19 `81b3dc1`; viewer: both columns, the focused weapon block, full long weapon names, the wrapped red flag warning and "Arm: …" lines seen at 720p/1080p; the settings hint and the browser tab have no picture)

Settings: `./play` local, default loadouts.

488. **Two columns.** Press N, click row 3 (heavy): the right column shows Hitpoints 3500, Shield 500, Energy 4000, Mass 700 kg, Thrusters 8, Weapon slots 4, counters all 1/1.
489. **Counters.** Set slot 4 to "none": "large 0/1". Set slot 1 to Disc Launcher L: "large 1/1", "sidearm 0/1". Put two mediums on a heavy: "medium 2/1" on a valid row — say whether that reads as an error (ISSUES "Loadout-screen-v2 leftovers" (c)).
490. **Weapon block.** Click the slot-2 combo (Chaingun S): the block shows its dps / per hit / rate / speed, and rate x per hit gives dps (mortar: 0.48/s x 1200 = 571). Say whether you miss a highlight on the slot being read out ((a)).
491. **Arm.** Set Arm to Weapon: the grenade submenus disappear (hidden, not greyed) and a red two-line warning about the flag appears; back to Utility: they return. Wrong: warning cut off at the panel edge.
492. **Settings hint.** Esc menu, scroll to the loadouts section at the very bottom: the hint names your loadout key (N) and the button opens the screen. Say whether the hint should move to the top ((d)).
493. **Browser.** `./play --configure`, loadouts tab: nine cards with the same four blocks and the same numbers as in game; slots hide per suit, grenade pickers hide per arm; save, reopen in game: identical. Wrong: any number differing between game and browser; over-corrected: pickers disabled instead of hidden.

## CG. Rail beam visibility (PLAN-rail-beam-visibility, merged 2026-09-19 `dcd00ad`; viewer: a local shot's beam holds byte-identical 200-1450 ms, measures alpha 0.50 at 1600 ms, is gone at 1750 ms, leaves the muzzle without a gap; a remote shooter, the 2D view and any real map have no picture)

Settings: `./play --host` on machine A, `./play --connect <A>` on B, both with arm = weapon / railgun.

494. **Remote beam.** B watches A fire across open ground: a bright cyan beam from A's muzzle, solid for a bit over a second, then gone within a blink. Wrong: nothing (the state before this plan), or a beam that starts fading at once. Over-corrected: beams stacking into a permanent lattice when A fires at the 1.5 s cadence (at most one full and one fading beam per shooter is correct).
495. **Both seats.** The same from A's seat watching B, and B watching its own shot: identical look.
496. **2D view.** F1 to the 2D view: the beam holds, then fades. Wrong: a beam fading from the first frame.
497. **Terrain.** Fire along the ground on `rolling_hills`: say whether grid or height lines cut the beam into dashes (ISSUES "Rail-beam-visibility leftovers" (a)) and whether the faded tail is visible over light ground.

## CH. Rail idle pose and crosshair (PLAN-rail-idle-and-crosshair, merged 2026-09-19 `bf75a48`; viewer: the stowed rail on light/medium/heavy from back, side and front, the ring-and-dot crosshair at 720p seen; no picture at range, at 1080p over bright ground, or of the swing to the firing position)

Settings: `./play` local, arm = weapon / railgun, third person where a step says so.

498. **Idle height.** Third person, another slot selected, each suit: the rail sits behind the right shoulder with its tip about level with the held pose's top. Expect it slightly above the head (about 0.1 m light, 0.4 m heavy). Decide: acceptable, or must it stay below the helmet (ISSUES "Rail-idle-and-crosshair leftovers" (a)). Wrong: towering as before (twice that). Over-corrected: buried in the back stack or invisible from the front.
499. **Swing.** Select the arm slot: the rail swings to the firing position exactly as before, no jump at the start of the swing.
500. **Heavy back stack.** Heavy, default loadout, look at a bot or a second client in profile: say whether the idle arm cuts through the stowed disc launcher ((b)).
501. **Crosshair.** Railgun selected at your usual resolution, aim at bright ground and at sky: a thin ring with a centre dot; other weapons keep their crosshair. Say whether the dot reads as a dot and survives a bright background ((e)).
502. **At range.** A bot with an idle arm railgun at 20 m and 60 m: say whether the cyan bar reads as a weapon or as a beam fragment ((d)).

## CI. Chaingun tracer (PLAN-chaingun-tracer, merged 2026-09-19 `89c1d98`; viewer: a continuous tapered line in first person at 1080p, a dotted 1 px hairline from the side at 15 m, other draws byte-identical to before; no picture of a stream, of sky or terrain, or of the protector turret)

Settings: `./play` local, chaingun M.

503. **Stream.** Fire a long burst across a dark hillside and against the sky, third person and first person: bright tapered lines from the muzzle. Wrong: dots or beads, or invisible against the sky (the viewer suggests this at 15 m and beyond, ISSUES "Chaingun-tracer leftovers" (a)). Over-corrected: a solid laser wall hiding the target, or your own stream filling the first-person view.
504. **Shotgun and turret.** Shotgun: six short needles. Protector turret volleys: the same look.
505. **Aim.** First person, level aim at a wall 15 m away: say whether the stream lands at the crosshair or clearly below it ((d)).

## CJ. Mine distance to the suit's surface (PLAN-mine-nearest-surface, merged 2026-09-19 `c381f1c`; unit and stepWorld tested, the existing mine scene trace is tick-identical; nothing visible changed, never seen in play)

Settings: `./play --host`, second client as heavy.

506. **Masking.** Place a mine, stand 3 m from it (alert blinking). The second player jets past at 4.5 m: no detonation. You step back: detonation.
507. **Suit parity.** A heavy and a light approach the same mine from opposite sides: the alert starts at the same visible gap for both. Wrong: the heavy has to come visibly closer.

## CK. Flag physics 2 (PLAN-flag-physics-2, merged 2026-09-19 `4a49cf5`; unit and stepWorld tested incl. 100 rounds on a planted flag and the unearth threshold; no picture, never seen in play)

Settings: `./play`, ctf on `dangerous_crossing_t2`.

508. **Throw.** Grab and throw at 45 degrees from standing: lands about 15 m away, thuds, no slide even on a slope. Wrong: skates or bounces (the state before). Over-corrected: drops at your feet (under 5 m).
509. **Bullets.** Chaingun a planted flag: tracers vanish into it, it does not move. Shoot it in mid-air: a slight nudge.
510. **Blasts.** Disc at its base: it hops a few metres and plants again. Grenade 3 m away: nothing.
511. **Ski throw.** Throw while skiing at 40 m/s: it carries forward with you, then brakes hard in the air.
512. **Shock on a standing carrier.** Shock-hit a carrier who stands still: expect the drop message and the flag straight back in their hands (known, ISSUES "Shock-payload leftovers" (d)); say how much that matters.

## CL. Flag carrier load (PLAN-flag-carrier-load, merged 2026-09-20 `31628ca`; unit and step tested against an uncarried twin; nothing visible changed, never felt in play)

Settings: `./play`, ctf.

513. **Light.** Ski the same downhill line with and without the flag: with the flag the speed bar tops out visibly lower and jetting uphill is more sluggish. Wrong: no difference. Over-corrected: a light carrier cannot reach about 35 m/s on a route that gives 50 m/s without it.
514. **Heavy.** Barely noticeable.
515. **Jet-off.** Light carrier, jump-jet straight off the ground and hover: no hitch or sag in the first instant compared with no flag (the first version taxed gravity there; fixed before merge).

## CM. Minimap symbols (PLAN-minimap-symbols, merged 2026-09-20 `e11b49c`; viewer: non-ego light as a solid dot at the default zoom and on map-select over pale and dark ground, the true-scale ladder at range=8, medium and heavy unchanged; the 2D bird's-eye view has no picture)

Settings: `./play`, 1080p, default HUD.

516. **Default zoom.** Light suit: your symbol is a small dark disc with a solid white dot in a ring, a little smaller than a medium's. Medium: one bar; heavy: two bars. Say whether your own symbol's heading tick swallowing the dot bothers you (ISSUES "Minimap-symbols leftovers" (a)).
517. **Zoomed.** Set the minimap element's `range=50` in the HUD config: symbols grow to the suits' real footprint, heavy clearly fatter than light. Wrong: the same size as at whole-map view. Over-corrected: symbols covering the flag stand at whole-map view.
518. **2D view.** F1 to the 2D bird's-eye view with bots of all three suits: dot, bar, two bars, no triangle anywhere.

## CN. Event feed polish (PLAN-event-feed-polish, merged 2026-09-20 `19380b2`; viewer: the feed under the score bar and above the speed bar at 720p and 1080p, seven seeded lines legible over dark sky, a blue structure and bright terrain, the plate tight to the text; the production strings reach a joined client per a net test; never seen in play)

Settings: `./play --host` ctf with a second client, 1080p, then 720p.

519. **Placement.** The feed starts just under the score bar at the right edge and ends above the speed bar, at both resolutions; its dark plate is only as tall as the lines shown. Say whether the plate's bottom edge stepping as lines come and go bothers you.
520. **Weapon words.** Kill with disc, chaingun, grenade, melee: the weapon word is blue / yellow / orange like the projectiles, melee in the line's tone colour. Decide whether a blue "disc" next to a blue victim name is acceptable (ISSUES "Event-feed-polish leftovers" (a)).
521. **Flag lines.** Grab, throw, grab, get killed: "X grabbed the flag with N km/h", "X threw the flag", "X dropped the flag", with "flag" in the flag's team colour for both teams' viewers and a spectator. Decide whether a red team's "flag" inside a red line, which looks like plain text, needs another cue ((b)).
522. **Shock on a standing carrier.** Expect "X dropped the flag" directly followed by "X grabbed the flag" ((d)).
523. **Old lines.** Let five lines age over a bright and over a mid-tone background: every line stays readable until it disappears.

## CO. Overcharge state and the new dash (PLAN-overcharge-state, merged 2026-09-20 `d9a206f`; unit, stepWorld and client-prediction tested, a headless trace shows the dash speed and the flat energy second; no picture, never felt in play)

Settings: `./play` roam for 524-525, ctf with a second client for 526-528.

524. **Dash.** Light suit, double-tap jet with a direction: a hard shove (about a full second of jet at once: 19.5 m/s light, 13 medium, 11 heavy); the energy bar reads "OC" and stays flat for a second, then refills. Wrong: the old 4.5 m/s nudge. Over-corrected: it reads as a teleport or chains to absurd speed (then tune thrust, not the dash).
525. **Arm dead for a second.** Right after a dash press the grenade key, the grapple key, select and fire the arm railgun: nothing for one second, then normal. Dash while hooked: the cord lets go. Throw a grenade and dash within the swing (about 60 ms): nothing is thrown and the grenade is gone; decide whether it should be refunded (ISSUES "Overcharge-state leftovers" (a)).
526. **Carrier.** Carry the flag and double-tap jet: nothing happens (default). Set `dash_while_carrying = true` in the input config: the dash happens and the flag falls away from you with your old speed. Run over an enemy flag within a second of dashing: no pickup.
527. **Shock near the carrier.** The second client throws a shock grenade near the carrier, not a direct hit: the flag drops and the carrier cannot pick it back up for a second; the feed shows one "dropped" line and no instant "grabbed".
528. **Tutorial.** The dash-wall phase is still completable (expected: easier).

## CP. Overcharge visuals (PLAN-overcharge-visuals, merged 2026-09-20 `d567eee`; viewer: a constant yellow silhouette ring on blue and gold suits at 4 m, 8 m and 25 m at 720p and 1080p, team colour untouched, the HUD arm row greyed with a yellow pulse over it and over the energy bar; the 2D view and motion have no picture)

Settings: `./play`; 530 needs a second client.

529. **Own dash.** Dash in third person: the suit's outline flashes yellow for a second; the arm row turns grey for that second, and the energy bar and arm row pulse yellow in step. Wrong: no cue, or only text. Over-corrected: the overlay hides the bar's fill level.
530. **Enemy at range.** Shock-grenade the other player: from 30 m the yellow blink is unmistakable and distinct from the blue shield blink. Say whether one 150 ms window is enough to notice in a fight (the ring is 1-2 px at that range, ISSUES "Overcharge-visuals leftovers" (d)).
531. **Ring at the feet.** Look at an overcharged suit from a few metres, standing on the ground and in front of a wall: say how much the missing bottom arc, where pale blue shows instead of yellow, bothers you ((a)).
532. **2D view.** F1, dash: a yellow border blinks around the suit, alternating with a regenerating shield's blue.

## CQ. Hurt ring (PLAN-hurt-ring, merged 2026-09-20 `2f7ce04`; viewer: a smooth halo between h/6 and h/4 of the crosshair, the bright arc measured at the right bearing from all four sides, under pitch and after turning toward the shooter, yellow after a shock, gone after 400 ms; sustained fire, bright ground and the 2D view need a human)

Settings: `./play --host` with a second client, first person, 1080p.

533. **Direction.** The second client chainguns you from your left: a soft red halo well outside the crosshair with a clearly brighter arc on the left; turn toward the shooter and the arc slides to the top. Wrong: a uniform ring, or mirrored (arc on the right). Over-corrected: you cannot see flanking enemies through the arc (then lower `k_hurt_ring_peak_alpha`).
534. **Sustained fire.** Stand in a long chaingun burst: expect a steady red glow rather than a pulse; decide whether that is acceptable or the 400 ms window must shrink (ISSUES "Hurt-ring leftovers" (a)).
535. **Disc jump.** One short flash, arc at the bottom, or wherever it last was if the blast is dead centre under you.
536. **Shock.** Get shock-grenaded: the ring is yellow for that second; ordinary hits afterwards are red again.
537. **Bright ground.** Take a hit while looking down at sunlit sand or snow: say whether the salmon flash is enough ((b)).
538. **Third person and 2D.** Third person: the same behaviour, centred on the crosshair. 2D slice view: a plain ring without an arc.

## CR. Lighter chaingun round, unrated mortar (PLAN-chaingun-mass-mortar-unique, merged 2026-09-20 `20f028b`; tables and the fire path unit tested, the loadout screen reads dps 667 / rate 0.56/s at 720p and 1080p, two shells 1.8 s apart seen in the viewer; time-to-kill and feel need a human)

Settings: `./play --host` with a second client for 539-540, local for 541-542.

539. **Chaingun.** Chaingun M on a standing light suit at 20 m: time-to-kill unchanged from before.
540. **Flag nudge.** Chaingun a flag in mid-air after a throw: a slight nudge only, smaller than before.
541. **Mortar.** Heavy with mortar: fires every 1.8 s; the loadout screen shows its dps (about 667) without a rating target or deviation. Wrong: a "+18 %" warning. Over-corrected: the mortar row missing from the screen. While there, look at your shield after firing it in a small room (ISSUES "Chaingun-mass-mortar-unique leftovers" (d)).
542. **Shotgun and turret.** Damage per volley unchanged.

## CS. Fired grenades kinetic (PLAN-night1-launcher-kinetic, merged 2026-09-20 `ca30532`; tables, push cap and the thrown-only flag-drop gate unit and stepWorld tested; nothing visible changed, never felt in play)

Settings: local for 543, `./play --host` CTF with a second client for 544.

543. **Thumper and launcher feel.** Rate of fire doubled, damage per round halved; a hit pushes clearly but never launches a light further than a disc does. Wrong: push weaker than before. Over-corrected: mid-air juggling locks a player.
544. **No flag drop from fired rounds.** A launcher or thumper hit on a carrier does not drop the flag; a thrown kinetic grenade still does.

## CT. Payload colour language (PLAN-night2-color-redesign, merged 2026-09-20 `924850c`; viewer: red, orange and cyan grenades with trails and blasts in one frame at 720p and 1080p, the launcher round orange, a flat payload plate on three mines from the side and from above, the red arm flash over it, arm-row pips per payload, a cyan overcharge rim from two cameras; the 2D slice view, a thumper round, a hover mine, minimap mine dots and the rail slug next to a mortar shell in one frame have no picture)

Settings: local for 545 and 547-548, `./play --host` with a second client for 546.

545. **Rail against mortar.** Fire the rail next to a mortar shell on a dusk-sky map: told apart at a glance, the rail the brighter, yellower green. Wrong: both read as one green, or the rail still cyan.
546. **Shock hit.** Get hit by a shock grenade: grenade, trail, blast, suit rim and HUD pulse are all cyan, nothing yellow remains. While overcharged the arm-row pips turn cyan whatever the payload (ISSUES "Night2-color-redesign leftovers" (a)); say whether that bothers you.
547. **Mine cores.** Place an explosive, a kinetic and a shock mine: a red, orange and cyan plate on top, the red alert blink still unmistakable at 9 m (§CD distance) on the red-core mine. Over-corrected: the core so loud that the blink is lost.
548. **2D slice view.** Thrown grenades of each payload and the three mines in the 2D view: same three colours, the mine core an inset stripe. The viewer cannot show this.

## CU. Window mode (PLAN-night3-fullscreen, merged 2026-09-20 `89facca`; tokens, cycle, config round trip and the live flag unit tested; the window switch itself needs a display and has never been run, no picture)

Settings: fresh `UNBOUND_CONFIG_DIR`, `./play`; Linux (Wayland and X11 if available) and Windows.

549. **Start.** Borderless, no title bar, fills the screen, alt-tab instant. Wrong: a 1280x720 window, or a black screen.
550. **F11 once.** Exclusive fullscreen; a mode-switch flicker is acceptable, the image is not stretched. **F11 again:** a centred window of the configured size. **Third:** borderless again. Alt+Enter does the same; on the spawn screen it must not confirm the spawn.
551. **After each switch.** Fire at a target under the crosshair (aim not offset), open the N and Esc menus (not clipped), Tab scoreboard centred, mouse stays captured in play. Wrong: HUD anchored to the old size, mouse escaping the window.
552. **Persistence.** Quit and restart: the last mode comes back. Change `window_mode` in the settings menu: it applies at once and is saved without pressing Save (ISSUES "Night3-fullscreen leftovers" (a)); say whether you want that.

## CV. Weapon-row pips, pistol magazine (PLAN-night4-weapon-pips-pistol-magazine, merged 2026-09-20 `481ba4f`; pip fills, pistol cadence, magazine and off-hand reload unit and step tested; viewer: 12 pistol pips legible at 720p and 1080p without overlap, the reload sweep, shotgun and impaler rows, the six-row heavy panel; the HUD editor, the loadout screen's pistol panel, empty pips over a bright sky and a magazine weapon in the arm slot have no picture)

Settings: local; 553 with a second client or a bot.

553. **Pistol duel at 20 m.** The burst feels snappy, the 1 s reload is a real window. Wrong: reload barely noticeable, or the pistol useless. Note that switching away from a part-spent pistol refills it off-hand.
554. **Reading the pips.** Shotgun pips read as "two shells, both gone"; the impaler name no longer jitters as rounds change. Say whether a reloading row (pips sweeping) is told apart from a partly spent one (ISSUES "Night4 leftovers" (a)), and whether counting 12 pips beats reading "9/12".
555. **HUD editor and loadout.** Move the weapons element in the HUD editor at 720p: no overlap with 12 pips. Loadout screen with the pistol focused: the new "magazine 12, reload 1.0 s" line fits. Look at empty pips over a bright sky.

## CW. Neutral mines (PLAN-night5-mines-neutral, merged 2026-09-20 `b040e1a`; constructors unit tested, teammate shot and blast, turret immunity and owner credit tested through stepWorld with friendly fire off; nothing visible changed, never seen in play)

Settings: `./play --host`, TDM, friendly fire off, two per team.

556. **Teammate clears a mine.** Place a mine in your own doorway, a teammate shoots it: it goes off. Wrong: it survives, or the scoreboard credits the teammate for a resulting enemy kill (the owner gets it).
557. **Blast on teammates.** Stand next to a teammate's mine when an enemy trips it: you take damage although friendly fire is off. That is the plan's no-friend-or-foe rule; say whether it feels right.

## CX. Hover-mine model (PLAN-night6-hover-mine-model, merged 2026-09-20 `8e1c290`; pose, `mine_hovers` and the wire byte unit tested; viewer: the same two-disc figure in flight and settled for all three payloads at 3 to 9 m, clean disc crossing, the arm flash on kinetic and shock, two mines out of phase, a ground mine unchanged beside it; the 2D view, 15 m and 40 m, near-coplanar poses and the settle instant have no picture)

Settings: local, a long corridor map.

558. **Same object throughout.** Throw a hover mine across a corridor at 15 m and at 40 m: it reads as the same object in flight and settled, the spin visible but calm. Wrong: strobing at distance, the blink lost in the motion, a visible pop in rotation when it settles (ISSUES "Night6 leftovers" (b)).
559. **Armed explosive mine.** Arm an explosive hover mine and step into its alert range: say whether you can still see the flash and the blink, the payload red and the alert red are the same (ISSUES "Night6 leftovers" (a)). Compare with a kinetic one.
560. **2D view.** A flying and a settled hover mine in the 2D slice view: same body size, a vertical line pulsing through the centre.

## CY. Melee follows the view pitch (PLAN-night7-melee-pitch, merged 2026-09-20 `9fb7af2`; swing frame, the three hit gates, 3D knockback, the latch, the wire field and a 300-tick replay tested; viewer: blade and trail tilted at +45, -30, +80 and -80 on all three suits, level unchanged, the latch held through a view drop; no shot has a target in it, first person at +-80 and a pitch-0 top view are missing)

Settings: `./play --host`, duel, light against light.

561. **What you see is what hits.** Jet over the opponent and swing looking down: hits. Stand under a hovering opponent and swing level: misses. Wrong: level hits got harder than before (the vertical band at pitch 0 shrank from 1800 to 1200 mm for light on light, ISSUES "Night7 leftovers" (a)); try a level swing at someone on a ledge 1.5 m up. Over-corrected: near-vertical swings hit through floors (report only).
562. **Knockback.** A downward hit on a grounded target: say whether most of the push vanishing into the floor feels right; an upward hit lifts the target.
563. **Reading the swing.** Look at a steep downward swing from outside (invisible for its first half, then through the floor) and at your own steep swing in first person (almost nothing on screen).

## CZ. Shock lance (PLAN-night8-shock-lance, merged 2026-09-21 `5995a7a`; table, energy gate, shock hit, config field, option lists and the wire byte tested; viewer: the cyan blade against the white one on a target from the side and the front, the overcharge rim on the target with the lance only, the melee row dimmed at 155 energy with no swing starting, the N screen's Melee combo at 720p and 1080p; the stat panel with the lance focused, the browser panel's melee select, the row at the 250 threshold and a joined client's view have no picture)

Settings: `./play --host` with a second client; N screen, Melee: Shock Lance.

564. **The price and the payoff.** Chase a skiing light with the lance: a hit visibly grounds them (no regen for 1 s) and you feel the energy price when you miss twice. Wrong: strictly better than the blade (then raise the cost), or never worth the slot.
565. **Telling it apart.** Watch an opponent swing the lance and the blade: the blade box is cyan against white, but the fading trail is the same cyan for both with the default effect colour (ISSUES "Night8 leftovers" (a)); say whether that matters.
566. **Screens.** N screen with the melee slot focused and the lance selected: "Shock Lance", "Energy cost 250", "Hit: 25 % of target energy, overcharge 1 s" on the right; with the blade selected the panel is blank (ISSUES (c)). Browser config panel, loadouts tab: a melee select ahead of the numbered positions; save, restart, the lance is still chosen.

## DA. Shield flash (PLAN-night9-shield-flash, merged 2026-09-21 `00de0ab`; the stamp's set and no-set classes, the fade curve, respawn, the wire field tested; viewer: no shell on an undamaged or regenerating suit, a fade measured to exactly zero by 1100 ms on three suits and both teams, a held shell under sustained fire that goes out when the shield is empty, the turret's permanent shell unchanged; the 2D view, a blast absorbed by the shield and real terrain at range have no picture)

Settings: `./play --host` with a second client, duel with chainguns and discs.

567. **Shield hits against armor hits at 30 m.** You can tell them apart on the enemy by the blue flash; between hits the suit is fully visible in its team colour. Wrong: the flash too faint to see at 30 m (the critic measured it as a faint darkening at 25 m, weaker still on a blue suit, ISSUES "Night9 leftovers" (a)); then the peak has to go up or the cue has to brighten. Flicker under chaingun fire reading as a permanent shell is acceptable.
568. **2D view.** Take a chaingun hit in the 2D slice view: the blue capsule border flashes once and is absent before and after, also while the shield regenerates. A turret's border is still permanent.
569. **Respawn.** Die with the shell lit and respawn: no flash on the new body.

## DB. Ski-jump exploit, jump rate limit (PLAN-night10-ski-jump-exploit, merged 2026-09-21 `e846042`; the capped boost's classes, the cooldown's set, decay, gate and wire field, and 30 s of jump spam on flat ground and 5 s on a 20 degree slope through step() tested; nothing visible changed, never felt in play)

Settings: local, any open map, light suit first, then medium and heavy.

570. **The exploit.** Hold ski + W and hammer jump along a flat stretch: speed climbs only a little above plain skiing (about 12 m/s against 10) and stops. Wrong: it keeps climbing.
571. **Ordinary jumps.** Standing forward jump, walking jump, ski-jump off a lip all feel as before. Wrong: forward jumps from a walk feel shorter.
572. **The cost of the rate limit.** Hop, land, press jump at once: the press is refused for about half a second (the 1.4 s interval against a 0.93 s hop). Try a wall-to-wall chain in a narrow corridor. Say whether that is tolerable until the charged jump exists; the one number is `k_shared_jump_min_interval_ns` in `physics/suit.hpp`, and below about 1.3 s the light suit's exploit is back over the old bound (1300 ms passes by 2 mm/s, 900 ms does nothing).


## DD. UPnP port mapping (PLAN-win3-upnp-port-mapping, merged 2026-09-21 `b5c82be`; address classes, the message per status, the disabled no-op and the no-gateway path tested; run live on the developer's LAN: refused with 403 before the Fritz!Box allowed 192.168.178.7 to share ports, mapped and released by the manual test after (developer, 2026-09-21, who also connected to himself over the public address); the host's own line, the router entry going away on a window close, renewal, double NAT and every Windows arm have not been seen; the Windows rows are PLAN-win6)

Settings: Linux box on the home LAN; the router lets 192.168.178.7 open ports itself since 2026-09-21 (Fritz!Box: Internet, Permit Access, Port Sharing, the device, "Permit independent port sharing").

577. **Host line.** `./play --serve`: within about 3 s one `[net] UPnP: ...` line with the public address; the router's port list shows udp/<port> to this machine; after closing a `./play --host` window the entry is gone (Ctrl-C on `--serve` leaves it until the lease ends, by plan). Wrong: start-up waits for the line, two lines, entry left after a window close.
578. **Off and refused.** `upnp = 0` in the server config: no UPnP line at all, no router entry. With the router permission taken away again: one line that says to forward udp/<port> by hand, with `403` in it.

## DE. Portable start and the zip (PLAN-win5-portable-zip, merged 2026-09-21 `cb4e59d`; the six mode flags, the four marker-and-flag classes, `--play` on the panel's local start and the data half of the zip's layout tested on Linux; the Windows zip has never been built, the static runtime never linked, `build.ps1 -Package` never parsed or run; all of that is PLAN-win6)

Settings: Linux box, a scratch copy so the repo stays clean: `mkdir /tmp/ub && cp bazel-bin/src/unbound/app/main /tmp/ub/ && cp -r maps configs /tmp/ub/ && touch /tmp/ub/unbound.portable`.

579. **Bare start is the panel.** `/tmp/ub/main` with no flags: the browser panel opens instead of a local game. Its local start button starts a game and does not open a second panel. Wrong: a game at once, or a panel loop.
580. **Flags win.** `/tmp/ub/main --play` starts a local game; `--host`, `--connect <ip>` and `--tutorial` behave as without the marker. Delete `unbound.portable`: the bare start is a local game again, as `./play` is.

## DF. Pre-net visual fixes (PLAN-prenet-visual-fixes, merged 2026-09-21 `b3a4a56`; `beamMuzzleFromFlight`, the pip fills, the reload overlay and the reconstructed round's parity with the sim tested; viewer: zones in the picker on `cave` and `rolling_hills` at 720p and 1080p, rail pips on all three suits with the grenade row unchanged, the beam anchored at the muzzle of a jetting firer from the side and the top, the pistol's empty-magazine reload, the shotgun unchanged; the host's and a joined client's picker, a remote shooter's beam and the ego's beam in first person have no picture)

Settings: 3D backend, 1280x720 and 1920x1080, map `cave` unless stated.

581. **Spawn zones.** `./play`, pick a team, reach the spawn picker: team-coloured zone fills on the terrain, own team bright, the other dimmed. Wrong: bare terrain. Repeat with `./play --host` and a second client `./play --connect 127.0.0.1`, and on `rolling_hills_1600x1600`. Then fire the chaingun in play: the cone tracer must still taper (it shares the uniform struct).
582. **Rail pips.** Railgun in the arm slot, each of the three suits: pips bright yellow-green like the beam, a white sweep while cycling, grey while overcharged. Wrong: orange pips. Over-corrected: grenade, protector or grapple pips changed colour.
583. **Beam origin.** Ski fast across `rolling_hills_1600x1600` and fire the railgun 20 times, third and first person; then stand still and watch a second client do the same. Correct: every beam starts at the gun, own and remote alike. Wrong: the beam starts metres ahead of the muzzle. Over-corrected: it starts behind the shooter. Also watch remote discs and grenades for a moment: reconstructed rounds now run one tick further along, matching the server; wrong would be a visible jump when a remote round explodes or despawns.
584. **Reload overlay.** Empty the pistol and the impaler: pips stay as they were, a white translucent bar grows left to right over the whole row, then all pips are full at once; the shotgun still fills two pips in parallel. Wrong: pips sweep one by one. Judge while at it (ISSUES "Prenet-visual-fixes leftovers" (a)): reload the pistol with half a magazine left and the impaler with two rounds left; if you cannot see the bar over the filled pips, say so and the overlay gets a stronger look.

## DG. Rejoin, scoreboard names, remote blast colour (PLAN-prenet-identity-and-blast, merged 2026-09-21 `101b51a`; the fold rules including quit-rejoin-quit-rejoin, names and presence, both codecs, the row order and layout, the payload from the sim to `RemoteExplosionFeed`, and a loopback smoke of the stale takeover with its `k_player_left` tested; nothing here has a picture, the viewer cannot show a scoreboard or a joined client)

Settings: two machines, or two instances with DIFFERENT player configs (`UNBOUND_CONFIG_DIR=/tmp/ub2 ./play --connect ...`); two instances sharing one config share a uid, which is the two-live-claimants case, not a rejoin.

585. **Rejoin keeps the row.** `./play --host` on `cave` with bots; the client joins, scores a kill, quits with the window's close button and rejoins within 3 s. Correct: one row with the kill on both screens, and one "left" line in the feed for the old connection (at once when it had been silent for a second, else at its 5 s timeout). Wrong: a zero row, or two rows. Repeat waiting 10 s before rejoining, then quit and rejoin a second time: still one row with everything.
586. **Departed rows.** While the client is away for more than 5 s: its row shows its real name in grey, under the present players of its team and above the team total, and the total still counts it. Wrong: "agent N", the row vanishes, or it sorts among present rows. Judge the grey (120) on the board's panel: readable but clearly absent; over-corrected would be unreadable.
587. **Late joiner.** A third client joining during 586 sees the same grey named row. Bots read `bot_<suit>` for every viewer, also bots that died before the viewer joined.
588. **Blast colour on the joined client.** Fire the grenade launcher and the thumper at a wall (orange blast), throw a shock grenade (cyan) and an explosive grenade (red), fire the mortar (unchanged green-family blast); the host's screen shows identical colours. Wrong: every grenade-kind blast red on the client. Note the colour of the host's thrown grenade BODY as the client sees it (ISSUES "Prenet-identity-and-blast leftovers" (c)).
589. **Same config twice.** Two instances with the SAME config join one host: both play, both keep their own row while connected, neither is kicked; when one leaves, its numbers fold into the other's row.

