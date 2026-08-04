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
| Jump | `bind_jump` | Up, Left Ctrl |
| Ski | `bind_ski` | Down, Space |
| Jet | `bind_jet` | Mouse Right |
| First ↔ third person | `bind_toggle_view` | Z |
| Side view cycle | `bind_toggle_slice_view` | X |
| Weapon 1-5 | `bind_weapon_1` … `bind_weapon_5` | 1/Delete, 2/End, 3/PageDown, 4/Insert, 5/Home |
| Open config menu | `bind_open_menu` | Escape |
| Respawn (opens map, confirms) | `bind_respawn` | K |
| Open map while alive | `bind_map` | M |
| Chat (all) | `bind_chat` | Y |
| Chat (team) | `bind_chat_team` | U |

## Hard-coded (`app/main.cpp`)

| Action | Key | Context |
|---|---|---|
| Scoreboard (held) | Tab | in-game |
| Suit / loadout pick | 1, 2, 3 | map/spawn screen |
| Join team 1-4 | F1-F4 | map/spawn screen |
| No team | F5 | map/spawn screen, teamless modes only |
| Spectate | F8 | map/spawn screen |
| Confirm spawn | Enter | map/spawn screen |
| Fly camera (debug) | F5 | in-game only (`app_mode == k_playing`) |
| Force widget / debug overlay | F3 | in-game only (`app_mode == k_playing`) |
| Spectator: follow ↔ free-fly | F6 | spectating, in-game only |
| Spectator: next follow target | F7 | spectating, in-game only |

**The F5/F3 double meaning is deliberate and gated**: the map screen and the
in-game view share one SDL event loop, so the fly-camera and debug toggles are
restricted to `k_playing` and the team keys to the picker. Changing either
gate without the other re-introduces a double-fire.

While spectating, `bind_toggle_view` (Z) flips the **follow** camera between
first and third person instead of the ego's own view — same key, same meaning,
applied to the followed player.

`bind_chat`/`bind_chat_team` default to **Y/U** (the messagemode / messagemode2
pairing), leaving T free. While the chat field is open it owns the keyboard
exactly as the settings menu does: mouselook capture is released, no keystroke
reaches gameplay, **Enter** sends and **Escape** cancels (it does not open the
settings menu).
