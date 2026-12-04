# PLAN-vgs-lines: the full VGS line catalogue, parametric role lines on the wire, and the server's role rule

Status: ready
Pair: normal
Backlog source: docs/backlog/add-full-vgs.md (part 1 of 3, see "Out of scope / follow-ups")
Concept sources: guidance/unbound - gameplay.csv row ",voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system"". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today the voice system knows one line (Shazbot). This plan adds every line the draft names (basics, flag, taunt, compliment, the four CTF role sets) as data. It adds the direction and time arguments the role lines carry, sends them over the wire, and has the server refuse role lines from a player who does not hold that role. The menu that offers the lines comes in the next plan. Splitting here keeps the 280-target edit to `voice_line.hpp` in one small, API-additive step, so the menu plan later works inside `ui` and `shell`.

## Scope

- In:
  - `VoiceLineId` grows from 1 line to 47; `k_shazbot` stays byte 0.
  - `VoiceDirection` (six directions) and three trailing argument fields on `VoiceCall`.
  - A per-line argument shape (`VoiceArgShape`) in the catalogue.
  - A new leaf `//unbound/game:voice_rules` with `voiceCallWellFormed`, `voiceLineRoles`, `voiceCallAllowed` (the one predicate the server uses now and the client menu uses in the next plan) and `voiceCallText` (the chat text, arguments filled in).
  - The voice wire grows from 3 to 6 call bytes.
  - `GameServer::acceptsVoiceCall` refuses a malformed call and a role line the speaker may not say.
  - `ui::voiceChatText` uses `voiceCallText`.
  - The sample loader stays quiet for lines that have no recording.
- Out (non-goals):
  - Any menu change: tree, grid keys, bindings, Ready on W, role gating in the menu. That is plan 2.
  - The grid view and the HUD layout move. That is plan 3.
  - Recorded samples for the new lines (the backlog follow-up "investigate sources"). Every new line is silent and shows in chat only.
  - The on-screen timer follow-up.
  - Server checks on audience or placement per category (a flag line sent to all is harmless). Flag lines are accepted in every mode (developer decision).

## Current state

- `unbound/game/voice_line.hpp` (`//unbound/game:voice_line`, no deps, header only):
  - `enum class VoiceLineId : std::uint8_t { k_shazbot, k_count }`; `VoiceAudience {k_team, k_all, k_nearby, k_count}`; `VoicePlacement {k_radio, k_positional, k_count}`.
  - `struct VoiceCall { line, audience, placement; operator== = default }`; `VoiceDelivery {speaker, call}`.
  - `VoiceLineDescription {text, sample_file}`; `k_voice_lines` sized by `k_count` = `{{"Shazbot", "voice/shazbot.wav"}}`; `voiceLineDescription(line)`.
  - Hearing radius and rate constants. `voice_rate.hpp` depends on it.
- `unbound/game/player_role.hpp` (`//unbound/game:player_role`, dep `:game_mode`): `PlayerRole {k_flex, k_capper, k_offense, k_defense, k_on_flag}`, `k_player_role_count = 5`, `modeHasRoles` (CTF only).
- `src/unbound/net/messages.cpp:832-892`:
  - `putVoiceCall` writes line, audience and placement (one byte each); `getVoiceCall` throws on a byte >= its enum's `k_count`.
  - `k_voice_call_bytes = 3`, `k_voice_speaker_bytes = 8`.
  - `decodeVoiceCall` and `decodeVoiceLine` throw on truncation.
  - Header doc in `messages.hpp:466-479` states the 3-byte payload.
  - `docs/STATUS.md` "Current versions": "Wire: no protocol version". Replays (`src/unbound/replay`, `src/unbound/sync`) carry no voice data (grep finds none).
- `src/unbound/server/game_server.cpp:445`:
  - `acceptsVoiceCall` refuses a spectator, and refuses a positional or nearby call from a bodiless speaker.
  - `admitVoiceCall` calls it and then applies the rate limit.
  - `GameServer::agentRole(id)` (`game_server.hpp:508-510`) is nullopt when `!modeHasRoles(modeRules().kind)`, else the recorded role or `k_flex`.
