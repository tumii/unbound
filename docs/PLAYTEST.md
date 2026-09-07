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

---

## A. Known broken — do NOT re-report

These are open, root-caused-or-tabled, and already written up in ISSUES.md.
Seeing them is expected; they are not new findings.

- **A1.** ~~The join funnel is bypassed.~~ **FIXED 2026-08-10** — root-caused
  to `DuelSpawnIntent` replaying a placeholder spawn. Now a §M check, not a
  known-broken item.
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

## AA. Default configs, wheel bindings, slot keys (PLAN-housekeep-config-files, merged 2026-09-03, not yet playtested)

Settings: the shipped `configs/default.input.cfg`, no personal input config
(rename yours away for steps 142–146). Any map, medium suit unless stated.

142. **Wheel cycles weapons, not the camera** — SUPERSEDED by §AJ 190: since
    PLAN-add-fov the wheel is unbound from weapons by default (bind it to see
    this). Original: In play, third person: wheel
    down cycles pistol → chaingun → disc_m and wraps; wheel up cycles back.
    Correct: exactly one weapon change per notch and the camera distance does
    not move. Wrong: two changes per notch, or the camera dollies as well.
    Over-corrected: the wheel does nothing at all (notch consumed but no
    weapon change).
143. **In-game capture.** Escape → input tab → click `bind_weapon_next`
    primary → roll the wheel down: the slot reads "Mouse Wheel Down". Backspace
    on the slot clears it; back in play, wheel down now dollies the camera (2D:
    zooms) and no longer changes weapons. Wrong: the slot stays in capture on a
    wheel event, or reads "Mouse Wheel Up" for a downward roll.
144. **Browser capture.** `./play --configure` → input tab → click any binding
    slot → roll the wheel: the field shows "Mouse Wheel Up"/"Down"; save; after
    a restart the game honours it. Wrong: the page scrolls instead, or the
    field shows nothing.
145. **Slot keys by loadout position.** Light suit: 1 equips pistol, 2 the
    disc launcher, 3 and 4 do nothing (no weapon change, no error). Heavy:
    1–4 equip shotgun/chaingun/disc_m/mortar. E still swings without changing
    the equipped slot. Wrong: 1 equips the melee blade, or 3 on a light suit
    changes the slot.
146. **Seeded default file.** With your personal `<name>.input.cfg` renamed
    away, start once: the seeded `default.input.cfg` has 41 key lines
    (`bind_up_jump = Up, Left Ctrl`, `bind_ski_down = Down, Space`, `bind_jump =`
    and `bind_ski =` empty) and the log shows no unknown-key or bad-value
    warning. Wrong: any warning, or fewer keys.

## AB. Weapons balance and modular grenades (PLAN-weapons-balance, merged 2026-09-03 `2f36e21`, not yet playtested)

Settings: default constants, `configs/default.loadouts.cfg` as shipped, one
stationary Light bot where a target is needed.

147. **Bullet yield.** Light with chaingun S vs. a stationary Light bot: a
    continuous burst kills in ~2 s (was 13 s); pistol in ~10 s (was 50 s).
    Wrong: bullets still tickle. Over-corrected: the chaingun out-duels a disc
    at close range.
148. **Radii.** Disc splash visibly reaches ~4.5 m; a mortar's ~9 m — an
    indirect hit that missed by 4 m still hurts. Wrong: old radii; over-
    corrected: you hurt yourself from further than feels fair.
149. **Thumper.** Fires a grenade that explodes where it lands (no bounce),
    hits like a grenade launcher, 2 s reload bar. Wrong: it bounces, or the
    bar is the pistol's.
150. **Loadout ladder.** Loadout screen (N): a medium row with sidearm/small/
    medium combos; put a pistol in all three and spawn — three pistols on the
    HUD, keys 1–3 switch between them. Choose `mine`/`kinetic`: throw one into
    the air — it stops and hovers; walk into it — you are launched hard, damage
    modest. Wrong: the third pistol is refused, or the mine drops.
151. **Chassis.** Sticky: throw at a wall, it sticks and blows after 2 s;
    impact: explodes on the wall at once; bouncy as before.
152. **Pouch.** Throw three grenades as a Light in rapid succession
    (hold-release ×3): the three pips empty left to right, then refill one at
    a time, ~10 s each; while holding F the translucent cooking overlay fills
    across the row. Wrong: a fourth throw, or all pips refilling at once.
153. **Melee never throws.** E repeatedly: no grenade is ever thrown.
154. **Live loadout.** Edit a row in the screen, Select, die, respawn: the new
    loadout is in hand; no restart, no menu reload.

## AC. HUD editor v2 — panel + bars, names and groups, a preview that draws (PLAN-hud-editor, merged 2026-09-04 `1bf5071`, not yet playtested)

Settings: fresh `configs/` (so the new `default.hud.cfg` seeds) or delete your
`.hud.cfg`; 3D backend, then 2D (X). Reference: §W 119's picture from before.

155. **Split looks like the block.** Launch, spawn: shield/health/energy bars
    sit bottom-left exactly where the old three rows were, labels
    `Shield 500/500` etc. inside each bar at its top-left, a translucent dark
    panel behind them with an 8 px margin. Wrong: bars shifted, labels above
    the bars, no panel, the panel over the bars (line order broken).
156. **Bars are independent.** In the in-game HUD tab set the health line's
    `color=#FF4040` and `offset=24,-140`: only the health bar recolours and
    moves; the panel and the others stay. Set the panel's `border=2`: a white
    outline. `enabled=0` on the panel: bars stay, backdrop gone.
157. **Vertical label.** The speed bar still shows its label above the bar
    (`Speed 0 km/h`, growing as you move; full at 360 km/h). Wrong: label
    inside the 28 px bar, cut off.
