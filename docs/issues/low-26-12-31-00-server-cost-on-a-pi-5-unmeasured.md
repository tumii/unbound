# The server's cost on a Raspberry Pi 5 is not measured

Area: network, tools
Where: `tests/stress/stress_harness.cpp`, `src/unbound/server/game_host.cpp` (`GameHost::tick`), `src/unbound/session/tick_load.hpp` (the `[serve] tick` line)

A Raspberry Pi 5 with 32 players is the smallest server the netcode is meant for, and nothing has run on one. The development machine needs 0.78 ms for a tick that sends snapshots to 32 clients and 0.52 ms for an average tick (measured with the stress harness on `ubd_drop`). With a factor of 3.5, assumed from public single-core scores, the snapshot tick would take about 2.7 ms of the 10 ms on a Pi 5.

The figure decides one open design question: the host sends every joiner's snapshot in the same tick. Spreading them over the ticks of a snapshot period lowers that peak but raises the average, so it is worth building only if the snapshot tick at 32 clients takes more than 5 ms on a real Pi 5.

Only the developer can run this. What to know before:

- Whether the project builds on ARM is unknown. On a machine without the compiler path in `.bazelrc`, `tools/toolchain/select-compiler.sh` picks one once. A failed build is a result too.
- Harness: `bazel build //tests/stress:stress_harness`, then `bazel-bin/tests/stress/stress_harness --map ubd_drop --clients 32 --light --ping 60 --jitter 5 --duration 30`, three times, without `--tally`. `Avg tick` is the average. The `[harness] t=` lines sample one tick a second; those whose `t` ends in 4 or 9 are snapshot ticks, and the median of their `tick=` after `t` = 300 is the figure for the rule.
- The harness runs its clients in the host's process, so on a Pi they compete with the host for four cores. The `Longest:` lines give the CPU time beside the wall time.
- A `./play --serve` with its clients on other machines answers a second question. In the harness the longest ticks of a run take 2.4 to 18.6 ms with at most 1.16 ms of CPU (measured on the development machine), so the host's thread was waiting. That a server in a process of its own does not show them is assumed; `max=` and `over=` of its `[serve] tick` line tell. With `record_replays = true` and `--profile-out DIR --profile-seconds 60` the scope `serve.record` gives the cost of recording.

Done when the average and the snapshot tick of a host with 32 clients on a Pi 5 are written into `docs/status/network.md`, with the longest tick of a dedicated server, and the spreading of the snapshots is either planned or ruled out by them; or the developer drops the Pi 5 as a target.
