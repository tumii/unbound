# Rail slugs tunnel through structures thinner than 1.5 m

Area: physics
Where: chooseSweepSubstepCount; beam segment step

A rail slug moves 50 m/tick and `chooseSweepSubstepCount` caps the structure sweep at 64 samples (about 0.78 m), so the first overlapping sample can lie past the box centre and the push-out exits the far face. Structures thinner than about 1.5 m are tunnelled. Done when a slug cannot pass through a thin structure (swept test or exit-face handling), with a test using a thin box; `beam_segment_step_world_test`'s fixture box is currently 2 m to hide this.
