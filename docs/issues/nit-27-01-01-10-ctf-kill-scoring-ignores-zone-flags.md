# A CTF with kill scoring would pay for side base flags

Area: rules
Where: `src/unbound/rules/match.cpp` (`flagKillMultiplier`, the teamless hold score)

Zone flags give their carriers nothing in every other count, but these two places do not ask `isZoneFlag`. No mode has both CTF flags and kill scoring, so nothing shows today.

Done when both places skip zone flags, before or together with the first such mode.
