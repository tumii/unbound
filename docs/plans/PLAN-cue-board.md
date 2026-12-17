# PLAN-cue-board: render every cue to WAV files for listening

Status: ready
Pair: low
Backlog source: docs/backlog/improve-sound-effects.md (series `docs/plans/PLAN-RUNWAY-musical-sound-effects.md`, piece MS-0; branch `feature/musical-sound-effects`)
Concept sources: none (a developer tool; no `guidance/` row covers sound).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A developer tool that writes every synthesized cue, the chaingun spin loops and short bursts of fire to WAV files, so recipes can be judged by ear without playing a match.
The musical sound pass (the series) picks every new instrument by ear from these files; without them, each listening round needs a match per weapon.

## Scope

- In: a library `//tools/cue_board:board` that builds the files in memory and hands them to a sink one at a time, plus an index of the listening sheets; a binary `//tools/cue_board` that writes them to a directory; dependency rule lines.
- Out: any change to a recipe, a loop or the mixer; spatial placement, Doppler, voice lines (sampled), the mixer's master gain and voice budget; a GUI or a player; MAP/STATUS text (the orchestrator's).

## Current state

- `src/unbound/audio/synth.hpp`: `renderRecipe(SynthRecipe const&, int sample_rate)` gives mono float PCM; `recipeDurationNs`.
- `src/unbound/audio/sound_cues.hpp`: `cueRecipe(SoundEvent const&)` for every `SoundKind` but `k_voice_line` (its \pre); `spinRotorCount(weapon)` (1 for `k_chaingun_s`/`_m`, 2 for `_l`).
- `src/unbound/audio/voice.hpp`: `LoopVoice(LoopKind, int sample_rate, weapon)`, `setPlacement(StereoGain)` (`spatial.hpp`), `setPitchFactor`, `setSpinLevels(std::array<double, 2>)`, `render(std::vector<float>* out, int samples)` (adds interleaved L/R into `out`; \pre `out->size() >= 2 * samples`), `release()`, `finished()`. `k_spin` has no envelope of its own: its gain is its rotor levels, followed with a 10 ms one-pole.
- `src/unbound/app/capture_audio.hpp` (`//src/unbound/app:capture_audio`, deps only `//src/unbound/audio:*`): `writeWavFile(std::string const& path, std::span<float const> interleaved, int sample_rate)`, 16-bit PCM stereo, values clamped.
- Weapons: `unbound/common/weapon/weapon_type.hpp` (`k_none` = 0 … `k_flag_throw`, then `k_count`), `weapon::name(w)` (slugs such as `chaingun_s`, `grenade_impact_explosive`; `weapons.hpp:790`), `weapon::describe(w).cooldown` (`NanosecondI64`), `weapon::isMeleeWeapon`, `weapon::isArmThrowable`. Explosion rows: `weapon::k_explosion_extensions` (`unbound/common/weapon/explosion.hpp`; thumper, disc S/M/L, imploder XS/S/M/L, grenade launcher S/M/L, mortar, every grenade and mine). Spin-up: `extension<weapon::Spinup>(w)->time` (`unbound/common/weapon/spinup.hpp`, `unbound/common/extension.hpp`): 0.25 / 0.5 / 0.75 s for S / M / L.
- Tools precedent: `tools/info_stats/BUILD.bazel` (a `cc_binary`), rule lines `tools/<name> -> <module>` in `scripts/dependency_rules.txt` (`tools/scene_viewer -> app` exists).
- `bazel run` starts the binary in its runfiles tree; the caller's directory is in the environment variable `BUILD_WORKING_DIRECTORY`.

## Design

New package `tools/cue_board/`: `board.hpp`, `board.cpp` (`cc_library` `:board`), `main.cpp` (`cc_binary` `:cue_board`), `BUILD.bazel`. Namespace `unbound::cue_board`.
Deps of `:board`: `//src/unbound/audio:sound`, `//src/unbound/audio:sound_types`, `//unbound/common:weapon`, `//unbound/common:extension`, `//unbound/common:units` (only those the code includes; `unused_deps.py` checks). `:cue_board`: `:board`, `//src/unbound/app:capture_audio`.
`scripts/dependency_rules.txt` gains, under a comment `# tools/cue_board: dev tool that renders every cue to WAV files for listening.`: `tools/cue_board -> app`, `tools/cue_board -> audio`.

Every file is stereo at `k_board_sample_rate` (48 000 Hz) with both channels equal, except the spin and burst files, which are the `LoopVoice` output at placement {1, 1} (also equal channels). No master gain, no placement, no Doppler: a cue file is exactly the PCM the mixer caches for that event.

