# unbound via ai

A toy project exploring how far AI models can help design and build a game.

`fpsz` — a **2D prototype of a jetpack shooter** in the Starsiege: Tribes
lineage (skiing + jetting movement, projectile combat), built to prove out
movement, gunplay, and deterministic server-authoritative netcode before a real
3D engine goes in. C++20, Bazel, clang-21, SDL3 + Dear ImGui.

## Documentation

This README is a hub. The living documentation is under [`docs/`](docs/):

- **[docs/TARGET.md](docs/TARGET.md)** — the target picture (end state). The
  north star; changed only with explicit confirmation.
- **[docs/STATUS.md](docs/STATUS.md)** — the status quo: what exists and how to
  build/run it.
- **[docs/ISSUES.md](docs/ISSUES.md)** — open known issues and smaller TODOs.
- **[docs/GUIDELINES.md](docs/GUIDELINES.md)** — coding guidelines.

Design write-ups (game-design source of truth) live in [`csvs/`](csvs/).

## Quick start

```sh
bazel build //...
bazel test //...
./play              # local single-player
./play --configure  # browser launcher: configure, then start local/host/connect/serve
./play --host       # listen-server
./play --connect IP # join a host
./play --serve      # dedicated headless server (no window)
```

Run from the repo root (map paths are relative). If the map is missing, run
`./bazel-bin/src/fpsz/world/gen_rolling_hills` first.
