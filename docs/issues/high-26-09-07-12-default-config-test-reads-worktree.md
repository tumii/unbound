# Decide: default_config_files_test reads working-tree configs

Area: build/hygiene
Where: default_config_files_test; configs/default.*.cfg; the game's config writes

`default_config_files_test` reads `configs/default.*.cfg` through its `data = ["//configs:default_cfgs"]` dep, but Bazel runfiles are symlinks into the working tree, and the game rewrites those files during play (player name, loadout edits). A developer's playtest state can therefore make `bazel test //...` red on main while the committed files pass. A runfiles dep cannot fix it. Decide: the game stops writing `default.*.cfg` (it writes the personal or active config instead), or the test compares against a committed copy under another path.
