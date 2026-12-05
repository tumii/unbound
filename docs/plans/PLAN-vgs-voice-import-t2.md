# PLAN-vgs-voice-import-t2: import the classic voice lines from your own Tribes 2 install

Status: ready
Pair: normal
Backlog source: docs/backlog/add-full-vgs.md, follow-up "investigate sources for the voice lines (should be available from t1/t2/ta, except some of the new role-dependent ones)"
Concept sources: guidance/unbound - gameplay.csv row "voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system""
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Third of three voice-pack plans. Needs `PLAN-vgs-voice-standin` merged (pack layout `sounds/voice/<pack>/<stem>.wav`, `.gitignore` for local packs, recursive dist layout tests). Can run in parallel with `PLAN-vgs-voice-packs`; it is useful in play only once that plan has landed too (`voice_pack = t2_male1`).

## Goal

A tester gets the original Tribes 2 voice lines without anyone redistributing them.
- Tribes 2 is freeware: free to download from TribesNext, still under copyright, with no licence for reuse.
- So the game never ships or commits these files.
- Instead, a pure-Python script, shipped in the dist packages, converts the voice files from the tester's own T2 install into a local pack `sounds/voice/t2_<set>/`. The game then plays it through the `voice_pack` sound option.

37 of the 47 lines have a T2 recording. The other ten role lines fall back to the stand-in pack.

## Scope

- In:
  - `tools/voice/import_t2_voices.py`: it finds T2's `.vl2` archives, lists voice sets, decodes IMA ADPCM in pure Python, and writes PCM16 mono WAVs named by our line stems;
  - `tools/voice/BUILD.bazel` with a `py_library` and a `py_test`;
  - the script packaged as `unbound/tools/import_t2_voices.py` in the portable zip and the Linux tarball;
  - both dist layout tests and both client READMEs.
- Out:
  - T1 and Tribes: Ascend sources (T1's `.vol` archives are a different format; TA is not freeware);
  - the bot, announcer and training voices;
  - a T2 pack per remote player;
  - resampling (the mixer resamples 22050 Hz itself);
  - ffmpeg;
  - the server tarball (it has no sounds).

## Current state

- **T2 data.** From probe **vgs-voice-1** (`generated/probe/vgs-voice-1/`, BASE 6f3815f, S1 and S2 passed).
  - Installer: TribesNext's `https://depot.tribes2.net/legacy/tribes2gsi.exe`, 564,721,416 bytes (Wise installer).
  - All 2393 voice WAVs sit in one `.vl2` (a zip) under `audio/voice/<Set>/<category>.<name>.wav`, and the extension's case varies (`.wav`, `.WAV`).
  - Sets: `Male1`..`Male5`, `Fem1`..`Fem5`, `Derm1`..`Derm3` (144 files each), `Bot1` (141), `Announcer` (46), and `Training/<Mission>` (five path components; not a voice set).
  - Every file is format tag 0x11 (IMA ADPCM), 1 channel, 22050 Hz, 4 bit, `block_align` 512, with a `fact` chunk.
  - Texts come from `scripts/cannedChatItems.cs` `installChatItem(command, text, audioFile, ...)`.
  - The unpacked archives are local at `generated/t2/x/vl2/` (`0080.vl2` holds the voices) for the coder's manual check only.
- **Decoder.** From probe **vgs-voice-2** (`generated/probe/vgs-voice-2/`, BASE 3721214, S1 432 files and S2 passed, no fixes). The bitwise IMA reference expansion (below) matches ffmpeg's `adpcm_ima_wav` with max |diff| 0 on every sample of all 432 files of Male1, Fem1 and Derm1.
  - Sample counts exceed ffmpeg's by 0, 2, 4 or 6 on most files (ffmpeg drops the samples of the last block's incomplete tail, at most 0.27 ms). On the 111 files this importer uses, the difference is 0 to 6.
  - On five `avo.deathcry_*` files (not used), ffmpeg emits samples beyond `fact` and the decoder does not.
  - The developer accepted the decoder with that tail difference.
- After `PLAN-vgs-voice-standin`:
  - `.gitignore` ignores `/sounds/voice/*` except `standin/`;
  - `dist/layout_test.py` and `dist/linux_layout_test.py` derive `unbound/sounds/...` by walking `sounds/`;
  - every line's file is `<stem>.wav` (enumerator without `k_`).
