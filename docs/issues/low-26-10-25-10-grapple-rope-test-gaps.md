# Grapple rope: owner-end cut rule

Area: physics/grapple
Where: src/unbound/physics/grapple_step.hpp `cutRopesByDamage`

Done when the rule is decided and written into the header.
- [ ] (d) `cutRopesByDamage` has no rule for a round that starts near the rope's owner end. An owner's round fired away from the rope stays clear today only because the weapon muzzle sits about 370 mm from the launcher muzzle (pinned by `TheOwnersRoundFiredAwayFromAnUpAndBackRopeDoesNotCutIt`); a weapon held closer would cut its owner's rope on firing. Decide whether that is wanted and say so in the header.
