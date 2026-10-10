# tools/windows/setup.ps1 fixes

Area: tools
Where: tools/windows/setup.ps1

Fix `tools/windows/setup.ps1`; done when each item below is resolved.

- [ ] (a) `tools/windows/setup.ps1` protects an existing `--output_user_root=` line in the user `.bazelrc` but appends a second `--disk_cache=` line when the Bazel root differs between runs (Bazel takes the last; the file collects stale lines). Replace the existing line.
- [ ] (b) `$PSScriptRoot` is empty when a script body is pasted instead of run with `-File` (the `MODULE.bazel` guard then names an unrelated folder); `Split-Path -Qualifier` on a UNC repo path yields a network Bazel root; `Read-Host` blocks a non-interactive run without `-NoShortcutPrompt`.
