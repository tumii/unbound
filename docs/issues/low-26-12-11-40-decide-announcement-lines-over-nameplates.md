# Decide: Should the centre announcement lines get a backing so a nameplate behind them stays readable?
Area: render/hud
Where: `src/unbound/render/hud.hpp` (`hud_state.announcements`, drawn stacked from the element's anchor); `src/unbound/render/hud_overlays_3d.hpp` `drawNameplate3d`

While an announcement line shows (a capture, a return, a kill streak), an enemy whose nameplate sits behind it on screen has a name the player cannot read.
World labels draw under the HUD (P-HUD-18), and the announcement lines carry no plate, so the line's letters and the nameplate's letters overlap.
Options: (1) accept it: the announcement lasts a few seconds; (2) give announcement lines a dark plate as the event log has; (3) move or fade nameplates that fall under an announcement line.
