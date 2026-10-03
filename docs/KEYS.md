# Key assignments

Every key the game reads today, and whether it is configurable. Keep this in
sync when a binding is added or changed — it is the reference for the backlog
item "all keys should be configurable" (ISSUES.md).

Two mechanisms exist:

- **Rebindable** — declared as a `Binding` in `config/game_config.hpp`'s `input`
  domain, resolved through the startup `binding_resolve` path, editable in the
  browser panel and the in-game config menu (live-applied). Up to two names per
  action (`bind_x = Name, Name`).
- **Hard-coded** — a raw `SDL_Scancode` compared in `app/main.cpp`. Not
  configurable, not discoverable in any UI.

## Rebindable (`input` domain)

| Action | Field | Default |
|---|---|---|
| Move left | `bind_move_left` | Left, A |
| Move right | `bind_move_right` | Right, D |
| Move forward | `bind_move_forward` | W |
| Move back | `bind_move_back` | S |
| Jet | `bind_jet` | Mouse Right |
| Ski + jet down (composite) | `bind_ski_down` | Down, Space |
| Up + jump (composite) | `bind_up_jump` | Up, Left Ctrl |
| Up + jump + jet (composite) | `bind_up_jump_jet` | unbound |
| Fire | `bind_fire` | Mouse Left |
| Throw / place (utility arm: hold ≥ 0.5 s spins up, release throws a grenade or places the deployable) · select the arm weapon slot (weapon arm) · fire the grapple on release (grapple arm) · throws the flag while carrying it (the arm reads FLAG, one pip; grenades return afterwards) · press again to cut the cord (grapple arm, since `461f37d`) | `bind_throw` | F |
| Melee attack (0.25 s swing, ~0.7 s cooldown; locks fire and throw for the swing) | `bind_melee` | E |
| Reload (manual; magazine weapons only, when the held magazine is not full) | `bind_reload` | R |
| Jump (elemental; at most one trigger per 1.4 s since PLAN-night10, a press during the wait is dropped) | `bind_jump` | unbound |
| Ski (elemental) | `bind_ski` | unbound |
| Jet up / down (elemental) | `bind_up`, `bind_down` | unbound |
| Attach (elemental; read only in `attach_mode = hold` / `toggle`; in the default `side` mode ski + the side key toward a ≥ 60° face locks, the away key or releasing ski unlocks — PLAN-ski-and-attach-remodel) | `bind_attach` | unbound |
| View cycle: first person → each enabled third-person port (graphics `third_1..3_enabled`) → first person; a following spectator cycles the same | `bind_toggle_view` | Z |
| Straight to first person / third-person port 1, 2, 3 (works on a disabled port; same tutorial gate as Z) | `bind_view_first`, `bind_view_third_1` … `bind_view_third_3` | unbound |
| Side view cycle (inert in a `server_clamp = no_slice` session) | `bind_toggle_slice_view` | X |
| Weapon slot 1-4 (the n-th *occupied* weapon position of the current loadout, positions 1–4 in order, empty positions skipped; a position holds any weapon the suit's capacity allows) | `bind_weapon_slot_1` … `bind_weapon_slot_4` | 1/Delete, 2/End, 3/PageDown, 4/Insert |
| Equip melee | `bind_weapon_slot_melee` | unbound |
| Equip the arm weapon slot (weapon arm only; no-op with the utility arm or the grapple) | `bind_weapon_slot_arm` | unbound |
| Weapon next / prev (one change per notch per frame) | `bind_weapon_next` / `bind_weapon_prev` | unbound (were Mouse Wheel Down / Up until PLAN-add-fov) |
| FOV hold zoom in (to `fov_min_deg`) / hold wide (to `fov_max_deg`) | `bind_fov_hold_in` / `bind_fov_hold_out` | Mouse Middle / Left Alt |
| FOV step in / out by `fov_step_deg` | `bind_fov_step_in` / `bind_fov_step_out` | unbound |
| FOV set to min / max / reset to `fov_deg` | `bind_fov_min` / `bind_fov_max` / `bind_fov_reset` | unbound |
| Weapon last | `bind_weapon_last` | Q |
| Open config menu | `bind_open_menu` | Escape |
| Suicide while alive (no spawn screen); while dead, held or in a death view: respawn on your spot (release the held body when ready, latched) | `bind_respawn` | K |
| Open the map/spawn screen, from every state (never gated in a kill-cam or the death zoom) | `bind_map` | M |
| Chat (all) | `bind_chat` | Y |
| Chat (team) | `bind_chat_team` | U |
| Screenshot | `bind_screenshot` | PrintScreen |
| Time scale faster by 5 % of normal (max 400 %; local sessions only, development) | `bind_time_faster` | Keypad + |
| Time scale slower by 5 % of normal (min 5 %; local only) | `bind_time_slower` | Keypad - |
| Time scale reset to 100 % and running (local only) | `bind_time_reset` | Keypad * |
| Time pause / resume (local only) | `bind_time_pause` | Keypad / |
| Replay: start / stop recording (host, dedicated server via `/record`, joined client; inert in local play) | `bind_replay_record` | F9 |
| Pick saved loadout 1..9 for the next spawn (amber notice once it takes effect); alive or on the map screen; inert while spectating/watching, in a replay or live rewind, and in the kill-cam, where the spectator/playback keys own the keypad (PLAN-numpad-loadouts-and-flag-unearth) | `bind_loadout_1` .. `bind_loadout_9` | Keypad 1 .. Keypad 9 |
| Replay: save the last 60 s ring (needs player setting `replay_ring = true`) | `bind_replay_save_ring` | F10 |
| Replay playback (`--replay FILE`, or watching live with `spectator_rewind_buffer`, PLAN-live-spooling): jump back 5 s (Shift: 30 s) | `bind_replay_back` | Left |
| Replay playback: jump forward 5 s (Shift: 30 s) | `bind_replay_forward` | Right |
| Replay playback: jump to the start (live: the buffer start) | `bind_replay_start` | Home |
| Replay playback: jump to the end (live: back to live) | `bind_replay_end` | End |
| Replay playback: Keypad + / − change the speed by 5 % (0 skipped, down to −400 %), Keypad * 100 % playing, Keypad / pause (the time-scale keys, read as playback keys in replay) | (time-scale bindings) | Keypad |
| Trajectory preview: your own path for the next 2 s as a translucent tube (hold; press-to-toggle with input setting `trajectory_preview_toggle = true`) | `bind_trajectory_preview` | C |
| Marker laser: a beam from the left wrist to the crosshair's point; a lasered player's inferred path draws as a tube; other players see the beam and the pointing left arm (PLAN-wrist-laser) (hold; press-to-toggle with `marker_laser_toggle = true`). With the large weapon current, a V press toggles its always-on laser off and on (dumb fire, panel row "(dumb fire)"), whatever `marker_laser_toggle` says | `bind_marker_laser` | V |

Dash is a double-tap of jet with a direction held, not a binding. Input setting `dash_while_carrying` (`true`/`false`, default `false`, input domain): while you carry the flag the double-tap is swallowed, because a dash overcharges you (1.6 / 2.1 / 3.2 s for light / medium / heavy since PLAN-landing-and-dash-balance) and an overcharged carrier drops the flag (PLAN-overcharge-state).

## Tutorial (`./play --tutorial`, or the first launch while `tutorial_completed = 0`)

The course reads your ordinary bindings and gates them per phase: K =
suicide + respawn at the section spawn; F1–F10, N and M are inert; X and Z are
unlocked by the view phases at the end (during the parcours part 2 the
side-view key X is inert again so the free heading is never re-clamped; Z
still works; X returns once the course completes); the weapon keys are taught in order
(LMB fire and slot 1 at the fire step, then the pistol in the room, the disc
launcher S after the first hit on the shielded block, the grenade throw after
the first hit on the mixed blocks; slots 2/3 open with the disc launcher). The first
phase asks your name in a WELCOME dialog (name, suit and effect colour):
**Enter confirms the dialog** (same as "Start", only with a non-blank name).
The SHIELDS and GRENADES popups close with **Enter** or "Got it", not during
their first second. While a dialog or popup is open the game gets no input,
Escape included. F3 shows the force arrows in 2D
too. **Key setup** (PLAN-tutorial-key-setup, 2026-09-10): after the three view
steps a CONTROLS panel opens (cursor released, sim input gated). "Keep the
recommended keys" keeps the shipped defaults; "Choose my own keys" asks the
twelve essentials one press each — forward, back, left, right, jump/jet up,
ski/jet down, jet, fire, weapon slots 1 and 2, throw, melee — then offers the
remaining thirteen (slots 3/4, last weapon, first/third person, slice view,
respawn, map, loadout screen, chat all/team, zoom in/out, screenshot) as one
yes/no. Inside the panel **Escape keeps the current key and moves on,
Backspace goes back one step**; a key already used is taken from its previous
action. Neither Escape (`bind_open_menu`) nor the F-keys are asked. When the
panel closes every domain is written to `<your name>.<domain>.cfg`, that
config becomes active, and the new keys are live without a restart. No new
bindings. `--tutorial` restarts the course; `tutorial_completed` (player
domain) records completion.

## Slice wars

No new bindings: the map/spawn screen keys apply; `game_mode = slice_wars` (config) selects the mode; a kill moves the front, a capture ends the match.

## Hard-coded (`app/main.cpp`)

Mouse wheel with its direction unbound: 2D pixel zoom; 3D dolly in side and
third person; **FOV step in first person** (`fov_step_deg`, wheel up = zoom
in) — since PLAN-add-fov `0f4f888`. A bound direction is consumed by its action.

| Action | Key | Context |
|---|---|---|
| Scoreboard (held) | Tab | in-game |
| Loadout pick (confirms the loadout step; 1–3 are the suit defaults, 4–9 your own) | 1 … 9 | map/spawn screen **or while watching**; with the loadout screen open they select its row instead |
| Loadout screen (edit the nine loadouts; owns the keyboard, releases mouselook) | `bind_loadout_screen` = N | in play or on the map screen |
| Join team 1-4 | F1-F4 | modes WITH teams; map/spawn screen **or while watching** |
| Play (the "no team" team) | F1 | teamless modes only; map/spawn screen **or while watching** |
| Auto-join (server picks the team that needs a player) | F5 | modes WITH teams; map/spawn screen **or while watching** |
| Zoom the map | wheel | map/spawn screen (since `a0c677c`, PLAN-minimap-again; zooms about the screen centre) |
| Pan the map | RMB drag | map/spawn screen (right-click no longer cancels) |
| Close the map screen (alive re-pick, spectator, or dead with a spot: back to the capsule without restarting the countdown); without team, loadout or spot it nags ("SELECT A SPAWN POSITION" or the owed step, own zones blink 2 s); never opens the settings menu here (the panel's Settings button does), repeats ignored; M does the same | Escape | map/spawn screen |
| Close the loadout screen (with a combo list open: closes only the list; in the name field: only leaves the field; never opens the settings menu, key repeat ignored) | Escape | loadout screen (N) |
| Spectate | F8 | map/spawn screen **or while watching** |
| Confirm spawn at the remembered point; with a held body, Enter (without Alt) instead releases it once ready (hard-wired, PLAN-fov-sensitivity-and-spawn-key; the SPAWN NOW button reads `[Enter]` here) | Enter | map/spawn screen |
| Place spawn (press), set heading (drag >= 6 px), confirm (release) | LMB | map/spawn screen; a plain click faces the map centre |
| Cycle window mode (borderless, fullscreen, windowed) | F11 / Alt+Enter (either Alt) | anywhere, menus and play, 2D and 3D; not rebindable; saved as graphics `window_mode` (PLAN-night3-fullscreen); ignored while chat is open |
| Fly camera (debug): WASD, Space/E up, C/Q down, LShift ×4, wheel sets base speed 5–60 m/s, mouse look (configured sensitivity) | F5 | in-game only (`app_mode == k_playing`); ignored while spectating |
| Force widget / debug overlay | F3 | in-game only (`app_mode == k_playing`); starts hidden since `00aca87`; since tutorial pass 2 it also toggles the 2D backend's force arrows |
| Spectator: follow ↔ free-fly (`bind_spec_free_fly`) | F6 | spectating or replay |
| Spectator: next follow target (`bind_spec_next`) | F7 | spectating or replay |
| Spectator: next / previous player of team 1 (`bind_spec_team1_next`, `bind_spec_team1_prev`); Shift glides there | Keypad 1 / Keypad 4 | spectating or replay (PLAN-spectator-cameras) |
| Spectator: next / previous player of team 2 (`bind_spec_team2_next`, `bind_spec_team2_prev`); Shift glides there | Keypad 2 / Keypad 5 | spectating or replay |
| Spectator: whole-map top view (`bind_spec_top`); Shift glides up | Keypad 0 | spectating or replay; left click on a player glides into their eyes |
| Spectator: follow in first person / third person / freelook (`bind_spec_first`, `bind_spec_third`, `bind_spec_freelook`) | Keypad . / Keypad 3 / Keypad 6 | spectating or replay |
| Spectator HUD (PLAN-spectator-hud): click a player row to glide to them; click/drag the timeline to seek; click the transport buttons and the speed dial (replay only) | LMB | spectating or replay, cursor free |
| Spectator: look around (free fly, freelook orbit) | hold RMB | spectating or replay; the cursor is visible otherwise; LMB picks in top view or free fly; wheel: fly speed (free fly) or dolly (third/freelook) |

**F5 has two meanings, on disjoint gates**: on the map/spawn screen and while
watching it is auto-join (team modes only; the server answers with
`k_team_assigned`: fewer present players, then lower score, then alternating);
in game (`app_mode == k_playing`) it is the fly camera. (The join funnel had
replaced the old "no team" F5 with `F1 = play` in a teamless mode.)
**F3 still carries a double meaning** — team 3 on the picker, the debug overlay
in game — and that is why both it and F5 stay gated to `k_playing`, together
with the plainer reason that the map screen is cursor-driven and the fly camera
would take the mouse away from it. The map screen and the in-game view share
one SDL event loop, so the team keys are gated by `join_flow.hpp`'s
`funnelInputLive` -- the map screen **or** a deliberate watch. A watcher's own
prompt promises "F1-F4 to join in whenever you want", and the app's render mode
still reads `k_playing` there (the spectator cameras need it), so gating these
keys on `app_mode` alone is exactly what used to leave a watcher with no way
back into the funnel. The weapon-slot keys take the exact negation of that
predicate, so 1/2/3 never mean two things at once.

`bind_respawn` (K) and `bind_map` (M) since PLAN-spawn-loop-and-death-camera (merged 2026-10-03): **K is suicide while alive** (the server's kill; an immediate zoom-out from where you stood, no spawn screen) and **respawn while dead** (in the kill-cam, the death zoom or held in the capsule it requests the release on your remembered spot, latched until the body is ready; on the spawn screen with a body waiting it returns to play and requests the release; otherwise it confirms the remembered spot). **M is the only way to the spawn screen**, from every state; alive and not held it opens the non-destructive map-edit re-pick. While you wait dead, a **K/M prompt** shows the two keycaps (from your bindings) with "spawning in x.x s" or "ready"; it blinks at 2 Hz once you interact with the kill-cam. The SPAWN NOW [Enter] button shows only on the spawn screen.

**The map/spawn screen is a funnel**, walked in order: select a team, then a
loadout (choosing a suit IS the confirmation), then a spawn point. Nothing
spawns before the last step, and switching team destroys the current body and
rewinds to the loadout step.

While spectating, `bind_toggle_view` (Z) flips the **follow** camera between
first and third person instead of the ego's own view — same key, same meaning,
applied to the followed player.

`bind_chat`/`bind_chat_team` default to **Y/U** (the messagemode / messagemode2
pairing), leaving T free. While the chat field is open it owns the keyboard
exactly as the settings menu does: mouselook capture is released, no keystroke
reaches gameplay, **Enter** sends and **Escape** cancels (it does not open the
settings menu).

Chat command `/record [start [low|high] | stop]` (PLAN-replay-recording): status, start or stop a recording on the host; in local play it answers "local play does not record".

During a kill-cam (PLAN-kill-cam): the playback keys, the spectator camera and view keys, RMB, the wheel and HUD clicks keep it up (and mark it interacted: it then stays until you leave); F11, Alt+Enter and screenshot do nothing to it; any other key or button skips into play on the held body (PLAN-respawn-flow: not before `min(1 s, respawn_delay - 1 s)` on screen; earlier presses, screen keys and chat included, are swallowed); after that gate Escape, M, N and K leave the kill-cam and then do their own job (menu, map screen, loadout screen, spawn screen with a fresh held re-spawn). Since PLAN-spawn-loop-and-death-camera K and M are never gated (K requests the release, M opens the spawn screen; a kill-cam arriving after M is dropped), every other cancel waits the gate from the first after-death frame, and the death zoom-out (crater after its replay, K suicide at once) follows the same rules. The rebindable SPAWN NOW key (`bind_spawn_now`) is gone since `1b5c282`: in play and in the kill-cam any key except view, playback, screen, screenshot and window keys releases a held body once ready (a press before ready is latched); the button reads `[any key]` there; a leftover `bind_spawn_now` line warns as an unknown key.

Spectator HUD speed dial (playtest fixups 2026-09-30): besides −/label/+, drag the bar under it to set the playback speed directly (−400..+400 % in 5 % steps, 0 skipped; live watching ignores ≥ 100 %).