- `src/unbound/ui/voice_menu.cpp`: `voiceChatText(call)` = "[" + path + "] " + `voiceLineDescription(call.line).text`; `session/voice_feed.cpp` builds the chat line from it.
- `src/unbound/app/voice_samples.cpp`: `loadVoiceSamples` opens `sounds_dir / sample_file` for every line and prints "[sound] voice line '<file>': missing" when it cannot.
  - `audio/sound_mixer.cpp:201-203` returns early for a line whose clip is null, so a line without a sample is silent.
  - `sounds/voice/` holds only `shazbot.wav`.
- Arrays sized by `VoiceLineId::k_count` (they grow with no edit): `audio/sound_types.hpp:172`, `audio/sound_mixer.hpp:157`, `k_voice_lines`.
- Tests touching these: `net/messages_test.cc` (voice cases at about 2078 and 2135 build a 3-byte payload), `server/game_server_voice_test.cc`, `ui/voice_menu_test.cc`, `session/voice_feed_test.cc`, `unbound/game/voice_rate_test.cc`.
- Issue `docs/issues/low-26-10-25-14-voice-local-play-delivery-untested.md` is in the area but is not closed here (it is about local-play delivery plumbing).

## Design

### Modules and files

| File | Change |
|---|---|
| `unbound/game/voice_line.hpp` | Enum grows; `VoiceDirection`, `VoiceArgShape`; three fields on `VoiceCall`; `shape` on `VoiceLineDescription`; table rewritten; time constants. Still header only, no deps. |
| `unbound/game/voice_rules.hpp`, `voice_rules.cpp` (new) | `voiceCallWellFormed`, `voiceLineRoles`, `voiceCallAllowed`, `voiceDirectionWord`, `voiceCallText`. |
| `unbound/game/BUILD.bazel` | `cc_library(name = "voice_rules", srcs = ["voice_rules.cpp"], hdrs = ["voice_rules.hpp"], deps = [":player_role", ":voice_line"], visibility like `:voice_line`)`. |
| `src/unbound/net/messages.cpp`, `messages.hpp` (doc only) | 6-byte call. |
| `src/unbound/server/game_server.cpp`, `game_server.hpp` (doc only), `server/BUILD.bazel` | `acceptsVoiceCall` adds the rule; dep `//unbound/game:voice_rules` on `:game_server`. |
| `src/unbound/ui/voice_menu.cpp`, `ui/BUILD.bazel` | `voiceChatText` uses `voiceCallText`; dep `//unbound/game:voice_rules` on `:voice_menu`. |
| `src/unbound/app/voice_samples.cpp` | An empty `sample_file` is skipped without a print. |

- New dependency edges: `game:voice_rules -> game:{player_role, voice_line}` (inside game); `server -> game` and `ui -> game` already exist in `scripts/dependency_rules.txt`.
- No sim, render or threading change. Not in the snapshot and not in replays.
- Wire change: both message types `k_voice_call` (42) and `k_voice_line` (43) carry 6 call bytes. There is no protocol version (STATUS "Current versions"), so old and new peers cannot exchange voice lines, which is accepted.

### Numbers

