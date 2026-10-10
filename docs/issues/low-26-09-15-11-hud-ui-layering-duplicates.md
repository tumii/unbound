# Remove HUD/UI value duplicates forced by layering

Area: build/hygiene
Where: render/hud.cpp:scoreClockText, render/hud_common.cpp; session_derivations.hpp, k_chat_line_hold_s, k_chat_line_fade_s, event_log.hpp

Done when each duplicated formatter/constant below has one home in a shared leaf.

- [ ] (a) `scoreClockText` in `hud.cpp` duplicates the clock formatter removed from `hud_common.cpp`, because `render:hud` may not depend on `render:hud_common`. A shared leaf module would remove the copy.
- [ ] (b) `session_derivations.hpp` duplicates `k_chat_line_hold_s`/`k_chat_line_fade_s` by value (same precedent as `event_log.hpp`: `ui` may not depend on `render:view_tuning`). A shared leaf for these two numbers would end the duplication.
