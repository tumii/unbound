# Voice menu: every page lookup rebuilds the pruned sub-trees

Area: presentation (voice menu)
Where: `src/unbound/ui/voice_menu.cpp` (`allowedOnly`, `buildPage`, `pageAt`), `voiceMenuPath`

A page entry exists only when its sub-tree holds an allowed leaf, so building any page builds its whole pruned sub-tree, and `pageAt` rebuilds every level of the path. For a capper, building the root builds the "VR" sub-tree (about 44 pages); a "VRWS" lookup builds about 90 pages and about 800 `voiceCallText` calls. While the menu is open that happens twice per frame plus once per menu key (reviewer estimate from the test log: about 35 µs per `stepVoiceMenu` call, about 0.1 ms per frame, only while open). `voiceMenuPath` repeats it under five roles once per delivered voice line.

Done when a lookup builds each page at most once (memoised root per availability, or the open path's pages cached in the routing state), with the existing voice_menu tests green.
