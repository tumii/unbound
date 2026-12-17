# PLAN-RUNWAY-musical-sound-effects: weapons as instruments, the series

Status: runway (not implementable; no coder reads this as a task)
Backlog source: docs/backlog/improve-sound-effects.md
Concept rows: none. `guidance/` has no sound rows; `guidance/unbound - weapons - public summary.csv` names the weapon families the instruments follow ("chaingun", "impaler", "shuriken launcher", "grenade launcher", side arms "light pistol", "heavy pistol", "shotgun", "thumper", "wrist crossbow"). No deviation or under-playtest file touches audio.
Owner: planner + developer.

The draft, quoted:

> * sound pass (the musical update):
>   - chaingun sound: basedrum like, spin whir mechanical low whirr/krrr (current version still "annoying")
>   - disc: e-guitar like sound (one note of distorted guitar)
>   - grenade launcher: e-base guitar like sound
>   - impaler: synth/keyboard sound ()
>   - derived weapons accordingly (we can have different notes per size, e.g., H-E-A-(D) for large/medium/small/s-a), and different drums for the pistol/revolver
>   - mortar: big tom
>   - boom blaster: deep electronic base sound
>   - explosions shall also all sound different (derived from their guns, but keep the clap-band they have atm in addition; shock may get a cymbal, explosive is like disc, impulse like gren launcher )
>   - rail: violine like?
>   - add short double alarm sirene sound if own flag is taken (uiu uiu)

## Goal of the series

Every weapon's shot and blast sounds like an instrument of one band, tuned to one scale, so a fight reads as rhythm and a player names the weapon by its instrument and the size by its note.
The series runs on branch `feature/musical-sound-effects`; it merges into `main` when MS-2 and MS-3 have landed and been heard (MS-0, MS-1 and MS-4 may merge earlier if the developer asks; each leaves `main` green alone).

## Decisions that bind (developer, 26-12-17)

