# Key assignments

Every key the game reads and whether it is configurable. Keep this in sync when
a binding is added or changed. Bindings are declared in
`src/unbound/config/game_config.hpp` (defaults) and `game_config_fields.cpp`.

Two mechanisms exist:

- **Rebindable**: a `Binding` in the `input` config domain, resolved at the app
  edge by `app/binding_resolve.hpp`, editable in the browser panel and the
  in-game config menu (live-applied). Up to two names per action
  (`bind_x = Name, Name`).
- **Hard-coded**: a raw `SDL_Scancode` compared in `app/main.cpp`. Not
  configurable, not shown in any UI.

## Rebindable (`input` domain)

| Action | Field | Default |
|---|---|---|
| Move left / right (while ski-locked, the key toward the face climbs and the key away descends) | `bind_move_left` / `bind_move_right` | A, Left / D, Right |
| Move forward / back | `bind_move_forward` / `bind_move_back` | W / S |
| Jet | `bind_jet` | Mouse Right |
| Ski + jet down (composite; while attached its down is dropped) | `bind_ski_down` | unbound |
| Up + jump (composite) | `bind_up_jump` | Left Shift |
| Jet + up (composite; never jumps; while attached its up is dropped so the ride stays level) | `bind_up_jet` | unbound |
| Up + jump + jet (composite; jets up instead of jumping while skiing up a slope steeper than about 6 degrees, or while the jump cooldown still runs) | `bind_up_jump_jet` | unbound |
| Fire | `bind_fire` | Mouse Left |
| Throw / place. Utility arm: hold >= 0.5 s spins up, release throws a grenade or places the deployable; with the flag carried, throws the flag. Weapon arm: selects the arm slot. Grapple arm: fires on release; press again to release the rope, in flight or attached | `bind_throw` | F |
| Melee attack (locks fire and throw for the swing; holds the speed lance out or the buckler up while held; with input setting `melee_deploy_toggle = true` a press raises them and the next press lowers them, and after the sim drops one the next press raises it; fire with the melee slot drawn still holds) | `bind_melee` | E, Mouse X2 |
| Reload (magazine weapons, held magazine not full) | `bind_reload` | R |
| Jump (elemental; repeat limited by `k_jump_min_interval`, a press during the wait is dropped) | `bind_jump` | unbound |
| Ski (elemental; with `attach_mode = hold` and `attach_with_ski`, ski with forward held also holds the attach; ski alone never attaches) | `bind_ski` | Space |
| Jet up / down (elemental; each thrusts only while the jet is held) | `bind_up`, `bind_down` | unbound / Left Ctrl |
| Attach (elemental; in the default `hold` mode, hold ski and forward (with `attach_with_ski`) or this key near a face of 60 degrees or more within reach, looking along it; once locked the view is free; releasing forward, ski or a jump lets go. With `attach_with_ski = false, attach_with_direction = true` the direction into the face both holds the lock and climbs, so the away key lets go. After a jump the same wall does not catch you again) | `bind_attach` | unbound |
| View cycle: first person, each enabled third-person port (graphics `third_1..3_enabled`), first person. A following spectator cycles the same | `bind_toggle_view` | C |
| Straight to first person / third-person port 1, 2, 3 (works on a disabled port) | `bind_view_first`, `bind_view_third_1` .. `_3` | unbound |
| Side view cycle (inert in a `server_clamp = no_slice` session) | `bind_toggle_slice_view` | unbound |
| Weapon slot 1-4 (the n-th occupied weapon position of the loadout, empty positions skipped) | `bind_weapon_slot_1` .. `_4` | 1/Delete, 2/End, 3/PageDown, 4/Insert |
| Equip melee | `bind_weapon_slot_melee` | unbound |
| Equip the arm weapon slot (weapon arm only) | `bind_weapon_slot_arm` | unbound |
| Weapon next / prev (one change per wheel notch per frame) | `bind_weapon_next` / `bind_weapon_prev` | unbound |
| Weapon last | `bind_weapon_last` | Q |
| FOV hold zoom in (to `fov_min_deg`) / hold wide (to `fov_max_deg`) | `bind_fov_hold_in` / `bind_fov_hold_out` | , Mouse X1 / unbound |
| FOV step in / out by `fov_step_deg` | `bind_fov_step_in` / `bind_fov_step_out` | unbound |
| FOV set to min / max / reset to `fov_deg` | `bind_fov_min` / `bind_fov_max` / `bind_fov_reset` | unbound |
| Open config menu | `bind_open_menu` | Escape |
| Respawn key: suicide while alive (immediate zoom-out, no spawn screen); while dead, in the kill-cam, the death zoom or held in the capsule, requests the release on your remembered spot (latched until the body is ready) | `bind_respawn` | K |
| Open the map/spawn screen, from every state (never gated in a kill-cam or the death zoom); alive and not held it opens the non-destructive re-pick | `bind_map` | M, F1 |
| Open the loadout screen (nine loadouts; owns the keyboard, releases mouselook), in play or on the map screen | `bind_loadout_screen` | L, F2 |
| Match summary: a passive screen opens itself at a match or map end; the key focuses it (passive -> focused), closes it (focused -> closed) or reopens the newest summary focused. Escape closes a focused screen. A click on a replayable award plays its highlight; during a highlight Escape, N or a left click returns to the summary | `bind_match_summary` | N |
| Chat (all) / chat (team) | `bind_chat` / `bind_chat_team` | Y / U |
| Screenshot | `bind_screenshot` | PrintScreen, P |
| Time scale faster / slower by 5 % of normal (max 400 %, min 5 %); local sessions only, not while a text field has focus | `bind_time_faster` / `bind_time_slower` | Keypad + / Keypad - |
| Time scale reset to 100 % and running / pause and resume; local only, not while a text field has focus | `bind_time_reset` / `bind_time_pause` | Keypad * / Keypad / |
| Pick saved loadout 1..9 for the next spawn; alive or on the map screen. Inert while spectating or watching, in a replay or live rewind, and in the kill-cam | `bind_loadout_1` .. `_9` | Keypad 1 .. Keypad 9 |
| Trajectory preview: your own path for the next 2 s as a translucent tube (hold; toggle with input setting `trajectory_preview_toggle = true`) | `bind_trajectory_preview` | Left Alt |
| Marker laser: a beam from the left wrist to the crosshair point (hold; toggle with `marker_laser_toggle = true`). With a shoulder weapon current (large slot or the utility arm's weapon), a press toggles guided mode instead, whatever `marker_laser_toggle` says: shoulder weapons start unguided; guided shows the laser and lands gravity rounds on its mark; the large slot and the arm share the setting | `bind_marker_laser` | Mouse Middle |
| Voice menu (VGS): opens the on-screen menu; the next keys pick by grid position (`bind_voice_top_1..5` Q-T, `bind_voice_mid_1..5` A-G, `bind_voice_bot_1..5` Z-B). Top level: V Vicinity, G Global, B Basics, F Flag, T Taunt, C Compliment, R your CTF role's lines (not Flex), W Ready/Unready in warmup, Y/N vote while a vote runs. A role page takes W S A D Q E as front, back, left, right, west, east and the top-row digits 0-9 as times (0 none, n = 5n s). Chat shows the canonical letters whatever the binds. A key not in the page closes the menu and does its own job; Escape closes it; captured keys stay off for gameplay until released. Opens only in play: not in a replay or playback, spectating, the kill-cam or death zoom, an open panel or tutorial dialog, or the chat field | `bind_voice_menu` | V |
| Voice grid, top row (positions Q W E R T of the open voice menu) | `bind_voice_top_1` .. `bind_voice_top_5` | Q, W, E, R, T |
| Voice grid, middle row (positions A S D F G) | `bind_voice_mid_1` .. `bind_voice_mid_5` | A, S, D, F, G |
| Voice grid, bottom row (positions Z X C V B) | `bind_voice_bot_1` .. `bind_voice_bot_5` | Z, X, C, V, B |
| Replay: start / stop recording (local play, host, dedicated server via `/record`, joined client) | `bind_replay_record` | F9 |
| Replay: save the last 60 s ring (needs player setting `replay_ring = true`) | `bind_replay_save_ring` | F10 |
| Replay playback (`--replay FILE`, or watching live with `spectator_rewind_buffer`): back 5 s (Shift: 30 s) / forward 5 s (Shift: 30 s) | `bind_replay_back` / `bind_replay_forward` | Left / Right |
| Replay with `--camera-track FILE`: any spectator key, view toggle or view select, a HUD player-row follow, or a faster/slower/reset speed key releases the track for the rest of the session (jump and pause keep it) | (the keys above) | |
| Replay playback: jump to the start (live: buffer start) / the end (live: back to live) | `bind_replay_start` / `bind_replay_end` | Home / End |
| Replay playback speed: the time-scale bindings above read as playback keys (+/- change speed by 5 %, 0 skipped, down to -400 %; * is 100 % playing; / pauses) | (time-scale bindings) | Keypad |
| Spectator: follow / free-fly toggle (in a replay or live rewind, keys bound to a playback binding seek and do not fly) | `bind_spec_toggle_free` | F6 |
| Spectator: next follow target | `bind_spec_next` | F7 |
| Spectator, replay or live rewind: slower / faster (Shift: smaller step) | `bind_spec_slower` / `bind_spec_faster` | Q / E |
| Spectator, replay or live rewind: pause / resume | `bind_spec_pause` | X |
| Spectator, replay or live rewind: speed back to 100 % and play | `bind_spec_speed_reset` | Z |
| Spectator: hide / show the whole HUD (plates, markers, build stamp included) | `bind_spec_hud` | R |
| Spectator free fly: fly on the movement bindings (move, up = jet/jump, down = ski/crouch); boost | movement bindings; `bind_spec_fly_boost` | W/A/S/D, Left Shift / Space or Left Ctrl; Left Alt |
| Spectator: a move key in a follow, flight or top view switches to free fly from that pose; C (view key) in free fly goes back to the last followed player at once in its view | movement bindings; `bind_toggle_view` | |
| Spectator: next / previous player of team 1; Shift glides there | `bind_spec_next_team_1` / `bind_spec_prev_team_1` | Keypad 1 / Keypad 4 |
| Spectator: next / previous player of team 2; Shift glides there | `bind_spec_next_team_2` / `bind_spec_prev_team_2` | Keypad 2 / Keypad 5 |
| Spectator: whole-map top view; Shift glides up | `bind_spec_top_view` | Keypad 0 |
| Spectator: follow in first person / third person / freelook | `bind_spec_first_person`, `bind_spec_third_person`, `bind_spec_freelook` | Keypad . / Keypad 3 / Keypad 6 |

The spectator and loadout keypad defaults overlap on purpose: spectating or
replaying activates the spectator set, playing activates the loadout set; in
debug spectate (F5 in game) the spectator set wins and the keypad loadout picks are off.

Dash is a double-tap of jet with a direction held, not a binding. Input setting
`dash_while_carrying` (default `false`): while you carry the flag the double-tap
is swallowed, because a dash overcharges you and an overcharged carrier drops
the flag.
A jet that comes back on while its key stays held (up+jump+jet after a landing)
is no tap.

A first start asks four key questions, preselected to the shipped default layout:
"Right mouse (jet) always lifts you up", then "... and jumps while you stand or
ride a wall" (shown only after a yes to the first), "Jet down with Left Ctrl
(recommended)" (ticked), then "... on Space together with ski instead (fewer
keys)" (shown only while the third is ticked). Both jet answers yes bind
`bind_up_jump_jet` to the default jet key; jet-up yes without jumps binds
`bind_up_jet` to it; either way `bind_jet` is unbound. No down jet sets
`jet_down_enabled = false` and unbinds `bind_down` and `bind_ski_down`; down jet
on ski binds `bind_ski_down` to the default ski key and unbinds `bind_ski` and
`bind_down`. `bind_up_jump` is always kept. "Done" goes on to the tutorial step;
"Customize" saves and opens settings > input with "Finish setup".

## Mouse wheel

With its direction unbound: 2D pixel zoom; 3D dolly in side and third person;
FOV step in first person (`fov_step_deg`, wheel up zooms in). A bound direction
is consumed by its action. On the map/spawn screen the wheel zooms the map
about the screen centre; in free fly it sets the fly speed (5-60 m/s); in
spectator third/freelook it dollies.

## Hard-coded (`app/main.cpp`)

| Action | Key | Context |
|---|---|---|
| Scoreboard (held) | Tab | in game, not while the chat field or the large scoreboard is open |
| Large scoreboard: every column of the match-end table, live, and the spectators list; frees the mouse; movement keys keep working, fire, throw and melee are off | Shift+Tab opens; Tab or Escape closes; click the "Spectators" line, wheel scrolls | in play, watching, replay and kill-cam; not in the tutorial, on the map screen, during a highlight or over a focused match summary |
| Scoreboard: click the "Spectators" line to show or hide the names | LMB | the large scoreboard open; or Tab held with a free cursor and no body that would fire: watching, map and spawn screen, but not in play and not in the 2D or side view with a living body |
| Funnel digits (top row; the step decides; each button shows its digit in a clickable box) | 1 .. 9, 0 | map/spawn screen or while watching |
|  team step: join team 1-4 (teamless: 1 plays as MERC), 0 auto-join (team modes; server picks the team that needs a player), 8 spectate (a duelist in warmup: forfeit) | 1-4, 0, 8 | while SELECT TEAM is active |
|  role step (modes with roles): 1 CAPPER, 2 OFFENSE, 3 DEFENSE, 4 ON FLAG, 0 AUTO/FLEX | 1-4, 0 | after a team pick |
|  loadout step: pick loadout n (1-3 are the suit defaults, 4-9 your own); with the loadout screen open they select its row | 1 .. 9 | otherwise |
| The respawn key (`bind_respawn`): SPAWN NOW for a held body; back to play during a first spawn's countdown (it goes on); else spawn at the remembered point. In the tutorial it is the tutorial's K. Not while a panel is open | Enter | map/spawn screen |
| Place spawn (press), set heading (drag >= 6 px), confirm (release); a plain click faces the map centre; a press on a UI panel over the map is the panel's | LMB | map/spawn screen |
| Pan the map (not when the press lands on a UI panel) | RMB drag | map/spawn screen |
| Close the map screen (back to the capsule without restarting the countdown); without team, loadout or spot it nags and blinks own zones; never opens the settings menu here, repeats ignored. `bind_map` does the same | Escape | map/spawn screen |
| Close the loadout screen (with a combo list open: only the list; in the name field: only leaves the field) | Escape | loadout screen |
| Cycle window mode (borderless, fullscreen, windowed); saved as graphics `window_mode`; ignored while chat is open | F11 / Alt+Enter | anywhere |
| Debug spectate: the spectator camera set and HUD on your own match, starting on a third-person follow of yourself; the spectator keys, F6/F7, top view, Shift fly-to and the view key (C) act on every agent including you, and the mouse turns free fly and freelook without RMB. Your body keeps playing: in a first/third-person follow your keys and mouse drive it, in freelook the keys drive it and the mouse orbits, in free fly, top view and flights it gets no input and holds its aim. F5 again, the kill-cam, the death zoom or watching ends it | F5 | in game only, 3D; ignored while spectating and in the tutorial |
| Force widget / debug overlay, the Player Debug window and the Profile window (start hidden; also the 2D force arrows) | F3 | in game only |
| No action by default (spectate is 8 on the spawn screen's team step); bindable to any `bind_*` | F4, F8 | anywhere |
| Spectator HUD: click a player row to glide to them; click or drag the timeline to seek, hover a highlight tick for its label; transport buttons and speed dial (drag the bar under it for -400..+400 % in 5 % steps; live watching ignores 100 % and above) | LMB | spectating or replay, cursor free |
| Spectator: look around (free fly, freelook orbit) | hold RMB | spectating or replay; LMB picks in top view or free fly (not while RMB is held) |

F5 in game (`app_mode == k_playing`) is debug spectate and F3 the debug overlay; neither acts on the spawn screen. Funnel digits are gated by `join_flow.hpp`'s `funnelInputLive` (the map
screen or a deliberate watch), because the app's render mode reads `k_playing`
while watching. The weapon-slot keys take the exact negation of that
predicate, so 1/2/3 never mean two things at once. Held keys never repeat a
toggle or a request: N, F3, F5, the view keys (`bind_toggle_view` (C), `bind_toggle_slice_view`, `bind_view_first`, `bind_view_third_1..3`), the team, spectate and
loadout keys and the tutorial's K act once per press.

**The map/spawn screen is a funnel**, walked in order: select a team, then a
loadout (choosing a suit is the confirmation), then a spawn point. Nothing
spawns before the last step; switching team destroys the current body and
rewinds to the loadout step. While dead, a K/M prompt shows the two keycaps
(from your bindings) with "spawning in x.x s" or "ready". The SPAWN NOW
button shows only on the spawn screen, with the respawn key (`[K]`) as its hint.

While spectating, `bind_toggle_view` (C) flips the followed player's camera
between first and third person.

Chat: while the field is open it owns the keyboard like the settings menu:
mouselook released, no keystroke reaches gameplay, Enter sends, Escape cancels
(it does not open the settings menu).
Up and Down walk the last 32 sent lines (Down past the newest brings back the
typed draft); Tab completes the word at the cursor from the command grammar
(command words, then maps, modes, players or list names by argument position;
players in plain chat), and repeated Tab cycles the matches and the typed word.
Tab in the open field shows no scoreboard.

Chat commands: a line whose first non-blank character is `/`, `\` or `!`
followed directly by a letter is a command, answered privately; anything else
is chat (`!!!` too). `/help` prints this list (`k_chat_command_help` in
`server/chat_commands.hpp`):

```
use / \ or !; names match by any part
/help  this list
/list [<what>]  what can be listed
the host types a command bare, e.g. /restart
others: /vote <command> | /force <command>
/force needs admin: /admin <password>
/map <map> [<mode>]
/mode <mode> [<map>]
/restart
/kick <player>
/kickban <player>  kick, banned 10 min
/mute|unmute <player>  chat and voice
/spec|merc|core|deep <player>
settings: /vote|/force <setting> <value>
<player>: a name part or its /list number
/bot spawn <team> <count> [l|m|h]
/force admin <player>  make an admin
/admin <password>  become admin
/ready  toggle your ready in warmup
/force ready  count the warmup as ready
/forfeit  give up your duel slot in warmup
/record [start [low|high] | stop]
/y /yes or /n /no  vote
```

`/record` reports, starts or stops a recording on the host and in local play (the
tutorial answers "local play does not record"). `/ready` and `/force ready` work in warmup only; every
ready change is broadcast with the tally; local play answers "local play starts
without ready". One vote runs at a time: the caller counts as yes; it
passes when more than half of all human players say yes, fails once yes cannot
reach that or after 30 s without a ballot, and a map change cancels it; local
play passes it at once. Every map change, forced or voted, waits 3 s with a
chat countdown; a newer map command replaces it. Change commands (map, mode, restart, kick, kickban, mute, unmute, spec/merc/core/deep, bot, `dev_test_map`) are typed bare by the host (local play's player, the listen host); anyone may `/vote` the votable ones (map, mode, restart, kick, kickban, mute, unmute, spec/merc/core/deep); `/force` needs admin or host. A joiner becomes admin by `/admin <password>` or the host's `/force admin <player>`, and loses it at its next Hello. `kickban` kicks and bans the player's uid for 10 minutes (no uid: kicked, not banned); a muted player's chat and voice reach nobody and it is told "you are muted"; the host and bots cannot be kicked or muted. `/list` names commands, players (with numbers usable as `<player>`), maps, modes (with the presets rabbit and ftdm), preambles and settings. A rule setting's key is a command word: `/<key>` reports its value, the host's `/<key> <value>` (or a vote or `/force`) stores it for the next map or mode change. `core`, `deep`
and `merc` are teams 1, 2 and 0; a team the mode does not play is refused.

Kill-cam: playback keys, the spectator camera and view keys, RMB, the wheel and
HUD clicks keep it up (and mark it interacted: it then stays until you leave);
F11, Alt+Enter and screenshot do nothing to it. K and M are never gated. Any
other key or button skips into play on the held body once the gate has passed
(`min(1 s, respawn_delay - 1 s)` on screen; earlier presses, screen keys and
chat included, are swallowed). After the gate Escape, N, K and M leave the
kill-cam and then do their own job. In play and in the kill-cam any key except
view, playback, screen, screenshot and window keys releases a held body once
ready (a press before ready is latched).

## Tutorial (`./play --tutorial`, the setup wizard's "tutorial", or a launch while `tutorial_completed = false`)

The course reads your ordinary bindings and gates them per phase: K is suicide
and respawn at the section spawn; F3-F10 are inert; M/F1 and L/F2 stay inert until their map and loadout steps (M/F1 from the map step after leg E), from which M opens the spawn screen and 1-9 pick the suit there (click a pillar or the roof, then K, or Enter on the spawn screen, to restart there in that suit with that leg's tools); team, auto, spectate and role digits and panel buttons never act in the tutorial, nor does debug spectate (F5), and chat commands other than `/help` and `/map` answer "not in the tutorial"; L, the keypad loadout keys and the settings menu's loadout button act only from the loadout step after the target bots; the view key (`bind_toggle_view`, C)
opens at the first 3D view step, `bind_toggle_slice_view` (slice/side view, unbound by default) only once the course
completes; weapon keys are taught in order (melee at the melee step, which
breaks the box in the first doorway; fire and slot 1 at the fire step, then the
pistol; the disc launcher after the first hit on the shielded box, slots 2/3
with it; the grenade throw at the grenade step in room 3; attach (hold ski near the wall) from leg A; leg D puts the rubber grenade and leg E the grapple on the arm, refilled on every respawn). The first phase asks your name in a WELCOME dialog: Enter
confirms it (same as "Start", only with a non-blank name). The SHIELDS and
GRENADES popups close with Enter or "Got it", not during their first second;
the TUTORIAL COMPLETE popup takes Enter as "Roam on" (or click "Quit"), with the same delay.
While a dialog or popup is open the game gets no input, Escape included.

`--tutorial` restarts the course; `tutorial_completed` (player domain) records
completion.

Slice wars adds no bindings: the map/spawn screen keys apply and
`game_mode = slice_wars` (config) selects the mode.
