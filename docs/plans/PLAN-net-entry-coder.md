# PLAN-net-entry-coder: a range coder with fixed tables for agent entries, built and proven beside the wire

Status: ready
Branch: feature/netcode-review
Pair: high
Backlog source: none; piece NR-6 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, findings B2 and C2 of `docs/reports/2026-12-22-netcode-review.md` (untracked, main checkout). This is the first half: the coder, its tables and the proof of size and speed. The second half, `PLAN-net-entry-wire.md`, puts it on the wire.
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

About half of every agent entry in a snapshot is packaging, and encoding one costs tens of thousands of cycles.
This plan builds a coder that writes an entry in about half the bytes and a fraction of the time, without losing information.
Nothing uses it yet, so a wrong premise costs nothing on the wire.

## Scope

- In:
  - an integer binary range coder;
  - a fixed table of every field of an agent record, and the cut of a record into those fields;
  - one model walk that encoder, decoder and trainer share;
  - the probability table, its training data in git, and the tool that builds it;
  - the measured size and speed.
- Out:
  - any change to `record_delta`, the snapshot version or the wire (`PLAN-net-entry-wire.md`);
  - the other sections: rounds, deployables, flags, patches, head and tail stay on the byte coding (see Decisions);
  - adaptive tables, tables per match, SIMD;
  - predicting `jet_dir` from keys and view, or `ski_heading` from velocity (Follow-ups).

## Before the coder starts

The probe `net-entry-coder-1` has run (commit `e553d1e7d`, whose agent record is that of this branch). It left two training files in `/ai/unbound/probes/net-entry-coder-1/`: `ubd_drop.agents.ubd` (9591 records, 481 KB) and `arx_novena_ta.agents.ubd` (9598 records, 361 KB), next to `model.py`, the walk as a script, and `output.txt` with the bytes per field.
Its sanity lines hold and the premise does: trained on the other map only, an entry takes 0.454 and 0.457 of today's size, where at most 0.545 was asked for. This plan stands as written, with 8 length buckets (16 save 0.01 B). Criterion 1's 0.545 stays.

**Expected sizes** (from the probe; mean bytes per public entry, key included, base 150 ms old):

| Tested on | Current coding | Trained on the other map | Trained on both |
|---|---|---|---|
| `ubd_drop` | 35.8 | 16.24 | 15.86 |
| `arx_novena_ta` | 26.9 | 12.29 | 11.90 |

## Current state

Read at `a079d1267`. NR-1 (`PLAN-net-encode-groups.md`) lands before this. From it this plan takes `appendRecordEntry(out, section, base, target, coding, heads)` and `RecordHeads` in `sync/record_delta.hpp`. Where names differ, follow the merged code.

- **The coding today** (`src/unbound/sync/record_delta.cpp`, `putAgentEntry`): the residual of every field against the base, written as runs of changed bytes. It parses base and target record with `agentRecordLayout` (a heap vector each), builds a residual image and two candidate bodies, and keeps the shorter.
- **The record** (`src/unbound/sync/serialization.cpp`, `putPlayer`): fixed-width little-endian integers in a fixed order. The variable parts are four optional ticks or ids, the aim point, up to two rope pivots, the owner-only fields and the loadout.
- **Countdowns** already travel as expiry ticks (`k_expiry_ticks`): `w = 0`, or `w = T + k * v`, with k = 2 for a slot that is not the current one. The unit is still ns.
- **The delay stream** (`net/delay_stream.hpp`) uses the same coding on another form: owner fields and loadouts, no form byte, no expiry ticks.
- **Replays** do not use `record_delta` at all. They store `encodeByteDelta` (`sync/byte_delta`) of whole serialized worlds, so their coding does not change.
- `agentRecordLayout(sections, record)` cuts a record by running the real decoder with a trace. It cannot miss a field, and that makes it the check for the table below.

Measured in the report (`a1.txt`, `a2.txt` in `/ai/unbound/probes/netcode-review-1/`): 35.33 and 28.71 B per public entry today, 18.32 and 14.80 B for the prototype, which is 0.518 and 0.516 of today. One encoded entry cost 31,000 to 57,000 cycles.

**Where the report is not followed, or is wrong:**
- "Send countdowns in ticks, escape the rest" is too coarse. `weapons.hpp` has cooldowns of 66'666'667 and 666'666'667 ns, so a firing chaingun would escape in every entry. This plan codes the part below 5 ms separately; both values leave the same rest, 1'666'667 ns.
- The prototype counted no byte for the entry's length or kind. So the stream itself must say where it ends.
- The prototype had a context per field, 8 motion states and 15 lengths, far more than fits L1. Here there are 495 contexts in 16 KB.
- It suggests encoding from the typed `PlayerState` pair. Decision 1 says why this plan does not.

## Design

### Modules

All new, all leaves. Only tests and the tool depend on them until the second plan.

