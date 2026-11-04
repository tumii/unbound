# PLAN-net-test-gaps: close the netcode series' test and contract gaps

Status: ready (runs after PLAN-net-16-replicated-held-controls has merged; both edit `serialization.hpp/.cpp`)
Pair: low
Backlog source: issues `nit-26-11-04-05-serialization-throws-doc-gaps.md`, `low-26-11-04-07-field-coding-test-gaps.md` and `low-26-11-04-09-shared-pass-test-gaps.md` (this plan closes all three). Developer, session 11-04h: "1, then 5, then 2".
Concept sources: none (contracts and tests).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Reviews of net-5, net-10 and net-12 left contract sentences that a test writer cannot rest on and tests that may not exercise what they name. This plan fixes the four doc and message items in code and names the tests that close the rest. One item is obsolete: the raw-snapshot size rule left with net-15.

## Scope

- In, coder:
  - `deserializeWorldState`'s `@throws`: the deployable half-extents check, little-endian stated, the expiry-tick clause as its own item;
  - `checkedNonNegativeNanos` naming the field it rejects;
  - one sentence in `decodeRecordDelta` on decoding with the other coding;
  - deleting the three issue files and their code links.
- In, tester: the tests listed in the test contract.
- Out:
  - 26-11-04-09 (b): the delta-or-raw boundary and `rawSnapshotSize` no longer exist (net-15 sends only parts), so it closes as obsolete;
  - 26-11-04-10 (partial-tick replay approximation) stays open as a deferred follow-up.

## Current state

- `src/unbound/sync/serialization.hpp`, `deserializeWorldState`'s `@throws` (about `:226-245`):
  - one long sentence with an inner "or" in its `k_expiry_ticks` clause (26-11-04-05 d);
  - it does not name the deployable check that rejects a `half_extents` component ≤ 0 (`getDeployable`; 26-11-04-05 a);
  - the header never says multi-byte fields are little-endian (only `snapshot_records.hpp` says so for counts; 26-11-04-05 b).
- `checkedNonNegativeNanos` (`serialization.cpp:258-262`, ISSUE link at `:257`) throws "deserialize: negative spawn_hold_remaining_ns" for each of its 5 call sites (`grep -c` gives 5), including the jump cooldown (`:661`), overcharge and the flag return timer (26-11-04-05 c).
- `src/unbound/sync/record_delta.hpp`, `decodeRecordDelta`: "A delta decoded with the other coding than it was encoded with is memory-safe and either throws or returns some records" (26-11-04-07 c). The marker shift (`k_bytes` m = L + 1; `k_fields` byte body m = L + 2, field body m = 1) means a non-zero agent marker decodes to a record of another length or into another body kind.
- `src/unbound/sync/record_delta_test.cc:824` (ISSUE 26-11-04-07 link): the wrap test only round-trips. No prediction case has differing base and target velocities (26-11-04-07 a, b).
- `src/unbound/server/snapshot_delta_test.cc:823-824` (ISSUE 26-11-04-09 link): the three-joiner smoke never asserts that two joiners got different kinds at one tick; `Arrival::full()` and `Arrival::tickNs()` exist (`:50-58`).
- net-16 changes `serialization.hpp/.cpp` too (held controls, version 76, a thrust reject in `@throws`), so this plan runs after it.

## Design

### Coder (`src/unbound/sync`)

- **`deserializeWorldState`'s `@throws`** becomes a bulleted list, one condition per bullet, keeping every existing condition and net-16's. Changes:
  - the `k_expiry_ticks` conditions form one bullet: "with k_expiry_ticks: a negative tick, a countdown written non-zero and at most T, or a half-rate countdown whose written value minus T is odd";
  - new bullet: "a deployable `half_extents` component ≤ 0 after decoding".
