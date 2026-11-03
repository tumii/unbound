# Scene viewer: scoreboard, connect, advanced menu, death states

Area: tools
Where: scene viewer, which never links `net`; the real death state machine in `shell/death`

States the viewer still cannot reach; done when each is photographed or accepted as a human step.

- [ ] (a) A joined client's rows and blast: the viewer has no second client, and a grey scoreboard row comes from a fixture.
- [ ] (b) The death zoom-out, the nag and the drag arrow: the K/M prompt and kill-cam label are HUD fixtures, not the real death state machine.
- [ ] (c) A melee swing (`SceneAction::Kind` has no melee action) and an open loadout combo cannot be scripted, so neither the swing nor a combo's list can be photographed.
- [ ] (d) `--camera first` ignores `--camera-agent` and always shows the ego, and `--spawn air` drops from only 10 m, so a first-person view at speed (the speed lance's lit rings from the wielder's eye) cannot be photographed.