File set (names are the file names, `<w>` is `weapon::name(w)`, `<o>` is `local` or `remote`):
1. `fire_<w>_<o>.wav` for every weapon from `k_sword` to `k_flag_throw` and both origins: `renderRecipe(cueRecipe({kind k_fire, origin, weapon w}))`.
2. `explosion_<w>_<o>.wav` for every weapon with a row in `weapon::k_explosion_extensions`, both origins.
3. `bounce_<w>_<o>.wav` for `k_grenade_impact_explosive`, `k_mine_explosive`, `k_ball_launcher`, `k_flag_throw` and `k_disc_launcher_s` (one per bounce body: grenade, mine, ball, flag, other), intensity 1, both origins.
4. `cue_<kind>.wav` for `k_melee_swing` (local), `k_mine_armed`, `k_mine_alert`, `k_hit_local`, `k_hit_confirmed`, `k_hit_midair`, `k_flag_grab`, `k_flag_drop`, `k_flag_capture`, `k_death`, `k_kill`, `k_buckler_block`, `k_hit_blocked` (weapon `k_none`, intensity 1), and `cue_hurt_<i>.wav`, `cue_crash_<i>.wav` for intensity 0, 0.5, 1 with `<i>` `0`, `50`, `100`. `<kind>` is the enumerator without `k_` (`hit_local`). A `SoundKind` added later joins this list in the plan that adds it.
5. `spin_<w>.wav` for each chaingun: `spinPass(w, false)`. `burst_<w>.wav` for each chaingun: `spinPass(w, true)`.
6. `burst_<w>.wav` for every other gun: `k_pistol`, `k_revolver`, `k_shotgun`, `k_thumper`, `k_impaler_xs`, `k_imploder_xs`, the disc, shuriken, impaler, imploder and grenade-launcher families, `k_mortar`, `k_boom_blaster`, `k_railgun`: four local fire cues, the k-th (k = 0..3) starting at sample `k * max(cooldown, 100 ms)` in samples (rounded down), summed; length the last start plus the cue length.
7. Listening sheets `sheet_fire_<o>.wav` (the files of 1 in enum order), `sheet_explosion_<o>.wav` (2, enum order), `sheet_cues.wav` (3 local then 4, in the order listed): each entry's samples, then `k_sheet_gap_ms` (400 ms) of silence, entry after entry; the sheet ends after the last gap.
8. `INDEX.txt`: one line per sheet entry, `<sheet file name>\t<start in seconds, three decimals>\t<entry file name>`, sheets in the order of 7.

`spinPass(w, with_fire)` (the hold-fire experience): a `LoopVoice(k_spin, 48000, w)`, placement {1, 1}, pitch 1, rendered in 10 ms pieces (480 frames). Before each piece both rotor targets are set to the level at the piece's start time t: 0 for t < 0.5 s; then rising linearly to 1 over the weapon's spin-up time T; 1 for 2 s; falling linearly to 0 over T; 0 for a 0.5 s tail. Length 3 s + 2T, rounded up to whole pieces. With fire: local fire cues of w added, the first at 0.5 s + T, then every `cooldown` while the level is 1 (start time < 2.5 s + T).

`main.cpp`: `cue_board --out DIR`. A relative DIR resolves against `BUILD_WORKING_DIRECTORY` when that variable is set, else the current directory. Creates DIR (with parents), writes every file through `writeWavFile` and `INDEX.txt`, prints `cue_board: <n> files in <absolute dir>` and exits 0. Missing or extra arguments: usage line on stderr, exit 2. A file that cannot be written: its path on stderr, exit 1.

### Public API sketch

