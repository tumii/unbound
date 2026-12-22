# Decide: may the packages ship maps converted from the Tribes games?

Area: dist
Where: `dist/BUILD.bazel` (`:classic_t1_maps`, the other classic and raw map zips, `_SHIPPED_MAPS`), `.github/workflows/release.yml`

The terrain of the `t1_`, `t2_` and `ta_` maps is taken sample by sample from the game files, and the nine remakes in `//maps:default` (`arx_novena_ta`, `dangerous_crossing_t1/t2/ta`, `katabatic_t2/ta`, `raindance_t1/t2/ta`) derive from it. The repository records no permission. They are in the classic zips, the raw zips, the client and server packages and the public repository.
Options: leave them out of the packages; ship no map but let players convert them from their own install, as `tools/voice/import_t2_voices.py` does for voices; keep only the remakes; ask the owners. The planner recommends the first until a permission exists.
Done when the developer has decided for the packages and for the repository. **Blocks publishing any release.**
