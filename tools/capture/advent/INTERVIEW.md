# Interview videos

`tools/capture/advent/interview.py` builds an advent interview video: the logo, a white question card while the interviewer's voice reads the question, the developer's recorded answer over a black screen with the question small at the top and bullet points that pop up, pulse and stay, then the ad card.

```sh
python3 tools/capture/advent/interview.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]
```

- `NN/interview.json` next to the script is the interview file.
- `--sections` (default `<main>/generated/advent/NN`) holds the inputs `question.wav` and `answer.wav`.
- `--work` (default `<checkout>/generated/advent/NN/interview`) receives `logo_from.png`, `logo.png`, `card.png`, `question.mp4`, `answer.mp4`, `ad.png` and `assembly.json`.
- `--out` defaults to `<main>/generated/advent/final/NN.mp4`.
- `--dry-run` prints the `tools/clip_edit` list and writes nothing.
- Exit codes: 0 done; 1 a tool failed; 2 a bad command line, series file, interview file or layout; 3 an input missing or not a readable WAV.

Only `timing` and `ad` of `series.json` are read; an interview video need not be listed there.

## The interview file

```json
{
  "logo_from": "merc.effect",
  "card": ["what is the origin story", "of Unbound?"],
  "top": ["what is the origin story of Unbound?"],
  "pulse_ms": 3000,
  "points": [
    {"text": "t:a ♥", "at_ms": 10380, "until_ms": 30120,
     "strike": {"from": 4, "to": 5, "at_ms": 12760}},
    {"text": "one prompt", "at_ms": 30120, "until_ms": 40000,
     "then": {"text": "software engineering", "at_ms": 35000}}
  ]
}
```

| Key | Meaning |
|---|---|
| `logo_from` | the logo colour the video opens in (one of `assemble.LOGO_FROM`) |
| `card` | 1 to 4 lines of the full-screen question card |
| `top` | 1 to 3 lines of the question at the top of the answer screen |
| `pulse_ms` | the length of one colour run while a point is talked about (at least 100) |
| `points` | 1 to 6 points in the order they are spoken (strictly increasing `at_ms`) |
| `text`, `at_ms`, `until_ms` | the point's line, when it pops up and when its pulsing ends, in ms of the answer recording |
| `strike` | optional: chars `[from, to)` of the text are struck through from `at_ms` on (inside `[at_ms, until_ms)`) |
| `then` | optional: a replacement line under the point, popping up at its own `at_ms` (inside `[at_ms, until_ms)`) |

Texts use the unbound alphabet (`tools/logo/alphabet.py`): lower case, `U`, `D`, digits and the symbols `. : , ? - _ ¯ \ / ( ) ♥ ⚡ ツ`.
No other key is allowed; the composer names the first violation.
A `.` right after `-` tucks under the dash (`ISSUE 26-12-15-22`); avoid that sequence.

## The answer screen

Every length scales with `u = height / 1080`.

- Black background. The `top` lines in white at the tagline size (1.08 u px per letter unit), each centred, the first 40 u px from the top, `LINE_GAP` apart.
- The points at 1.2 u px per letter unit, top to bottom, 16 letter units apart; a `then` line sits `LINE_GAP` under its point, indented 4 W (120 units). The column shares one left edge, its widest extent is centred, and it is centred vertically in the space between the question (plus 40 u) and 40 u above the bottom. Every point's place is fixed from the start.
- Colour: while `at_ms <= τ < until_ms` a point runs the colour cycle green, MERC, CORE, DEEP, green `n = max(1, round((until − at) / pulse_ms))` times; afterwards it is the logo's green. Its `then` line and strike share the colour.
- Pop: over 250 ms a line fades in and scales from 0.6 to 1 about its centre (ease-out cubic).
- Strike: from `strike.at_ms` a stroke grows left to right over 300 ms through the struck chars, 9 units beyond the first and last struck glyph, at half the x-height. When only hearts are struck, the stroke is a diagonal rising to the right from half the x-height 18 units left of the heart to the ascender 18 units right of it, so it crosses the outline away from its widest row and the heart stays readable.

The composer refuses a layout whose top line or point column is wider than 85 % of the frame or whose points do not fit below the question.

## Length

```
Q = ceil50(600 + question_wav_ms + 900)
A = ceil50(600 + max(answer_wav_ms, max until_ms) + 1500)
length = logo_ms + Q + A + ad_ms − 3 · fade_ms = 5100 + Q + A     (series timing)
```

`ceil50` rounds up to a multiple of 50 ms (a whole number of frames at 60 fps); `wav_ms = floor(frames · 1000 / rate)`.
The speech of each segment starts 600 ms in, after the fade through black.
Both segments' audio is normalised by two loudnorm passes (measure, then apply the measured values) to −16 LUFS with a −1.5 dBTP ceiling, so the interviewer and the developer play at the same loudness.

| NN | `logo_from` | question wav | Q | answer wav | max until | A | length |
|---|---|---|---|---|---|---|---|
| 12 | `merc.effect` | 1968 | 3500 | 59392 | 61200 | 63300 | 71900 ms |
| 13 | `merc.player` | 3629 | 5150 | 58880 | 55700 | 61000 | 71250 ms |
| 14 | `core.effect` | 4432 | 5950 | 50176 | 48520 | 52300 | 63350 ms |

## Inputs

From the main checkout; the Kokoro venv and models live in `generated/kokoro/`. The answers are copies of the developer's recordings.

```sh
mkdir -p generated/advent/12 generated/advent/13 generated/advent/14
cp question1.wav generated/advent/12/answer.wav
cp question2.wav generated/advent/13/answer.wav
cp question3.wav generated/advent/14/answer.wav
K=generated/kokoro
"$K/venv/bin/python" tools/voice/speak.py --model "$K/models/kokoro-v1.0.onnx" --voices "$K/models/voices-v1.0.bin" --voice af_heart --lang en-us --text "What is the origin story of Unbound?" --out generated/advent/12/question.wav
"$K/venv/bin/python" tools/voice/speak.py --model "$K/models/kokoro-v1.0.onnx" --voices "$K/models/voices-v1.0.bin" --voice af_heart --lang en-us --text "What differentiates Unbound from the next-best AI slop game?" --out generated/advent/13/question.wav
"$K/venv/bin/python" tools/voice/speak.py --model "$K/models/kokoro-v1.0.onnx" --voices "$K/models/voices-v1.0.bin" --voice af_heart --lang en-us --text "Why are you doing this project, there is like zero chance that this becomes popular?" --out generated/advent/14/question.wav
```

The interviewer is Kokoro's `af_heart` (American English, female).

## Stills

Stills of `generated/advent/final/NN.mp4` go to `generated/advent/final/stills/`, extracted as `ASSEMBLY.md` "Stills" does (frame `round(t · 60 / 1000)`).
Answer time τ (ms of the recording) is final time `t = 2000 + Q + τ`.

| Still | Final time | Shows |
|---|---|---|
| `NN_card.png` | `1700 + Q / 2` | the question card |
| `NN_end.png` | `1400 + Q + A − 1000` | every point shown, all green |
| `12_strike.png` | τ 13500 | "t:a ♥" with the heart struck, pulsing |
| `13_strike.png` | τ 18500 | both struck lines and both replacement lines |
| `14_pulse.png` | τ 20000 | the shrug in a pulse colour |