- **Endianness.** `serializeWorldState`'s `\detail` gains "Every multi-byte integer is little-endian."
- **Field names.** `checkedNonNegativeNanos(Reader&, std::string_view field)` throws "deserialize: negative " + field. Each call site passes its field's name: `spawn_hold_remaining_ns`, `overcharge_remaining_ns`, `jump_cooldown_remaining`, `flag_return_ns`, and the fifth site's own field. The `@throws` bullet for negative countdowns says "with a message naming the field".
- **`decodeRecordDelta`'s cross-coding sentence** becomes: "A delta decoded with the other coding than it was encoded with is memory-safe; when at least one of its agent entries has a marker other than 0, it throws or returns records unequal to the encoder's target."
- **Issues.** Delete the three issue files and the links at `serialization.cpp:257`, `record_delta_test.cc:824` and `snapshot_delta_test.cc:823`.

### Public API sketch

No signatures change. The Doxygen changes are given above verbatim.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 126 (Doxygen only) |
| `src/unbound/sync/record_delta.hpp` | `//src/unbound/sync:record_delta` | 53 (Doxygen only) |

Size: 3 coder files (`serialization.hpp/.cpp`, `record_delta.hpp`) plus three issue files; 1 module; about 20 to 30 coder turns, plus the tester's tests.

### Derived data

None: no wire change. Error message text changes for four of the five negative-countdown rejects.

## Acceptance criteria

1. The `@throws` list, the endianness sentence and the `decodeRecordDelta` sentence read as in Design.
2. `checkedNonNegativeNanos` names the field at all 5 call sites.
3. The three issue files and their links are deleted (`grep -rn "26-11-04-0[579]" src tests docs/issues` is empty).
4. The tests below exist and pass; `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

Tester, one test per item, each failing under the defect it names.

- **26-11-04-07 (a), wrap through the field body.** Base agent B with velocity V (components multiples of 100 mm/s) at tick t₀. Target: same agent at t₀ + k ticks, position + V·k/100, with one u8 field wrapped 255 → 0 and one i16 field −32768 → 32767. Assert the round trip, and that the entry costs exactly varint(key) + 1 (marker) plus the tokens of a residual image that is zero except those two fields. The u8 255 → 0 has d = +1, so zigzag 2; the i16 −32768 → 32767 has d = −1, so zigzag 1; each sits in its field's low byte. Compute that cost from the documented token grammar.
- **26-11-04-07 (b), linear velocity change.** Base velocity V_B, target V_T = V_B + Δ with V_B, V_T multiples of 200 mm/s. Over k = 5 ticks, target position = base + ((k − 1)·V_B + (k + 1)·V_T)/200 mm. Assert the entry is the all-zero field body (marker + one zero-run token) and round-trips. Also assert that swapping the weights (position from (k + 1)·V_B + (k − 1)·V_T) gives a longer entry.
- **26-11-04-07 (c).** A `k_fields` delta with a changed agent entry, decoded with `k_bytes` (and the reverse), throws or returns records unequal to the target. Assert "throws or unequal".
- **26-11-04-09 (a).** In the three-joiner smoke, assert that at least one cadence tick has `Arrival::full()` true for one joiner and false for another, matched by `tickNs()`.
- **26-11-04-05 (a).** A serialized world whose deployable record has a half-extents component patched to 0 (and to −1) throws. Locate it by decoding the record layout from the snapshot records, not by a fixed offset.
- **26-11-04-05 (c).** A negative jump cooldown in an agent record throws with a message containing "jump_cooldown_remaining", and a negative flag return with "flag_return_ns".

**Must not be tested:** full message strings beyond the field name; exact record byte offsets.

## Playtest steps

None.

## Sequencing

1. **Coder:** Doxygen, `checkedNonNegativeNanos`, issue files and links. Run `tools/run_tests.sh`, commit.
2. **Tester:** the tests above.

After net-16 (same `serialization.*` files). Disjoint from everything else queued.

## Open questions

None.

## Ready checklist (planner)

- [x] Doxygen changes given verbatim; no signature changes.
- [x] Numbers: none beyond counts read from the code.
- [x] "Current state" cited from `serialization.*`, `record_delta.hpp`, both test files and the three issues.
- [x] No premises needing a probe.
- [x] Issues exist; 26-11-04-09 (b) recorded as obsolete with the reason.
- [x] No dependency change.
- [x] Blast radius filled in.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
