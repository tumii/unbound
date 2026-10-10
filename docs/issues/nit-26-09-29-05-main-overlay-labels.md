# Fix time-scale label z-order and numpad notice position

Area: hud/ui
Where: app/main.cpp time-scale label; drawFrame; main.cpp notice

One unit of work: fix time-scale label z-order and numpad notice position. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Time-scale label drawn under HUD items**: The time-scale label goes onto the foreground draw list before `drawFrame`, so HUD items paint over it; there is no hook inside `drawFrame`. Fine at y = 64; fix only if it collides.
- [ ] (b) **Pick notice sits two text lines below the time-scale label**: The notice sits two text lines below the time-scale label (REC/SAVED took the plan's row). Also pre-existing build warning: unused `k_weapon_slots` at `loadout_config.cpp:168`.
