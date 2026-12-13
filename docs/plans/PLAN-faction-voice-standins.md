# PLAN-faction-voice-standins: one generated stand-in voice pack per faction

Status: ready
Pair: low
Backlog source: none (developer request in a planning session: "deep keeps an AE voice, core gets a BE voice, merc an Australian English voice"); second of the series voice-resample-sinc, faction-voice-standins, voice-banks, faction-voice-routing, faction-voice-keys
Concept sources: none (voice casting; `docs/background/{deep,core,merc}.md` name the factions, no accent)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Each faction gets its own stand-in voice, so a line tells by ear which side spoke: DEEP an American voice, CORE a British one, MERC a third distinct voice.
This plan only generates and commits the three packs and the generator that makes them. The game starts playing them with PLAN-voice-banks, PLAN-faction-voice-routing and PLAN-faction-voice-keys.

## Scope

- In: `tools/voice/generate_standin.py` generates one faction's pack from a faction table; a 5 ms fade at both ends of every clip; the three packs `sounds/voice/standin_deep/`, `standin_core/`, `standin_merc/` (47 clips each) committed; `sounds/voice/README.md` describing them; `.gitignore` and `//sounds:voice_samples` carry them; a `py_library` for the generator so its pure parts are testable.
- Out: loading or playing the new packs (later plans); deleting `sounds/voice/standin/` (PLAN-faction-voice-keys); an Australian voice (Kokoro has none: see Design; follow-up); voice blending, speed or text tuning beyond the table.

## Current state

- `tools/voice/generate_standin.py` (119 lines): `LINES` (47 `(stem, text)` pairs), `shape(samples, rate)` (trim to the span above `TRIM_LEVEL` 0.01 plus `PAD_S` 0.03 s, peak-normalise to `PEAK` 0.708), `write_wav`, `main` with `--model`, `--voices`, `--out`, `--voice` (default `am_michael`); calls `kokoro.create(text, voice=..., speed=1.0, lang="en-us")`. No Bazel target, no test.
- `sounds/voice/standin/` holds 47 clips (24000 Hz PCM16 mono, about 2.2 MB) and `README.md` (model files, sha256, voice `am_michael`). It is the only pack in `//sounds:voice_samples` (`sounds/BUILD.bazel`, `glob(["voice/standin/*.wav"])`) and the only pack `.gitignore` lets in (`/sounds/voice/*`, `!/sounds/voice/standin/`).
- The dist layout tests (`dist/layout_test.py`, `dist/linux_layout_test.py`) derive the expected `unbound/sounds/<path>` entries from `//sounds:voice_samples`, so new files in the filegroup need no test change.
- Model files are in the main checkout's `generated/kokoro/models/` (`kokoro-v1.0.onnx`, `voices-v1.0.bin`, the sha256 in the standin README), with kokoro-onnx 0.4.7 in `generated/kokoro/venv/` (git-ignored; a coder's worktree reaches them by the main checkout's absolute path `/ai/unbound/generated/kokoro/`).
- Kokoro's voice file holds American male voices `am_adam, am_echo, am_eric, am_fenrir, am_liam, am_michael, am_onyx, am_puck, am_santa` and British male voices `bm_daniel, bm_fable, bm_george, bm_lewis`; no Australian voice. kokoro-onnx's tokenizer takes `lang` `"en-us"` or `"en-gb"` (`kokoro_onnx/tokenizer.py:67`); espeak-ng's data has no `en-AU` variant (`espeakng_loader/espeak-ng-data/lang/gmw/`).
- Today's clip edges (measured by the planner over the 47 standin clips): the first millisecond peaks at 0.0028 at most, the last at 0.0097 (about -40 dB), a cut, not a fade.

## Design

