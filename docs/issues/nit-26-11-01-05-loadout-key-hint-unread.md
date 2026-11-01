# `k_loadout_screen_key_hint` is read by no production code

Area: ui, app
Where: `src/unbound/ui/join_prompt.hpp`, `src/unbound/app/loadout_screen_default_key_test.cc`

The spawn screen names the loadout key from the live binding, so the constant is checked by its test only, against text nobody displays.

Done when the constant and its test are deleted, or something reads it.
