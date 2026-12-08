# Flag blast world smoke: the -x check cannot tell the blast from the contact push

Area: physics
Where: src/unbound/physics/flag_hit_volume_test.cc `FlagBlastSmokeTest.AThrownFlagPassingADetonatingDiscTurnsAwayNotDown`

One test gap left; done when the world smoke tells the blast push from the disc's contact push.
- [ ] (c) The world smoke's -x check cannot tell the blast from the contact push (its z check discriminates): the disc meets the flag's hit volume on the same tick it detonates, so the pair pass's contact push alone already turns the flag toward -x.