158. **Preview draws.** Escape → HUD → Edit in browser: the four crosshair
    lines are short strokes at the centre (not four boxes), labelled
    `crosshair_left` etc.; the panel a dark box with three coloured bars,
    labelled `status_box`, `shield`, `health`, `energy`. Add `type=circle
    name=ring anchor=center offset=0,0 radius=30 border=2 color=#FFFFFF80
    fill=#FF000030`: a translucent red disc with a half-transparent white
    ring. Add `type=text name=hi anchor=top offset=0,40 text="hello" font=32
    color=#00FF00`: green 32 px text top-centre, box sized to the text.
    Wrong: placeholder boxes; alpha ignored; a line drawn from the box corner
    instead of its `from`/`to`.
159. **Selection both ways.** Click the shield bar in the preview: its row
    (`hud_element_4`) gets an outline and scrolls into view; the bar is
    outlined yellow, the other three `status` members faint yellow. Click
    into the `hud_element_8` (weapons) text field: the weapons box becomes
    the highlighted one. Click empty canvas: no highlight.
160. **Group drag.** Drag the health bar 300 px right: panel, shield, health
    and energy move together, all four `offset=` tokens change by the same
    delta; the speed bar does not move. Save; in game (within a second) the
    block sits 300 px further right with the panel still framing the bars.
161. **Undo.** After two separate drags the button reads `undo drag (2)`;
    click: the last drag's lines (all group members) revert to their exact
    previous text and the preview snaps back; click again: `(0)`, disabled.
    A mousedown without moving adds no entry. Reload: the stack is empty.
162. **Errors still local.** Type `name=has space` into a row and Save: the
    game logs the line's error, keeps the last good layout, the in-game tab
    names the line; the browser preview skips that line (no crash). Fix it →
    it comes back.
163. **2D backend (X)**: steps 155–157.

## AD. Modelled thrusters (PLAN-jetpack-blast Phase B, merged 2026-09-04 `72bccec`; viewer-reviewed, not yet seen in game)

Settings: 3D backend, any map, Heavy for the most thrusters (16 flames), then
a Light. Viewer shots A–F already match the plan's table (orchestrator,
2026-09-04); these are the in-game checks.

164. **Outlets.** Standing still: small grey-darkened spheres at the back,
    both shoulders and both boots, no flames. Wrong: the old sphere-chain
    plume; outlets floating off the body.
165. **Direction.** Jet straight up: boots, back and both shoulders flame
    downward (shoulders fire on a pure vertical thrust — by the table's rule,
    not a bug). Jet left: the left shoulder goes dark, the right shoulder and
    back flame to the right. Jet down: boots dark, top thrusters flame
    upward. Wrong: any thruster flaming on its travel side.
166. **Dash.** Dash: flames visibly fatter and brighter for ~0.15 s.
167. **Backfire.** Jet up from the ground: a translucent sphere in your effect
    colour at the feet, ~1.3 m at 1 m clearance, gone above 3 m. Wrong: none
    (compare F3 `jet_clearance_mm`); a sphere while hovering high.
168. **Remote agents.** Watch a jetting teammate: their flames point down
    regardless of their thrust direction (known limit — `thrust_accel` and
    `view_yaw` are not replicated; ISSUES if it bothers you).
169. **Flame length.** 3 m flames (`k_thruster_flame_length_mm`) — say if
    they read too long in play; the viewer crops them at close range.

## AE. Weapon models v2 — mounts, muzzle, melee sweep, swap, colours (PLAN-weapon-models-2, merged 2026-09-04 `d5ae478`; viewer steps done, game steps open)

Viewer (orchestrator, 2026-09-04, developer's display): Heavy first person
shows the mortar tube entering top-left with the shell leaving its muzzle;
Heavy from the front shows the white blade left, yellow sidearm right, three
boxes on the back; the swap lands the chaingun in the hand between 150 and
200 ms with no double copy; the melee blade sweeps with a trail through
300 ms. The plan's "no trail at 600 ms" was inconsistent with its own
650 ms design — the trail is gone by 700 ms after the commit. Not judged by
eye: the chaingun muzzle's suit invariance (rounds too small in the frame;
pinned by tests instead).

170. **Colours match the HUD.** Play a Heavy; cycle the slots: the equipped
    box's colour equals its HUD bar colour (shotgun yellow, chaingun yellow,
    disc blue, mortar green); melee white. Throw a grenade (F): it leaves
    from the upper right of the view. Wrong: brown/olive/dark-red boxes; the
    grenade leaving from the centre or the left.
171. **Mounts in first person.** Medium and Heavy: the held small/medium box
    sits lower right and the large one enters from the upper left, at the
    same screen place as on a Light. Wrong: the box barely visible or off
    screen on a Heavy (the pre-v2 complaint).
172. **Remote swaps and swings.** `--host` plus a second client `--connect`:
    from the host's third-person view the joined player's switch animates
    back→hand and the melee swing shows the blade and trail. Wrong: the
    remote box teleports; the swing shows nothing.
173. **2D.** In the 2D backend (X) the equipped box, the side boxes and the
    swing blade + fading trail draw at the same places as in 3D, projected on
    the slice. Known: the 2D boxes still aim along the slice heading, not the
    mouse (ISSUES "Weapon model does not track the aim").
