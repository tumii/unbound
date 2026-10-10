# Hermetic toolchain and first-build network dependency

Area: build/hygiene
Where: .bazelrc --repo_env=CC; MODULE.bazel (rules_pkg), agent sandbox allowlist

Done when the build needs neither the system clang-21 nor an undocumented host allowlist entry.

- [ ] (a) `.bazelrc` still pins the system clang-21 via `--repo_env=CC`, the last non-Bazel dependency of the build. Use a hermetic toolchain.
- [ ] (b) A fresh output base needs `bcr.bazel.build` once for `rules_pkg` 1.1.0; in the agent sandbox that host must be allowed for the first build. Document or vendor.