- **Procedural, not samples.** The instruments are `SynthRecipe`s (`src/unbound/audio/synth.hpp`). The synth grows a distortion stage, a plucked string (Karplus-Strong) and pitch vibrato (MS-1); no WAV assets for weapons. ISSUE 26-07-09-03 (a) "swap for asset-based audio" stays open; this series does not close it.
- **Scale.** Notes per size are H-E-A-D (German H = B), consecutive fourths: large H, medium E, small A, side-arm size D. So within a sized family the pitch still falls small > medium > large (today's contract), now by a fourth (ratio 3/4) per step instead of 0.84 and 0.84.
- **Remote origin keeps the note.** A remote shot, blast, swing or bounce plays the local recipe with every filter cutoff halved and its gain times 0.7; no pitch drop (today: every frequency x0.8, which lands between scale notes). Doppler still bends remote pitch as it does today.
- **Instruments (fire cues):**
  - chaingun S/M/L: bass drum (kick); its spin loop becomes a mechanical low whirr with a "krrr" rattle in place of today's low-passed saw (220 to 330 Hz, `audio/voice.cpp` `k_spin`).
  - disc launcher S/M/L: one note of distorted electric guitar. Shuriken launcher S/M/L: clean (undistorted) electric guitar on the disc's notes.
  - grenade launcher S/M/L: electric bass guitar. Thumper: bass guitar on D (the side-arm note).
  - impaler S/M/L and the wrist crossbow (`k_impaler_xs`): synth/keyboard. Imploder S/M/L/XS: a second keyboard patch on the same notes (the impaler's with a low thump, as today).
  - pistol: tight snare. Revolver: floor tom, higher and shorter than the mortar's. Shotgun: a trashy clap/snare stack.
  - mortar: big tom. Boom blaster: deep electronic bass. Railgun: a short bowed violin stab on a high E.
  - Unchanged: grapple, marker, protector, ball launcher, arm throws, melee swing, buckler, mine beeps, bounces, hit, kill, death, hurt, crash and the flag swoosh and fanfare.
- **Explosions** derive from their gun's instrument and keep today's 1500 Hz crack layer (the "clap band", `k_explosion_crack_hz`) on top. Thrown grenades and mines sound by payload: explosive like the disc (guitar), impulse like the grenade launcher (bass), shock a cymbal. Rubber keeps today's explosive recipe (no guitar for a harmless burst).
- **Own-flag alarm.** A short double siren ("uiu uiu") plays for players on a flag's team when that flag is taken from its stand (`k_flag_taken`, detail 0), in place of the grab swoosh for them; a pick-up from the ground or a catch keeps the swoosh. Enemies, spectators and a free replay camera hear the swoosh.
- **Ear first.** Each recipe plan (MS-2, MS-3) is ready only after the developer has picked its recipes by ear from WAVs the cue board (MS-0) rendered in a probe.

## Measured facts

26-12-17, BASE `28136e70f`:
- Dependents (`bazel query 'rdeps(//..., T)' | wc -l`): `//src/unbound/audio:sound` 83 (holds `synth`, `sound_cues`, `voice`, `sound_mixer`), `//src/unbound/audio:sound_types` 132, `//src/unbound/session:sound_feed` 70, `//src/unbound/session:session_sounds` 28. A recipe change is a `.cpp` change inside `:sound`; only a new `SoundKind` touches `sound_types.hpp`.
- Fire cues today: `audio/sound_cues.cpp` `fireRecipe`, two to three layers each, size factors s 1, m 0.84, l 0.71, side arm 1.19. The chaingun shot is already a falling 160 to 55 Hz sine thump plus a click, at most 0.6 x the cooldown long.
- Explosions today: by payload (explosive, impulse, shock), pitch and length scaled by `blastCentreHitpoints / 500`; every blast at least 2 dB above every fire cue (contract in `sound_cues.hpp`, test in `sound_cues_test.cc`).
- No way to hear a cue outside a match (no tool renders `cueRecipe` to a file).
- Flag cues: `session/sound_feed.cpp` `flagCueFor` maps the event kind alone; the event carries the flag's team (`MatchEventData::winner_team`); three producers call it (local and host via `session_sounds.cpp` `pushAuthoritativeFeedback`, the joiner in `client_session.cpp`, replays in `sound_feed.cpp` `recordedSounds`).

## Pieces

### MS-0 Cue board: done on `feature/musical-sound-effects` (`tools/cue_board`)

`bazel run //tools/cue_board -- --out DIR` renders every cue, the chaingun spin loops, chaingun bursts and listening sheets to WAV files with an index. The tool for the ear-picking rounds of MS-2 and MS-3, and for the developer's later tuning.

### MS-1 Synth instruments: done on `feature/musical-sound-effects` (`audio/synth.hpp`)

`SynthLayer` gains drive, vibrato and a cutoff glide for tonal layers, plus `Waveform::k_pluck`; `k_max_synth_layers` 6 to 8. Every existing recipe renders bit-identical PCM. May run beside MS-0 and MS-4 (disjoint files).

### MS-2 Fire cues as instruments, the chaingun spin loop (after MS-0 and MS-1; planned after the ear round)

Rewrites `fireRecipe` per the instrument list and the H-E-A-D notes, the remote rule, and the `k_spin` loop in `voice.cpp`. Changes the `cueRecipe` contract's size law (fourths), the remote law (same `nominal_hz`, cutoffs halved), the chaingun clauses and the heavy pistol clause. Supersedes P-AUD-03 and P-AUD-11.
Before it is ready: a probe renders two or three candidate recipes per instrument through the cue board; the developer picks.

### MS-3 Explosions from their guns (after MS-2; planned after its ear round)

Rewrites `explosionRecipe`: each gun's blast is its instrument (lower, longer) plus the crack; thrown payloads by the rules above. Replaces the "within one payload" load law with a law within one instrument family, keeps the 2 dB loudness margin over every fire cue and the 0.95 peak bound. Revisits P-AUD-20's wording.

### MS-4 Own-flag alarm: done on `feature/musical-sound-effects` (`k_flag_alarm`)

`SoundKind::k_flag_alarm`, the team-aware `flagCueFor`, one shared team rule (`agentTeam`) behind `voiceSpeakerTeam` and the alarm. May run beside MS-0 and MS-1; it edits `sound_cues.cpp` and so runs before MS-2 or after it, not at the same time.

## Out of the series (follow-ups)

- Melee, bounce, hit, kill and flag-fanfare cues in the band's scale (a later pass if the developer wants the whole mix in key).
- A key or chord per faction or per team.
- ISSUE 26-07-09-03 (b) occlusion stays open.

## Open decisions for the developer

None for MS-0, MS-1 and MS-4. MS-2 and MS-3 wait for the ear rounds.

## For the orchestrator

Run nothing from this file as a task. Implement the plans marked `Status: ready` on `feature/musical-sound-effects` and ping the planner on each merge.
- MS-0, MS-1, MS-4 merged (head `0825a6a84`). The MS-1 review notes are in "Ear rounds and review notes" below.
- MS-2 `PLAN-musical-fire-cues.md` is ready (Pair low). Its code is the step-B hunks of `/ai/unbound/probes/musical-fire-3/probe.patch`; its playtest steps P-AUD-23 and P-AUD-24 are held with P-AUD-22 for the main merge and supersede P-AUD-03 and P-AUD-11. MS-3 (explosions) follows after MS-2 merges.

### Ear rounds and review notes

- Synth as landed: a `k_pluck` line's starting noise has its mean removed; damping 0 has no loop-filter loss, but the linear fractional-delay read still damps high partials, most where sr/f has a fractional part near one half. A plan cannot push an arbitrary recipe through `SoundMixer` (`push` plays only `cueRecipe(event)`); tests use `renderRecipe`.
- Round 1 (`probes/musical-fire-1/`, BASE `0825a6a84`; candidates level-matched to today's cue by loudest 50 ms RMS), developer's picks 26-12-18: chaingun kick `a_punch` and spin loop `b_motor`; disc `a_power_chord`; shuriken `c_chorus`; impaler and wrist crossbow `a_synth_pluck`; imploder `c_brass_stab`; mortar big tom `a_round`; boom blaster `a_808`; shock blast cymbal `c_crash` (MS-3). Pistol, revolver and shotgun keep today's cues (the drums leave the draft's scope). Railgun keeps today's cue in MS-2.
- Round 2 (`probes/musical-fire-2/`, BASE `0825a6a84`), picks 26-12-18: grenade launcher and thumper `c_grit_synth` (a driven square bass with a short pluck and a click); disc blast in the style of `a_chord_low` (the power chord an octave down with a falling noise boom and the crack), grenade blast in the style of `a_bass_low` (the bass an octave down, driven, with a falling sub and the crack) — both for MS-3.
- Probe `musical-fire-3` (BASE `0825a6a84`): the MS-2 change on production code. Blast-over-shot margin 2.74 dB (today 2.86; loudest shot the boom blaster −20.14 dB, quietest blast −17.40 dB, `loudestWindowDb`); largest fire peak 0.415; only the two rewritten contract tests fail. MS-3's new blasts must keep the margin against these shots.
- Follow-up MS-5, railgun rework (developer, 26-12-18): one fire sound at the shot, then the beam hums that sound one or two octaves lower for as long as it shows (`render/visuals.hpp` `k_beam_hold_ns` 1.3 s + `k_beam_fade_ns` 0.2 s), audible only within a short distance of the beam. The developer liked round 2's held violins `a_legato` and `b_marcato` as material. A beam loop is a new loop source (`LoopKind`) placed along the beam, not a one-shot; planned after MS-3.

### Playtest steps held for the merge into main

PLAYTEST.md is over its 150-step cap; these go in when the branch merges into `main`, against steps retired then.

- P-AUD-22 Own-flag alarm: headphones, default volumes, `./play --host`, `game_mode = ctf`, `bots = 6`, a map with flag stands, 3D first person. Stay near your own stand until a bot takes your flag from it: a short double "uiu uiu" siren (two rising-and-falling calls, under 1 s in all), centred, and no rising swoosh with it. Then take the enemy flag from its stand yourself: the rising swoosh, no siren. Kill the bot carrying your flag and let another bot pick it up from the ground: the swoosh, no siren. Repeat the first case as a joiner (`./play --connect 127.0.0.1` on the defending team) and in a replay of the match from your own view (`./play --replay replays/<file>`): the siren where it played live. Wrong: a siren when you take the enemy flag, or on a ground pick-up, or no siren on a stand take. Over-corrected: a siren that masks gunfire and blasts at 10 m, or lasts longer than a second.
