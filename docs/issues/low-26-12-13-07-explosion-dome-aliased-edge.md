# Explosion dome has a stair-stepped outline and little halo

Area: render-3d
Where: explosion dome draw (src/unbound/render)

- [ ] In the moving 16-heavy render scene (`perf_gate.moving_scenarios()`, 1280x720, 1000 ms, free world camera between the lines) the blue disc-explosion dome shows a hard, aliased, stair-stepped silhouette and almost no glow of its own, unlike tracers and shield shells. Seen on main and on the cheaper bloom chain alike (art critic, pre-existing).

Done when the dome's outline reads smooth at 720p and it carries a halo comparable to the other emissive effects, judged on the same shot.