```cpp
// tools/cue_board/board.hpp
namespace unbound::cue_board {

/// \brief The sample rate of every board file (Hz).
inline constexpr int k_board_sample_rate = 48'000;
/// \brief The silence after each entry of a listening sheet (ms).
inline constexpr int k_sheet_gap_ms = 400;

/// \brief One board file: its file name (with ".wav") and its interleaved stereo samples.
struct BoardFile {
    std::string name;
    std::vector<float> interleaved;
};

/// \brief Where an entry starts in a listening sheet.
struct SheetEntry {
    std::string sheet;  ///< the sheet's file name
    std::int64_t start_sample = 0;  ///< frame index of the entry's first sample in the sheet
    std::string entry;  ///< the entry's own file name
};

/// \brief Renders the whole board (file sets 1 to 7 of the plan's Design: fire, explosion,
///   bounce, cue, spin and burst files, then the sheets) and calls `sink` once per file, in that
///   order; appends one SheetEntry per sheet entry to `index`.
/// \detail Every file name is unique and ends in ".wav". Every file holds an even, non-zero
///   number of values, left equal to right per frame. A fire, explosion, bounce or cue file is
///   renderRecipe(cueRecipe(event), k_board_sample_rate) of its event with every sample written
///   to both channels, nothing else. A sheet is its entries' samples in order, each followed by
///   k_sheet_gap_ms of zeros (k_sheet_gap_ms * k_board_sample_rate / 1000 frames); an entry's
///   start_sample is the sum of the frame counts and gaps before it. Deterministic: two calls
///   give equal files.
/// \pre index is non-null.
void buildCueBoard(std::function<void(BoardFile const&)> const& sink,
                   std::vector<SheetEntry>* index);

/// \brief The spin loop of chaingun `weapon` through one hold of the trigger, and with
///   `with_fire` its local fire cues on top (the plan's spinPass rule).
/// \detail Interleaved stereo at k_board_sample_rate, left equal to right; length 3 s + 2 x the
///   weapon's spin-up time, rounded up to whole 10 ms pieces. The first 0.5 s is silent (all
///   zeros) without fire. While the level is 1 the file is not silent. With fire, the first fire
///   cue starts at 0.5 s + spin-up and the next ones every describe(weapon).cooldown while the
///   level is 1.
/// \pre spinRotorCount(weapon) > 0.
[[nodiscard]] std::vector<float> spinPass(weapon::WeaponType weapon, bool with_fire);

/// \brief INDEX.txt: one line per entry, "<sheet>\t<seconds>\t<entry>\n" with seconds =
///   start_sample / k_board_sample_rate printed with exactly three decimals; empty for no entries.
[[nodiscard]] std::string indexText(std::vector<SheetEntry> const& index);

}  // namespace unbound::cue_board
```

### Blast radius

New package; no existing header changes. `scripts/dependency_rules.txt` gains two lines. Expected size: 4 new files plus the rule file, one module (tools), about 30 coder turns.

### Derived data

None (no recipe, table, wire or kernel change).

## Acceptance criteria

- `bazel run //tools/cue_board -- --out /tmp/cues` exits 0 and writes `INDEX.txt` and, among others, `fire_chaingun_l_local.wav`, `explosion_mortar_remote.wav`, `spin_chaingun_m.wav`, `burst_disc_launcher_s.wav`, `sheet_fire_local.wav`.
- `cue_board` without `--out` exits 2.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
- No file outside `tools/cue_board/` and `scripts/dependency_rules.txt` changes.

## Test contract

`buildCueBoard`:
- Names: unique; each ends in ".wav"; the fire set has exactly 2 x (number of weapons from `k_sword` to `k_flag_throw`) files; the explosion set 2 x the number of `k_explosion_extensions` rows; a `spin_` and a `burst_` file per chaingun.
- Every file: size even and non-zero; left equals right per frame.
- Equality: `fire_disc_launcher_m_remote.wav` equals `renderRecipe(cueRecipe({k_fire, k_remote, k_disc_launcher_m}), 48000)` duplicated to stereo (the same for one explosion and one `cue_` file).
- Sheets: `sheet_fire_local.wav`'s frame count equals the sum of the local fire files' frame counts plus one gap per entry; every `SheetEntry` of it has `start_sample` equal to the running sum; the frames of the gap after an entry are all zero.
- Two calls give equal files (determinism).
`spinPass`:
- Classes: each chaingun with and without fire; precondition violation (a non-chaingun) is undefined, not tested.
- Length relation: the L file is longer than the S file by 2 x (L spin-up − S spin-up), within one 10 ms piece.
- Without fire: first 0.5 s all zero; RMS over the hold window (from 0.5 s + spin-up + 0.1 s for 1 s) above zero; with fire, that window's RMS is above the window's RMS without fire.
`indexText`: one line per entry; three decimals (`start_sample` 24000 prints `0.500`); empty input gives "".
Do not test: recipe contents, loudness, the exact number of cue kinds beyond the counts above, the binary's printed line.
Smoke: run `buildCueBoard` with a sink that counts files and bytes; the count equals the sum of the file sets and no file is empty.

## Playtest steps

None: a developer tool; the series' ear rounds use it.

## Sequencing

1. `tools/cue_board/BUILD.bazel`, `board.hpp`, `board.cpp`, rule lines in `scripts/dependency_rules.txt`; `bazel build //tools/cue_board:board`.
2. `main.cpp` and the `cc_binary`; `bazel run //tools/cue_board -- --out /tmp/cues`.
Disjoint from `PLAN-synth-instruments.md` and `PLAN-flag-alarm.md`; may run beside both. The plan that adds `SoundKind::k_flag_alarm` adds its `cue_flag_alarm.wav` entry to file set 4 when it lands after this one (named in that plan).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan.
- [x] Playtest steps hold only what a human must see: none.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (tools -> app precedent: scene_viewer).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
