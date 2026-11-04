# PLAN-net-6-varint: one shared LEB128 and zigzag varint helper

Status: ready
Pair: low
Backlog source: docs/backlog/LATER-revisit-event-handling.md (netcode review, planning session 11-04b; decisions in `docs/plans/PLAN-runway.md`, "Netcode review")
Concept sources: none (an engineering helper for the netcode series).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Sixth plan of the netcode series, and a prerequisite of `PLAN-net-7-compact-game-events.md`. It moves the varint code that `sync/record_delta.cpp` keeps private into a small public target, so the game-event encoding can use the same code.

## Goal

One implementation of unsigned LEB128 varints and zigzag-signed varints, with the same hostile-input checks everywhere they are read. Today the only one is private to `record_delta.cpp`; net-7 needs it in `net`.

## Scope

- In:
  - New target `//src/unbound/sync:varint` (`varint.hpp`, `varint.cpp`): append and read for unsigned varints, zigzag mapping, append and read for signed (zigzag) varints.
  - `record_delta.cpp` uses it instead of its private `putVarint` and `Reader::varint`.
- Out:
  - Any change to the record delta's format or behaviour. Its bytes stay identical, and every existing `record_delta_test` case passes unchanged.
  - Any other user (net-7 adds the game events).

## Current state

- `src/unbound/sync/record_delta.cpp`:
  - `putVarint(Bytes&, std::uint64_t)` (`:17-24`) writes unsigned LEB128: 7 bits per byte, least significant group first, the high bit set on every byte but the last.
  - `Reader::varint()` (`:87-99`) reads it and throws `std::runtime_error` past the end, on a tenth byte carrying more than its lowest bit ("varint overflow"), and when there are more than 10 bytes.
- The format is documented in `record_delta.hpp` (`encodeRecordDelta`'s Doxygen) and stays there.
- `scripts/dependency_rules.txt` allows `net -> sync` (line 57), which net-7 relies on.

## Design

- `varint.hpp` declares free functions in namespace `unbound`. Deps: none beyond the standard library; visibility public.
- `record_delta.cpp`: `putVarint` calls become `appendVarint`; `Reader::varint()` becomes a call to `readVarint` over the reader's span and position. Its own `u8()` reader and its error messages for other checks stay. `:record_delta` gains the dep `:varint`.
- Zigzag: `zigzag(v) = (u64(v) << 1) ^ u64(v >> 63)` (arithmetic shift), so 0, -1, 1, -2, 2 map to 0, 1, 2, 3, 4; `unzigzag` is its inverse over all of `std::uint64_t`.

### Public API sketch

`src/unbound/sync/varint.hpp`:

```cpp
/// \brief The most bytes one varint takes (a full 64-bit value).
inline constexpr std::size_t k_max_varint_bytes = 10;

/// \brief Appends `v` as an unsigned LEB128 varint: 7 bits per byte, least significant group
///   first, the high bit set on every byte but the last. 1 byte for v < 2^7, 2 for v < 2^14, ...,
///   10 for v >= 2^63.
void appendVarint(std::vector<std::byte>& out, std::uint64_t v);

/// \brief Reads one unsigned LEB128 varint starting at `bytes[pos]` and advances `pos` past it.
/// \throws std::runtime_error when the varint runs past the end of `bytes`, has more than
///   k_max_varint_bytes bytes, or its tenth byte carries more than its lowest bit (a value above
///   UINT64_MAX). `pos` is unspecified after a throw.
/// \detail Non-canonical encodings that stay within 10 bytes (a value padded with 0x80 bytes) are
///   accepted and read as their value.
[[nodiscard]] std::uint64_t readVarint(std::span<std::byte const> bytes, std::size_t& pos);

/// \brief The zigzag mapping of a signed value to an unsigned one: 0, -1, 1, -2, 2, ... map to
///   0, 1, 2, 3, 4, ...; INT64_MIN maps to UINT64_MAX. Pure; a bijection.
[[nodiscard]] constexpr std::uint64_t zigzag(std::int64_t v);
/// \brief The inverse of zigzag over all of std::uint64_t. Pure.
[[nodiscard]] constexpr std::int64_t unzigzag(std::uint64_t u);

/// \brief appendVarint(out, zigzag(v)).
void appendZigzagVarint(std::vector<std::byte>& out, std::int64_t v);
/// \brief unzigzag(readVarint(bytes, pos)); throws as readVarint.
[[nodiscard]] std::int64_t readZigzagVarint(std::span<std::byte const> bytes, std::size_t& pos);
```

(`zigzag` and `unzigzag` are defined in the header, as `constexpr`.)

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `sync/varint.hpp` (new) | `//src/unbound/sync:varint` | new; reaches `:record_delta`'s 49 dependents through a `.cpp` edit only |

- Size: 4 files (`varint.hpp`, `varint.cpp`, `record_delta.cpp`, `sync/BUILD.bazel`), one module (sync), about 15-25 coder turns.

### Derived data

None: no format, version, hash or wire change.

## Acceptance criteria

- `record_delta.cpp` contains no varint encode or decode loop of its own (read in the file); it calls `appendVarint` and `readVarint`.
- Every existing test in `//src/unbound/sync/...` passes unchanged.
- `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`appendVarint` / `readVarint`:
- Round trip and exact byte length at the boundaries 0, 127, 128, 16383, 16384, 2^63 − 1, 2^63, UINT64_MAX (lengths 1, 1, 2, 2, 3, 9, 10, 10).
- Exact bytes for 0 (`00`), 1 (`01`), 127 (`7F`), 128 (`80 01`), 300 (`AC 02`).
- Several varints back to back: each read advances `pos` to the next.
- Malformed (each throws `std::runtime_error`): an empty span; a varint whose last byte still has the high bit set at the end of the span; eleven `0x80` bytes; nine `0x80` bytes followed by `0x02` (value above UINT64_MAX).
- Accepted: `80 00` reads 0 and advances by 2.

`zigzag` / `unzigzag`:
- 0, -1, 1, -2, 2 map to 0, 1, 2, 3, 4; INT64_MAX maps to UINT64_MAX − 1; INT64_MIN to UINT64_MAX.
- `unzigzag(zigzag(v)) == v` for those and for ±2^31, ±2^40; `zigzag(unzigzag(u)) == u` for 0, 1, UINT64_MAX.

`appendZigzagVarint` / `readZigzagVarint`: round trip of the values above; −64 and 63 take 1 byte, −65 and 64 take 2.

Smoke: `record_delta_test` passes unchanged (the record delta reads and writes through the helper).

Do not test: performance.

## Playtest steps

None (no behaviour change).

## Sequencing

1. `sync/varint.hpp/.cpp` and the `:varint` target.
2. `record_delta.cpp` on the helper; `:record_delta` depends on `:varint`.

Runs beside any plan that does not edit `src/unbound/sync/record_delta.*`, net-3 included (net-3 edits `serialization.*`; both add lines to `sync/BUILD.bazel` in different targets).

## Out of scope / follow-ups

- `PLAN-net-7-compact-game-events.md`: the game events written with these varints.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (None apply.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
