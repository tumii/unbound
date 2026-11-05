# Tutorial map step: leftovers from review

Area: tutorial/shell
Where: `src/unbound/shell/routing.cpp` (`k_chat_open`, `k_fly`), `src/unbound/session/local_session.cpp` and `local_commands.cpp` (chat commands, zone owners after `/mode`, `/restart`, `/map`), `src/unbound/app/shell_panels.hpp`, `src/unbound/tutorial/director.hpp`

- (a) Chat opens in a tutorial and local play runs `/` lines through the server's chat commands, so `/spec <own name>` or `/team <team> <own name>` should still move the tutorial ego to spectators or CORE (traced, not run). Team and spectate keys and panel clicks are closed in a tutorial; this route is not.
- (b) F5 in play in a tutorial still toggles the debug spectate camera (`k_fly`); the ego keeps its body.
- (c) The director re-sends zone owners only when its pickable set changes; `/mode`, `/restart` and `/map` restore the authored owners, opening every anchor until the next change.
- (d) `drawFunnelPanel`'s doc (`shell_panels.hpp`) says only the team block is skipped with `team_choice` false; the separator after it goes too.
- (e) `notePick`/`afterTick`: "a later completion that moves the anchor returns the tools; the suit stays" cannot be reached on today's course (nothing after `k_map` moves the anchor); test it when a later row does.

Done when each item is fixed or consciously dropped.
