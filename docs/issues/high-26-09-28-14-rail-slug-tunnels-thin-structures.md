# Rail slugs tunnel through structures thinner than 1.5 m

Area: physics
Where: chooseSweepSubstepCount; beam segment step

A rail slug moves 50 m/tick and `chooseSweepSubstepCount` caps the structure sweep at 64 samples (about 0.78 m), so the first overlapping sample can lie past the box centre and the push-out exits the far face. Structures thinner than about 1.5 m are tunnelled. Done when a slug cannot pass through a thin structure (swept test or exit-face handling), with a test using a thin box; `beam_segment_step_world_test`'s fixture box is currently 2 m to hide this.

Shockwave parts on deployables, possibly another cause, not traced: in a `stepWorld` test a boom blaster part at 100 m/s (1 m/tick) starting 200 mm before a 600 mm box deployable ended past it with velocity unchanged, `bounces` 0 and no `DeployableDamageEvent`; at 30 m/s, ending the tick inside the box, it behaved. A real part flies 694 mm/tick, more than a mine (100 mm thick) or a marker turret. Done also needs a part that cannot pass a deployable, tested at launch speed; `round_on_deployable_test`'s `AShockwavePartDealsItsDemand` fires at 30 m/s and so stays clear of this.
