# Rename unbound::render3d namespace to unbound::render

Area: build/hygiene
Where: src/unbound (grep 'render3d::')

Every file that came from `render3d/` keeps the `unbound::render3d` namespace. Rename it to `unbound::render` repo-wide (`grep -rn 'render3d::' src/unbound`) in one mechanical change.
