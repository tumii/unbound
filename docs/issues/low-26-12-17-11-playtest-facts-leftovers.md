# Playtest facts: raw flag pointer and a dead weapon guard

Severity: low (guideline and a misleading header sentence; output is correct).

- `flewWholeWay` in `src/unbound/replay/playtest_facts.cpp` finds the team's flag through a raw `FlagState const*` initialised to `nullptr`; GUIDELINES prefers an iterator from `std::find_if` or `std::optional`.
- The fires loop guards `w < out.fires.size()`, and `playtest_facts.hpp` says "a weapon byte at or past k_count adds nothing". `decodeGameEvents` already throws on such a byte ("bad weapon"), so the guard is dead and the whole datagram is skipped by the "fails to decode" rule: every fire in that message is lost, not only the bad one. The header sentence should say so, and the guard can go.
- Side note for the plan series: `replay_info --facts` with no FILE exits 1 ("cannot open file"), consistent with `--kills`; the file comment of `replay_info_main.cpp` defines that, not the usage line.
