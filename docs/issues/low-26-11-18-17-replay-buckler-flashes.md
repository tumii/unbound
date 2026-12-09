# Replays lose the buckler block and break flashes

Area: sync replay presentation
Where: `sync/serialization.cpp` `putAgentPresentation` / `getAgentPresentation`, `sync/serialization.hpp` (`k_presentation` layout)

Done when the replay presentation carries `last_buckler_block` and `last_buckler_break` and a replayed block or break shows its flash.

- [ ] The `k_presentation` section carries neither stamp (code and layout doc agree), so `render/buckler_flash.hpp` has nothing to draw in a replay. Needs a snapshot format bump.