- dist packaging:
  - `dist/BUILD.bazel:76-88` `:data` (`pkg_filegroup` of `:data_configs`, `:data_docs`, `:data_maps`, `:data_sounds`) feeds `:unbound_windows_zip`, `:unbound_linux_tar` (line 173) and `:data_zip`;
  - `dist/linux_layout_test.py:47` lists the fixed entries and line 63 pins the README bytes from `dist/README-linux.txt`;
  - `dist/README.txt` ends with the classic-maps paragraph.
- Python tools pattern: `tools/capture/BUILD.bazel` (`py_library` with `imports = ["."]`; `py_test` with `legacy_create_init = False`, `main = ...`).

## Design

- **Pack name.** `t2_<set lowercased>`, e.g. `t2_male1`. It is valid under `PLAN-vgs-voice-packs`' `voicePackNameValid` for all 13 sets.
- **Line map** `T2_LINES` (our stem → T2 file base name without extension). These are 37 entries, from `cannedChatItems.cs` (probe vgs-voice-1, `allitems.txt`). The three near matches are a developer decision (the T2 clip is used although its words differ).

  | stem | T2 | | stem | T2 |
  |---|---|---|---|---|
  | shazbot | gbl.shazbot | | defend_our_flag | def.flag |
  | quiet | gbl.quiet | | have_flag | flg.flag |
  | wait | gbl.wait | | give_flag | flg.give |
  | move | vqk.move | | retrieve_flag | flg.retrieve |
  | oops | gbl.oops | | flag_secure | flg.secure |
  | thanks | gbl.thanks | | take_flag | flg.take |
  | anytime | gbl.anytime | | too_bad | gbl.aww |
  | dont_know | gbl.dunno | | best_you_can | gbl.obnoxious |
  | woohoo | gbl.woohoo | | greatest | gbl.brag |
  | hi | gbl.hi | | graceful | gbl.sarcasm |
  | yes | gbl.yes | | when_learn | gbl.when |
  | no | gbl.no | | awesome | gbl.awesome |
  | sorry | vqk.sorry | | good_game | gbl.goodgame |
  | help | vqk.help | | nice_move | gbl.nice |
  | bye | gbl.bye | | great_shot | gbl.shooting |
  | will_capture | slf.att.flag ("I'll go for the enemy flag.") | | you_rock | gbl.rock |
  | will_attack | slf.att.attack | | cover_me | def.me |
  | will_defend | slf.def.defend | | incoming_from | wrn.enemy ("Incoming hostiles!") |
  | will_stay_on_flag | slf.def.flag ("I'll defend our flag.") | | | |

  No T2 recording, so these fall back to standin: `grab_route`, `grab_exit`, `clear_enemy_stand`, `attack_via`, `grab_time_query`, `enemy_stand_clear`, `roaming`, `capper_incoming`, `spot_capper`, `our_stand_clear`.
- **Decoder.** It is the probe's function (vgs-voice-2, variant a), which the importer implements as `decode_ima_adpcm_wav`:
  ```python
  # per block of block_align bytes: int16 LE predictor, uint8 step index (<= 88), 1 reserved byte,
  # then nibbles, low nibble first; the predictor itself is the block's first sample
  def expand(nib, pred, idx):
      step = STEP[idx]                      # the 89-entry IMA step table (7 .. 32767)
      diff = step >> 3
      if nib & 1: diff += step >> 2
      if nib & 2: diff += step >> 1
      if nib & 4: diff += step
      pred = pred - diff if nib & 8 else pred + diff
      return max(-32768, min(32767, pred)), max(0, min(88, idx + INDEX[nib & 7]))
  # INDEX = [-1, -1, -1, -1, 2, 4, 6, 8]; the output is cut to the fact chunk's count when present
  ```
  A final block shorter than `block_align` is decoded through its last byte. A tail shorter than the 4-byte header ends decoding.
- **Archive scan.**
  - SOURCE is a `.vl2` file or a directory, searched recursively for `*.vl2` (case-insensitive suffix), in sorted path order.
  - A voice entry is a zip member whose `/`-split path has exactly four parts `audio`, `voice`, `<Set>`, `<base>.wav`, matched case-insensitively on `audio`, `voice` and the `.wav` suffix.
  - Sets and bases are matched case-insensitively. When two archives hold the same set and base, the first in path order wins.
  - A file that is not a valid zip is skipped with a `skip <path>: not a zip` line.