- Time step: `k_voice_time_step_s = 5` and `k_voice_time_steps = 9`, from the draft ("1: 5 seconds, 2: 10 seconds, ... 9: 45 seconds"). `time_step` n in 1..9 means 5·n s. `time_step` 0 on a timed line means "no time given" (developer decision, the menu's 0 key) and picks the line's untimed text.
- 47 lines: 1 Shazbot + 14 more basics + 6 flag + 5 taunt + 5 compliment + 5 capper + 4 offense + 5 defense + 2 on flag. Defense and on flag share three lines, which are counted once under defense.
- Direction words (draft): front, back, left, right, west, east. `direction` is the first key pressed and `direction2` the second (developer decision). For `k_grab_route` the first key is where the run goes ("to") and the second where it comes from ("from"): keys W then S give "Grabbing, back to front". The two must differ.

### Line catalogue (verbatim; enumerator order is the wire byte)

The draft's "Wohoo" is spelled "Woohoo" here. The menu path in the last column is for plan 2 and is not part of this plan's contract.

Templates: `{d1}` is the word of `direction`, `{d2}` the word of `direction2`, `{s}` the seconds. A timed line has two templates, "untimed text / timed text": time_step 0 uses the first and 1..9 the second.

| # | Enumerator | Text | Shape | Sample | Roles | Menu path (plan 2) |
|---|---|---|---|---|---|---|
| 0 | k_shazbot | Shazbot | none | voice/shazbot.wav | any | V?S |
| 1 | k_quiet | Quiet | none | "" | any | V?Q |
| 2 | k_wait | Wait | none | "" | any | V?W |
| 3 | k_move | Move | none | "" | any | V?E |
| 4 | k_oops | Oops | none | "" | any | V?R |
| 5 | k_thanks | Thanks | none | "" | any | V?T |
| 6 | k_anytime | Anytime | none | "" | any | V?A |
| 7 | k_dont_know | I don't know | none | "" | any | V?D |
| 8 | k_woohoo | Woohoo | none | "" | any | V?F |
| 9 | k_hi | Hi | none | "" | any | V?G |
| 10 | k_yes | Yes | none | "" | any | V?Z |
| 11 | k_no | No | none | "" | any | V?X |
| 12 | k_sorry | Sorry | none | "" | any | V?C |
| 13 | k_help | Help | none | "" | any | V?V |
| 14 | k_bye | Bye | none | "" | any | V?B |
| 15 | k_defend_our_flag | Defend our flag! | none | "" | any | VFD |
| 16 | k_have_flag | I have the flag! | none | "" | any | VFF |
| 17 | k_give_flag | Give me the flag! | none | "" | any | VFG |
| 18 | k_retrieve_flag | Retrieve our flag! | none | "" | any | VFR |
| 19 | k_flag_secure | Our flag is secure! | none | "" | any | VFS |
| 20 | k_take_flag | Take the flag from me! | none | "" | any | VFT |
| 21 | k_too_bad | Awww, that's too bad! | none | "" | any | VTA |
| 22 | k_best_you_can | Is that the best you can do? | none | "" | any | VTB |
| 23 | k_greatest | I am the greatest! | none | "" | any | VTG |
| 24 | k_graceful | THAT was graceful! | none | "" | any | VTT |
| 25 | k_when_learn | When will you learn? | none | "" | any | VTW |
| 26 | k_awesome | Awesome | none | "" | any | VCA |
| 27 | k_good_game | Good game | none | "" | any | VCG |
| 28 | k_nice_move | Nice move | none | "" | any | VCC |
| 29 | k_great_shot | Great shot | none | "" | any | VCS |
| 30 | k_you_rock | You rock! | none | "" | any | VCR |
| 31 | k_grab_route | Grabbing, {d2} to {d1} / Grabbing, {d2} to {d1}, in {s}s | two directions + time | "" | capper | VR to from n |
| 32 | k_grab_exit | Grabbing, exit {d1} / Grabbing, exit {d1}, in {s}s | direction + time | "" | capper | VR to n |
| 33 | k_will_capture | I will capture the enemy flag! | none | "" | capper | VRR |
| 34 | k_clear_enemy_stand | Clear the enemy flag stand! | none | "" | capper | VRF |
| 35 | k_cover_me | Cover me! | none | "" | capper | VRC |
| 36 | k_attack_via | Attacking via {d1} | direction | "" | offense | VR d |
| 37 | k_will_attack | I will attack! | none | "" | offense | VRR |
| 38 | k_grab_time_query | What is the flag-grab time? | none | "" | offense | VRF |
| 39 | k_enemy_stand_clear | Enemy stand is clear. | none | "" | offense | VRC |
| 40 | k_roaming | Roaming {d1} | direction | "" | defense | VR d |
| 41 | k_capper_incoming | Enemy capper incoming! / Enemy capper incoming in {s} seconds! | time | "" | defense, on flag | VR n |
| 42 | k_will_defend | I will defend! | none | "" | defense | VRR |
| 43 | k_spot_capper | Spot the enemy flag capper! | none | "" | defense, on flag | VRF |
| 44 | k_our_stand_clear | Our stand is clear. | none | "" | defense, on flag | VRC |
| 45 | k_incoming_from | Incoming from {d1} | direction | "" | on flag | VR d |
| 46 | k_will_stay_on_flag | I will stay on flag! | none | "" | on flag | VRR |

The texts live in `k_voice_lines`: `text` is the first (or only) template and `timed_text` the second. `timed_text` is empty for every line whose shape has no time. "Roles: any" means the line has no role gate.

### Public API sketch

`unbound/game/voice_line.hpp` (additions and changes; everything else stays):

```cpp
/// \brief One utterance of the voice-command system. The enumerator value is the wire byte;
///   values >= k_count are invalid. Order and texts: k_voice_lines.
enum class VoiceLineId : std::uint8_t {
    k_shazbot, k_quiet, k_wait, k_move, k_oops, k_thanks, k_anytime, k_dont_know, k_woohoo,
    k_hi, k_yes, k_no, k_sorry, k_help, k_bye,
    k_defend_our_flag, k_have_flag, k_give_flag, k_retrieve_flag, k_flag_secure, k_take_flag,
    k_too_bad, k_best_you_can, k_greatest, k_graceful, k_when_learn,
    k_awesome, k_good_game, k_nice_move, k_great_shot, k_you_rock,
    k_grab_route, k_grab_exit, k_will_capture, k_clear_enemy_stand, k_cover_me,
    k_attack_via, k_will_attack, k_grab_time_query, k_enemy_stand_clear,
    k_roaming, k_capper_incoming, k_will_defend, k_spot_capper, k_our_stand_clear,
    k_incoming_from, k_will_stay_on_flag,
    k_count,
};

/// \brief A direction a role line names. k_none: no direction. The enumerator value is the
///   wire byte; values >= k_count are invalid.
enum class VoiceDirection : std::uint8_t {
    k_none, k_front, k_back, k_left, k_right, k_west, k_east, k_count,
};

/// \brief Seconds per time step of a timed role line: time_step n means n * k_voice_time_step_s.
inline constexpr std::uint8_t k_voice_time_step_s = 5;
/// \brief The largest time step; a timed line takes 0 (no time given) .. k_voice_time_steps.
inline constexpr std::uint8_t k_voice_time_steps = 9;

/// \brief Which arguments a line takes.
enum class VoiceArgShape : std::uint8_t {
    k_none,               ///< no direction, no time
    k_direction,          ///< direction
    k_direction_time,     ///< direction, and time_step 0 .. k_voice_time_steps
    k_two_directions_time,///< direction, direction2 (different), time_step 0 .. k_voice_time_steps
    k_time,               ///< time_step 0 .. k_voice_time_steps
};

/// \brief One voice call: what is said, with which arguments, to whom, from where.
/// \detail The arguments trail so every positional {line, audience, placement} initializer
///   keeps compiling; voiceCallWellFormed (voice_rules.hpp) says which must be set.
struct VoiceCall {
    VoiceLineId line = VoiceLineId::k_shazbot;
    VoiceAudience audience = VoiceAudience::k_all;
    VoicePlacement placement = VoicePlacement::k_radio;
    VoiceDirection direction = VoiceDirection::k_none;   ///< first key's direction ("to" of k_grab_route)
    VoiceDirection direction2 = VoiceDirection::k_none;  ///< second key's direction ("from")
    std::uint8_t time_step = 0;                          ///< 0: no time given; 1 .. k_voice_time_steps
    bool operator==(VoiceCall const&) const = default;
};

/// \brief A line's texts, its argument shape and its sample file (relative to `sounds/`; empty:
///   no recording, the line is silent and shows in chat only).
/// \detail `text` is the full chat text of a k_none line, else the template voiceCallText fills
///   (`{d1}`, `{d2}`) when no time is given. `timed_text` is the template for time_step >= 1
///   (`{d1}`, `{d2}`, `{s}`); it is non-empty exactly for the shapes with a time.
struct VoiceLineDescription {
    std::string_view text;
    std::string_view timed_text;
    VoiceArgShape shape = VoiceArgShape::k_none;
    std::string_view sample_file;
};

/// \brief Every line by VoiceLineId (the catalogue table of PLAN-vgs-lines, verbatim): only
///   k_shazbot has a sample ("voice/shazbot.wav"); k_grab_route is k_two_directions_time,
///   k_grab_exit k_direction_time, k_attack_via, k_roaming and k_incoming_from k_direction,
///   k_capper_incoming k_time, every other line k_none.
inline constexpr std::array<VoiceLineDescription, static_cast<std::size_t>(VoiceLineId::k_count)>
    k_voice_lines{{ /* 47 rows */ }};
```

New `unbound/game/voice_rules.hpp`:

```cpp
/// \brief Whether `call`'s arguments match its line's shape. Pure.
/// \detail false when call.line >= k_count. Else, by voiceLineDescription(call.line).shape:
///   k_none: direction and direction2 k_none, time_step 0.
///   k_direction: direction in k_front..k_east, direction2 k_none, time_step 0.
///   k_direction_time: direction in k_front..k_east, direction2 k_none, time_step in
///     0..k_voice_time_steps.
///   k_two_directions_time: direction and direction2 in k_front..k_east and different,
///     time_step in 0..k_voice_time_steps.
///   k_time: direction and direction2 k_none, time_step in 0..k_voice_time_steps.
///   A direction byte >= VoiceDirection::k_count is never in k_front..k_east.
///   Audience and placement are not looked at.
[[nodiscard]] bool voiceCallWellFormed(VoiceCall const& call);

/// \brief The roles that may say `line`, as a bit set with bit (1 << PlayerRole value); 0 for a
///   line every player may say. Pure.
/// \pre line < VoiceLineId::k_count.
/// \detail capper: k_grab_route, k_grab_exit, k_will_capture, k_clear_enemy_stand, k_cover_me.
///   offense: k_attack_via, k_will_attack, k_grab_time_query, k_enemy_stand_clear.
///   defense: k_roaming, k_will_defend. on flag: k_incoming_from, k_will_stay_on_flag.
///   defense and on flag: k_capper_incoming, k_spot_capper, k_our_stand_clear. No line carries
///   the k_flex bit. Every other line: 0.
[[nodiscard]] std::uint8_t voiceLineRoles(VoiceLineId line);

/// \brief Whether a speaker playing `role` may say `call`: voiceCallWellFormed(call), and
///   either voiceLineRoles(call.line) == 0 or `role` is set and its bit is in it. Pure.
/// \detail `role` is GameServer::agentRole's value: nullopt in a mode without roles, so a role
///   line is refused there; k_flex never matches. The server's acceptsVoiceCall and the client
///   menu (next plan) both call this; neither restates it.
[[nodiscard]] bool voiceCallAllowed(VoiceCall const& call, std::optional<PlayerRole> role);

/// \brief The word of a direction: "front", "back", "left", "right", "west", "east"; "" for
///   k_none and for any value >= k_count. Pure.
[[nodiscard]] std::string_view voiceDirectionWord(VoiceDirection direction);

/// \brief The chat text of `call`: its line's `timed_text` when time_step >= 1, else its `text`,
///   with `{d1}` replaced by voiceDirectionWord(direction), `{d2}` by
///   voiceDirectionWord(direction2) and `{s}` by the decimal of time_step * k_voice_time_step_s.
///   A k_none line gives its text unchanged.
/// \pre voiceCallWellFormed(call).
/// \detail Examples (direction, direction2, time_step):
///   {k_grab_route, front, back, 4} -> "Grabbing, back to front, in 20s";
///   {k_grab_route, front, back, 0} -> "Grabbing, back to front";
///   {k_grab_exit, west, none, 2} -> "Grabbing, exit west, in 10s";
///   {k_grab_exit, west, none, 0} -> "Grabbing, exit west";
///   {k_attack_via, east} -> "Attacking via east";
///   {k_capper_incoming, step 9} -> "Enemy capper incoming in 45 seconds!";
///   {k_capper_incoming, step 0} -> "Enemy capper incoming!".
[[nodiscard]] std::string voiceCallText(VoiceCall const& call);
```

`src/unbound/net/messages.hpp` (doc changes; signatures unchanged):

```cpp
/// \brief A voice call, client -> server through net/reliable_stream. Payload after the type
///   byte: line, audience, placement, direction, direction2, time_step, one byte each (6 bytes).
std::vector<std::byte> encodeVoiceCall(VoiceCall const& call);
/// \brief A delivered voice line, server -> one recipient. Payload after the type byte: speaker
///   (8 bytes, little-endian), then the 6 call bytes as encodeVoiceCall.
std::vector<std::byte> encodeVoiceLine(VoiceDelivery const& delivery);
/// \brief The VoiceCall encodeVoiceCall wrote.
/// \detail Throws std::runtime_error on a datagram of another type, a payload shorter than 6
///   bytes, a line, audience, placement, direction or direction2 byte >= its enum's k_count, or a
///   time_step byte > k_voice_time_steps. Shape is not checked (a decoded call need not be
///   voiceCallWellFormed; the server refuses it). Bytes after the payload are ignored. Round
///   trip: decodeVoiceCall(encodeVoiceCall(c)) == c for every c whose bytes pass these checks.
VoiceCall decodeVoiceCall(std::vector<std::byte> const& datagram);
/// \brief The VoiceDelivery encodeVoiceLine wrote; the same rules with a payload of at least
///   8 + 6 bytes. Round trip identity for every delivery whose call bytes pass.
VoiceDelivery decodeVoiceLine(std::vector<std::byte> const& datagram);
```

`src/unbound/server/game_server.hpp` (doc change):

```cpp
/// \brief Whether `speaker` may say `call` now.
/// \detail false while teamOf(speaker) is k_spectator_team; false when
///   !voiceCallAllowed(call, agentRole(speaker)) (a malformed call; a role line in a mode
///   without roles, from k_flex, or from a role not in voiceLineRoles); false for a
///   k_positional placement or a k_nearby audience while `speaker` has no body; true otherwise.
[[nodiscard]] bool acceptsVoiceCall(std::uint64_t speaker, VoiceCall call) const;
```

`src/unbound/ui/voice_menu.hpp` `voiceChatText` doc: "... + voiceCallText(call)" in place of "voiceLineDescription(call.line).text"; the `\pre` becomes `voiceCallWellFormed(call)`.

`src/unbound/app/voice_samples.hpp`: `loadVoiceSamples` doc adds "a line whose sample_file is empty is left without a clip and prints nothing".

### Blast radius

| Header | Target | rdeps (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `unbound/game/voice_line.hpp` | `//unbound/game:voice_line` | 280 |
| `unbound/game/voice_rules.hpp` (new) | `//unbound/game:voice_rules` | new, a leaf |
| `src/unbound/net/messages.hpp` (doc) | `//src/unbound/net:messages` | 175 |
| `src/unbound/server/game_server.hpp` (doc) | `//src/unbound/server:game_server` | 104 |
| `src/unbound/ui/voice_menu.hpp` (doc) | `//src/unbound/ui:voice_menu` | 71 |
| `src/unbound/app/voice_samples.hpp` (doc) | `//src/unbound/app:voice_samples` | 8 |

- `voice_line.hpp` is the shared header. Its edit is step 1 on its own and only adds: new enumerators after `k_shazbot`, trailing struct fields with defaults, and one middle field (`shape`) in `VoiceLineDescription`, which only `k_voice_lines` initializes (checked by grep: no other aggregate init of `VoiceLineDescription`). Every existing caller compiles unchanged.
- The doc-only header edits are folded into the step that changes the matching `.cpp`.
- Size: 12 files (2 new), modules game, net, server, ui, app (5). The net, server, ui and app edits are each one function or one line, so this stays one plan; the alternative would leave a wire that carries arguments nobody checks. Expect about 60-90 coder turns.

### Derived data

- Snapshot version, kernel hash and replay format: untouched (voice is not in snapshots or replays).
- Wire: voice messages change size; there is no protocol version to bump (STATUS "Current versions").
- `sounds/`: no new files. `dist :data_sounds` is unchanged.
- HUD layouts, maps and hold tables: none.

## Acceptance criteria

1. `VoiceLineId::k_count` is 47, `k_shazbot` is 0, and the enumerator order, texts, shapes and sample files equal the catalogue table above (`unbound/game/voice_line.hpp`).
2. Only `k_shazbot` has a non-empty `sample_file`.
3. `//unbound/game:voice_rules` exists with deps `:player_role` and `:voice_line` only, and the four functions plus `voiceDirectionWord` of the sketch.
4. `voiceCallText` gives the seven example strings of its `\detail`.
5. `encodeVoiceCall` and `encodeVoiceLine` payloads are 6 and 14 bytes after the type byte; the decoders throw on a direction byte >= 7 or a time_step byte > 9.
6. `GameServer::acceptsVoiceCall` calls `voiceCallAllowed(call, agentRole(speaker))` and the rule is not restated anywhere else (grep `voiceLineRoles` hits only `voice_rules.*` and tests).
7. `ui::voiceChatText` uses `voiceCallText`.
8. A start with the current `sounds/` prints no "[sound] voice line" line (`app/voice_samples.cpp` skips empty `sample_file`).
9. `bazel build //...`, `tools/run_tests.sh`, `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `check_docs_refs.py --check` pass.

## Test contract

- `voiceCallWellFormed`:
  - For each shape, take one line of that shape and check:
    - a call with exactly the required arguments is true;
    - each missing argument gives false;
    - each extra argument gives false.
  - time_step boundaries 0, 9 and 10 on timed lines (true for 0 and 9); on untimed lines time_step 1 gives false.
  - Directions: `k_none` is never valid where a direction is required.
  - A direction value `k_count` cast in gives false.
  - `k_two_directions_time` with direction == direction2 gives false.
  - A line value >= `k_count` gives false.
  - Audience and placement variations do not change the result.
- `voiceLineRoles`:
  - Every line of the catalogue maps to the role set its "Roles" column names ("any" = 0).
  - No line has the `k_flex` bit.
  - Assert this as a relation (the bit of each named role), not as literal masks.
- `voiceCallAllowed`:
  - For each `PlayerRole` and nullopt:
    - a "any" line is allowed (well-formed);
    - each role line is allowed only for the roles in its set;
    - nullopt and `k_flex` refuse every role line.
  - A malformed call is refused for every role.
- `voiceDirectionWord`: the six words; "" for `k_none` and for `k_count`.
- `voiceCallText`:
  - The seven examples.
  - For every line of shape none, the text equals `voiceLineDescription(line).text`.
  - For every timed line, time_step 0 gives a text that has no digit, and each time_step 1..9 gives one containing its seconds.
  - For every direction-bearing shape, each direction's word appears.
  - The seconds relation: 5·n for n = 1 and 9.
- `encodeVoiceCall`/`decodeVoiceCall`, `encodeVoiceLine`/`decodeVoiceLine`:
  - Round trip over every line × a sample of argument values (including the zero arguments).
  - Throws: a payload of 5 bytes, a direction byte 7, a direction2 byte 7, a time_step byte 10.
  - Accepts time_step 0 and 9, and direction 6.
  - A decoded malformed-shape call does not throw.
- `GameServer::acceptsVoiceCall`, `admitVoiceCall`:
  - In CTF:
    - capper says `k_grab_route` (well-formed): accepted;
    - offense says the same: refused (and `admitVoiceCall` gives `k_refused` and records nothing, so the rate state is unchanged);
    - `k_flex` refused;
    - defense and on flag both accepted for `k_capper_incoming`.
  - In TDM, the same role line from any player: refused.
  - Shazbot and a basics line are accepted in both modes.
  - A malformed call is refused.
  - The existing spectator and bodiless rules still hold.
- `ui::voiceChatText`: a parametric call gives "[...] " + `voiceCallText` when it has a menu path; with no path (all new lines, until plan 2) the text alone.
- `loadVoiceSamples`: against a temporary directory holding only `voice/shazbot.wav`, entry 0 has a clip and every other entry is empty.
- Smoke: in a `GameHost` CTF session with two joiners on one team (capper and offense), the capper's `routeVoiceCall` of {`k_grab_exit`, team, radio, west, step 2} reaches the teammate as a `VoiceDelivery` whose `voiceChatLine` text is "Grabbing, exit west, in 10s". The offense player's identical call reaches nobody.
- `k_voice_lines`: every line has non-empty text; a non-empty `sample_file` ends in `.wav`; only `k_shazbot` has one. This replaces `voice_rate_test.cc`'s `EveryLineHasTextAndAWavSample`.
- Do not test: the position of a line inside the enum beyond `k_shazbot == 0`, the numeric values of the time constants (use the relation), the hearing radius or rate constants.

## Playtest steps

None. No line is reachable from the menu until plan 2, which brings its own `P-VGS` steps (next free number: `P-VGS-07`).

## Sequencing

1. `unbound/game/voice_line.hpp`: enum, `VoiceDirection`, time constants, `VoiceArgShape`, the `VoiceCall` fields, `VoiceLineDescription::shape`, and the 47-row table. Commit on its own (280 rdeps). The tree builds: every caller compiles unchanged, and `messages.cpp` still encodes 3 bytes, which round-trips calls without arguments.
   - One existing test pins the old contract: `unbound/game/voice_rate_test.cc` `VoiceLineDescriptionTest.EveryLineHasTextAndAWavSample` requires a sample for every line. The coder rewrites it in this step, following the contract change, to "every line has non-empty text; a non-empty `sample_file` ends in `.wav`; only `k_shazbot` has one", and lists it under "Tests I rewrote or deleted". The step then stays green.
2. `unbound/game/voice_rules.{hpp,cpp}` and its BUILD target.
3. `net/messages.cpp` plus the `messages.hpp` docs: 6-byte call and the new decode checks.
4. `server/game_server.cpp` plus the `.hpp` doc and BUILD dep: `acceptsVoiceCall` uses `voiceCallAllowed`.
5. `ui/voice_menu.cpp` (`voiceChatText`) plus the `.hpp` doc and BUILD dep; `app/voice_samples.cpp` plus the `.hpp` doc.

- Steps 3-5 are independent of each other after step 2.
- Conflicts with other plans: any plan touching `voice_line.hpp`, `messages.cpp` or `game_server.cpp` conflicts. Plan 2 (vgs-menu) must start after this one lands.

## Out of scope / follow-ups

Developer decisions (2026-12-04) that belong to the next plans:

- **Plan 2a, PLAN-vgs-grid-keys** (pair low): the 15 grid bindings and the key-to-letter function. **Plan 2b, PLAN-vgs-menu** (pair normal): the tree, the routing and the poll hint.
  - The grid menu tree over canonical keys: the top row Q W E R T, middle A S D F G, bottom Z X C V B.
  - Bindings `bind_voice_top_1..5`, `bind_voice_mid_1..5` and `bind_voice_bot_1..5` default to those letters. A pressed key maps to the canonical letter of the first grid binding it matches. The top-row digits 1-9 are fixed time keys. Y and N stay fixed vote keys.
  - The chat path shows canonical letters whatever the speaker's binds.
  - Top level: V vicinity (nearby, positional), G global (all, radio), B basics (team, radio), F flag (team, radio; in every mode), R role (team, radio), C compliment (all, radio), T taunt (all, radio), Y and N vote, and **W Ready/Unready** (moved off R).
  - R is shown only when the mode has roles, the funnel role is set and it is not Flex. Its visibility uses `voiceCallAllowed`.
  - The capper sub-tree: VR to (a direction key W S A D Q E), then either a "from" direction (the other five; the "to" key is not shown) followed by a digit, or a digit. The digits are 0 (no time) and 1-9. The other roles: VR d leaf; VR digit leaf, 0-9 (defense and on flag).
  - `RoutingState::voice_menu` becomes the typed path. `VoiceMenuView` cells carry the canonical letter, the bound key's label and the line label. Digits fold into one cell "1-9".
- **Plan 3, PLAN-vgs-grid-view** (pair art-ultra).
  - Draw the open menu as a 3×5 keyboard grid ("[Q] Quiet [W] Wait ..."), with the digit cell under it.
  - Move the default `voice_menu` element to the screen's left edge at the usual margin.
  - Raise the bottom of the left speed bar so the menu fits below it, and raise the right speed bar the same amount.
  - Check at 720p and 1080p; update P-HUD-38's "Press V" line.
- Recorded samples for lines 1-46 (backlog follow-up). Adding one is a `sample_file` edit plus a WAV in `sounds/voice/`.
- The on-screen timer for offense and defense times (backlog follow-up; it needs the parametric calls this plan adds).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (47 = 1+14+6+5+5+5+4+5+2; payload 6 and 8+6).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; no probe needed; derived data listed.
- [x] Playtest and issue IDs exist or are free; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (voice_rules is a leaf over two game leaves).
- [x] Blast radius filled in; the shared-header edit is step 1 on its own; 12 files, about 60-90 turns. There are five modules, and the reason is stated above.
- [x] Simulation invariants untouched (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
