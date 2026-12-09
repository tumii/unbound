# Checked-in SPIR-V can go stale without failing any gate

Area: render/build
Where: `tools/shaders/recompile.sh` (`--check`), `tools/shaders/shader.bzl` (`glsl_shader` embeds the checked-in `.spv`), `tools/run_tests.sh`

The build never compiles GLSL; it embeds the committed `.spv` files. A branch that edits a shader's GLSL but not its `.spv` builds, passes every test (the shader tests read the GLSL text) and changes nothing on screen. This happened on the tube-stripe branch: every after still was pixel-identical to main until the SPIR-V was regenerated. `recompile.sh --check` reports the staleness but is in no merge gate.

Done when a stale `.spv` fails `tools/run_tests.sh` or a merge gate (e.g. a test or gate step running `recompile.sh --check` where the compiler exists).

Decided: `tools/run_tests.sh` runs `tools/shaders/recompile.sh --check`, skipped when `glslc` is missing; verify first that the output is byte-stable.
