# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Builds a two-point interview (one point with a strike and a then line) from generated 1 s
sine recordings at the default size and checks the result with ffprobe.

Skips when ffmpeg, ffprobe or rsvg-convert is not on the PATH.
"""

import contextlib
import io
import json
import pathlib
import shutil
import subprocess
import tempfile
import unittest
import unittest.mock

import assemble
import interview

INTERVIEW = {
    "logo_from": "core.effect",
    "card": ["what is the question?"],
    "top": ["what is the question?"],
    "pulse_ms": 500,
    "points": [
        {"text": "one prompt", "at_ms": 100, "until_ms": 700,
         "strike": {"from": 0, "to": 3, "at_ms": 300},
         "then": {"text": "two", "at_ms": 500}},
        {"text": "end", "at_ms": 700, "until_ms": 900},
    ],
}  # fmt: skip


def make_sine(path):
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
         "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000:duration=1", str(path)],
        check=True,
    )  # fmt: skip


def probe(path, entries, stream=None):
    command = ["ffprobe", "-v", "error"]
    if stream:
        command += ["-select_streams", stream]
    command += ["-show_entries", entries, "-of", "default=noprint_wrappers=1:nokey=1",
                str(path)]  # fmt: skip
    return subprocess.run(command, capture_output=True, text=True, check=True).stdout.split()


@unittest.skipUnless(all(shutil.which(t) for t in ("ffmpeg", "ffprobe", "rsvg-convert")),
                     "needs ffmpeg, ffprobe and rsvg-convert")  # fmt: skip
class InterviewSmokeTest(unittest.TestCase):
    def test_builds_an_interview(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            (root / "interviews" / "07").mkdir(parents=True)
            (root / "interviews" / "07" / "interview.json").write_text(json.dumps(INTERVIEW))
            sections = root / "sections"
            sections.mkdir()
            make_sine(sections / "question.wav")
            make_sine(sections / "answer.wav")
            out = root / "final" / "07.mp4"
            log = io.StringIO()
            with unittest.mock.patch.object(interview, "INTERVIEW_ROOT", root / "interviews"), \
                    contextlib.redirect_stdout(log):  # fmt: skip
                code = interview.main(["07", "--sections", str(sections), "--work",
                                       str(root / "work"), "--out", str(out)])  # fmt: skip
            self.assertEqual(code, 0, log.getvalue())
            timing = assemble.load_series(assemble.SERIES_PATH)["timing"]
            question_ms = interview.wav_ms(sections / "question.wav")
            answer_ms = interview.wav_ms(sections / "answer.wav")
            expected = interview.interview_length_ms(
                timing, interview.question_length_ms(question_ms),
                interview.answer_length_ms(INTERVIEW["points"], answer_ms))  # fmt: skip
            duration_ms = float(probe(out, "format=duration")[0]) * 1000
            self.assertLessEqual(abs(duration_ms - expected), 50)
            self.assertEqual(probe(out, "stream=width,height", "v:0"), ["1920", "1080"])
            self.assertEqual(probe(out, "stream=codec_type", "a"), ["audio"])


if __name__ == "__main__":
    unittest.main()