- **Output.**
  - One PCM16 mono WAV per mapped line found, at the source rate (22050), written with the stdlib `wave` module (RIFF, `fmt ` of 16 bytes, `data`; `decodeWav` accepts it). The name is `<out>/<stem>.wav`, an existing file is overwritten, and other files in `<out>` are left alone.
  - Default `<out>`: walk up from the script file's resolved directory (itself first) to the first directory that has a `sounds` subdirectory, then use `<that>/sounds/voice/t2_<set lowercased>`. In the repo that is `<repo>/sounds/voice/t2_male1`; in a dist folder, `unbound/sounds/voice/t2_male1`.
- **CLI.** `import_t2_voices.py SOURCE [--set NAME] [--out DIR] [--list-sets]`
  - `--set` defaults to `Male1`.
  - `--list-sets` prints each set name found, one per line, sorted case-insensitively, and writes nothing.
  - On success it prints `wrote <n> of 37 lines to <out>` and then `set voice_pack = t2_<set lowercased> in the sound settings and restart`.
  - Exit codes:
    - 0: at least one line written, or `--list-sets` with at least one set;
    - 2: SOURCE does not exist; no `.vl2` found; no voice set found; `--set` not among the sets (it prints the available ones); no `--out` and no `sounds` ancestor; zero lines written.
  - A file that fails to decode prints `skip <entry>: <reason>` and does not stop the run.
  - Python stdlib only (`argparse`, `pathlib`, `struct`, `wave`, `zipfile`); runs on Python 3.9+, and on Windows as `py import_t2_voices.py ...`.
- **Packaging.**
  - `tools/voice/BUILD.bazel`: `py_library(name = "import_t2_voices", srcs = ["import_t2_voices.py"], imports = ["."], visibility = ["//visibility:public"])`, `exports_files(["import_t2_voices.py"])`, and `py_test(name = "import_t2_voices_test", ...)` in the `tools/capture` pattern.
  - `dist/BUILD.bazel`: `pkg_files(name = "data_tools", srcs = ["//tools/voice:import_t2_voices.py"], prefix = "unbound/tools", strip_prefix = strip_prefix.files_only())`, added to `:data`.
  - Both layout tests expect the extra entry `unbound/tools/import_t2_voices.py`.
  - The tester adds the test file. `tools/voice/generate_standin.py` (from `PLAN-vgs-voice-standin`) stays outside Bazel.
- **READMEs.** `dist/README.txt` (Windows paths) and `dist/README-linux.txt` (POSIX paths) each get one paragraph after the classic-maps one, worded as below (Windows form; Linux uses `python3 tools/import_t2_voices.py` and `/`):
  ```
  Classic voices (optional). The game ships a generated stand-in voice. If you
  have Tribes 2 installed (free from tribesnext.com), you can use its original
  voice lines locally: with Python 3 installed, run
    py tools\import_t2_voices.py "<your Tribes 2 folder>\GameData\base"
  then set voice_pack = t2_male1 in the sound settings and restart. Other voice
  sets: add --set Fem1 (see --list-sets). The converted files stay on your
  machine; do not share them.
  ```
- No C++ change, no config key, no new dependency edge in `scripts/dependency_rules.txt` (Python and pkg targets only; check `dependency-graph.sh --check`).

### Public API sketch

The tester tests from this module docstring and these signatures alone.

