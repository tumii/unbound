# Drydock frame cost regressed after the diagonal fit regeneration

Area: maps (classic import) / render performance
Where: `maps/ta_drydock_source/ta_drydock.json` (8332 structures, 5088 feature blocks), `maps/tools/ta_rocks.py` (`asset_cover` column fill), `maps/tools/mesh_fit.py` (raster judge)

`python3 tools/bench/perf_gate.py check dev --render dgpu` fails on `drydock_top` and `drydock_third`, reproduced on two runs: `drydock_top` frame mean 1.61 -> 2.05 ms (+27.5 %), p99 1.73 -> 2.58 ms; `drydock_third` mean 1.60 -> 1.91-1.97 ms (+20-24 %). `render.cameras` rises 55-75 % and `render.world` / `render.gpu` 23-29 %. `--render igpu` passes but shows the same direction (`drydock_top` +12.1 %, `drydock_third` +4.1 %). The regenerated map has 189 more structures and 421 more rock blocks than before (the open-rock column fill and the yawed pieces); the plan expected an unchanged cost within noise. The baselines `tools/bench/baselines/dev-dgpu/` were not re-recorded.

Done when the dgpu gate passes on both Drydock scenes, or the developer accepts the cost and the baselines are re-recorded.
