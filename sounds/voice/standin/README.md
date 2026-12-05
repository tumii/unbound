# Stand-in voice pack

One clip per voice line, `<stem>.wav`, where the stem is the `VoiceLineId` enumerator name without `k_` (`k_dont_know` is `dont_know.wav`).
The game ships this pack and loads it from `sounds/voice/standin/`.

## How the clips are made

The clips are synthesized with Kokoro-82M, whose weights are licensed Apache-2.0 (hexgrad/Kokoro-82M), through kokoro-onnx 0.4.7:

```sh
python3 tools/voice/generate_standin.py --model kokoro-v1.0.onnx --voices voices-v1.0.bin --out sounds/voice/standin --voice am_michael
```

- Model files from the kokoro-onnx release `model-files-v1.0`:
  - `kokoro-v1.0.onnx`, sha256 `7d5df8ecf7d4b1878015a32686053fd0eebe2bc377234608764cc0ef3636a6c5`
  - `voices-v1.0.bin`, sha256 `bca610b8308e8d99f32e6fe4197e7ec01679264efed0cac9140fe9c29f1fbf7d`
- Voice `am_michael`, `lang="en-us"`, speed 1.0.
- Each clip is trimmed to the span above 0.01 plus 30 ms on each side and peak-normalized to 0.708 (-3 dBFS); the files are PCM16 mono at Kokoro's rate.

## Spoken text

A line without arguments speaks its chat text, spelled for the speech model where that helps ("Woo-hoo!", "flag grab").
A line with arguments (directions or seconds) has one clip that speaks its base phrase only: `grab_route` and `grab_exit` say "Grabbing!", `attack_via` "Attacking!", `roaming` "Roaming!", `capper_incoming` "Enemy capper incoming!", `incoming_from` "Incoming!".
The exact texts are the `LINES` table in `tools/voice/generate_standin.py`.
