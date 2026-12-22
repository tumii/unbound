# The Windows half of the map editor's bake has never been built

Area: platform
Where: `src/unbound/platform/logged_child_windows.cpp`

The file is written but was never compiled, and `map_compile.exe` in the Windows zip, `tools/package-linux.sh` and `release.yml` with the raw map zips have never run. On Windows the build may fail, or the editor's Bake button may not work.
Done when a Windows build is green and P-MAP-142 is confirmed.
