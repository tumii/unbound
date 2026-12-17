# PLAN-female-voice-packs: three female stand-in voice packs

Status: ready
Pair: low (one Python option, three generated packs, one glob, one README table; no C++)
Backlog source: none; the developer's request of 26-12-17 ("Also add female voices"), quoted in `docs/plans/PLAN-RUNWAY-female.md` (piece FB-2a)
Concept sources: `guidance/unbound - gameplay.csv` row "voicecommands (vgs)": "especially in order to make public play more enjoyable, use the tribes-typical voice-command system". Voice choice: the runway's "Decisions that bind" (developer, 26-12-17).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Base: branch `feature/female` (head `608112982`). Independent of the C++ pieces; `PLAN-female-voice-banks` (FB-2b) plays these packs.

## Goal

Ship a female stand-in voice pack per faction, made exactly like the male ones, so female players can be voiced (FB-2b wires them in).
The voices are the developer's choice: DEEP `af_heart` (American), CORE `bf_emma` (British), MERC `af_alloy` (American).

## Scope

- In: `tools/voice/generate_standin.py --gender {male,female}` (default male) with the female voice table; the packs `sounds/voice/standin_deep_female/`, `standin_core_female/`, `standin_merc_female/` (48 clips each, generated with the local Kokoro); `//sounds:voice_samples` ships them; `sounds/voice/README.md`.
- Out: any C++ (banks, keys, feed: FB-2b, FB-2c); new or gendered line texts (the female packs speak the same `LINES`); re-generating the male packs.

## Current state

- `tools/voice/generate_standin.py`: `FACTIONS = {"deep": ("am_onyx", "en-us"), "core": ("bm_george", "en-gb"), "merc": ("am_santa", "en-us")}`; `LINES` holds 48 `(stem, text)` entries; `main(argv)` takes `--model`, `--voices`, `--out`, `--faction` (required, `choices=sorted(FACTIONS)`), imports `kokoro_onnx` only after parsing (so argparse errors exit 2 without it), calls `kokoro.create(text, voice=voice, speed=1.0, lang=lang)` per line, shapes and writes `<out>/<stem>.wav`.
- `tools/voice/generate_standin_test.py`: tests `shape`, `FACTIONS` (keys exactly deep/core/merc; voice matches `^[ab]m_[a-z]+$`, lang in en-us/en-gb), exit 2 on a missing or unknown `--faction`, and `ShippedPacksTest` (every `LINES` stem of every `FACTIONS` pack is a PCM16 mono WAV starting and ending on a 0 sample, one rate across all), reading `//sounds:voice_samples`.
- `sounds/BUILD.bazel` `:voice_samples` globs `voice/standin_{deep,core,merc}/*.wav`; `dist` packages exactly that filegroup and `dist/layout_test.py` derives its expected list from it (no pinned names).
- `sounds/voice/README.md`: the pack format, the faction/voice table, the generation command, model file hashes, shaping rules.
- A male pack is about 2.4 MB (`du -sh sounds/voice/standin_deep`).
- The local Kokoro install: `/ai/unbound/generated/kokoro/venv/bin/python` (kokoro-onnx 0.4.7, the README's version), `/ai/unbound/generated/kokoro/models/kokoro-v1.0.onnx` and `voices-v1.0.bin` (the README's release files; `af_heart`, `bf_emma`, `af_alloy` are in the voices file). `generated/` is git-ignored and exists only in the main checkout, so the coder uses these absolute paths from its worktree.

## Design

- `generate_standin.py`:
  - `FACTIONS` keeps its meaning (the male table) and its name, so today's tests and callers stay valid.
  - New `FEMALE_FACTIONS = {"deep": ("af_heart", "en-us"), "core": ("bf_emma", "en-gb"), "merc": ("af_alloy", "en-us")}`.
  - New `GENDERS = ("male", "female")` and `voice_for(faction, gender)` returning `FACTIONS[faction]` for "male" and `FEMALE_FACTIONS[faction]` for "female" (KeyError for anything else).
  - New `pack_name(faction, gender)`: `"standin_" + faction` for "male", `"standin_" + faction + "_female"` for "female".
  - `main`: new `--gender` with `choices=GENDERS`, default `"male"`; the voice and lang come from `voice_for`; an unknown `--gender` is an argparse error (exit 2) raised before `kokoro_onnx` is imported. Module docstring and `main`'s docstring name the option and the female table.
- Generation (run once by the coder, from the worktree root):
  ```sh
  K=/ai/unbound/generated/kokoro
  for f in deep core merc; do
    $K/venv/bin/python tools/voice/generate_standin.py --model $K/models/kokoro-v1.0.onnx \
      --voices $K/models/voices-v1.0.bin --out sounds/voice/standin_${f}_female --faction $f --gender female
  done
  ```
  Expected: 48 lines printed per pack, under a few minutes in all on CPU.