| Target | Files | Content | Deps |
|---|---|---|---|
| `//src/unbound/sync:range_coder` | `range_coder.hpp` | `RangeEncoder`, `RangeDecoder` | std only |
| `:agent_fields` | `agent_fields.{hpp,cpp}` | the field table, record to fields and back | `:serialization`, `//unbound/game:loadout`, `//unbound/state:rope` (or the target that holds `rope.hpp`) |
| `:agent_model` | `agent_model.{hpp,cpp}`, `agent_model_data.inc` | contexts, node numbering, the shipped table | `:agent_fields` |
| `:agent_walk` | `agent_walk.hpp` | the walk, a template over the coder | `:agent_fields`, `:agent_model`, `:serialization`, `//unbound/kinematics:tuning` |
| `:agent_entry` | `agent_entry.{hpp,cpp}` | one entry body, written and read | the four above, `:varint` |
| `//tools/entry_tables:entry_tables_lib` | `corpus.{hpp,cpp}`, `train.{hpp,cpp}` | training files, trainer | `sync` targets above, `:varint` |
| `//tools/entry_tables:entry_tables` | `main.cpp` | `extract`, `train`, `report` | the lib, `replay`, `sync:record_delta` |

Data in `tools/entry_tables/corpus/`, exported for tests. New lines in `scripts/dependency_rules.txt`: `tools/entry_tables -> sync`, `-> replay`, `-> state`, `-> kinematics`, each only if the target needs it. No edge into or out of a game module is new.

### The entry body

```
body := range-coded stream, whole bytes
stream := [same]                  only when the base has a record with the key
          [raw]                   when same is absent or 0
          the walk                when raw is 0
after a raw stream: varint L, then the L record bytes as they are
```

- `same` = 1: the record equals its base byte for byte. The body is then one byte.
- `raw` = 1: the record cannot be cut into fields, or a head that is needed does not read. No record the game writes takes this path. It keeps every input exact while the table lags behind the record.
- There is no marker, no length and no key in the body. The key varint before it stays as it is.
- A body depends only on its base record, its target record and the two heads, never on its neighbours. NR-1 shares and cuts entries on that.

### The range coder

State: `low` in a `uint64_t` of which 32 bits stay after each step, `range` in a `uint32_t`. All arithmetic is unsigned.

- Start: `low = 0`, `range = 0xFFFFFFFF`.
- `bit(p0, v)`: `bound = (range >> 12) * p0`. v = 0: `range = bound`. v = 1: `low += bound; range -= bound`.
- `raw(n, v)`: from the top, in chunks of at most 12 bits: `range >>= c; low += chunk * range`.
- After each step, while `range < 2^24`: emit the top byte of `low`, `low = (low << 8) mod 2^32`, `range <<= 8`. A carry out of bit 31 is added to the bytes already emitted.
- `finish`: the smallest n in 1..4 for which a multiple V of `2^(32 - 8n)` exists with `low <= V` and `V + 2^(32 - 8n) <= low + range`. Take the smallest V and emit its top n bytes; if V reaches 2^32, the carry goes into the bytes before, as above. n = 4 always works.

So the bytes decode the same **whatever follows them**; that is why no length is needed.
The carry never passes the first byte of the entry, because the whole interval stays inside the start interval.

The decoder keeps `range`, `code` (value minus low) and `low mod 2^32`. It starts with 4 bytes and takes one byte per shift. Past the end of its input it reads zeros.
`finish` applies the same rule to `low` and `range` and gets the same n, so the length is shifts + n. If that is more than the input has, the input was cut short: throw.
In `raw`, a chunk value above its maximum can only come from malformed input: throw.

**No endless loop, no read outside:** the walk visits each field once, a raw read is at most 64 bits, and the only stored length (raw body) is checked against the remaining bytes and the caller's limit before anything is allocated.

**Precision:** `p0` is 12 bits, in [4, 4092]. An unchanged flag then costs at least 0.0014 bits, a surprise at most 10. The `same` node stays in [64, 4032], so that `same` = 1 always fits one byte: the range is then about 2^26, and n = 1 never needs more than 2^25.

### The field table

126 fields in record order, one enumerator `AgentField::k_<name>` each. The names are those of the training files, whose second line lists all 126 in this order (`pivot0_far_x`, `loadout_0`, `grapple_anchor_x` and so on):

| Fields | Width | Present when | Kind |
|---|---|---|---|
| form | 1 | `k_per_viewer` | flag |
| agent_id, shots | 8 | always | number |
| suit, team | 1 | always | number |
| loadout_0..5 | 1 | `k_loadouts` | number |
| position_x/y/z | 8 | always | number |
| prev_position_x/y/z | 8 | owner form | number |
| velocity_x/y/z | 8 | always | number |
| grounded | 1 | always | flag |
| ski_normal_x/y/z | 2 | always | number |
| ski_lock_drain, jet_drain | 4 | owner form | number |
| jetting, jet_dir_x/y/z, skiing, ski_heading_x/y/z, ski_locked | 1, 2, 1, 2, 1 | always | flag, number |
| attach_work | 2 | always | number |
| jump_cooldown | 8 | always | countdown |
| energy, armor, shield | 4 | always | number |
| has_last_damage, last_damage | 1, 8 | always; when the flag is set | flag, stamp |
| spawn_hold, overcharge | 8 | always | countdown |
| hold_until_release | 1 | always | flag |
| current_slot | 1 | always | number |
| has_switched_at, switched_at | 1, 8 | always; when set | flag, stamp |
| cooldown_0..5 | 8 | always | slot countdown |
| magazine_0..5 | 1 | always | number |
| reload_0..5 | 8 | always | slot countdown |
| spin, arm_charge | 8 | always | duration |
| arm_cooldown | 8 | always | countdown |
| arm_item, arm_weapon, items_ready | 1 | always | number |
| arm_refill | 8 | always | countdown |
| grapple_phase, grapple_target | 1 | always | number |
| grapple_target_id, grapple_length | 8, 4 | always | number |
| grapple_anchor_x/y/z, hook_velocity_x/y/z | 8, 4 | always | number |
| grapple_remaining | 8 | always | countdown |
| pivot_count | 1 | always | number |
| pivotN_kind, _structure, _feature, _winding, _wrapped, _far_x/y/z, _owner_x/y/z (N = 0, 1) | 1, 2, 1, 1, 4, 4, 4 | N < pivot_count | number |
| melee_swing, melee_cooldown | 8 | always | countdown |
| swing_yaw, swing_pitch | 2 | always | number |
| melee_deployed | 1 | always | flag |
| has_deployed_at, deployed_at | 1, 8 | always; when set | flag, stamp |
| view_yaw, view_pitch | 2 | always | number |
| has_aim, aim_x/y/z | 1, 8 | owner form; when set | flag, number |
| laser_on, held, guided | 1, 2, 1 | always | flag, held, flag |
| laser_warmup | 8 | always | duration |
| has_laser_mark, laser_mark | 1, 8 | always; when set | flag, number |

