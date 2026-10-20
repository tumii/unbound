# Decide: dependency-graph check fails on three edges

Area: build, architecture
Where: `scripts/dependency_rules.txt`; `src/unbound/render/BUILD.bazel` (`:sky`, `:backend_3d`); `src/unbound/serve/BUILD.bazel` (`shell:loadout_config`)

`scripts/dependency-graph.sh --check` reports `render:backend_3d -> render:sky`, `render:sky -> world` and `serve -> shell` as disallowed edges. The edges exist in the build and no rule line allows them: `render:sky` (map sky colour) and the `serve -> shell:loadout_config` edge (the model tab's `/loadout_tables`) both arrived without rule lines. The check is not part of the merge gate, so it stays red unnoticed.
The developer decides per edge: allow it with a rule line and a comment saying why, or remove the dependency (e.g. move the sky rule's map read or `loadout_config` into a leaf both sides may reach). Done when `scripts/dependency-graph.sh --check` passes on main.
