# Scene args: the missing-value error is not in parseSceneArgs' Doxygen

Severity: nit. Area: tools/scene_viewer.

`parseSceneArgs` (`tools/scene_viewer/scene_script.hpp`) documents each flag's errors but not the generic `'<flag>' needs a value` that `scene_script.cpp` returns for any value flag at the end of argv (`--digest`, `--trace`, `--until`, ...). Tests can only assert that an error occurs.

Fix: state the generic error once in the `parseSceneArgs` Doxygen and pin it in `scene_script_test.cc`.
