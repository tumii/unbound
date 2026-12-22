# The converted Tribes maps ship without a recorded permission

Area: dist
Where: `dist/BUILD.bazel` (`:classic_t1_maps`, the other classic and raw map zips, `_SHIPPED_MAPS`), `LICENSE.md` ("Not covered by this licence")

The developer keeps the maps converted from Starsiege: Tribes, Tribes 2 and Tribes: Ascend in the packages and in the repository for now; no game file is included. The `t1_`, `t2_` and `ta_` packs take the original terrain sample by sample and convert the original buildings. The nine remakes in `//maps:default` (`arx_novena_ta`, `dangerous_crossing_t1/t2/ta`, `katabatic_t2/ta`, `raindance_t1/t2/ta`) smooth the terrain with the project's own spline, which keeps every original height. Such a map may still count as derived from the game, and the repository records no permission; `LICENSE.md` therefore grants no rights to them.
Options if this is taken up again: remake terrain and layout, let players convert the maps from their own install (as `tools/voice/import_t2_voices.py` does for voices), or ask the owners.
Done when the maps no longer carry original terrain, or a permission is recorded.
