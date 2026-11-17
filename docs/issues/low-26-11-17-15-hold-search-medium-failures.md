# Hold search ends with hard failures on unchanged main's medium medium

Severity: low
Area: tools

With a 300 s budget the hold search (`tools/arm_layout` `:hold_search`) ends at 5 hard failures on unchanged `main`'s medium suit, medium slot, where the baked hold curves have 0 (probe `generated/probe/neck-9/`, base 90e0528). The search therefore cannot yet confirm or rebuild the shipped medium medium curves, which the look-down numbers series needs.

- [ ] Find why the search does not reach the baked curves' result (local refinement, budget, or a rule the baked data predates) and make it reproduce them.
