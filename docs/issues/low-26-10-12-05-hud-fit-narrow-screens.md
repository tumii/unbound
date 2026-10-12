# HUD fit can push chat and event log into each other on narrow screens

Area: render, serve
Where: src/unbound/render/hud_layout.cpp (`fitHudLines`, chat and event-log step)

- [ ] (a) The fit moves chat right of `speed_l` and the event log left of `speed_r` (44 px inward each on the shipped layout). Chat and event log share y 212..448; before the fit they are clear at any width of 1072 px or more, after it only from 1160 px. `/setup/display` accepts widths from 640, so a borderless 1152x864 screen gets an overlap the fit created.
- [ ] (b) The centre announcements are not part of the fit. At 1280x720 the moved event log's dark backing covers the right end of the announcement lines (about x 700..777, y 205..240; before the fit only x 745..777). Both stay readable because the log is right-aligned; at 1920x1080 there is no overlap.
- [ ] (c) The fit's no-overlap promise covers 16:9 from 1280x720 only; either extend the rule (shrink or stack chat and event log, include the announcements) or clamp the setup's accepted widths.