- Casting (developer's decision): DEEP `am_onyx`, lang `en-us`; CORE `bm_george`, lang `en-gb`; MERC `am_santa`, lang `en-us`, a placeholder until an Australian voice is found. Speed 1.0 for all.
- Generator:
  - `FACTIONS = {"deep": ("am_onyx", "en-us"), "core": ("bm_george", "en-gb"), "merc": ("am_santa", "en-us")}`.
  - `--faction {deep,core,merc}` (required) replaces `--voice`; `--out DIR` is the pack directory as before. `main` passes the table's voice and lang to `kokoro.create(text, voice=voice, speed=1.0, lang=lang)`.
  - `shape` gains the fade: after trimming, the first and the last `FADE_S = 0.005` s (engineering choice: removes the cut, far shorter than any consonant) are multiplied by a linear ramp from 0 to 1 and from 1 to 0, before the peak gain and int16 rounding, so sample 0 and the last sample are 0. A clip shorter than two fades is ramped over half its length from each end.
  - The `kokoro_onnx` import stays inside `main`, so the module imports without Kokoro installed.
- Bazel: `tools/voice/BUILD.bazel` gains `py_library(name = "generate_standin", srcs = ["generate_standin.py"], imports = ["."])`, the same shape as `:import_t2_voices`.
- Packs: run three times from the repo root with the main checkout's venv:
  `/ai/unbound/generated/kokoro/venv/bin/python tools/voice/generate_standin.py --model /ai/unbound/generated/kokoro/models/kokoro-v1.0.onnx --voices /ai/unbound/generated/kokoro/models/voices-v1.0.bin --out sounds/voice/standin_<faction> --faction <faction>` for `deep`, `core`, `merc`. Each writes 47 WAVs at 24000 Hz. About 30 s per pack on the CPU. Each pack is about 2 MB.
- `sounds/voice/README.md` (new): how the stand-in packs are made (the model notes, sha256 and trim/fade/normalise rules from `standin/README.md`), the faction table, the MERC placeholder note, and that a pack is a directory of `<stem>.wav`. It does not mention `standin/`, whose own README stays with that pack until PLAN-faction-voice-keys deletes both.
- `.gitignore`: add `!/sounds/voice/standin_deep/`, `!/sounds/voice/standin_core/`, `!/sounds/voice/standin_merc/`, `!/sounds/voice/README.md` after the existing `standin` line.
- `sounds/BUILD.bazel`: the glob becomes `["voice/standin/*.wav", "voice/standin_deep/*.wav", "voice/standin_core/*.wav", "voice/standin_merc/*.wav"]`; its comment names the faction packs.
- Module: tools and data only; no C++ changes, no new C++ edge.

### Public API sketch

```python
FACTIONS: dict[str, tuple[str, str]]
"""Faction name to (Kokoro voice, Kokoro lang): deep am_onyx en-us, core bm_george en-gb,
merc am_santa en-us (a placeholder for an Australian voice)."""

FADE_S = 0.005  # seconds of linear fade at each end of a clip

def shape(samples: list[float], rate: int) -> list[int]:
    """Trims to the loud span (plus PAD_S), fades both ends and peak-normalizes to PEAK.

    The loud span runs from the first to the last sample whose magnitude exceeds TRIM_LEVEL,
    widened by PAD_S * rate samples on each side and clamped to the input. The first and the last
    round(FADE_S * rate) samples of that span are scaled by a linear ramp that is 0 at the clip's
    outer sample and reaches 1 at the fade's inner end; a span shorter than two fades ramps over
    half its length from each end. The result is scaled so its largest magnitude is
    PEAK * 32767 (rounded) and returned as int16 values (clamped to [-32768, 32767]). The first
    and last values are 0. All-quiet input (no sample above TRIM_LEVEL) returns len(samples)
    zeros. Empty input returns []. Pure.
    """

def main(argv: list[str]) -> int:
    """--model, --voices, --out DIR, --faction {deep,core,merc} (required). Writes one PCM16 mono
    WAV at Kokoro's rate per LINES entry to DIR/<stem>.wav and prints one line per clip; returns 0.
    An unknown or missing --faction is an argparse error (exit 2) before Kokoro is imported."""
```

### Blast radius

- No C++ header changes. `//sounds:voice_samples` is a data dep of `app:main`, `app:voice_samples_test`, the `audio:sample_bank_test` and the `dist` packages; adding files reruns those tests and the package layout tests, nothing recompiles.
- Size: 4 text files (`generate_standin.py`, `tools/voice/BUILD.bazel`, `sounds/BUILD.bazel`, `.gitignore`), 1 new README, 141 generated WAVs. No C++ module. About 25 coder turns.

### Derived data

- The dist packages grow by the three packs (about 6 MB); their layout tests follow the filegroup.
- Nothing else: no map, hold table, kernel hash, snapshot or wire version.

## Acceptance criteria

- `tools/voice/generate_standin.py` has `FACTIONS` and `FADE_S` as in the API sketch, `--faction` replaces `--voice`, and `shape` fades both ends.
- `sounds/voice/standin_deep/`, `standin_core/`, `standin_merc/` each hold exactly one `<stem>.wav` per `LINES` stem (47), PCM16 mono at 24000 Hz, each starting and ending on a 0 sample.
- `sounds/voice/README.md` names the three voices and langs and the generation command, and says MERC's voice is a placeholder.
- `git status` after a build shows the three packs and the README tracked (not ignored); `bazel build //dist:...` packages them (the layout tests are green).
- `sounds/voice/standin/` is unchanged.
- `tools/run_tests.sh` is green.

## Test contract

`generate_standin` (tester, new `py_test` `generate_standin_test` in `tools/voice/`, deps `:generate_standin`, Linux-only like `import_t2_voices_test`):
- `shape`:
  - Silent input: all-zero output of the input's length. Empty input: `[]`.
  - Loud span in the middle with quiet padding beyond `PAD_S`: output length = span + 2 x `PAD_S` x rate (clamped at the input ends).
  - First and last output values are 0; the value `round(FADE_S * rate)` samples in from an end (on a constant-level input) equals the clip's level after the gain, within 1 LSB.
  - Peak: the largest magnitude equals `round(PEAK * 32767)` within 1 LSB.
  - A span shorter than two fades: still starts and ends on 0, peak still normalised.
- `FACTIONS`: exactly the keys `deep`, `core`, `merc`; each voice is a Kokoro voice name of the form `<a|b>m_<name>` and each lang is `"en-us"` or `"en-gb"`. Do not pin which voice a faction has.
- `main`: a missing or unknown `--faction` exits with code 2 without importing `kokoro_onnx` (run with `kokoro_onnx` absent).
- Shipped packs (data test, data dep `//sounds:voice_samples`): each of the three directories holds a decodable PCM16 mono WAV for every `LINES` stem, all at one rate, each beginning and ending on a 0 sample.
- Do not test: Kokoro's output, durations, `TRIM_LEVEL`, `PAD_S`, `FADE_S`, `PEAK` values themselves.

Smoke: none (nothing in the game reads the new packs yet).

## Playtest steps

None in this plan: the packs are not played until PLAN-faction-voice-keys, whose playtest step covers them.

## Sequencing

1. Generator: `FACTIONS`, `FADE_S`, the fade in `shape`, `--faction`; `py_library :generate_standin` in `tools/voice/BUILD.bazel`. The tree builds.
2. Generate the three packs with the commands of Design; write `sounds/voice/README.md`; extend `.gitignore` and the `//sounds:voice_samples` glob. The tree builds and the dist layout tests pass.

Parallel: disjoint from PLAN-voice-resample-sinc, PLAN-voice-banks and PLAN-faction-voice-routing. PLAN-faction-voice-keys needs this plan merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has a docstring stating behaviour per input class.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (kokoro-onnx `create(..., lang)` and `tokenizer.phonemize` en-us/en-gb; voice names from `voices-v1.0.bin`).
- [x] No geometric, manoeuvre or search premise; derived data listed.
- [x] Playtest steps: none here, deferred to the plan that makes the packs audible.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no shared header touched; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
