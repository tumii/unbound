# PLAN-vgs-grab-call-line: V R <digit> "Grabbing in N s" for the capper

Status: ready
Pair: low
Backlog source: none (the developer's request in the planning session), quoted: "there is an even earlier exit, v-r-[num], just grabbing in num x 5 seconds."
Concept sources: guidance/unbound - gameplay.csv row 9 ",voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system"". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First of three plans from one request: this one (the line and the shared grab-call predicate), then `PLAN-vgs-grab-clock` (clock look, side letter, skull/flag marks) and `PLAN-vgs-grab-timing-points` (server grab-timing bonus). Both later plans need this one landed; they do not touch each other's files.

## Goal

A capper who knows only when, not where, can call the grab with three keys: V R 4 says "Grabbing in 20s" to the team and starts the offense clock. The plan also adds the one predicate that says whether a call announces a timed grab, so the client clock and the server's grab bonus (a later plan) read the same rule.

## Scope

- In: new voice line `k_grab_time` (time only, capper only); digits 0-9 on the capper's "VR" page say it; its clip in the three stand-in packs; offense voice timer for it with the row text "grab"; `voiceGrabCallSeconds` in `game/voice_rules.hpp`, used by the shell's timer fold.
- Out: any clock look change, the side letter, status marks (PLAN-vgs-grab-clock); any scoring (PLAN-vgs-grab-timing-points); new Kokoro synthesis (the clip is a copy, see Design); KEYS.md (the role-page digit rule there already covers it).

## Current state

- `unbound/game/voice_line.hpp`: `enum class VoiceLineId : std::uint8_t`, the enumerator value is the wire byte; last line `k_will_stay_on_flag` (46), `k_count` 47. `k_voice_lines` holds `{text, timed_text, shape, sample_file}` per line; `k_grab_exit` is `{"Grabbing, exit {d1}", "Grabbing, exit {d1}, in {s}s", k_direction_time, "grab_exit.wav"}`; `k_capper_incoming` is the only `k_time` line. `k_voice_time_step_s` = 5, `k_voice_time_steps` = 9.
- `unbound/game/voice_rules.hpp/.cpp`: `voiceCallWellFormed` (k_time: no directions, time_step 0..9), `voiceLineRoles` (capper bit: k_grab_route, k_grab_exit, k_will_capture, k_clear_enemy_stand, k_cover_me; `voice_rules.cpp` ~line 59), `voiceCallAllowed`, `voiceCallText` (`timed_text` when time_step >= 1, `{s}` = time_step * 5).
- `src/unbound/ui/voice_menu.cpp` `rolePage`: the capper case sets `RoleLines{k_will_capture, k_clear_enemy_stand, k_cover_me, nullopt, nullopt}` and adds the six direction pages (Q W E A S D). `if (lines.time_line.has_value()) addDigits(page, teamRadio(*lines.time_line));` already adds '0'..'9' for defense and on flag. The capper "VR" page has no digit row today; R, F and C are its other keys, so the digits are free. `voiceMenuPath` searches every role's tree, so "VR<d>" resolves for a capper line on its own. The tree comment in `voice_menu.hpp` lines 34-44 describes the capper page.
- `src/unbound/shell/voice_timers.hpp/.cpp`: `voiceTimerSide` (offense: k_grab_route, k_grab_exit; defense: k_capper_incoming); `foldTag` admits a timer when `voice_call`, `voiceCallWellFormed`, `time_step >= 1` and a side is set; duration `time_step * k_voice_time_step_s * 1e9`; `timerWhat` gives "<d2> to <d1>", "exit <d1>", else "incoming".
- Clips: `sounds/voice/standin_{deep,core,merc}/` hold 47 clips each; `grab_route.wav` and `grab_exit.wav` are byte-identical (`cmp` on standin_core). `tools/voice/generate_standin.py` `LINES` speaks "Grabbing!" for both; `generate_standin_test.py` `ShippedPacksTest` checks a clip per `LINES` stem in every pack. `sounds/BUILD.bazel` globs `voice/standin_*/*.wav`. `sounds/voice/README.md` says "47 clips each".
- Wire: `net/messages.cpp:1002` rejects a line byte `>= VoiceLineId::k_count`; voice lines are not in the snapshot or the replay format (`grep` of `sync/serialization.cpp`, `replay/`).

## Design

- `k_grab_time` is appended after `k_will_stay_on_flag` (wire byte 47; `k_count` becomes 48). Appending keeps every existing byte. Row: `{"Grabbing!", "Grabbing in {s}s", VoiceArgShape::k_time, "grab_time.wav"}`. Chat: "[VR4] Grabbing in 20s"; "[VR0] Grabbing!" (time 0 = no time, no timer). Menu digit row label: "Grabbing! [1-9: 5-45 s]" (existing voiceMenuView rule).
- Roles: capper only (it joins the capper list in `voiceLineRoles`).
- Menu: in `rolePage`'s capper case the `RoleLines` time_line becomes `VoiceLineId::k_grab_time`; nothing else in the builder changes. Update the tree comment (capper: "a digit says k_grab_time {digit}") and the `voiceMenuPath` example list ("VR4" {k_grab_time, team, radio, -, -, 4}).
- Shared predicate `voiceGrabCallSeconds` (voice_rules): set exactly for a well-formed k_grab_route, k_grab_exit or k_grab_time call with time_step >= 1, value time_step * k_voice_time_step_s. The shell's `foldTag` takes an offense timer's duration from it (and admits an offense timer exactly when it is set). The server's grab-call record in PLAN-vgs-grab-timing-points calls the same function. Defense timers keep their own check (k_capper_incoming, well-formed, time_step >= 1).
- `voiceTimerSide(k_grab_time)` = k_offense; `timerWhat` gives "grab" for it.
- Clip: each pack's `grab_time.wav` is a byte copy of that pack's `grab_exit.wav` (`cp`), which is what Kokoro would produce: the text is the same "Grabbing!". `LINES` gains `("grab_time", "Grabbing!")` after `will_stay_on_flag`, so a regeneration makes it too. README: "48 clips each".
- No new dependency edge. Wire: a new valid byte value, no layout change, so no snapshot version bump. The game version is cut at series end by the orchestrator.

### Public API sketch

```cpp
// unbound/game/voice_line.hpp
enum class VoiceLineId : std::uint8_t {
    // ... unchanged through k_will_stay_on_flag ...
    k_grab_time,  ///< capper: "Grabbing in {s}s"; appended, wire byte 47
    k_count,
};
/// \brief ... k_grab_route is k_two_directions_time, k_grab_exit k_direction_time, k_attack_via,
///   k_roaming and k_incoming_from k_direction, k_capper_incoming and k_grab_time k_time, every
///   other line k_none.
// row 47: {"Grabbing!", "Grabbing in {s}s", VoiceArgShape::k_time, "grab_time.wav"}

// unbound/game/voice_rules.hpp
/// \detail capper: k_grab_route, k_grab_exit, k_grab_time, k_will_capture, k_clear_enemy_stand,
///   k_cover_me. (rest unchanged)
[[nodiscard]] std::uint8_t voiceLineRoles(VoiceLineId line);

/// \brief The seconds until the flag grab `call` announces: time_step * k_voice_time_step_s
///   when voiceCallWellFormed(call), call.line is k_grab_route, k_grab_exit or k_grab_time and
///   time_step >= 1; nullopt for every other call (another line, time_step 0, a malformed call,
///   a line byte >= k_count). Audience and placement are not looked at. Pure.
/// \detail The one rule for "a timed grab call": the shell's offense voice timers and the
///   server's grab-call record both read it.
[[nodiscard]] std::optional<std::int64_t> voiceGrabCallSeconds(VoiceCall const& call);

/// voiceCallText examples gain: {k_grab_time, step 4} -> "Grabbing in 20s";
///   {k_grab_time, step 0} -> "Grabbing!".

// src/unbound/shell/voice_timers.hpp
/// \brief The box of `line`: k_offense for k_grab_route, k_grab_exit and k_grab_time,
///   k_defense for k_capper_incoming, nullopt for every other line. Pure.
[[nodiscard]] std::optional<VoiceTimerSide> voiceTimerSide(VoiceLineId line);
/// foldVoiceTimers \detail: a folded tag admits an offense timer exactly when it has
///   `voice_call` and voiceGrabCallSeconds(*voice_call) is set (duration that many seconds), a
///   defense timer exactly when voice_call is a well-formed k_capper_incoming with time_step >= 1
///   (duration time_step * k_voice_time_step_s s). Rules (1)-(4) unchanged.
/// voiceTimerRows \detail: what = ... "grab" for k_grab_time ... (rest unchanged)
```

`voice_menu.hpp`: the tree comment and the `voiceMenuPath` examples as in Design; no signature change.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/game/voice_line.hpp` | `//unbound/game:voice_line` | 464 |
| `unbound/game/voice_rules.hpp` | `//unbound/game:voice_rules` | 210 (inside the 464) |
| `src/unbound/ui/voice_menu.hpp` (comment only) | `//src/unbound/ui:voice_menu` | 104 |
| `src/unbound/shell/voice_timers.hpp` | `//src/unbound/shell:voice_timers` | 16 |

voice_line.hpp is the expensive one; both shared headers change in step 1 together, once, so later steps rebuild only ui and shell. Size: 9 text files plus 3 copied clips, 4 modules (game, ui, shell, assets/tools), about 40 coder turns.

### Derived data

- Voice packs: one new clip per stand-in pack (in scope). A player's own pack under `sounds/voice/<pack>/` lacks it and falls back to the stand-in (existing rule).
- Snapshot version, kernel hash, replays: untouched (voice lines are not serialized there).
- Game version: a joiner of an older build would refuse byte 47; the Hello's version check covers that once the orchestrator cuts the version at series end. Out of scope here.

## Acceptance criteria

- `VoiceLineId::k_grab_time` is the last enumerator before `k_count`; every earlier enumerator keeps its value (diff shows no reorder).
- `k_voice_lines[k_grab_time]` is `{"Grabbing!", "Grabbing in {s}s", k_time, "grab_time.wav"}`.
- `voiceLineRoles(k_grab_time)` is exactly the capper bit.
- On the "VR" page with role capper, each digit d in 0..9 says `{k_grab_time, k_team, k_radio, none, none, d}`; the page's other keys are unchanged.
- `voiceGrabCallSeconds` is defined once in `unbound/game/voice_rules.cpp`, and `shell/voice_timers.cpp` calls it for offense timers (grep).
- `sounds/voice/standin_{deep,core,merc}/grab_time.wav` exist and each is byte-identical to the same pack's `grab_exit.wav`; `LINES` ends with `("grab_time", "Grabbing!")`; README says 48 clips.
- `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check` and `check_docs_refs.py --check` pass.

## Test contract

- `voiceGrabCallSeconds`: each of k_grab_route (two different directions), k_grab_exit (one direction), k_grab_time (no direction) at time_step 1 gives 5 and at time_step k_voice_time_steps gives k_voice_time_steps * k_voice_time_step_s; time_step 0 gives nullopt for all three; time_step k_voice_time_steps + 1 (malformed) gives nullopt; k_capper_incoming at step 3 and any non-timed line give nullopt; a call with line byte k_count gives nullopt; a malformed shape (k_grab_time with a direction set) gives nullopt; audience and placement do not change the result.
- `voiceCallWellFormed` for k_grab_time: as every k_time line (time_step 0..k_voice_time_steps, no directions).
- `voiceCallText`: {k_grab_time, 4} is "Grabbing in 20s"; {k_grab_time, 0} is "Grabbing!".
- `voiceLineRoles` / `voiceCallAllowed`: k_grab_time is allowed for capper and refused for offense, defense, on flag, flex and nullopt.
- `stepVoiceMenu("VR", d, capper)`: say k_grab_time with time_step d for every digit; `voiceMenuPath` of that call is "VR<d>"; `voiceChatText` of step 4 is "[VR4] Grabbing in 20s"; `voiceMenuView("VR", capper)` has a digit row whose label is "Grabbing! [1-9: 5-45 s]". Digits on "VR" for offense still miss.
- `voiceTimerSide(k_grab_time)` is k_offense. `foldVoiceTimers` with a k_grab_time tag at time_step 2 admits an offense timer whose end - start is 10 s, and a time_step 0 tag admits none. `voiceTimerRows` gives what "grab".
- Wire: `decodeVoiceLine` accepts line byte k_count - 1 and rejects k_count (existing range rule, the new boundary).
- Packs: `generate_standin_test` `ShippedPacksTest` covers the new clip once `LINES` has it; `voice_samples` loading tests that count lines use `k_count`, not 47.
- Existing tests that pin the old table and must follow the new contract: `unbound/game/voice_rules_test.cc` (role table switch near line 108), `src/unbound/shell/voice_timers_test.cc` (the side loop near line 68: offense exactly for route and exit), `src/unbound/ui/voice_menu_test.cc` (capper page rows and digit misses).
- Smoke: `session/voice_lines_smoke_test.cc`-style: a ctf host with a capper agent routes `{k_grab_time, k_team, k_radio, none, none, 4}`; a teammate receives that VoiceDelivery and an enemy does not; an offense agent routing the same call is refused (no delivery).
- Do not test: the clip's audio content, the exact README wording.

## Playtest steps

None. The chat text, menu row, roles and timer admission are all in the test contract. The clock's look is PLAN-vgs-grab-clock's. P-VGS-07 step 8 ("On every role page, the digit row ... stays inside the menu box") already covers the capper's new digit row; it is unchanged.

## Sequencing

1. `voice_line.hpp` (enumerator, row, doc) and `voice_rules.hpp/.cpp` (`voiceLineRoles` capper case, `voiceGrabCallSeconds`, `voiceCallText` doc examples). Builds: the menu has no capper digits yet and the shell ignores the line until step 3.
2. `ui/voice_menu.cpp` capper time_line and `voice_menu.hpp` comments.
3. `shell/voice_timers.hpp/.cpp`: `voiceTimerSide`, `timerWhat`, offense admission and duration through `voiceGrabCallSeconds`.
4. Copy `grab_exit.wav` to `grab_time.wav` in each of the three packs; `LINES` entry; README count.

Disjoint from every other open plan except the two follow-ups named at the top, which start after this one lands.

## Open questions

None.
