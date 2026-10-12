# dependency-graph.sh --check is red on main (render edges)

Area: build/hygiene
Where: scripts/dependency-graph.sh; scripts/dependency_rules.txt; render:region_wall_mesh, render:structure_mesh, render:structure_renderer

Done when `scripts/dependency-graph.sh --check` passes on main and runs `unused_deps.py --check` afterwards; one bug reported twice, details unioned below.

- [ ] (a) `scripts/dependency-graph.sh --check` is red on main with 2 disallowed render edges (`render:region_wall_mesh -> render:structure_mesh`, `render:structure_renderer -> render:region_wall_mesh`), and it stops before `unused_deps.py --check` runs, so that check must be run directly. Fix the edges (or the rules) so `--check` passes and runs both checks.
- [ ] (b) `scripts/dependency-graph.sh --check` fails with main's render edges; fix the render dependency edges so the check passes (no branch can currently satisfy it). It also cannot see third-party edges (its query keeps `cc_library`/`cc_binary` under `//...`; external repos and aliases fall out), so "one new third-party edge" criteria are unverifiable.