```python
"""Imports the Tribes 2 voice lines from the user's own Tribes 2 install into a local voice pack.

Usage: import_t2_voices.py SOURCE [--set NAME] [--out DIR] [--list-sets]
SOURCE: a .vl2 archive or a directory searched recursively for *.vl2 (T2's GameData/base).
Writes <out>/<stem>.wav (PCM16 mono, the source rate) for each T2_LINES entry the set has;
<out> defaults to <first ancestor of this script's directory with a sounds/ subdirectory>/
sounds/voice/t2_<set lowercased>. Exit 0 when at least one line is written (or --list-sets found
a set), 2 for every usage or input error. Python standard library only. The files it writes are
Tribes 2 assets: keep them local, never commit or redistribute them.
"""

T2_LINES: dict[str, str]
"""Our voice-line stem -> T2 file base name without extension (37 entries, table in the plan)."""


def decode_ima_adpcm_wav(data: bytes) -> tuple[int, list[int]]:
    """Decodes a RIFF/WAVE file of IMA ADPCM (format tag 0x11), mono, 4 bits per sample.

    Returns (sample rate, int16 samples). Block layout: block_align bytes per block; the
    first 4 are an int16 LE predictor (the block's first sample), a uint8 step index and a
    reserved byte; every following byte gives two samples, low nibble first, by the IMA
    expansion (step table of 89 entries, index table [-1, -1, -1, -1, 2, 4, 6, 8] by nibble & 7,
    predictor clamped to int16, index to 0..88). A last block shorter than block_align is
    decoded through its last byte; a remainder under 4 bytes is ignored. With a fact chunk,
    the result is cut to its sample count (never padded).
    Raises ValueError for: no RIFF/WAVE header; no fmt or no data chunk; format tag other than
    0x11; channels other than 1; bits per sample other than 4; block_align < 5; a block's step
    index above 88.
    """


def pcm16_wav(rate: int, samples: list[int]) -> bytes:
    """A RIFF/WAVE file of 16-bit PCM, one channel, `rate` Hz, holding `samples` (int16 range).

    The fmt chunk is 16 bytes, format tag 1; then the data chunk. Empty samples give an empty
    data chunk.
    """


def find_voice_sets(source: pathlib.Path) -> dict[str, dict[str, tuple[pathlib.Path, str]]]:
    """Voice sets under `source` (a .vl2 file or a directory searched recursively for *.vl2).

    Keys are set names as spelled in the archive (first spelling wins); each maps the lowercased
    file base name without extension to (archive path, member name). A member counts when its
    path is exactly audio/voice/<Set>/<base>.wav, case-insensitive on audio, voice and .wav.
    Archives are read in sorted path order; the first holding a set and base wins. A file that
    is not a zip is skipped with one printed line. A missing source gives {}.
    """


def main(argv: list[str]) -> int:
    """The command line above; returns the exit code."""
```

### Blast radius

No C++ header changes.

| Changed target | rdeps |
|---|---|
| `//dist:data` and its packages | the dist tests only |
| `//tools/voice` | new |

Size: `tools/voice/import_t2_voices.py`, `tools/voice/BUILD.bazel`, `dist/BUILD.bazel`, `dist/layout_test.py`, `dist/linux_layout_test.py`, `dist/README.txt`, `dist/README-linux.txt`: 7 files, plus the tester's test. Modules: tools, dist. About 40 coder turns.

### Derived data

- The dist packages gain one file.
- `WINDOWS.md` is untouched (it describes building).
- MAP (`dist` paragraph: what `:data` holds; a `tools/voice` mention) and STATUS (presentation audio bullet) are the orchestrator's.
- No game data changes.

## Acceptance criteria

- `python3 tools/voice/import_t2_voices.py generated/t2/x/vl2 --list-sets` prints the 13 voice sets plus `Announcer` and `Bot1` and exits 0; the coder runs it on the main checkout's `generated/t2/` and the reviewer reruns it.
- `python3 tools/voice/import_t2_voices.py /ai/unbound/generated/t2/x/vl2 --out $TMPDIR/t2m1` prints `wrote 37 of 37 lines to ...` and exits 0. Each written file decodes with the game's rules (tag 1, 1 channel, 16 bit, 22050 Hz). Its sample count is at most the source member's `fact` count.
- `T2_LINES` equals the plan's 37-row table.
- Both dist layout tests expect `unbound/tools/import_t2_voices.py`, and `bazel test //dist:layout_test //dist:linux_layout_test //tools/voice:import_t2_voices_test` pass.
- Both READMEs carry the paragraph; `linux_layout_test`'s README-bytes check still passes because it reads the file.
- No file under `sounds/voice/` other than `standin/` is tracked (`git ls-files sounds/voice | grep -v standin` is empty).
- `tools/run_tests.sh` and the four merge-gate scripts are green.

## Test contract

Every case below runs on synthetic bytes built in the test; no T2 file enters the repo or the test.

- `decode_ima_adpcm_wav`:
  - One block, predictor 1000, index 0, data byte 0x00: samples [1000, 1000, 1000] (step 7, diff 0, index stays 0).
  - Data byte 0x07 (low nibble 7): second sample 1011 (diff 0+1+3+7), and the index becomes 8.
  - Nibble 0xF (8 set): the sign is negative.
  - Clamping: predictor 32767 with a positive nibble stays 32767; -32768 with a negative one stays -32768; the index never leaves 0..88.
  - Two blocks: each restarts from its own header.
  - A last short block decodes through its last byte; a 1-3 byte remainder is ignored.
  - `fact` shorter than the decoded count cuts; `fact` longer does not pad.
  - Rate is returned from fmt.
  - ValueError for: non-RIFF; missing fmt; missing data; tag 1; 2 channels; 8 bits; block_align 4; step index 89.