- `sounds/BUILD.bazel`: the glob adds `voice/standin_{deep,core,merc}_female/*.wav`; its comment names the six shipped packs.
- `sounds/voice/README.md`: the shipped packs line names all six; the table gains three female rows (pack, Kokoro voice, lang); the command line shows `--gender female` and the `standin_<faction>_female` output; a sentence that the female packs speak the same `LINES` texts. The keys sentence stays as is (the female keys are FB-2c's).
- Size: about 7 MB more in git and in every dist package (3 × about 2.4 MB). Accepted (the male packs set the precedent).

### Public API sketch

```python
# tools/voice/generate_standin.py

FEMALE_FACTIONS = {
    "deep": ("af_heart", "en-us"),
    "core": ("bf_emma", "en-gb"),
    "merc": ("af_alloy", "en-us"),
}
GENDERS = ("male", "female")


def voice_for(faction, gender):
    """(Kokoro voice, Kokoro lang) of `faction`'s stand-in for `gender`: FACTIONS[faction] for
    "male", FEMALE_FACTIONS[faction] for "female". Raises KeyError for a faction outside
    deep/core/merc or a gender outside GENDERS."""


def pack_name(faction, gender):
    """The pack directory name under sounds/voice/: "standin_<faction>" for "male",
    "standin_<faction>_female" for "female". Raises KeyError like voice_for."""


def main(argv):
    """Writes one PCM16 mono WAV at Kokoro's rate per LINES entry to DIR/<stem>.wav.

    Takes --model, --voices, --out DIR, --faction {deep,core,merc} (required) and --gender
    {male,female} (default male); speaks with voice_for(faction, gender); prints one line per
    clip and returns 0. An unknown or missing --faction or an unknown --gender is an argparse
    error (exit 2) raised before kokoro_onnx is imported."""
```

### Blast radius

No C++ header changes. `//sounds:voice_samples` feeds `dist` packaging, `//tools/voice:generate_standin_test` and the app's runfiles (`src/unbound/app/BUILD.bazel` data); adding files rebuilds only those packaging and data steps.
Size: `generate_standin.py`, `sounds/BUILD.bazel`, `sounds/voice/README.md` plus 144 generated WAV files; packages tools/voice and sounds; about 15 coder turns.

### Derived data

The three female packs are generated data: they are regenerated by the command above whenever `LINES`, the shaping or the female voice table changes. Nothing else is invalidated.

## Acceptance criteria

- `generate_standin.py` has `FEMALE_FACTIONS`, `GENDERS`, `voice_for`, `pack_name` and `--gender` as sketched; `FACTIONS` is unchanged.
- `sounds/voice/standin_{deep,core,merc}_female/` each hold exactly one `<stem>.wav` per `LINES` stem (48), PCM16 mono at the male packs' rate.
- `//sounds:voice_samples` contains the six packs; `dist:layout_test` and `//tools/voice:generate_standin_test` pass.
- `sounds/voice/README.md` lists the six packs and the female voices and shows the `--gender female` command.
- The commit message names the Kokoro voices and the venv's kokoro-onnx version used.
- `tools/run_tests.sh` and the four gate scripts pass.

## Test contract

- `voice_for`: each faction with "male" equals `FACTIONS[faction]`; each with "female" equals `FEMALE_FACTIONS[faction]`; an unknown faction ("pirate") and an unknown gender ("Female", "") raise KeyError.
- `FEMALE_FACTIONS`: keys exactly deep/core/merc; each voice matches `^[ab]f_[a-z]+$`, each lang in en-us/en-gb; each faction's female lang equals its male lang.
- `pack_name`: "male" gives `standin_<faction>`, "female" gives `standin_<faction>_female`; unknown gender raises KeyError.
- `main` without kokoro_onnx: an unknown `--gender` ("other") exits 2 and stderr does not mention kokoro_onnx; omitting `--gender` with a missing `--faction` still exits 2.
- Shipped packs: for every faction and every gender in `GENDERS`, the `pack_name` directory under `sounds/voice/` holds a WAV per `LINES` stem, PCM16 mono, starting and ending on a 0 sample, peak at most PEAK (within one PCM step), one sample rate across all six packs.
- Do not test: the audio content, clip lengths, the voice names beyond their documented forms.

## Playtest steps

None here: the packs are heard in game once FB-2b plays them (its step covers them).

## Sequencing

1. `generate_standin.py`: `FEMALE_FACTIONS`, `GENDERS`, `voice_for`, `pack_name`, `--gender`, docstrings. `bazel test //tools/voice:generate_standin_test`.
2. Run the generation command above; check each of the three directories has 48 WAV files.
3. `sounds/BUILD.bazel` glob and comment; `sounds/voice/README.md`. `tools/run_tests.sh` and the four gate scripts.

May run in parallel with any plan that does not touch `tools/voice/` or `sounds/`; independent of FB-2b's C++ (FB-2b needs it merged before its own merge, for the shipped packs).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has a docstring stating its behaviour per input class.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code and files read for this plan.
- [x] No geometric premise; derived data is listed.
- [x] Playtest steps: none here (FB-2b).
- [x] No playtest or issue IDs used; no "with tests" in coder steps.
- [x] No new C++ dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
