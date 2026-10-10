# default_config_files_test reads working-tree configs

Area: build/hygiene
Where: default_config_files_test; configs/default.*.cfg

`default_config_files_test` reads `configs/default.*.cfg` from the working tree, but the game rewrites those files during play (player name, loadout edits), so a developer's playtest state makes `bazel test //...` red on main with a parse warning while the committed files pass. Either the test reads the committed defaults from runfiles (`data` dep) or the game never writes `default.*.cfg` (write the personal/active config instead).