`AgentFields` is a flat array of 126 `int64_t`, each the wire value sign-extended from its width. An absent field is 0.
Without `k_per_viewer` there is no form byte and `form` is 1, since such a record has the owner-only fields.
"Owner form" means `form` is 1.

### The walk

`walkAgent(coder, base, target, heads)` is written once. An encoder reads `target`, a decoder fills it, the trainer counts. Every value goes through the coder and is written back to `target`, so both sides compute each prediction from the same numbers.

Rules for every field:
- **Absent fields** (column "Present when", asked of the target head's sections and the target's own form, flags and pivot count) are not coded and are 0. Without `k_per_viewer` the form is not coded and is 1.
- **A closed gate** gives every present field of its group the value its prediction stands for, countdowns included.
- **Arithmetic** on field values and ticks is done in `uint64_t` and wraps; it is read as signed only to compare or to divide. A value rebuilt from a prediction and a difference is cut to the field's width and sign-extended before it is stored. Base records, heads and differences can hold any bits, so a plain signed `+`, `-` or `*` would be undefined behaviour.
- **Elapsed time** is the target tick minus the base tick, and 0 when the target is not after the base.
- **"As predicted"** (the first bit of a countdown, stamp or duration, and the gates) compares wire values, not remaining times. So a wire value the prediction would not rebuild exactly is always sent.
- **Pivot count:** a decoded value outside 0..k_rope_max_pivots, negative ones included, throws before a pivot is read.

The order, wherever a prediction or context needs it:
1. form; grounded, jetting, skiing, ski_locked; velocity; position; the owner-only body fields; ski_normal, jet_dir, ski_heading;
2. the ungated rest in table order, but last_damage with its flag before armor and shield;
3. the gated groups below in the order of their table, then the six cooldowns, which need the target's current slot.

**Predictions.** p is what the decoder expects; only the difference is sent.