173a. **Heavy in third person.** Your held box sits about a metre in front of
    the body (by design of the first-person calibration; ISSUES "A Heavy's
    held weapon floats"). Say whether that is acceptable or wants a separate
    third-person pose.
174. **Trail lifetime.** Swing once and watch: the trail is gone about 0.7 s
    after the swing started, before the next swing is allowed. Wrong: a
    residue that never fades; no trail at all.

## AF. Four small app fixes (merged 2026-09-04 `091e211`, not yet playtested)

175. **K while dead.** Die, let the map open, do not click: press K — you
    respawn at the spawn you last confirmed, no picker round-trip. First death
    of a session (nothing remembered): K opens the picker as before. K while
    alive: suicide + map as before. Wrong: K does nothing while dead, or
    respawns somewhere else.
176. **Chat fades.** Send a chat line: it holds ~12 s, then fades over ~3 s.
    Wrong: it stays until pushed off by 16 newer lines.
177. **Scoreboard top speed.** Tab in a team game with two players on one
    team: the team's top-speed total equals the faster player's, not the sum;
    kills/deaths/damage still sum.
178. **Dead bot names.** Kill a bot, Tab: its row still reads `bot_<suit>`,
    not `agent N`.

## AG. Attach cues on grip load; 2D weapon aim (merged 2026-09-04 `2fd4882`, not yet playtested)

179. **Attach cues.** Stand and walk on a flat roof or a gentle slope: no
    attach hum, no "attachable" arrow. Ski onto a sub-vertical structure face
    or a wall: hum and arrow as before. Wrong: hum while walking; no cue on a
    steep face you can grip.
180. **2D aim.** In the 2D backend (X), stand still and move the mouse around:
    the held box (and the resting blade) turn to follow the mouse; walk one
    way while aiming another: the box follows the mouse, not the heading. A
    bot's box still follows its own movement. Wrong: the box fixed along the
    slice heading.

## AH. Skybox (PLAN-classic-maps engine half, merged 2026-09-04 `f2c4c84`)

Orientation confirmed by the orchestrator on the GPU with the labelled probe
(`bazel run //src/unbound/testing:gen_skybox_probe -- <dir>`, then
`map_compile`, then `scene_viewer --map <dir>/probe.fpsmap`). Nothing to
confirm in game until a map carries a `skybox` (the classic maps). One thing
to do after pulling: **rebake the shipped maps** — `bazel build //maps:all &&
cp -f bazel-bin/maps/*.fpsmap maps/` — the `.fpsmap` trailer grew and an old
file fails to load.

## AI. Classic maps (PLAN-classic-maps, merged 2026-09-04 `93f84c7`, viewer-checked, not yet played)

Settings: `render_mode = 3d`, `game_mode = tdm`, `team_count = 2`. Rebake
first (`bazel build //...`).
Developer 2026-09-04 (2nd round): still terraced — the pack decode was wrong;
fixed and regenerated in `bf3385e`; developer 2026-09-04: "smoothness seems
restored" — the terrain half of 182 is confirmed; orientation/flags still to check.
Developer 2026-09-04: skies and faceting fixed since (`7a7d950`, `2fc561f`,
`af5cfd0` — generated skies, per-square diagonal, ×2 Catmull-Rom upsampling to
4 m cells). Re-run 181–187; note the spawn/flag strips sit 4 m off-centre
(ISSUES leftover (a)) until the next regeneration.
Caveat: the terrain origin, which edge is team 1's, and whether the pack's
PNG row 0 is south are heuristics (no `.mis`); step 182 is where that shows.

181. **Katabatic loads.** `map_path = maps/katabatic_t2.fpsmap`, join team 1:
    your spawn zone is the strip at your edge; the flag pedestal is visible
    from spawn; the snow sky does not move when you translate and rotates
    with the camera. Wrong: sky parallax; no sky; pedestal floating/buried.
182. **Orientation.** Ski the classic route (down the base hill, across the
    middle, up the enemy hill): the terrain reads like the original — front
    hill, flat middle, two side ridges. Mirrored/transposed → say which way;
    the fix is a flip in `read_heightmap_png` or a different team-1 edge in
    `stub_mission_from_heightmap`, not a re-bake by hand.
183. **Heights.** The pedestal sits on the ground at both flags (no float,
    no burial).
184. **Travel time.** Base to base without dash on Katabatic: near the 30 s
    the CSV names for a ctf map; note the three maps' numbers.
185. **2D.** `render_mode = 2d`: the three maps load and play; no sky.
186. **rolling_hills sky.** The clear-day sky shows; a screenshot for the
    README if you like it.
187. **Dangerous Crossing, Raindance.** Steps 181–183 on each.

## AJ. Field of view (PLAN-add-fov) — CONFIRMED 2026-09-04 ("Zooming (fov) works great"); 188–194 struck

Setup: `render_mode = 3d`, `view_mode = first`, 1920×1080, a fresh
`configs/default.*.cfg` (or a personal input file without `bind_weapon_next`/
`prev` and without `fov_*` keys). Local play on rolling_hills. F8 done by the
orchestrator (default viewer frame is 90° horizontal, no first-frame glide).


## AK. Minimap and map overview (PLAN-add-minimap, merged 2026-09-04 `5ff0f5b`, not yet playtested; game-only — the viewer draws no HUD)

Developer 2026-09-04: "seems to work fine, BUT hard to judge since the debug
view renders over it"; spawn-screen symbols missing; browser watch untested;
three defects filed in ISSUES and in flight — re-run 195–203 after they land.
Settings: `./play` (local), map `rolling_hills_1600x1600`, default `hud`
config (fresh checkout or delete the personal hud file so the 15-line
default seeds).

195. **Default minimap.** Spawn in 3D: a 180 px square top-left (since `00aca87`; was top-right), translucent
    dark background, whole map letterboxed with grey height shading, white
    1 px border; your symbol (small light-grey disc, neutral ring, white outer
    ring, a short heading line) moves as you ski; bots as discs without the
    white ring. Wrong: missing, wrong corner, terrain outside the border.
196. **Shots and blasts.** Fire a mortar at a bot: a green dot travels across
    the minimap; on impact a green ring expands and fades within ~⅓ s.
    Chaingun rounds: tiny yellow dots. Wrong: dots that never disappear;
    rings that stay; a white ring (the kind must colour it).
197. **Scale.** HUD tab, line 15 `size=360,360`: symbols roughly double, the
    map fills the box; `size=90,90`: symbols shrink to their floor and stay
    legible. Over-corrected: symbols bigger than the box.
198. **Range.** `range=200` on the line: 200 m across, centred on you; ski to
    the map edge — the world scrolls under you, outside shows as background,
    no jump. `range=0`: whole map again.
199. **Both backends.** X (2D): same minimap, same symbols, top-left (since `00aca87`; was top-right).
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
203. **Team colours.** Host a `tdm`: rings on the HUD minimap and discs in the
    browser use the same red/blue as capsules and zones.

## AL. Playtest-batch fixes (merged 2026-09-04 `7a7d950`, not yet playtested)

Developer 2026-09-04: 204 CONFIRMED ("debug view position is fixed").
204. **Debug widget below the minimap.** 3D, F3 on: the force widget sits
    below the minimap (the `debug_vectors` line's `offset=-16,212`), never
    over it, with your personal `.hud.cfg` too (a hint appears in the HUD tab
    if that file predates line 15). `enabled=0` on the line hides only the
    passive layout copy; F3 still works. Wrong: still over the minimap; F3
    showing nothing at all.
205. **Map-screen symbols.** M in 3D: agents (team rings, your white ring +
    heading), shots and blast rings on the map screen, like the minimap;
    zones/markers as before. X then M in 2D: same (rings thinner).
206. **Spectate ↔ map.** F8 to watch, M opens the map, M again returns to
    free-fly without picking a team.
207. **Skies.** Katabatic: deep blue-black night gradient with the engine's
    own stars, no photo; Raindance: uniform rainy grey. Rebake first.
208. **Browser shots.** Play tab watch view: shot dots and blast rings in the
    projectile's colour.

## AM. Crosshair aim (merged 2026-09-04 `031ab81`, HIGH fix, not yet playtested)

Developer 2026-09-04: "crosshair offset seems fixed" — 209 CONFIRMED for the
trajectory; the off-centre explosion on slopes is ISSUES "Explosion drawn
off-centre", fix in flight (re-check as 210 when it lands).
209. **Shots hit the crosshair.** Every suit, first person: aim at a distinct
    spot on a wall or the ground at 5 m, 20 m and 60 m with pistol, chaingun,
    disc, mortar (lob aside) and a grenade throw: the round passes through
    the crosshair point (mortar/grenade: the launch line does, gravity
    aside). Heavy is the worst case (largest muzzle offset). Wrong: the
    impact offset to the muzzle's side; a shot that veers when aiming very
    close to your own body (fallback).

210. **Explosion centred on slopes** (merged 2026-09-04 `bb994a9`). Fire a disc
    at a hillside at 20–60 m: the blast ring is centred where the disc met
    the ground, on the crosshair line, not displaced up-slope; a mortar shell
    lobbed onto a ridge likewise. Wrong: the sphere hanging off the impact
    point or inside the hill.

## AN. Bot spawns, weapon-key labels, spawn weapon (merged 2026-09-04 `cfd4908`, not yet playtested)

211. **Bots in their zones.** Host a `tdm` with bots on Katabatic or
    rolling_hills: every bot appears inside its team's spawn strip, none on
    top of another or on you after a respawn. Wrong: a bot off-zone or
    overlapping.
Developer 2026-09-04 on 212: keys must be LEFT of the bar, not in the name,
and melee/grenade keys must show too — ISSUES, fix in flight; re-check after.
212. **Weapon-key labels.** HUD line `weapons keys=1`: each row is prefixed
    with the actual bound key (`1`…`4` for the occupied non-melee slots in
    order, E for melee if bound, nothing when unbound); rebind a slot key in
    the menu — the label follows; `keys=0`: no numbers at all. Wrong: "1
    Melee".
213. **Spawn weapon.** Spawn as Heavy: the mortar is in hand; Medium: the
    disc launcher (medium slot); Light: the disc (small). Wrong: the sidearm.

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
219. **Skies.** Each new map shows its gradient (rainy grey, ice-blue day,
    overcast alpine, warm dusk, dry clear); `dangerous_crossing_t2` keeps its
    photo; no parallax when you translate.
220. **2D.** `render_mode = 2d`: every new map loads and plays.

## AP. HUD bars and key column (merged 2026-09-04 `fbb4422`, not yet playtested)

221. **Bar labels.** Fresh `default.hud.cfg` (or delete your personal one):
    shield/health/energy are weapon-bar-sized rows with `Shield 500/500`
    etc. drawn above each bar and readable at any fill. Wrong: text behind
    the fill; bars the old 34 px height.
222. **Key column** — SUPERSEDED 2026-09-05 (developer: keys as caps centred per
    weapon row, see ISSUES "HUD: key caps per weapon row"); original: `weapons keys=1`: the key sits in its own column left
    of each bar (E for melee, F for the grenade row, 1–4 for the slots), the
    name no longer starts with a number; `keys=0`: no column. Wrong: keys
    inside the name; melee/grenade rows without a key.

223. **Minimap heading** (merged 2026-09-05 `cc7d326`). Stand still and turn: your
    tick on the minimap turns with the view (3D: mouselook; 2D: mouse aim);
    a followed bot's tick still follows its movement. Wrong: the tick frozen
    or pointing along your last movement.

## AQ. Tutorial course, part 1 (PLAN-tutorial-map, merged 2026-09-05 `89c9345`, game-only — the viewer draws no HUD; not yet playtested)

Setup: `bazel build //...`;
move `configs/active.cfg` and any personal `*.player.cfg` aside so
`default.player.cfg` (`tutorial_completed = 0`) loads; `./play`.

224. **First launch routes to the tutorial** — SUPERSEDED 2026-09-06 by 264. 2D side view on a flat start,
    checklist panel at the right, "Move left and right" active, LEFT/RIGHT
    caps with the bound names. Wrong: the map/spawn screen.
225. **Locked keys are inert.** Up, Down, RMB, LMB before their phase do
    nothing; K, Escape, Tab, PrintScreen work.
226. **Move → jump → step → slope.** Walk 5 m each way, jump, the 0.8 m step
    needs a jump, reach the slope.
227. **Ski.** Hold Down downhill: completes after ~1 s of real skiing (DOWN cap
    lit). Over-corrected: completes while standing still.
228. **Building.** Jump alone never reaches the roof; jump + RMB lands on it.
229. **The gap, three ways** — SUPERSEDED 2026-09-06 by 271. Walk off: fall, hint after ~1 s, K respawns on
    the roof; ski + kicker, no jet: fall short; ski + kicker + RMB: land on
    the far shore. Straight-up jet from the valley floor is capped by a
    ceiling at 22 m (the shore is 14 m — see ISSUES "Tutorial leftovers").
230. **Blocks** — SUPERSEDED 2026-09-06 by 272 (the prompt now also names slot 1). Prompt names the ball launcher and LMB; three grey 1-hp blocks
    under a low roof, one ball each removes them; no jumping over.
231. **Shielded blocks.** Blue-outlined blocks; balls chip the shield; after
    ~100 shield damage the prompt says balls won't cut it and names keys 2
    and 3 (pistol replaces the ball launcher; chaingun); the outline blinks
    while regenerating; no Melee row anywhere in 2D.
232. **Lessons.** Two-sentence prompt; walk into the arena.
233. **Boss.** A heavy jumps, jets, falls, fires mortar → disc → grenade →
    shotgun in a loop; dying returns you to the arena entrance with your
    weapons, the boss keeps its damage; kill it.
234. **Views.** X → 3D side view; Z → third person mouselook; Z → first
    person; "Part 1 complete"; `default.player.cfg` gets
    `tutorial_completed = 1`.
235. **Second launch is free play.** `./play` → ordinary spawn screen;
    `./play --tutorial` restarts; the browser Play tab's "Start tutorial".
236. **Keymap element in free play** — SUPERSEDED 2026-09-06 by 274. `type=keymap name=keys anchor=bottom
    offset=0,-40 size=180,90 set=slice`: inverted-T caps light with the keys;
    `keys=0` hides names; `set=free` shows the WASD set.
237. **3D check of the course.** `render_mode = 3d` with `--tutorial`: blocks
    are boxes with a translucent blue shell while shielded; roof/barrier/
    arena boxes as the table says.

## AR. Scene viewer HUD/menus refactor — game side (PLAN-scene-viewer-hud-menus, merged 2026-09-05 `b40da4f`; viewer steps 3–4 done by the orchestrator)

238. **The game is unchanged.** `./play` on `testbed`: the join screen (panel
    top-right, "CHOOSE YOUR TEAM", "F1: play", spectate, nine greyed loadouts,
    prompt, greyed "Spawn Here"), then the Esc menu and N loadout screen look
    exactly as before (they now come from `app/shell_panels`/`app/hud_state`).
239. **Buttons still act.** Click "F1: play", a loadout, "Spawn Here"; `./play
    --connect 127.0.0.1` with nothing listening shows the centred
    "Connecting to …" box.

223a. **Minimap north-up** — CONFIRMED 2026-09-05 ("minimap fix confirmed"). (merged 2026-09-05 `9df01d9`, supersedes 223). The minimap
    is north-up (world +y at the top); turning left sweeps your tick
    counter-clockwise; the terrain and bots sit where they are in the world.
240. **Key caps and thin bars** — caps CONFIRMED 2026-09-05; bars superseded by step 242. (`9df01d9`). Each weapon row shows its key in a
    rounded cap centred on the row; shield/health/energy are weapon-bar-thin
    at a tight pitch with the numbers inside, bottom-right, never hidden by
    the fill. Wrong: caps in the name row; numbers above the bar.
241. **Explosion sound retest.** Fire the slot-2 weapon on button-down with
    bots present and with `bots = 0`, default bindings, without having fired
    the spawn weapon first: any explosion sound on press? Say which
    combination reproduces it (ISSUES "Explosion sound … UNCONFIRMED").

## AS. HUD polish (PLAN-hud-polish, merged 2026-09-05 `00aca87`; viewer-checked at 1280 and 1920, not yet played)

First delete or regenerate your personal `.hud.cfg` (it is 16 lines now; the stale-file hint only fires on a missing line 15).

242. **One row family.** Spawn as Heavy (six weapon rows). Correct: shield/health/energy bars are the same width, height and spacing as the weapon rows, caption above, number inside bottom-right and readable on a full bar; all six weapon rows sit at the same pitch inside a translucent backdrop that covers the top row. Wrong: squeezed rows, a row outside the backdrop, numbers smeared into the fill. Over-corrected: the backdrop taller than the rows by more than the 8 px margin.
243. **Corners.** Minimap top-left, chat under it, ping/fps top-right, nothing under ping/fps at launch. Press F3: the force widget appears under ping/fps and does not cover the minimap. Open the Player Debug window: it sits below the chat, not on the minimap.
244. **Speed unit.** Config menu → player → `speed_unit`: switch `kmh` → `ms` → `mph` while moving. Correct: the number inside the speed bar and the caption below change at once, no restart. Wrong: caption stays `km/h`, or the value needs a reconnect.

## AT. Spawn funnel: one-click pick, reservations, spawn-in-the-orb (PLAN-spawn-funnel, merged 2026-09-05 `2fb12bc`; not yet playtested)

Settings: `render_mode = 3d`, `view_mode = first`, `respawn_delay_s = 3`, `spawn_reservation_distance_m = 5`, map `testbed`, mode `tdm`, `bots = 2`. Run `./play --host` and a second instance `./play --connect 127.0.0.1` (same team as the host).

245. Die (K). On the map screen press and release without moving: you appear at that point within a frame, in FIRST person, facing the map centre, inside the shell; "Spawning in 3.0 s" counts down; mouse look works; LMB fires nothing; 1–9 switch the weapon in hand (HUD shows it); after 3 s the shell pops, you drop the 10 m to the ground and can fire. Wrong: a third-person preview camera, the map staying on screen, the view switching to third person, movement during the hold. Over-corrected: mouse look frozen or slot keys dead.
246. Die again, press, drag 100 px to the right, release: you face the drag direction. Drag 3 px: you face the map centre.
247. Second client (same team): open its map screen while the first is held; the first's marker shows a 5 m ring. Click inside the ring: refused, prompt "TOO CLOSE TO A TEAMMATE'S SPAWN"; click just outside: accepted. Switch the second client to the other team (F2): the ring disappears and a click on the first's point is accepted.
248. During the hold have the host stand at the spawn and hit the held body with the mortar and the chaingun: no damage, no knockback, no hit marker on the host; K during the hold kills you and reopens the map screen.
249. M while alive, pick a new point, release: no death, no countdown; the map screen of the other client shows the new ring position.
250. `render_mode = 2d`: repeat 1 — the countdown and a translucent circle around your capsule are visible on the slice view; you stay in the 2D view (no map screen) during the hold.
251. Bots: with `bots = 2`, at match start both bots sit in shells for 3 s and then move.
250. **Duel promotion after a re-pick.** Mode `duel`, host alive: press M, pick a new point, release; then die and get promoted from the queue: you spawn at the NEW point (host and joiner alike). Wrong: the old point.

## AU. Maps: per-layer colours, classic bases, spawn boxes, north-vs-south (PLAN-improve-maps-again, merged 2026-09-06 `d5a967b`; overview shots viewer-checked for zones/colours, not yet played)

Note: katabatic_ta bases were NOT moved (ISSUES "Classic-map placement research needs three developer calls"); raindance_ta's terrain will not read like the original.

Settings: `render_mode = 3d`, `game_mode = tdm`, `team_count = 2`; rebake first (`bazel build //...`); `map_path = maps/<name>.fpsmap`.

251. **Colours, rolling_hills.** Ground shade as before (grey height palette, no tint); the 5 m x/y grid reads green, the 2 m height lines brown, both a touch stronger than the old grey lines. Wrong: a green tint over the whole ground (the fill leaked); lines still grey (uniform not pushed). Over-corrected: lines so strong the terrain reads as a wireframe — say by how much to lower `a`.
252. **Colours, classic maps.** Katabatic reads snow-white with a blue grid; Raindance/Riverdance ochre-brown; Dangerous Crossing grey-green rock; Arx red mesa; Drydock dusty tan. Height shading is still visible through the fill (hills lighter than valleys). Wrong: flat single-colour ground (fill alpha too high); the map-select overview no longer grey-by-height (the overview mix must still dominate).
253. **Structures unchanged.** On Katabatic the base blocks keep the old grey grid look (structures are not styled).
254. **North vs south.** Open the map screen (north-up) on every classic map, rolling_hills and cave: team 1's zone is the southern one, team 2's the northern; the flag pedestals are inside the play field, each zone a rectangle behind its own flag (classic maps) — no zone touches the far map edge unless the map is small (`riverdance_t2` may clip). Wrong: zones left/right of each other; a zone in front of its flag.
255. **Orientation vs the original.** For each classic map, spawn team 1 and ski to the enemy base: the terrain reads like the original (Katabatic: down the base hill, flat middle, the two side ridges; Dangerous Crossing: the chasm between the bases; Raindance: the two mesas). Mirrored/transposed → say which; the fix is `flip_x`/`rotate_quarter_turns` in that map's manifest, not a regeneration.
256. **Spawn box distance.** Pick the point nearest the enemy in your zone: you are ≥ 50 m behind your own flag; the far edge of the zone is about a quarter of the base-to-base distance behind the flag. Over-corrected: a zone so deep the rear half is outside the interesting terrain — name the map.
257. **Bases.** Each classic map shows its two bases as clusters of blocks (bunker, towers, pads) where the original had them; the flag pedestal sits within the cluster; blocks stand on the ground (no floating, no burying more than their skirt). T:A maps: bases where you remember them, not on the map edge.
258. **Bridges.** On maps with a bridge (Dangerous Crossing family, Katabatic where the research lists one): a flat deck spans the chasm at the right height; you can walk/ski across; ends meet the terrain within a jump. Wrong: deck buried in the terrain or floating high (say by how much, in metres).
259. **Aqueduct (arx_novena_ta).** A half-pipe trough runs where the original's aqueduct runs; you can ski inside it and ride the walls; it is open at the top. Wrong: the pipe is on its side (yaw off by 90°) or upside down (a convex roof — sweep start wrong).
260. **Sky follows the turn.** On `dangerous_crossing_t2` (photo sky, rotated 1 turn) the sun/bright side of the sky is where it was relative to the terrain before this plan (compare with an old screenshot) — the sky turned with the world.
261. **cave.** The two triangles are south and north, walkable floor throughout, the solid wall at y = −70 m is not inside team 1's triangle.
262. **2D.** `render_mode = 2d`: every map loads; the ground colours are unchanged (2D is out of scope).

## AV. Tutorial unblocked (`7dcaef6`, not yet playtested)

262. **Fire phase holds the ball launcher** — SUPERSEDED 2026-09-06 by 272. `./play --tutorial` fresh (`tutorial_completed = false`): at the fire step the weapons widget shows the ball launcher highlighted with no melee and no grenade row; LMB fires a ball without touching a slot key; at the switch step the pistol replaces it. Wrong: melee still highlighted, a swing on LMB, a grenade row. Then run the whole course and report where you get stuck, if anywhere.

263. **Jet + forward in 3D** (`7126c1c`). `render_mode = 3d`, free heading: hold jet and W only, no strafe: you accelerate forward and up along the thrust vector (as jet + strafe already did). In the 2D clamped slice the same keys still hover. Wrong: hovering in 3D with W held; free-falling in 2D with W held. Over-corrected: say if jet + W now feels stronger than jet + A/D.

## AW. Tutorial part 1, second pass (PLAN-improve-first-half-of-tutorial, merged 2026-09-06; not yet playtested)

Setup: `bazel build //...`; move `configs/active.cfg` and personal `*.player.cfg`/`*.hud.cfg` aside; `./play`.

264. **Name.** First launch: 2D, chat line "(spec) unbound-tutor: What is your name, friend? Press Y…", panel shows the single task "Tell me your name", no bars, no minimap, a dark `keys` overlay left of the weapons box with UP/LEFT/DOWN/RIGHT/JET caps and their key names. Press Y, type your name, Enter: your line appears, then "Nice to meet you, <name>!" and the move prompt; panel now has two rows. Restart `./play --tutorial`: the question is asked every run; the greeting uses the new answer. Wrong: the name prompt skipped, name not saved (`configs/default.player.cfg` `player_name`), no "(spec)" prefix, "(unbound)" in the first line (ISSUES "Tutorial pass 2 leftovers" (a)).
265. **Reveal.** No upcoming rows ever show; each completed row turns green and the next appears.
266. **Keys overlay.** Pressing Left/Right/Up/Down/RMB lights the matching cap; the panel shows no caps; every cap's key name stays inside its cap (RMB, not "Mouse Ri…").
267. **F3.** At the "keep going right" step the prompt mentions F3; the force arrows are absent until F3, present after, gone on F3 again.
268. **Bars.** Energy bar (and the status backdrop) appear the moment the building step starts; health + shield appear at the fire step. Speed bar sits at the right-centre with its unit below; it does not overlap the panel or the weapons box at 1280×720 and 1920×1080.
269. **Building seam.** Walk from the roof onto the ramp: no kick-up, a smooth 24→18 m descent, then the terrain ramp. Try it ten times.
270. **Terrain.** Plateau and bowl visibly undulate (gentle swell), structures flat; no seam gaps at the step or the building base; `render_mode = 3d --tutorial` shows rolling ground off the slice too.
271. **The gap.** Ski, kicker, jet: land on the ledge (x 46–54) or the shore. Ski without jet: fall ~46 m into the valley, survive, hint after ~1 s, K respawns on the roof; walking back up the cliff is possible but slow. From the valley floor, jetting straight up never reaches the ledge's underside; from the ledge, jetting straight up never clears the tunnel wall. Over-corrected: the crossing needs more than one attempt out of three with a clean ski.
272. **Slot key / fire phase** — SUPERSEDED 2026-09-06 by 279. At the fire step the weapons widget shows the ball launcher highlighted with no melee and no grenade row; press 1 (or Delete): it stays/gets selected, LMB fires; 2/Q do nothing until the switch step. Wrong: melee still highlighted, a swing on LMB.
273. **Minimap.** Absent in 2D and in the 3D side view (X), present in third/first person (Z) at the end; `enabled` still 1 in the HUD tab.
274. **Free play.** Second launch → ordinary spawn screen; the `keys` element shows your bound movement keys as the big glyphs in 3D mouselook and the inverted T in the 3D side view; bars all present.
275. **Respawn under roofs.** Die in the arena (boss phase): you respawn on the arena floor, not on its roof. Same in the corridor.

## AX. Tutorial playtest findings (PLAN-tutorial-playtest-findings, merged 2026-09-06 `0ed675e` + `d35a0d1`; not yet playtested)

Setup as §AW. Re-run 264–271, 273–275 on the new map, plus:

276. **Spawn slot** — FAILED 2026-09-07, fixed the same day (tutorial spawns bypassed the guard): RE-TEST in the tutorial and in free play. Free play on any map, any loadout: the spawn comes up on the loadout's default slot (pistol for the default loadout), never melee; also after a respawn with a different loadout, and as a `--connect` client. Wrong: melee highlighted at spawn.
277. **Zone list.** Each zone (plateau; slope/bowl; building; roof/gap; shore..lessons; arena) shows only its own tasks. When the zone's last task turns green the list stays and the hint reads "You may proceed to the next task (move right)."; the list switches when you reach the next zone's start. Note: after the gap you walk ~12 m on the shore before the switch while the fire prompt is already in chat (by spec — say if it confuses).
278. **UP/DOWN caps** light while Up/Down are held (default bindings).
279. **Room progression.** Fire step: ball launcher, three unshielded blocks at the room entry. Inside the room the pistol is granted and the prompt says so; hitting the first shielded block once grants the disc launcher S; destroying it grants bouncy explosive grenades with a one-line regen hint (one at a time, 10 s); the throw key works from then on; destroying the second block opens the lessons. No chaingun anywhere. Wrong: a grant arriving early/late, the pistol lesson skipped.
280. **Terrain.** Rolling hills everywhere (3 m swells over ~80 m), no flat plateaus; the step (walk west from the spawn, look at it from y ≠ 0 too) and the house stand on the hills without light under them; from the valley floor look up between the pylons: the plate's underside meets the pylon tops without flicker; steep hill → natural kicker → sheer cliff; the valley is ~51 m deep; the far shore is a plate on two pylons and its underside overhangs them. Ski + kicker + jet still crosses with a clean run; ski alone falls short; a straight-up jet from the valley never reaches the plate.
281. **BOSS_2D** — PARTIAL 2026-09-07 (no shotgun at a player behind); no code defect found, the volley is proven in a sim test — RE-TEST standing clearly behind and level with the boss, and say whether it turns / switches weapon at all. The scoreboard/roster names the boss BOSS_2D. Stand in front: the mortar→disc→grenade→shotgun volley, aimed at you (not at the map origin). Get behind it: it alternates sticky kinetic grenades and shotgun at you while still jumping/jetting. Wrong: shots flying off to the left regardless of where you stand.

## AY. Models v3 — weapon parts, disc, view angles on the wire, throwing arm (PLAN-visual-fidelity-weapons-arm, merged 2026-09-07 `7b956e5`; viewer steps done by the orchestrator except 3)

Viewer evidence 2026-09-07 under `/tmp/unbound_sv/visual-fidelity3/` (regenerate with `tools/scene_viewer/scenes/*.sh` after `bazel build //tools/scene_viewer`): shotgun twin blocks, back stack above the back thruster, chaingun_m barrel spin, disc as a plate top-down and a bar edge-on, and the arm cycle inside the suit's box are confirmed.

282. **chaingun_l twin clusters.** In game, third person, heavy with chaingun_l in the large slot, look at yourself from the front while holding fire: one block with two clusters of four barrels side by side, both spinning. Wrong: one cluster, static barrels.
283. **Remote heading.** `./play --host` and `./play --connect 127.0.0.1`, both 3D third person. Turn the joined player in place: on the host's screen its held weapon, arm and thruster bodies turn with it within a snapshot's delay; strafe while looking forward: the weapon points where the player looks, not along the travel. Wrong: the model faces +x or the travel direction. Repeat in the 2D/side view for the box orientation.
284. **Throw feel.** First person, press F once: the arm appears top-right, cocks back out of view, snaps forward past the top-right corner as the grenade leaves; hold F longer than 0.5 s: it stays cocked until release. Rapid throws: the arm settles before the next one (swing 60 ms + return 200 ms). Over-corrected: the arm blocks the crosshair.
285. **Arm pose** — third decision 2026-09-07 (0.4 m segments, exact keyframes; PLAN-protector-arm-mines-findings 5, phase 2). Earlier: redone per your second decision (joint sphere on the back between the shoulder thrusters, idle first segment down / second up, throw arcs over the right shoulder): RE-TEST; the cocked frame still swings the forearm out to the right (`/tmp/unbound_sv/findings2/arm_back/600.png`) — say whether that is acceptable. Earlier: idle hangs tight beside the body, cocked is hidden behind it, throw goes over the shoulder. Re-check at distance and in first person. Watch a heavy (bot or the joined player) from 20–30 m: does the folded arm over the right shoulder harm the class read? (ISSUES "Models v3 leftovers" (a); decide whether it goes to a plan.)
286. **Disc hitbox.** With a disc launcher, shots that visibly graze a capsule's edge now hit (160 mm for every size); note anything that feels like a phantom hit. Disc in flight: a thin plate, but with a comet streak behind it — say whether the streak should shrink.

## AZ. Out-of-bounds grid (PLAN-out-of-bounds-grid, merged 2026-09-07 `e905a5b`; viewer steps done by the orchestrator: fade-in band, terrain occlusion, corner join, overview rectangle, grazing-angle thinning all confirmed on tutorial/testbed)

287. **Default edge grid, 3D.** `./play` on `rolling_hills_1600x1600`, `render_mode = 3d`, third person. Ski toward any map edge: nothing until ~20 m, then a yellow 1 m grid fades in on a vertical wall, fully bright with a soft halo by ~10 m; you stop at the wall and can slide along it; jetting up it keeps it in view. Wrong: grid visible from spawn, grid offset from where you stop, flicker along a structure face at the edge. Over-corrected: pops in hard at 20 m. Known (ISSUES "Bounds grid leftovers" (a)): with the camera in the plane the grid paints over your own suit — say how bad it is in play.
288. **Projectiles pass.** Fire the disc launcher into the wall from 5 m: the round passes through and explodes on the far terrain, no impact flash on the grid. Wrong: detonates on the wall.
289. **Inset bounds.** In a local copy of `maps/testbed_source/testbed.json` add `"play_bounds": { "x_mm": [-20000, 20000], "y_mm": [-20000, 20000] }`, rebuild maps: terrain beyond ±20 m still drawn; you cannot cross ±20 m; map-select shows the yellow rectangle inside the terrain and refuses a click outside with "OUTSIDE THE PLAY AREA". Revert afterwards.
290. **Styled.** Same copy, add `"color": [0.2, 0.9, 1.0, 0.8], "grid_spacing_mm": 2000`: cyan 2 m grid. Wrong: still yellow.
291. **2D slice view.** `render_mode = 2d`, side view along x, ski toward the edge: a vertical yellow line with 1 m ticks fades in at the crossing; you stop at it. Bird's-eye/map select shows the yellow rectangle. (Not viewer-checkable.)
292. **Spectator.** Spectate a bot near the edge: the grid fades relative to the followed bot, not the camera.
293. **Jetting high at an edge.** Jet 50+ m up next to a boundary: does the wall top fade out against the sky or stay a bright column? (The viewer's agent never gained altitude.)
294. **3D side view ego** — STILL BROKEN 2026-09-07 (developer); second fix in flight. Was: `render_mode = 3d`, X for the side view: your own model's weapon parts, arm and thrusters follow your aim and animate (throw, jet). Wrong: frozen at the slice direction.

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
