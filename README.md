# unbound via ai

A toy project exploring how far AI models can help design and build a game.

`unbound` — a **2D prototype of a jetpack shooter** in the Starsiege: Tribes lineage (skiing + jetting movement, projectile combat).
Its built to prove out movement, gunplay, and deterministic server-authoritative netcode before a real 3D engine goes in.
C++20, Bazel, clang-21, SDL3 + Dear ImGui.

## Documentation

This README is a hub. The living documentation is under [`docs/`](docs/):

- **[docs/MAP.md](docs/MAP.md)** — the module map: what each package is for,
  its public headers, and the allowed dependency direction. Read this first.
- **[docs/TARGET.md](docs/TARGET.md)** — the target picture (end state). The
  north star; changed only with explicit confirmation.
- **[docs/STATUS.md](docs/STATUS.md)** — the cold-start handover: what each
  feature does, where it lives, the invariants that bite. Current state only.
- **[docs/issues/](docs/issues/)** — one file per open issue or TODO.
- **[docs/GUIDELINES.md](docs/GUIDELINES.md)** — coding guidelines.
- **[docs/KEYS.md](docs/KEYS.md)** — every key the game reads, and whether it
  is rebindable.
- **[docs/PLAYTEST.md](docs/PLAYTEST.md)** — the checklist of what a
  human still has to confirm, by step ID, with exact steps.
- **[docs/ORCHESTRATION.md](docs/ORCHESTRATION.md)** — how the agent loop
  (planner, orchestrator, coder, tester, reviewer) is run, and who owns which
  file.

Rough feature drafts live in `docs/backlog/` (human-owned); refined,
implementable plans in `docs/plans/PLAN-*.md` (shape: `PLAN-TEMPLATE.md`).

Design write-ups (game-design source of truth) and accepted deviations from them live in [`guidance/`](guidance/).

## Quick start

```sh
bazel build //...
bazel test //...
./play              # local single-player
./play --configure  # browser launcher: configure, then start local/host/connect/serve
./play --map-editor # the same launcher, opened on its map editor page
./play --host       # listen-server
./play --connect IP # join a host
./play --serve      # dedicated headless server (no window)
```

Run from the repo root (map paths are relative).
If the map is missing, recompile it from its source assets:

```sh
bazel build //src/unbound/world:map_compile
./bazel-bin/src/unbound/world/map_compile \
  maps/ubdev_rolling_hills_source/ubdev_rolling_hills.json maps/ubdev_rolling_hills.map.ubd
```

The `gen_rolling_hills` generator is **deprecated** and no longer part of the map pipeline (the source was exported from it once via `map_export`).

## Docker (Linux dev environment)

`tools/docker/Dockerfile` is a portable Linux environment with everything the build, the tests,
the merge gates, the pre-commit hook, the scene viewer and the Claude Code agent loop need
(Ubuntu 26.04 LTS, clang-21, Bazelisk running the Bazel in `.bazelversion`). The only host
requirement is Docker.

```sh
tools/docker/run.sh                       # shell in the checkout
tools/docker/run.sh tools/run_tests.sh    # the test suite
tools/docker/run.sh claude --agent orchestrator
tools/docker/run.sh --x11 --gpu ./play    # play on the host's display
```

The scene viewer renders without a display or GPU (SDL's offscreen driver on Mesa's lavapipe);
`--gpu` passes the host's `/dev/dri` in for speed. `.devcontainer/` wraps the same image for
VS Code and Codespaces. The Windows build is unaffected: it stays native, see below.

## Windows

Never used a compiler before and just want to build and play `unbound` on a
Windows PC? Follow **[WINDOWS.md](WINDOWS.md)** — one document, four scripts
(`tools/windows/setup.ps1`, `build.ps1`, `play.ps1`, `test.ps1`), no prior
setup assumed.

## License

CC BY-NC 4.0 (non-commercial reuse with credit); see [LICENSE.md](LICENSE.md). `third_party/` keeps its own licenses. Maps converted from the Tribes games are not covered.
