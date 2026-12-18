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

### MS-2 Fire cues as instruments, the chaingun spin loop: done on `feature/musical-sound-effects` (`fireRecipe`, `k_spin`)

The main guns play the developer's picked instruments on H-E-A-D; remote cues keep the note, darkened and at 0.7 gain; the chaingun spin loop is a motor tone with a click rattle. Supersedes P-AUD-03 and P-AUD-11 (P-AUD-23, P-AUD-24 held below).

### MS-3 Explosions from their guns: done on `feature/musical-sound-effects` (`explosionRecipe`)

Each gun family's blast is its instrument an octave down plus the shared crack; thrown explosive and impulse rows play the disc's and the grenade launcher's blast at their own gain, shocks a cymbal with the crack; the mortar's blast is at least 3 dB above every other. P-AUD-25 held below.

### MS-4 Own-flag alarm: done on `feature/musical-sound-effects` (`k_flag_alarm`)

`SoundKind::k_flag_alarm`, the team-aware `flagCueFor`, one shared team rule (`agentTeam`) behind `voiceSpeakerTeam` and the alarm. May run beside MS-0 and MS-1; it edits `sound_cues.cpp` and so runs before MS-2 or after it, not at the same time.

## Out of the series (follow-ups)

- Melee, bounce, hit, kill and flag-fanfare cues in the band's scale (a later pass if the developer wants the whole mix in key).
- A key or chord per faction or per team.
- ISSUE 26-07-09-03 (b) occlusion stays open.

## Open decisions for the developer

Blockers, written while planning unattended (26-12-18):
- B1 resolved (26-12-19): the developer confirmed the imploder and mortar blasts of `probes/musical-blast-1/wav/` by ear. B2 resolved (developer: "GLs fine"), then superseded for the thumper by the mortar rule below: the thumper gets its own blast gain at today's loudness and the imploder family drops 0.5 dB, so the mortar leads by 3.12 dB. Earlier default, for the record: the thumper shares the grenade-launcher blast gain (2.9 dB louder than today; the mortar 0.39 dB and the grenade launcher L 0.09 dB quieter, all capped by peak); a separate thumper gain is a later tweak if a playtest asks for it.
- B3 decided (26-12-19, as proposed): railgun fire `b_marcato`; the beam hum two octaves below it; full level within 5 m of the beam, silent beyond 15 m; the own beam hums too.
- B4 resolved by the planner's default (26-12-19, unattended, so the queue does not stall): the dark hum (`/ai/unbound/probes/musical-rail-1/wav/01_shot_and_a_hum_dark.wav`). The developer may still pick the bright one (`02_shot_and_b_hum_bright.wav`): one number in `voice.cpp`, before or after MS-5b merges.
- Mortar (developer, 26-12-19): "the mortar should be louder than any normal explosion, it is BY FAR the biggest explosion in game". Planner's rule: its blast's loudest high-passed 50 ms window is at least 3 dB above every other k_explosion's, peak < 0.95.

## For the orchestrator

