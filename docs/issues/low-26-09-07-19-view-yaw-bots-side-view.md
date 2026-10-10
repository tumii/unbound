# Real view_yaw for bots and side-view players

Area: server/modes
Where: bot input; `view_yaw` written by src/unbound/app/main.cpp

Real view_yaw for bots and side-view players. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Bots send view_yaw = 0 and face +x when idle: Bots send `view_yaw = 0` and so face +x when idle. Send the bot's real facing.
- [ ] (b) Remote client sees a side-view player's frozen slice yaw: A remote client watching a side-view player still sees the frozen slice yaw. `view_yaw` is written by main.cpp; write the mouse aim's angles into the input in side view so remote clients see the true aim. Done when the remote view follows the side-view aim.