- `pcm16_wav`: round-trips through the stdlib `wave` module (1 channel, sample width 2, the rate, the samples); empty samples give 0 frames; negative values keep their sign.
- `find_voice_sets`:
  - A zip with `audio/voice/Male1/gbl.Shazbot.WAV`, `AUDIO/Voice/Fem1/x.wav`, `audio/voice/Training/Any/y.wav` (five parts, ignored) and `audio/other/z.wav` gives exactly `Male1` and `Fem1`, with lowercased bases.
  - A directory with two archives holding the same base: the earlier path wins.
  - A non-zip `.vl2`: skipped.
  - Missing source: {}.
- `main`:
  - `--list-sets` lists sets sorted, exit 0.
  - An import with `--out` writes `<stem>.wav` only for mapped bases present, with stems from `T2_LINES`, and the count in the summary.
  - `--set fem1` matches `Fem1`.
  - Unknown set: exit 2.
  - Missing SOURCE: exit 2.
  - A set with no mapped file: exit 2.
  - Default out: copy the script into a temp tree `<t>/a/tools/import_t2_voices.py` with `<t>/a/sounds/` and run it as a subprocess; files land in `<t>/a/sounds/voice/t2_male1/`. Without a `sounds` ancestor: exit 2.
  - An undecodable mapped member: a `skip` line, and the others are still written.
- Smoke: one synthetic `.vl2` with a set holding two mapped bases, through `main([...])`, then each output re-read by `wave`.
- Do not test: the exact help text, the README wording, real T2 data, or the specific T2 base names beyond what a fixture needs (take them from `T2_LINES` itself).

## Playtest steps

- P-VGS-12 Classic T2 voices (needs `PLAN-vgs-voice-packs` merged; `./play` from the repo root; local play on a CTF map):
  1. `python3 tools/voice/import_t2_voices.py generated/t2/x/vl2` (or your own `GameData/base`); it reports `wrote 37 of 37 lines`.
  2. Set `voice_pack = t2_male1` in the sound tab and restart. The console shows `[sound] voice pack 't2_male1': 37 of 47 lines, the rest from 'standin'`.
  3. Play the Vicinity, Flag, Taunt and Compliment lines.
     - Correct: the classic Tribes 2 voice, clean, at about the stand-in's loudness; the role lines without a T2 clip (e.g. "Roaming") are the stand-in voice.
     - Wrong: noise or crackle (a decoder fault), silence, or chipmunk or slow speech (a rate fault).
  4. Repeat with `--set Fem1` and `voice_pack = t2_fem1`.
  5. Windows portable zip: unzip it, run `py tools\import_t2_voices.py "<T2>\GameData\base"` inside the folder, and check that `sounds\voice\t2_male1\` appears and plays the same way.

## Sequencing

1. `tools/voice/import_t2_voices.py` (module docstring, `T2_LINES`, the four functions, `if __name__ == "__main__": sys.exit(main(sys.argv[1:]))`) and `tools/voice/BUILD.bazel` (`py_library`, `exports_files`). Builds alone. Check by hand with the acceptance commands on `generated/t2/x/vl2`.
2. `dist/BUILD.bazel` `:data_tools` in `:data`; both layout tests expect the new entry. Commit together, so the layout tests stay green.
3. Both READMEs.

Runs in parallel with `PLAN-vgs-voice-packs` (disjoint files). It must follow `PLAN-vgs-voice-standin` (layout tests, `.gitignore`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has a docstring stating its classes and errors.
- [x] Every number has a source: 37 lines from the table; 22050 Hz, tag 0x11, `block_align` 512 from vgs-voice-1; decoder agreement from vgs-voice-2.
- [x] Every "Current state" claim is cited from code or a probe.
- [x] Probe results cited with path and BASE; both sanity lines passed in each; the count rule's failure and the developer's acceptance are recorded.
- [x] P-VGS-12 is free; no issue IDs.
- [x] No new C++ dependency edge.
- [x] Blast radius filled in; 7 files, 2 modules.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