Run nothing from this file as a task. Implement the plans marked `Status: ready` on `feature/musical-sound-effects` and ping the planner on each merge.
- MS-0, MS-1, MS-4 merged (head `0825a6a84`). The MS-1 review notes are in "Ear rounds and review notes" below.
- MS-2 merged into `feature/musical-sound-effects` (`4b00658d7`; 1070 unit + 26 smoke green). Review: one Doxygen round closed two contract gaps; `cueRecipe` now names which cues carry each remote darkening class and lists the six envelope fields equal across sizes (chaingun excepted: its decay follows the cooldown), and `LoopVoice` promises a level-1 rotor is audible after 50 ms. Code matched the probe's step-B hunks. MS-3 starts now.
- MS-3 merged into `feature/musical-sound-effects` (`ce4a550b9`; 1070 unit + 26 smoke green). The port matched the probes layer for layer; one Doxygen round: the shock recipe carries the crack too, the crack is defined (k_noise, k_bandpass, start = end = 1500 Hz, q 0.9), equal load gives equal gain within a family, and the load law excludes the thrown and placed rows. Tested: every family blast an octave below its shot, the mortar's 3 dB lead. MS-5a starts now.
- MS-5a merged into `feature/musical-sound-effects` (`0541999e2`; 1070 unit + 26 smoke green). Code matched the plan; one Doxygen round added the railgun's k_fire promise to `cueRecipe` (E5, two vibrato saws then noise, shorter than 1.3 s), which the plan had left out of scope though its test contract needed it; the tests compare against the literal 1.3 s because audio may not include `render/visuals.hpp` (reviewer nit: the test will not follow a change of `k_beam_hold_ns`). P-AUD-26 held. Next: MS-5b when ready.
- MS-5b merged into `feature/musical-sound-effects` (`2c99d0505`; 1070 unit + 26 smoke green). Code matched the plan, `k_beam_hum_gain` 0.0644 measured 6.0 dB under the merged stroke. One Doxygen round: `voice.hpp`'s 6 dB sentence now names its placement (`stereoGainFrom(Spatialization{1.0, 0.0})`), left channel, 48 kHz and the 2nd-order 100 Hz high-pass ({1,1} vs that placement differ by 3 dB). Filed: issue 26-12-18-01 (pre-existing, flyby grace release rated by `spatialize`). Next: MS-5c.
- MS-5c merged into `feature/musical-sound-effects` (`4a4f0c431`; 1072 unit + 26 smoke green). Code matched the plan; no fix round. Notes: the plan missed the `render:visuals -> render:beam_timing` rule (added by the coder); one coder commit (`f1741751e`) does not build alone, the next restores it. Filed: issue 26-12-18-02 (a backward replay jump publishes one scene of full-level hums from the previous publish's `ended_rounds`; the plan's ordering). P-AUD-27 held with P-AUD-22..26 for the main merge. The series' runway order is done.
- Order: MS-2 → MS-3 → MS-5a → MS-5b → MS-5c.
- Planner (26-12-19): MS-2 merge noted; the committed MS-3 plan (`b242195e4`) is the final one (driven mortar, thumper's own gain, imploder −0.5 dB). The three railgun plans are untracked in this worktree, waiting for your commit; MS-5b stays draft until the developer answers B4.
- Planner (26-12-19): MS-3 merge (`ce4a550b9`) noted; nothing to change in MS-5a/5b/5c from its review round. B4 is still with the developer.
- Planner (26-12-19): MS-5a merge (`0541999e2`) noted. MS-5b is now ready (B4 defaulted to the dark hum); lesson applied: every fact its test contract pins has its header sentence in scope. The 1.3 s literal nit stays: audio may not include render, and MS-5c's new `render:beam_timing` leaf is for session only; making audio follow `k_beam_hold_ns` would need the timing in a module below both (a follow-up only if the hold ever changes).
- Planner (26-12-19): MS-5b merge (`2c99d0505`) noted. ISSUE 26-12-18-01 does not reach the hum: the grace-release pass already rates `k_beam_hum` voices by `beamHumAudibleGain` (`sound_mixer.cpp`), only `k_flyby` keeps the wrong gain. Nothing in MS-5c changes from this round.
- Planner (26-12-19): MS-5c merge (`4a4f0c431`) noted; the two plan gaps are mine (the intra-render rule `render:visuals -> render:beam_timing`; a step that did not build alone). New, ready: MS-5d `PLAN-beam-hum-replay-jump.md` (Pair low) closes ISSUE 26-12-18-02 by computing `SpoolPublisher::publish`'s round-reset condition once, before the scene, and skipping the hums when it holds; `live_spool.cpp` goes through the same `publish`, so the client rewind path is covered too. It extends P-AUD-27 with one replay sub-step instead of a new ID. After MS-5d the series has no further pieces; the branch is ready for the developer's ear and the main merge.
- MS-5d merged into `feature/musical-sound-effects` (`0c1462d68`; 1072 unit + 26 smoke green), no fix round; ISSUE 26-12-18-02 closed. The held steps P-AUD-23..27 (from the merged plans) are now listed below with P-AUD-22, P-AUD-27 with its replay sub-step (4), so they survive the plans' deletion. The series is complete on this branch.

### Ear rounds and review notes

- Synth as landed: a `k_pluck` line's starting noise has its mean removed; damping 0 has no loop-filter loss, but the linear fractional-delay read still damps high partials, most where sr/f has a fractional part near one half. A plan cannot push an arbitrary recipe through `SoundMixer` (`push` plays only `cueRecipe(event)`); tests use `renderRecipe`.
- Round 1 (`probes/musical-fire-1/`, BASE `0825a6a84`; candidates level-matched to today's cue by loudest 50 ms RMS), developer's picks 26-12-18: chaingun kick `a_punch` and spin loop `b_motor`; disc `a_power_chord`; shuriken `c_chorus`; impaler and wrist crossbow `a_synth_pluck`; imploder `c_brass_stab`; mortar big tom `a_round`; boom blaster `a_808`; shock blast cymbal `c_crash` (MS-3). Pistol, revolver and shotgun keep today's cues (the drums leave the draft's scope). Railgun keeps today's cue in MS-2.
- Round 2 (`probes/musical-fire-2/`, BASE `0825a6a84`), picks 26-12-18: grenade launcher and thumper `c_grit_synth` (a driven square bass with a short pluck and a click); disc blast in the style of `a_chord_low` (the power chord an octave down with a falling noise boom and the crack), grenade blast in the style of `a_bass_low` (the bass an octave down, driven, with a falling sub and the crack) — both for MS-3.
- Probe `musical-fire-3` (BASE `0825a6a84`): the MS-2 change on production code. Blast-over-shot margin 2.74 dB (today 2.86; loudest shot the boom blaster −20.14 dB, quietest blast −17.40 dB, `loudestWindowDb`); largest fire peak 0.415; only the two rewritten contract tests fail. MS-3's new blasts must keep the margin against these shots.
- Follow-up MS-5, railgun rework (developer, 26-12-18): one fire sound at the shot, then the beam hums that sound one or two octaves lower for as long as it shows (`render/visuals.hpp` `k_beam_hold_ns` 1.3 s + `k_beam_fade_ns` 0.2 s), audible only within a short distance of the beam. The developer liked round 2's held violins `a_legato` and `b_marcato` as material. A beam loop is a new loop source (`LoopKind`) placed along the beam, not a one-shot; planned after MS-3.
  Planner's sketch (unattended, 26-12-18), for the plan after B3: the railgun round lives one sim step, but the session's `RoundLedger` (`src/unbound/session/round_ledger.hpp`) keeps each ended round as an `EndedRound` (`unbound/state/ended_round.hpp`: muzzle, end position, end tick, weapon); `collectSoundScene` (`session/sound_feed.hpp`) adds one `LoopKind::k_beam_hum` source per railgun `EndedRound` younger than `k_beam_hold_ns + k_beam_fade_ns`, placed at the point on the muzzle-to-end segment nearest the listener, its level following `beamTrailAlpha` (one shared predicate with `render/visuals.hpp`, which audio may not include today: the plan moves the beam timing to a header both may use). `LoopKind` lives in `audio/sound_types.hpp` (132 dependents), so the plan's first step adds the enum value alone. Split: MS-5a fire cue (one file, after B3's instrument pick), MS-5b the hum loop.

