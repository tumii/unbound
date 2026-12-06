# The match strip may grow over the queue line in shootout and slice-wars

Area: hud
Where: `src/unbound/render/hud_common.cpp` `drawMatchStrip` (auto-resized window at top 72) against the `queue` element (`anchor=top offset=0,92 size=320,28` in the default spectator layout)

Reasoned from the layout, not photographed: in slice-wars (front label) and shootout (rows) the strip auto-resizes downward from y 72 and would cover the queue box at y 92 to 120 while spectating; the vitals bars at 76 were already covered before. A shootout spectator capture with the default HUD would show it.
Done when a spectator in shootout and slice-wars sees the queue line clear of the strip, or the overlap is shown not to happen.
