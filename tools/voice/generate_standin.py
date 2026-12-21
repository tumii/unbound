#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates one faction's stand-in voice pack (sounds/voice/standin_<faction>[_female]/) with Kokoro-82M.

Usage: generate_standin.py --model kokoro-v1.0.onnx --voices voices-v1.0.bin --out DIR
       --faction {deep,core,merc} [--gender {male,female}] [--words-only]

--gender picks the voice table: FACTIONS for male (the default), FEMALE_FACTIONS for female.

Needs `pip install kokoro-onnx` and the two model files of the kokoro-onnx release
model-files-v1.0. Writes one PCM16 mono WAV at Kokoro's rate per entry of LINES, then of WORDS,
named <file>.wav (--words-only: WORDS alone); each clip is trimmed to its first and last sample above TRIM_LEVEL (plus PAD_S of
the original on either side, clamped to the clip), faded in and out over FADE_S and
peak-normalized to PEAK. The model weights
are Apache-2.0 (hexgrad/Kokoro-82M).
"""
import argparse
import pathlib
import struct
import sys
import wave

PEAK = 0.708  # -3 dBFS
TRIM_LEVEL = 0.01
PAD_S = 0.03
FADE_S = 0.005  # seconds of linear fade at each end of a clip

# Faction name to (Kokoro voice, Kokoro lang); merc is a placeholder for an Australian voice.
FACTIONS = {
    "deep": ("am_onyx", "en-us"),
    "core": ("bm_george", "en-gb"),
    "merc": ("am_santa", "en-us"),
}

# The female counterpart of FACTIONS: faction name to (Kokoro voice, Kokoro lang).
FEMALE_FACTIONS = {
    "deep": ("af_heart", "en-us"),
    "core": ("bf_emma", "en-gb"),
    "merc": ("af_alloy", "en-us"),
}
GENDERS = ("male", "female")


def voice_for(faction, gender):
    """Returns (Kokoro voice, Kokoro lang) of `faction`'s stand-in for `gender`.

    FACTIONS[faction] for "male", FEMALE_FACTIONS[faction] for "female". Raises KeyError for a
    faction outside deep/core/merc or a gender outside GENDERS.
    """
    return {"male": FACTIONS, "female": FEMALE_FACTIONS}[gender][faction]


def pack_name(faction, gender):
    """Returns the pack directory name under sounds/voice/ for `faction` and `gender`.

    "standin_<faction>" for "male", "standin_<faction>_female" for "female". Raises KeyError for
    a gender outside GENDERS.
    """
    return {"male": "standin_" + faction, "female": "standin_" + faction + "_female"}[gender]

# (file stem, spoken text). Stems are the VoiceLineId enumerator names without "k_"; a line
# with arguments speaks its base phrase only.
LINES = [
    ("shazbot", "Shazbot!"),
    ("quiet", "Quiet!"),
    ("wait", "Wait!"),
    ("move", "Move!"),
    ("oops", "Oops!"),
    ("thanks", "Thanks!"),
    ("anytime", "Anytime!"),
    ("dont_know", "I don't know."),
    ("woohoo", "Woo-hoo!"),
    ("hi", "Hi!"),
    ("yes", "Yes."),
    ("no", "No."),
    ("sorry", "Sorry."),
    ("help", "Help!"),
    ("bye", "Bye!"),
    ("defend_our_flag", "Defend our flag!"),
    ("have_flag", "I have the flag!"),
    ("give_flag", "Give me the flag!"),
    ("retrieve_flag", "Retrieve our flag!"),
    ("flag_secure", "Our flag is secure!"),
    ("take_flag", "Take the flag from me!"),
    ("too_bad", "Aww, that's too bad!"),
    ("best_you_can", "Is that the best you can do?"),
    ("greatest", "I am the greatest!"),
    ("graceful", "That was graceful!"),
    ("when_learn", "When will you learn?"),
    ("awesome", "Awesome!"),
    ("good_game", "Good game!"),
    ("nice_move", "Nice move!"),
    ("great_shot", "Great shot!"),
    ("you_rock", "You rock!"),
    ("grab_route", "Grabbing!"),
    ("grab_exit", "Grabbing!"),
    ("will_capture", "I will capture the enemy flag!"),
    ("clear_enemy_stand", "Clear the enemy flag stand!"),
    ("cover_me", "Cover me!"),
    ("attack_via", "Attacking!"),
    ("will_attack", "I will attack!"),
    ("grab_time_query", "What is the flag grab time?"),
    ("enemy_stand_clear", "Enemy stand is clear."),
    ("roaming", "Roaming!"),
    ("capper_incoming", "Enemy capper incoming!"),
    ("will_defend", "I will defend!"),
    ("spot_capper", "Spot the enemy flag capper!"),
    ("our_stand_clear", "Our stand is clear."),
    ("incoming_from", "Incoming!"),
    ("will_stay_on_flag", "I will stay on flag!"),
    ("grab_time", "Grabbing!"),
]

# The word clips a capper grab call appends after its line's clip, in VoiceWord order
# (unbound/game/voice_words.hpp): stem "word_" + the enumerator name without "k_".
WORDS = [
    ("word_front", "front"),
    ("word_back", "back"),
    ("word_left", "left"),
    ("word_right", "right"),
    ("word_west", "west"),
    ("word_east", "east"),
    ("word_to", "to"),
    ("word_exit", "exit"),
    ("word_in_5s", "in five seconds"),
    ("word_in_10s", "in ten seconds"),
    ("word_in_15s", "in fifteen seconds"),
    ("word_in_20s", "in twenty seconds"),
    ("word_in_25s", "in twenty-five seconds"),
    ("word_in_30s", "in thirty seconds"),
    ("word_in_35s", "in thirty-five seconds"),
    ("word_in_40s", "in forty seconds"),
    ("word_in_45s", "in forty-five seconds"),
]


def shape(samples, rate):
    """Trims to the loud span (plus PAD_S), fades both ends and peak-normalizes to PEAK.

    The loud span runs from the first to the last sample whose magnitude exceeds TRIM_LEVEL,
    widened by int(PAD_S * rate) samples on each side (the product truncated toward zero, not
    rounded) and clamped to the input. The first and the last round(FADE_S * rate) samples of
    that span are scaled by a linear ramp that is 0 at the clip's
    outer sample and reaches 1 at the fade's inner end; a span shorter than two fades ramps over
    half its length from each end. The result is scaled so its largest magnitude is
    PEAK * 32767 (rounded), except that a span whose samples are all exactly 0 after the fade
    (a one-sample span, whose only sample the fade zeroes) has no peak to scale and returns that
    many zeros. Values are int16 (clamped to [-32768, 32767]). The first
    and last values are 0. All-quiet input (no sample above TRIM_LEVEL) returns len(samples)
    zeros. Empty input returns []. Pure.
    """
    loud = [i for i, s in enumerate(samples) if abs(s) > TRIM_LEVEL]
    if not loud:
        return [0] * len(samples)
    pad = int(PAD_S * rate)
    lo, hi = max(0, loud[0] - pad), min(len(samples), loud[-1] + 1 + pad)
    clip = samples[lo:hi]
    n = len(clip)
    if n < 2:
        return [0] * n
    fade = min(round(FADE_S * rate), n // 2)
    for i in range(fade):
        ramp = i / fade
        clip[i] *= ramp
        clip[n - 1 - i] *= ramp
    peak = max(abs(s) for s in clip)
    if peak == 0:
        return [0] * n
    gain = PEAK / peak
    return [max(-32768, min(32767, round(s * gain * 32767))) for s in clip]


def write_wav(path, values, rate):
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(struct.pack("<%dh" % len(values), *values))


def main(argv):
    """Writes one PCM16 mono WAV at Kokoro's rate per LINES entry, then per WORDS entry, to
    DIR/<stem>.wav; with --words-only, per WORDS entry alone.

    Takes --model, --voices, --out DIR, --faction {deep,core,merc} (required), --gender
    {male,female} (default male) and --words-only; speaks with voice_for(faction, gender), so female uses
    FEMALE_FACTIONS; prints one line per clip and returns 0. An unknown or missing --faction or an
    unknown --gender is an argparse error (exit 2) raised before kokoro_onnx is imported.
    """
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--model", required=True)
    parser.add_argument("--voices", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--faction", required=True, choices=sorted(FACTIONS))
    parser.add_argument("--gender", choices=GENDERS, default="male")
    parser.add_argument("--words-only", action="store_true")
    args = parser.parse_args(argv)
    voice, lang = voice_for(args.faction, args.gender)
    from kokoro_onnx import Kokoro

    kokoro = Kokoro(args.model, args.voices)
    out = pathlib.Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    for stem, text in (WORDS if args.words_only else LINES + WORDS):
        samples, rate = kokoro.create(text, voice=voice, speed=1.0, lang=lang)
        values = shape([float(s) for s in samples], rate)
        write_wav(out / f"{stem}.wav", values, rate)
        print(f"{stem}.wav {len(values) / rate:.2f}s {text}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
