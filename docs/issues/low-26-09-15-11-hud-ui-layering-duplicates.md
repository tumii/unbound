# Remove HUD/UI value duplicates forced by layering

Area: build/hygiene
Where: render/score_clock.hpp:scoreClockText; session_derivations.hpp, k_chat_line_hold_s, k_chat_line_fade_s, event_log.hpp

Done when each item below is resolved: duplicated constants have one home in a shared leaf and docs say so.

- [ ] (a) `scoreClockText`'s Doxygen in `render/score_clock.hpp:11-12` calls it a copy of `hud_common.cpp`'s `clockText`, but `render:score_clock` is the single clock formatter. Correct the `\detail`.
- [ ] (b) `session_derivations.hpp` duplicates `k_chat_line_hold_s`/`k_chat_line_fade_s` by value (same precedent as `event_log.hpp`: `ui` may not depend on `render:view_tuning`). A shared leaf for these two numbers would end the duplication.
