# Faction stand-in voice packs

A voice pack is a directory of `<stem>.wav`, one clip per voice line, where the stem is the `VoiceLineId` enumerator name without `k_` (`k_dont_know` is `dont_know.wav`).
The shipped stand-in packs are `standin_deep/`, `standin_core/`, `standin_merc/` and their female counterparts `standin_deep_female/`, `standin_core_female/`, `standin_merc_female/`, 48 clips each.
The sound keys `voice_pack_deep`, `voice_pack_core` and `voice_pack_merc` choose each faction's male pack, and `voice_pack_deep_female`, `voice_pack_core_female` and `voice_pack_merc_female` its female pack; the six stand-ins are their defaults and each fills the lines its chosen pack lacks. The speaker's gender selects the male or the female bank.

## Voices

| Faction | Pack | Kokoro voice | lang |
|---|---|---|---|
| DEEP | `standin_deep/` | `am_onyx` (American) | `en-us` |
| CORE | `standin_core/` | `bm_george` (British) | `en-gb` |
| MERC | `standin_merc/` | `am_santa` (American) | `en-us` |
| DEEP | `standin_deep_female/` | `af_heart` (American) | `en-us` |
| CORE | `standin_core_female/` | `bf_emma` (British) | `en-gb` |
| MERC | `standin_merc_female/` | `af_alloy` (American) | `en-us` |

MERC's voice is a placeholder: Kokoro has no Australian voice, and espeak-ng has no `en-AU` variant.

## How the clips are made

The clips are synthesized with Kokoro-82M, whose weights are licensed Apache-2.0 (hexgrad/Kokoro-82M), through kokoro-onnx 0.4.7, once per faction and gender:

```sh
python3 tools/voice/generate_standin.py --model kokoro-v1.0.onnx --voices voices-v1.0.bin --out sounds/voice/standin_<faction> --faction <faction>
python3 tools/voice/generate_standin.py --model kokoro-v1.0.onnx --voices voices-v1.0.bin --out sounds/voice/standin_<faction>_female --faction <faction> --gender female
```

- Model files from the kokoro-onnx release `model-files-v1.0`:
  - `kokoro-v1.0.onnx`, sha256 `7d5df8ecf7d4b1878015a32686053fd0eebe2bc377234608764cc0ef3636a6c5`
  - `voices-v1.0.bin`, sha256 `bca610b8308e8d99f32e6fe4197e7ec01679264efed0cac9140fe9c29f1fbf7d`
- Speed 1.0 for all factions.
- Each clip is trimmed to the span above 0.01 plus 30 ms on each side, faded in and out linearly over 5 ms, and peak-normalized to 0.708 (-3 dBFS); the files are PCM16 mono at Kokoro's rate (24000 Hz), starting and ending on a 0 sample.

## Spoken text

A line without arguments speaks its chat text, spelled for the speech model where that helps ("Woo-hoo!", "flag grab").
A line with arguments (directions or seconds) has one clip that speaks its base phrase only.
The female packs speak the same texts as the male ones.
The exact texts are the `LINES` table in `tools/voice/generate_standin.py`.
