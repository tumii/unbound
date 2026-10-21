# tools/profile.sh restarts the Bazel server and kills a concurrent build

Area: tools
Where: `tools/profile.sh` (`bazel build --config=profile`)

Building with `--config=profile` changes the startup-affecting options, so Bazel restarts its server and aborts any other build or test running in the same checkout. Done when profiling builds no longer disturb a parallel build (e.g. a separate `--output_base` for profile builds), or the script warns before it starts.
