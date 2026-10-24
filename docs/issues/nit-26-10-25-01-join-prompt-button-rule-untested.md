# Join prompt "no button on steps 1 and 2" rule has no test

Area: ui/funnel
Where: `src/unbound/render/hud_common.cpp` `drawJoinPrompt` (`show_confirm`)

The rule that the confirm button never shows on the team and loadout steps lives as one boolean inside the ImGui drawer, so no test covers it; the pure `joinPromptPlacement` that covered it indirectly was removed with the centred placement.

Done when a pure predicate (for example in `ui/join_prompt.hpp`) carries the rule, `drawJoinPrompt` uses it, and a test pins it.