| Field | p |
|---|---|
| any field not named below | the base's value (0 if the base lacks it) |
| position | today's rule in `encodeRecordDelta`'s Doxygen: base plus travel over k ticks with linearly changing velocity, same limits, same truncation |
| prev_position | target position minus target velocity / 100 (truncated) |
| ski_normal, jet_dir | 0 when the target is not skiing, or not jetting; else the base's |
| z of ski_normal, jet_dir, ski_heading | if x or y differed from their prediction: r = floor(sqrt(10^8 - x² - y²)), 0 if negative; when r >= 1000, r with the sign of the prediction above (0 counts as positive); else the prediction above |
| countdown | remaining time v of the base minus the elapsed time (halved for a slot that is not the target's current one), not below 0; a predicted 0 is the wire value 0 |

The z rule works because those vectors have unit length on a grid of 10,000. Below 1000 the rounding of x and y moves r too much; flat ground, with z = 0, must stay exact.
The square root is an integer one, written in `agent_walk.hpp`. No floating point appears anywhere in these files.

**How a value is written.**

- *flag*: one bit, "differs from the base's value". Only grounded, jetting, skiing and ski_locked send the value itself, since their contexts already hold the base's.
- *number*: z = zigzag of (t - p) in the field's width. One bit "z is not 0"; then the bit length L of z as a leaf 0..15 of a 4-level binary tree; then the bits below the top one, raw. Leaf L - 1 for L up to 15; leaf 15 is followed by L - 16 in 6 raw bits (above 48: malformed). So every 64-bit value has a code.
- *countdown, stamp, duration*: one bit "not as predicted". Then v in units of 5 ms, half a tick, as q = floor(v / 5 ms) and rest φ: the bit length of q + 1 as a leaf 0..14, its lower bits raw, one bit "φ is not 0", one bit "φ is not the expected rest", then φ in 23 raw bits.
  - v is the remaining time for a countdown, target tick minus stamp for a stamp, the value for a duration. The remaining time of a wire value w is w itself without `k_expiry_ticks` in that record's head; with it 0 for w = 0, else (w - T) / k, T being that head's tick and k = 2 for a slot that is not that record's own current one.
  - The expected rest is that of the base's v when it is not 0, else 1'666'667 ns.
  - Leaf 15: the wire value in 64 raw bits. The encoder takes it when v is negative, q + 1 needs more than 15 bits (above 163 s), or rebuilding from q and φ does not give the wire value back.
- *held*: one bit "changed", then 11 bits, each "this bit flipped".

**Gates.** One bit says whether anything in a group differs from its prediction. If not, the group is done.

| Gate | Group |
|---|---|
| identity | agent_id, suit, team, loadouts, hold_until_release |
| slots | current_slot, switched_at with its flag, magazines, reloads, spin |
| arm | arm_charge to arm_refill |
| grapple | grapple_phase to the last pivot |
| melee | melee_swing to deployed_at |

**Contexts.** A context is a set of nodes: 1 for a bit, 16 for a number or time (the first bit and the 15 tree nodes).
M = the target's 3 motion flags as a number 0..7. B(L) = 8 buckets of a bit length: 0, 1-3, 4-5, 6-7, 8-9, 10-11, 12-13, 14 and more. S = 0 the vector's flag is off, 1 on in both, 2 newly on.

| Field | Context | Count |
|---|---|---|
| velocity x; y; z | M; M, B(x); M, B(max of x, y) | 8 + 64 + 64 |
| position x; y; z | M, B(velocity x); M, B(x); M, B(max of x, y) | 192 |
| three unit vectors, x; y; z | S; S, B(x); S, whether x or y moved | 3 x (3 + 24 + 6) |
| energy; armor; shield | M; last_damage changed; the same | 8 + 2 + 2 |
| view_yaw; view_pitch | none; B(yaw) | 1 + 8 |
| cooldown; reload; magazine | whether it is the target's current slot | 2 each |
| grapple anchor | x or not | 2 |
| prev_position; both drains; aim; loadout; hook_velocity | one each for the group | 5 |
| pivot kind, structure, feature, winding; wrapped; points | one each for the group | 3 |
| every other number or time | one per field | 31 |
| **Numbers and times** | | **495** |

Bits: `same`, `raw` 1 each; form, and every flag not named here, 2 (the base's value); grounded 8, jetting 16, skiing 32 (the base's M, then the flags already known); ski_locked 4 (base's value, skiing); held changed 2 (whether M moved), held bits 11; rest φ 2; gates 1 each, grapple 2 (whether the base's hook is out). That is 103.
495 x 16 + 103 = 8023 nodes of 2 bytes = 16,046 bytes.

`k_agent_model_max_bytes` = 16384, checked by a `static_assert`. L1 data is 32 KB on the development machine and 64 KB on a Pi 5, and one entry touches a small part of the table. About ten contexts are free for later fields. If the probe chose 16 buckets, B is the length itself, capped at 15, and the limit is 32768.

### The tables and their training data

- **Training files.** Recordings are not in git, and a build only reads recordings of its own version. So the repository keeps two small files cut from recordings: `tools/entry_tables/corpus/ubd_drop.agents.ubd` and `arx_novena_ta.agents.ubd`, 120 s each at 20 Hz. They hold agent fields by name and nothing else: no player names, no chat, no input.
- **Neutral format.** The file names its fields. A table field the file does not name reads as 0; a name the table does not know is skipped. So a changed record does not make the files unreadable.
- **Trainer.** For each training file, for base ages of 100, 150 and 200 ms, for each agent in both frames, once in public and once in owner form, both with `k_per_viewer | k_expiry_ticks`: count the `same` node; when the two records differ, also run the walk with a counting coder. Equal pairs must not run the walk: they never reach it on the wire, and counting them would make every field look more still than it is.
- **From counts to p0**, integers only. For a node with counts n0, n1, and F0, F1 the same node summed over all contexts of its family (its row in the table above, x, y and z apart):
  - q = 4096 (F0 + a0) / (F0 + F1 + a0 + a1), with (a0, a1) = (1, 1) for the 15 tree nodes and (63, 1) for every other node, as in the probe's `model.py`;
  - p0 = (4096 n0 + 16 q) / (n0 + n1 + 16), then clamped to [4, 4092], `same` to [64, 4032];
  - `raw` is always 4092.
- **Committed:** the training files and the generated `agent_model_data.inc`. A test trains from the files and compares, so the table cannot drift from the walk or the files.
- **Rebuild on a fresh checkout:** `bazel run //tools/entry_tables -- train`. It writes the `.inc` into `$BUILD_WORKSPACE_DIRECTORY`. Expected run time: seconds.
- **New training data:** `bazel run //tools/entry_tables -- extract <replay> <out> <start_s> <duration_s>` on a recording of the current version. Relative paths count from `$BUILD_WORKING_DIRECTORY`, as in `tools/route_replay/route_replay_main.cpp`.

**Tie to the version.** Host and client must hold the same table. `agent_entry_identity_test` pins a hash over the table and over a fixed set of encoded bodies. Its rule: the constant changes only together with a raised `k_snapshot_format_version`, once per branch. A version that moves for another reason needs no new table.

**Why every compiler and system agrees.** Only fixed-width unsigned arithmetic, defined shifts and truncating division; explicit little-endian; no floating point, no `size_t` in a coded value, no iteration over an unordered container; the table is committed numbers. The identity test runs on every system, unlike the kernel hash, which is Linux only.

### A field added later

1. Someone adds a field to `putPlayer`. `readAgentFields` no longer fits any record, so every entry takes the raw path. The game still works, at several times the bytes.
2. `agent_fields_test` fails: the table's cut must equal `agentRecordLayout`'s for every form.
3. The fix: a row in the table, a line in the walk, a context, `train`, and the version raise that a new wire field needs anyway. The training files need no change: the field reads 0 there, so it is modelled as never changing, and a change costs about 10 bits plus its value. New recordings can improve that later.

The queued weapon switch planned on `feature/visual-fidelity-opus-5-6` is the first such field.

### Public API sketch

`sync/range_coder.hpp`

```cpp
/// \brief Writes binary decisions and raw bits as one string of whole bytes.
class RangeEncoder {
   public:
    /// \brief Appends to `out`, which outlives this and is not touched by others until finish().
    explicit RangeEncoder(std::vector<std::byte>& out);
    /// \brief Writes `value`; `p0` / 4096 is the assumed probability of false.
    /// \pre 1 <= p0 <= 4095.
    void bit(std::uint16_t p0, bool value);
    /// \brief Writes the low `count` bits of `value`, all equally likely. count == 0 writes nothing.
    /// \pre count <= 64; value < 2^count.
    void raw(unsigned count, std::uint64_t value);
    /// \brief Ends the string: 1 to 4 more bytes, as few as possible.
    /// \detail The string decodes the same whatever bytes follow it. Call once, last.
    void finish();
};

/// \brief Reads what RangeEncoder wrote, given the same sequence of calls.
class RangeDecoder {
   public:
    /// \brief Reads from the start of `bytes`, which outlive this and may go on after the string.
    explicit RangeDecoder(std::span<std::byte const> bytes);
    /// \brief The next decision. On malformed input some value; never reads outside `bytes`.
    /// \pre 1 <= p0 <= 4095.
    [[nodiscard]] bool bit(std::uint16_t p0);
    /// \brief The next `count` raw bits.
    /// \pre count <= 64.
    /// \throws std::runtime_error on bits no encoder writes.
    [[nodiscard]] std::uint64_t raw(unsigned count);
    /// \brief The length of the string that was read, after its last decision.
    /// \throws std::runtime_error when `bytes` is shorter than that.
    [[nodiscard]] std::size_t finish() const;
};
```

`sync/agent_fields.hpp`

```cpp
/// \brief The integers of an agent record, in record order.
enum class AgentField : std::uint8_t { k_form, k_agent_id, /* ... as in the table ... */ k_laser_mark };
inline constexpr std::size_t k_agent_field_count = 126;

/// \brief When a record holds a field.
enum class AgentFieldPresence : std::uint8_t {
    k_always, k_form_byte, k_loadouts, k_owner, k_last_damage, k_switched_at,
    k_deployed_at, k_aim, k_laser_mark, k_pivot_0, k_pivot_1 };

/// \brief One row of the field table.
struct AgentFieldRow {
    AgentField field;
    /// Its name in training files; unique, without spaces.
    std::string_view name;
    /// Bytes in the record: 1, 2, 4 or 8.
    std::uint8_t width;
    AgentFieldPresence presence;
};
/// \brief Every field, row i holding the enumerator of value i.
inline constexpr std::array<AgentFieldRow, k_agent_field_count> k_agent_fields = { /* ... */ };

/// \brief An agent record as numbers: each field sign-extended from its width, 0 when absent.
struct AgentFields {
    std::array<std::int64_t, k_agent_field_count> values{};
    [[nodiscard]] std::int64_t operator[](AgentField f) const;
    [[nodiscard]] std::int64_t& operator[](AgentField f);
    bool operator==(AgentFields const&) const = default;
};

/// \brief The longest record the table describes.
inline constexpr std::size_t k_max_agent_record_bytes = /* sum of all widths */;

/// \brief `record` cut into fields; nullopt when it does not fit the table.
/// \detail Reads the bits of `sections` that agentLayoutSections keeps. Without k_per_viewer there
///   is no form byte and k_form reads 1. nullopt when: the record is shorter or longer than its
///   fields; a flag byte (form, a presence byte or a bool) is above 1; `held` has a bit above 10
///   set; the pivot count, read as an unsigned byte, is above k_rope_max_pivots. No other value
///   is judged.
///   For every agent record snapshotRecords or ownerAgentRecord writes with `sections` it has a
///   value, and the present fields have, in order, the widths agentRecordLayout gives. No heap use.
[[nodiscard]] std::optional<AgentFields> readAgentFields(SnapshotSections sections,
                                                         std::span<std::byte const> record);

/// \brief Appends the record of `fields`: the inverse of readAgentFields with the same `sections`.
/// \pre flags are 0 or 1, the pivot count is at most k_rope_max_pivots, k_form is 1 without
///   k_per_viewer. Values wider than their field are cut to its width; absent fields are ignored.
void appendAgentRecord(std::vector<std::byte>& out, SnapshotSections sections,
                       AgentFields const& fields);
```

`sync/agent_model.hpp`

```cpp
/// \brief The most bytes the table may take, so that it fits the L1 data cache.
inline constexpr std::size_t k_agent_model_max_bytes = 16384;
/// \brief The number of coded decisions the model tells apart.
inline constexpr std::size_t k_agent_model_nodes = /* from the context families */;

/// \brief The probability of 0, in 1/4096, for every node.
struct AgentModel {
    std::array<std::uint16_t, k_agent_model_nodes> p0{};
    bool operator==(AgentModel const&) const = default;
};
static_assert(sizeof(AgentModel) <= k_agent_model_max_bytes);

/// \brief The table host and client use, built from the committed training files.
[[nodiscard]] AgentModel const& shippedAgentModel();
```

The header also holds the constexpr list of context families (name, first node, number of contexts, 1 or 16 nodes each). Walk and trainer take node numbers only from it.

`sync/agent_walk.hpp`

```cpp
/// \brief The most whole ticks between base and target over which a position is extrapolated.
inline constexpr std::int64_t k_max_travel_ticks = 1024;

/// \brief The two heads an entry is coded between. Without a base record both are the target's.
struct AgentHeads { SnapshotHead base; SnapshotHead target; };

/// \brief Codes every field a record of `target` holds against `base` through `coder`.
/// \detail Coder offers `static constexpr bool k_decodes`, `bool bit(std::size_t node, bool value)`
///   and `std::uint64_t raw(unsigned count, std::uint64_t value)`; `node` is an index into
///   AgentModel::p0. An encoding coder takes the value and returns it; a decoding one ignores it
///   and returns what it read. With a decoding coder `target` starts as AgentFields{} and holds
///   the result afterwards: whatever the coder returns, readAgentFields cuts the record
///   appendAgentRecord writes of it (sections of heads.target) back into the same fields.
/// \pre `base` and, when encoding, `target` came from readAgentFields, or `base` is AgentFields{}.
/// \throws std::runtime_error (decoding only) on a pivot count outside 0..k_rope_max_pivots or a
///   bit length above 64; whatever the coder throws.
template <class Coder>
void walkAgent(Coder& coder, AgentFields const& base, AgentFields& target, AgentHeads const& heads);
```

`sync/agent_entry.hpp`

```cpp
/// \brief Appends the body of one agent entry: `target` against `base`.
/// \detail `base` empty: the base has no record with this key. The body is a whole number of
///   bytes, depends on the arguments alone, and is read back by readAgentBody whatever follows it.
///   A target equal to its base takes exactly one byte. Every `target` round-trips. It is coded by
///   fields when `target_head` is set, readAgentFields cuts `target`, and, with a base, `base_head`
///   is set and readAgentFields cuts `base`; else it is stored whole and takes at most
///   |target| + 6 bytes. No heap use but the growth of `out`.
/// \pre target.size() <= 65536.
void appendAgentBody(std::vector<std::byte>& out, std::optional<std::span<std::byte const>> base,
                     std::span<std::byte const> target,
                     std::optional<SnapshotHead> const& base_head,
                     std::optional<SnapshotHead> const& target_head,
                     AgentModel const& model = shippedAgentModel());

/// \brief Reads one body at bytes[pos], moves `pos` past it and returns the record.
/// \detail With the arguments the encoder had it returns the encoder's target. With another base,
///   other heads or altered bytes it returns some record or throws; it never reads outside
///   `bytes`, and its work is bounded by a constant plus the record's length.
/// \throws std::runtime_error when the body runs past the end of `bytes`; the record would be
///   longer than `max_bytes` (checked before it is allocated); it is coded by fields but
///   `target_head` is empty, or there is a base and `base_head` is empty or readAgentFields does
///   not cut the base; the walk or the coder throws. `pos` is then unspecified.
[[nodiscard]] std::vector<std::byte> readAgentBody(
    std::span<std::byte const> bytes, std::size_t& pos,
    std::optional<std::span<std::byte const>> base, std::size_t max_bytes,
    std::optional<SnapshotHead> const& base_head, std::optional<SnapshotHead> const& target_head,
    AgentModel const& model = shippedAgentModel());
```

`tools/entry_tables/corpus.hpp`, `train.hpp`

```cpp
/// \brief The agents of one moment; k_form is 1, countdowns are expiry ticks of `tick_ns`.
struct CorpusFrame { std::int64_t tick_ns = 0; std::vector<AgentFields> agents; };
/// \brief A training file as frames, and back.
/// \detail Format: the line "unbound agent corpus 1", a line with the field names separated by
///   single spaces, then per frame: varint tick_ns, varint agent count, per agent varint agent_id,
///   then until all named fields are passed: varint number of fields equal to the agent's previous
///   record in the file (zeros at first), then, if any field is left, the zigzag varint of the next
///   one's difference. A table field without a name in the file reads 0; unknown names are skipped.
/// \throws std::runtime_error on anything else.
[[nodiscard]] std::vector<CorpusFrame> readCorpus(std::span<std::byte const> bytes);
[[nodiscard]] std::vector<std::byte> writeCorpus(std::span<CorpusFrame const> frames);

/// \brief The model trained on `corpora`. Pure; the order of the corpora does not matter.
[[nodiscard]] AgentModel trainAgentModel(std::span<std::vector<CorpusFrame> const> corpora);
/// \brief The text of agent_model_data.inc for `model`.
[[nodiscard]] std::string modelSource(AgentModel const& model);
/// \brief The mean bytes of a public network entry, key varint included, with every base
///   `base_age_ns` old. Unchanged entries count; agents missing from the older frame do not.
[[nodiscard]] double meanEntryBytes(std::span<CorpusFrame const> corpus, AgentModel const& model,
                                    std::int64_t base_age_ns);
```

### The report

`bazel run //tools/entry_tables -- report` (the default build, which is the played one) prints per training file:
- mean bytes per public entry at a base age of 150 ms: shipped table, trained on the other file only, and today's coding (`appendRecordEntry`, `k_fields`), with the ratio of each to today's;
- the same for the delay stream's form at 50 ms (`k_loadouts`, no `k_per_viewer`, no `k_expiry_ticks`, countdowns turned back into remaining times): shipped table against today's;
- nanoseconds per changed public entry, for encode, decode and today's encode. Records are prepared first; one pass runs over all changed pairs of the file into one reused buffer; the smallest of 20 passes counts, which leaves out interruptions.

### Blast radius

No existing header changes. `bazel query` was not allowed during planning; the new targets have no dependents but tests and the tool.
Existing files touched: `src/unbound/sync/BUILD.bazel`, `scripts/dependency_rules.txt`.
Size: 9 new source files in `sync`, 5 and a BUILD file in `tools/entry_tables`, 2 data files; about 130 coder turns. More files than the usual dozen, but every one is a new leaf.

### Derived data

None. Snapshot version, kernel hash, replays and maps do not change.

## Decisions taken for this plan

The developer chose the range coder and delegated the rest; each is binding for the coder.

1. **Encode from record bytes cut by a fixed table, not from `PlayerState`.** The host's ring and the client's baselines both hold records. Typed pairs would need a second copy of every state, would redo the rounding of nine unit vector components, and would leave the client with another path than the host. The cut is a walk over 126 rows without heap use, which is what C2 asked for.
2. **One walk for encoder, decoder and trainer.** Two hand-written copies would drift, and the trainer must number contexts exactly as the coder does.
3. **Agents only.** They are 53 % of the downlink. After NR-5a a client gets very few rounds; deployables, flags and patches change rarely and cost one or two bytes when they do not. Each would need its own table and training data.
4. **The stream marks its own end.** A length byte would cost about 6 % of an entry.
5. **An agent without a base is coded against zeros** by the same walk. It is rare (a join, a new agent), but a second format would be more code than it saves.
6. **Stored records are plain bytes.** The path exists for exactness, not for size.
7. **Training files in git**, an estimated 0.5 to 0.8 MB each, at most 1.5 MB. Without them nobody could rebuild the table once the recordings' version is gone. They also make the size criterion a test.
8. **A trainer in C++, not a script.** It runs the real walk; a script would have to copy it.

## Acceptance criteria

1. On both training files, `meanEntryBytes` at 150 ms is at most 0.545 of today's coding, for the shipped table and for the one trained on the other file only. (The prototype's 0.518 and 0.516 plus 5 %. If the probe's decision table set another ratio, that one.)
2. The four sizes of the new coding are within 2 % of the probe's in "Expected sizes".
3. `report` on the development machine: encode and decode each at most 1200 ns per changed public entry, or step 5's rule for a miss was followed and the numbers are in the commit message. 1200 ns is 5000 cycles at the 4.2 GHz of the time-stamp counter the report used.
4. The commit that adds the trained table quotes the whole `report` output.
5. `sizeof(AgentModel)` is at most `k_agent_model_max_bytes`.
6. `trainAgentModel` of the two committed files equals `shippedAgentModel()`.
7. No `float`, `double`, `std::sqrt` or unordered container in `range_coder.hpp`, `agent_fields.*`, `agent_model.*`, `agent_walk.hpp`, `agent_entry.*`; no heap allocation in them except growth of `out` and the returned record.
8. No file outside `src/unbound/sync`, `tools/entry_tables` and `scripts/dependency_rules.txt` is in the diff.

## Test contract

Do not test: exact encoded sizes other than those named here, table values, context numbers, timings, the text of errors.

**1. Range coder** (`range_coder_test`)
- Round trip of long pseudo-random sequences that mix `bit` with p0 of 1, 2048 and 4095 (both values) and `raw` with 0, 1, 12, 13, 63 and 64 bits.
- The same string followed by zeros, by 0xFF bytes and by nothing decodes to the same values, and `finish()` returns its length.
- A sequence that forces carries: many `bit(1, true)`, and `raw` of all ones.
- An empty input: decisions return something, `finish()` throws. Every proper prefix of a string either throws or `finish()` returns at most the prefix length.

**2. Fields** (`agent_fields_test`)
- **The check for a missing field.** For worlds with every optional part present and absent, 0, 1 and 2 pivots, for every combination of `k_per_viewer`, `k_loadouts`, `k_expiry_ticks`, public and owner form: `readAgentFields` has a value, and the widths of the present rows equal those of `agentRecordLayout`. The failure message says: a field was added to the agent record; give it a row in `k_agent_fields`, a place in `walkAgent`, and rebuild the table.
- `appendAgentRecord` gives the record back.
- nullopt for: one byte short, one byte long, empty, a flag byte of 2, `held` with bit 11, a pivot count above the maximum.
- Row i holds enumerator i; names are unique.

**3. Entries** (`agent_entry_test`)
- **Each field alone.** For every row present in the form: base and target equal but for that field, set to the base plus 1, minus 1 and to the smallest and largest value of its width (flags: the other value; `held`: any 11 bits; `pivot_count`: 0 to the maximum). Round trip. This also finds a field the walk forgets.
- Round trip over worlds stepped by the sim, with base ages 0, 1, 5 and 200 ticks, target before base, and a tick difference that is no whole tick; public and owner form, and one on the other; the delay stream's sections.
- No base; a base that does not cut; heads missing: base only, target only, both.
- Countdowns: started, running, ended between base and target, restarted; with a rest of 0, 1'666'667 ns and another; on the current slot and another one, and across a slot switch; just under and over 163 s; negative or odd wire values in a hand-made record.
- Unit vectors: flat ground (z = 0 stays the same), z changing sign, x² + y² above 10^8.
- Target equal to base: exactly one byte. Arbitrary bytes as target, with length 0, 1 and 65536: round trip, at most 6 bytes more.
- Two bodies back to back read in turn; `pos` ends at the end.
- `max_bytes` one below the record's length throws, at the length it does not.

**4. Decoder fuzz** (`agent_entry_fuzz_test`), fixed seeds, at least 200,000 cases, a few seconds
- Random bytes of length 0 to 200; valid bodies with 1 to 8 flipped bits, cut short, or decoded against another base or other heads.
- Every case returns or throws `std::runtime_error`. After a return `pos` is within the input and the record is at most `max_bytes` long.
- `walkAgent` alone, with a decoding coder over `RangeDecoder` and the shipped table, on random bytes: it throws `std::runtime_error`, or its result keeps the relation in its Doxygen (record written and cut again gives the same fields). `readAgentBody` does not tell which path a body took, so this is not tested there.
- Bases and heads with extreme values: smallest and largest 64-bit fields, ticks at both ends.
- Put the input into a buffer of exactly its size, so that a run under a sanitizer finds a read outside.

**5. Table** (`agent_entry_identity_test`, `entry_tables_test`)
- Identity: an FNV-1a hash over the table and the bodies of a fixed set of field pairs made by an integer generator in the test. The rule for changing the constant stands above it (Design, "Tie to the version"). No restriction to an operating system.
- Criteria 1 (against `appendRecordEntry`), 5 and 6.
- Training files: `writeCorpus` then `readCorpus` gives the frames back; a file without one table name reads 0 there; a file with an unknown name reads the rest; a cut file throws.

**Smoke scenario** (in `entry_tables_test`, because a `sync` test must not depend on a tool): every agent of one training file, frame by frame, base 150 ms old, all bodies of a frame in one buffer, decoded in order: every record equal.

## Playtest steps

None. Nothing uses the coder yet.

## Sequencing

Needs NR-1 merged (for `appendRecordEntry` in the report) and the probe's result. Touches no file of another piece, so it may run at any time after that; one build at a time still holds.

1. `range_coder.hpp`.
2. `agent_fields.{hpp,cpp}`. `static_assert` that `k_inventory_slot_count` is 6 and `k_rope_max_pivots` is 2, since the table spells the rows out.
3. `agent_model.*`, `agent_walk.hpp`, `agent_entry.*`, with a placeholder `.inc` that holds 2048 for every node. Every round trip already works with it. Criteria 1, 2 and 6 and the pinned identity hash wait for step 5.
4. `tools/entry_tables`: training files copied from the probe directory, trainer, `main.cpp` with `extract`, `train`, `report`; the dependency rules.
5. Run `train`, commit the table, run `report`, and compare:
   - Sanity: today's coding is within 2 % of the probe's "current" size on both files. Otherwise the files or the form are wrong; stop.
   - Sizes more than 2 % from the probe's: the walk differs from this plan. Compare the bytes per field with the probe's field lines and fix the walk.
   - Size criterion met, speed above 1200 ns: profile; the usual cause is work outside the coder (cutting twice, copying). Between 1200 and 2400 ns after that: hand over with the numbers, the orchestrator files an issue, and the second plan goes on. Above 2400 ns: `BLOCKED`.
   - Delay stream form above today's size: hand the number over; `PLAN-net-entry-wire.md` says what follows.

For the orchestrator at the merge: `docs/MAP.md`, sync (`range_coder`, `agent_fields`, `agent_model`, `agent_walk`, `agent_entry`) and `tools/entry_tables`.

## Follow-ups

- `jet_dir` follows from held keys, view yaw and velocity, about 1 to 1.5 B per entry. It needs the sim's rounding in integers.
- `ski_heading` from velocity needs a better rule first (report, B2).
- Training data from more maps and full matches, once there are recordings of a 32-player match.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (495 x 16 + 103 = 8023 nodes, 16,046 bytes).
- [x] Every "Current state" claim is cited from code read for this plan; what NR-1 changes is cited from its plan.
- [x] Probe: the size premise is measured (`net-entry-coder-1`). The speed is measured in step 5.
- [x] Playtest steps: none.
- [x] No "with tests" in coder steps; no issue IDs or scene shots.
- [x] No new edge between game modules; no include cycle.
- [ ] Blast radius: no existing header changes; transitive counts were not taken (no Bazel during planning).
- [x] Simulation invariants hold: the simulation is not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
