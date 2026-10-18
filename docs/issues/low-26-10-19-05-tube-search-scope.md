# Tube search refines only the anchors

Area: tools
Where: `tools/arm_layout/tube_search.hpp` (`refineTubeRow`, `tubeReport`)

The search nudges only the `hand_over`, `take_over` and `swing` anchors; directions, tube bases, rest ends and `hand_back` are hand-set (the plan asked for all of them, with 2 deg / 0.25 deg direction steps). The report gives one minimum per gun rather than per sample, and the refinement ran out its 30 s per slot budget, so the rows are not bit-reproducible.
Done when the search covers the keys the table says it refines and converges inside its budget, or the hand-set keys are accepted.
