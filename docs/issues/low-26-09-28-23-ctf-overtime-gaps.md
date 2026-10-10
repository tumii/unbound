# CTF overtime test gaps and stale client overtime state

Area: server/modes
Where: CTF early exit before overtime switch; makeMatchView, MatchHudView::overtime; k_match_state

CTF overtime test gaps and stale client overtime state. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) CTF overtime: score limit ends the match in any overtime is untested: Criterion 9 (the score limit ends the match in any overtime) is untested: it needs a 3-team CTF fixture (the code's early exit sits before the overtime switch).
- [ ] (b) `/mode ctf` applying ctf_overtime_min and MatchHudView copies are untested: Criterion 13 (`/mode ctf` applies `ctf_overtime_min`) and the `makeMatchView` / `MatchHudView::overtime` copies have no test (file-local functions); the browser server-tab row is not asserted. A scene-viewer `--match` overtime field would also allow a picture.
- [ ] (c) Joined client's score row can show --:-- or stale overtime for up to 2 s: A joined client's score row can show `--:--` or a stale `overtime` for up to 2 s after the banner (`k_match_state` goes out every 200 ticks; an overtime change sends nothing extra). Send a `k_match_state` on overtime changes.
