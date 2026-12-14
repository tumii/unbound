# The blast push rule is process state, not a stepWorld input

Severity: low. Area: physics.

`stepWorld` depends on the process-wide `blastPushRule()` (`src/unbound/physics/blast_push_rule.hpp`, set from the `dev_blast_push_t2` game key), so the same (prev, input, map) gives a different result under `k_tribes2` than under `k_feet`.
A replay recorded under `k_tribes2` re-simulates under `k_feet` in the replay tools, and `route_search` and the tests always run `k_feet`.
This breaks the GUIDELINES invariant "stepWorld is pure and deterministic" for as long as the toggle exists.

Fix: keep one rule only once P-WPN-100/101 decide it (see issue 26-12-08-13), or carry the rule as a session setting that the snapshot and replays record.
