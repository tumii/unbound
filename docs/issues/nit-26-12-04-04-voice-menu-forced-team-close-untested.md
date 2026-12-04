# Voice menu: the close after a forced team change is untested

Area: presentation (shell, voice menu)
Where: `src/unbound/shell/shell_smoke_test.cc` (`ARoleDroppedByTheFunnelSyncClosesTheRolePageInThatFrame`), `src/unbound/shell/shell.cpp` (`afterEvents`), `src/unbound/ui/voice_menu.cpp` (`buildPage`)

`afterEvents` judges the voice menu's close rule after `syncFunnelFromView`, so a role that `adoptForcedTeam` drops (forced team move, move to spectator) closes an open role page in the same frame and `FrameLabels::voice_menu` never carries a page that is not open. The test named for it drops the role by announcing tdm, which `syncModeRoles` applies in `beginFunnelFrame` before routing; it passes with the close check at either place and does not guard the order. Also, `buildPage`'s internal `\pre` ("`path` minus its last key is an open page") no longer holds: `allowedOnly` builds child pages while their parent is being built.

Done when a shell test forces a team change (or a move to spectator) on a capper with "VR" open and asserts both nullopt in that frame, the misnamed test is renamed to the step it exercises, and the `buildPage` comment states the real condition.