### Playtest steps held for the merge into main

PLAYTEST.md is over its 150-step cap; these go in when the branch merges into `main`, against steps retired then.

- P-AUD-22 Own-flag alarm: headphones, default volumes, `./play --host`, `game_mode = ctf`, `bots = 6`, a map with flag stands, 3D first person. Stay near your own stand until a bot takes your flag from it: a short double "uiu uiu" siren (two rising-and-falling calls, under 1 s in all), centred, and no rising swoosh with it. Then take the enemy flag from its stand yourself: the rising swoosh, no siren. Kill the bot carrying your flag and let another bot pick it up from the ground: the swoosh, no siren. Repeat the first case as a joiner (`./play --connect 127.0.0.1` on the defending team) and in a replay of the match from your own view (`./play --replay replays/<file>`): the siren where it played live. Wrong: a siren when you take the enemy flag, or on a ground pick-up, or no siren on a stand take. Over-corrected: a siren that masks gunfire and blasts at 10 m, or lasts longer than a second.
- P-AUD-23 Chaingun as a drum: headphones, default volumes, `./play --host`, testbed, a heavy with chaingun L, then a medium with M, then a light with S. Hold fire at a wall for 3 s, release, repeat; then let a bot fire a chaingun at you from 20 m. Correct: the spin-up is a low motor hum with a mechanical "krrr" rattle that speeds up with the barrels (~0.75 s L, ~0.5 s M, ~0.25 s S), never a whine; the first shot comes where it reaches full; each shot is a short kick-drum punch, L deepest, S tightest; the bot's chaingun has the same notes, darker and quieter. Wrong: a whine or a high saw tone during the spin, or shots that sound like clicks. Over-corrected: the rattle or kick masks disc shots and explosions at 20 m.
- P-AUD-24 The band: same settings, `bots = 6`, `game_mode = tdm`. Fire each of disc S/M/L, shuriken S/M/L, impaler S/M/L and the wrist crossbow, imploder S/M/L/XS, grenade launcher S/M/L and the thumper, mortar, boom blaster at a wall, then listen to bots using them from 20–40 m. Correct: disc a distorted guitar power chord, shuriken a clean chorused guitar, impaler a synth pluck, imploder a short brass stab, grenade launcher a gritty synth bass, mortar a big tom, boom blaster a deep 808; within a family the large plays lowest and each smaller size a fourth higher; bots' shots keep their notes, darker and quieter, from their side. Wrong: two families that sound alike, or a size out of order. Over-corrected: any shot louder than an explosion at the same distance.
- P-AUD-25 Blasts as instruments: headphones, default volumes, `./play --host`, testbed, bots off. Fire at a wall 15 m away, one shot each: disc S, M, L; grenade launcher S, M, L; thumper; imploder S, M, L and XS; mortar; then throw an explosive, an impulse and a shock grenade. Correct: each disc blast is a heavy distorted guitar chord with a boom, lower for larger discs; grenade-launcher and impulse blasts a deep, dry, distorted bass thump; imploder blasts a held brass chord; the mortar a deep, driven tom boom with a roar, plainly the loudest blast of all at 15 m and still the loudest at 60 m; the shock grenade a crash cymbal; each with a short bright crack on top; the explosive grenade sounds like the disc M blast. Wrong: two blast families that sound alike, or a blast without a crack. Over-corrected: a blast that rings on longer than about a second and a half, or distorts at 15 m.
- P-AUD-26 Railgun shot: headphones, default volumes, `./play --host`, testbed, a railgun. Fire at a wall 30 m away, then let a bot fire one past you. Correct: each shot is one short, bright violin stroke (about half a second) with a tiny snap at the start; the bot's shot the same stroke, darker and quieter. Wrong: a sustained violin note that outlasts the stroke (that is MS-5b's hum, not this cue), or the old electronic zap. Over-corrected: the stroke is shrill or louder than a disc shot.
- P-AUD-27 Rail beam hum: headphones, default volumes, `./play --host`, testbed, `bots = 2`. (1) Fire the railgun at a wall 30 m away, standing still: after the violin stroke, a low bowed hum sounds as long as the beam is drawn and fades out with it. (2) Fire, then jet sideways away from the beam at full speed: the hum fades within about 15 m and is gone before the beam vanishes. (3) Stand 3 m beside a beam a bot fires past you: its hum comes from the beam's side. Wrong: a hum that outlasts the drawn beam, a hum heard from 30 m away, or no hum on your own beam. (4) In a replay of that match, scrub back to just before a rail shot and play: no hum before the shot, the hum with the beam after it. Over-corrected: the hum masks footsteps, shots or the hit sounds within 5 m.
