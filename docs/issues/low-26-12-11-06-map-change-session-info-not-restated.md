# A map change's session info and Welcome are not restated after a full reliable outbox

Area: net, server
Where: `src/unbound/server/game_host.cpp` `GameHost::changeMap` (the plain and reliable `k_session_info`/`k_welcome` pair); `GameHost` restate (`restateLostState`)

`changeMap` sends `k_session_info` and `k_welcome` once plainly and once on each joiner's reliable stream. When that joiner's outbox is full, both reliable copies are refused, and the restate covers only loadouts, team and match summaries. If the two plain copies are lost too, a client that resumes acking within the 3 s re-Hello wait stays on the old map while datagrams keep arriving: its map-wait re-Hello only starts once `k_session_info` has arrived. The hiccup line tells the player something was lost, but the client does not recover by itself.

The spectator delay has the same gap (`refreshDelay`, `sendDelayState`): a refused `k_delay_state` is not restated, so a live player with a full outbox who goes to spectate never learns that it is delayed and stands before a frozen picture; a refused part of the sequence that turns a joiner live is lost the same way.

Done when a refused map-change `k_session_info`/`k_welcome` pair is owed like the other stateful kinds and restated (the newest map generation only), with a test that refuses both reliable copies, drops both plain ones, and sees the client reach the new map after it resumes acking. The same for `k_delay_state` and the live sequence.
