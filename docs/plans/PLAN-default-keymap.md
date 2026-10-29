# PLAN-default-keymap: new default movement keys and mouse buttons

Status: draft (cluster from the 10-28 playtest; needs its own planning session)
Pair: normal (expected)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "side note: default keys should not combine down and ski -> shift up, ctrl down, space ski+attach, hold ski as default attach mode; mouse 3 for laser? (can we bind capslock without ill side effect?) mouse 4 for melee?" (the loadout key move N -> L is PLAN-playtest-ui-quick)
Concept sources: guidance/unbound - core features.csv / movement.csv rows on controls (quote in the session); docs/KEYS.md.
Owner of the plan: planner + developer.

## Goal (draft)

The shipped default keys separate jet down from ski. Left Shift jets up, Left Ctrl jets down, Space skis and attaches (hold mode). Mouse buttons take the wrist laser and melee. The first-start wizard's two schemes, KEYS.md and the tutorial's key names stay consistent with this.

## Facts found in planning

- Defaults live in `src/unbound/config/game_config.hpp` (`Binding` fields) and `configs/default.input.cfg`; today: `bind_ski_down = Down, Space`, `bind_up_jump = Up, Left Ctrl`, `bind_up/bind_down/bind_ski/bind_jump/bind_attach` unbound, `attach_mode = side`, `attach_with_ski = true`, `bind_marker_laser = Left Shift`, `bind_fov_hold_in = Mouse Middle`, `bind_melee = E`, `bind_trajectory_preview = Left Alt`.
- The wizard's schemes (`serve/first_start.hpp` `applyKeyScheme`): advanced = the defaults; simplified = defaults then `bind_up_jump_jet = Mouse Right`, `bind_ski = Space`, jet/up/down/combined keys unbound, `jet_down_enabled = false`, `attach_mode = hold`. The new defaults may make "advanced" and "simplified" closer; decide what each means afterwards.
- `AttachMode` (`input/keymap.hpp`): `k_hold`, `k_toggle`, `k_side`; "hold ski as default attach mode" probably means `attach_mode = hold` with `attach_with_ski = true`.
- Conflicts to resolve: Left Shift is the laser today; Mouse Middle is FOV hold-in today; Caps Lock is a lock key (OS toggles state and LED; on some platforms only toggle events arrive), so the recommendation is not to bind it by default.
- The join prompt hard-codes key hints (`ui/join_prompt.hpp` `k_*_key_hint`); making them read the live bindings belongs here. ISSUE 26-09-15-05 (ATT keycap empty when `bind_attach` is unbound) and ISSUE 26-08-03-03 (all keys configurable) are related.

## Open questions

- Does "shift up" mean `bind_up` (jet up) or `bind_up_jump` (up + jump)? Where does jump go?
- Laser on Mouse Middle: where does FOV hold-in go (Mouse 5? unbound)?
- Melee on Mouse 4 (`Mouse X1`): does E stay as a second binding?
- Do existing player sets migrate (only new sets and `default` change, per "only new config dirs are seeded"), and does the wizard re-offer schemes?
