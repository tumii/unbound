# dependency-graph.sh --check is red on main (render edges)

Area: build/hygiene
Where: scripts/dependency-graph.sh; scripts/dependency_rules.txt; hurt_ring, overcharge_visual; scripts/dependency-graph.sh, render targets

Done when `scripts/dependency-graph.sh --check` passes on main and runs `unused_deps.py --check` afterwards; one bug reported twice, details unioned below.

- [ ] (a) `scripts/dependency-graph.sh --check` is red on main with 11 disallowed render edges involving `hurt_ring` / `overcharge_visual`, and it stops before `unused_deps.py --check` runs, so that check must be run directly. Fix the edges (or the rules) so `--check` passes and runs both checks.
- [ ] (b) `scripts/dependency-graph.sh --check` fails with main's 11 render edges; fix the render dependency edges so the check passes (no branch can currently satisfy it). It also cannot see third-party edges (its query keeps `cc_library`/`cc_binary` under `//...`; external repos and aliases fall out), so "one new third-party edge" criteria are unverifiable.
