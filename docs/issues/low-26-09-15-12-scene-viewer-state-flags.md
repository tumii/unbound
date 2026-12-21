# Scene viewer: scoreboard, connect, advanced menu, death states

Area: tools
Where: scene viewer, which never links `net`; the real death state machine in `shell/death`

States the viewer still cannot reach; done when each is photographed or accepted as a human step.

- [ ] (a) A joined client's rows and blast: the viewer has no second client, and a grey scoreboard row comes from a fixture.
- [ ] (b) The nag and the drag arrow: the K/M prompt and kill-cam label are HUD fixtures, not the real death state machine. The death cam's camera is reachable (`--death-cam <elapsed_ms>,<hold_ms>` with `--death-point`, `--death-yaw` and `--camera first|third`, through `ui::deathCamPose`), its HUD is not.
- [ ] (c) An open loadout combo cannot be scripted, so a combo's list cannot be photographed.
- [ ] (d) `--camera first` ignores `--camera-agent` and always shows the ego, and `--spawn air` drops from only 10 m, so a first-person view at speed (the speed lance's lit rings from the wielder's eye) cannot be photographed.
- [ ] (e) A teamless ffa score row and a team-0 flag: `--match --match-mode ffa` passes no score rows or flags, so the solo score element only ever reads "0" with an empty flag column.
- [ ] No key for "no arm item" or "rest pose": the bots' sword rest pose hides the waist on light and heavy suits.
