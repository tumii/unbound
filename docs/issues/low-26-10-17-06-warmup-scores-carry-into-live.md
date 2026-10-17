# Warmup kills and captures carry into the live score

Area: match rules
Where: src/unbound/rules/match.cpp (`stepMatch` scoring), rules/match.hpp step 5

In a continuous mode (tdm, ctf) kills and captures bank into `team_scores` in every phase, warmup included, and the warmup-to-live transition does not zero them (only `SetModeRules` and the intermission-to-warmup transition do). Frags and captures made during warmup therefore count in the live match. The behaviour is documented as is in `stepMatch` (step 5) and pinned by `KillsBankDuringWarmup`/`CapturesBankDuringWarmup`.

- [ ] Decide: zero the scores when warmup goes live, or stop banking outside `k_live` (and update the header sentence and the two tests).
