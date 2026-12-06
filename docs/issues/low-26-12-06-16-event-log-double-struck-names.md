# Event log: names drawn double-struck, a stale name that never fades

Area: hud
Where: `src/unbound/render/hud.cpp` `drawEventLogElement`

In the advent 02 gameplay capture (HUD set `killfeed`: video preset without score and banner; `generated/advent/02/cap_gameplay_b_lead/frame_000100.png`, `cap_gameplay_b/frame_000070.png`): "hendrik" in an older kill line is drawn twice, offset, and stays at full alpha while the rest of its line fades, leaving a smeared name in an empty dark box for about 4 s; in the new line "(midair 90 m) tumi — Disc Launcher S → imot" "tumi" is double-struck green over white (clean in clip A). While the frame is tinted by a blast, fully faded lines reappear as dark double-struck text. Related layout items: ISSUE 26-09-15-01.
Done when each name is drawn once and fades with its line.
