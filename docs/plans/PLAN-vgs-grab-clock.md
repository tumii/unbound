# PLAN-vgs-grab-clock: voice clock phases, no side letter, capper dead/flag marks

Status: ready
Pair: normal (the look is fully specified in pixels and colours below and most of the work is timing logic in a pure function; `art-ultra` would fit if the developer wants the look judged by the ultra critic)
Backlog source: none (the developer's request in the planning session), quoted: "the clock shall become thick and bright 5s before the grab and blink for 3s before and after the 0 before fading; what is the ZERO before the countdown (is that the player number? what does it do there?) => remove. if the capper is DEAD, draw the skull symbol next to their name in the clock. if the capper already has the flag, draw the flag symbol next to their name in the clock"
Concept sources: guidance/unbound - gameplay.csv row 9 ",voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system"". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second of three plans: runs after `PLAN-vgs-grab-call-line` has landed (it touches `shell/voice_timers.*` too). Independent of `PLAN-vgs-grab-timing-points` (disjoint files).

## Goal

The offense clock tells the team at a glance that the grab is about to happen and whether it still can: the row turns bold white 5 s before the zero, blinks from 3 s before to 3 s after it, and shows a skull when the capper is dead or the flag when they already carry it. The "O"/"D" side letter, which reads as a zero in front of the countdown, goes.

## Scope

- In: timer phases (normal, bright, blinking, fading) computed in `shell::voiceTimerRows`; rows live until blink-after plus fade; the fold's expiry rule follows; side letters removed from both boxes; a status mark cell (skull / carried flag) in the offense box; drawing in `render/hud.cpp`; `app/main.cpp` wiring; the scene viewer's `--voice-timer` grammar and `vgs_timers.sh` shots for the new looks.
- Out: marks in the defense box (the draft names the capper only); any sound cue at zero; any scoring (PLAN-vgs-grab-timing-points); changing the box placement in `configs/default.hud.cfg`.

## Current state

- `src/unbound/render/view_state.hpp:232` `struct HudVoiceTimer {speaker, speaker_name, what, remaining_ns, alpha}`; `HudState::offense_timers` / `defense_timers`. view_state.hpp already includes `render/spectator_row.hpp`, whose `enum class SpectatorStatus : std::uint8_t { k_none, k_dead, k_flag }` the spectator rows use.
- `src/unbound/shell/voice_timers.hpp/.cpp` (after PLAN-vgs-grab-call-line): `k_voice_timer_rows` 2, `k_voice_timer_fade_ns` 1 s; `foldVoiceTimers` rule (1) drops timers with `end_ns <= s` on each admission; `voiceTimerRows(state, side, now_ns, name_of)` gives a row while `now_ns < end_ns + k_voice_timer_fade_ns`, alpha 1 then a linear fade.
- `src/unbound/render/hud.cpp:2239` `drawVoiceTimersElement`: box fill and outline at the largest row alpha; side letter "O"/"D" at `rect.x + pad` in the border colour (white when `border_px` is 0); text start = pad + letter width + 6 px gap; per row seconds right-aligned (`ceil(remaining_ns / 1e9)` + "s", "0s" when <= 0), `what` 6 px left of them, the name from the text start, both cut by `render::fitTextWithEllipsis`; all text white at the row's alpha. Pitch `font_px + 3`, pad 4. The contract text is in `render/hud.hpp` lines 178-189 (drawHudLayout's Doxygen).
- Glyphs: `render/hud.hpp:264` `drawSkullSymbol(draw_list, center, size_px, color)`; `hud.hpp:295` `drawOverviewFlagSymbol(draw_list, base, height_px, scale, team_effect, filled, alpha)`. The spectator row draws the flag with `flag_h = h * 0.6`, base `(cx - flag_h * 0.375, cy + flag_h * 0.5)`, colour `paletteTeam(palette, flag_team).effect` (hud.cpp ~2381).
- Dead / carrier rule used by the spectator rows (`ui/spectator_rows.cpp` makeRow): no body with that id in the agent list means dead; a flag with `live.phase == k_carried && live.holder == id` means carrier, `flag_team = spawn.team_id`.
- `src/unbound/app/main.cpp:2297` fills the two lists with `voiceTimerRows(shell.voice_timers, side, frame.epoch_now_ns, name_for)`; in scope there: `local_view` (`view->local`, `has_body`), `snapshot` (`local_view.state`), `bots` (`*view->others`), `flags` (`*view->flags`).
- Scene viewer: `tools/scene_viewer/scene_script.hpp:479` documents `--voice-timer <offense|defense>:<name>:<what>:<seconds>` (exactly four fields; seconds 0..45; 0 means alpha 0.5); `scene_script.cpp:137` `parseVoiceTimer`; `tools/scene_viewer/scenes/vgs_timers.sh` shoots six scenes at 1280x720 and 1920x1080.
- Status: `docs/status/presentation.md` (HUD paragraph, "Type `voice_timers` ...") describes the side letter; the orchestrator updates it.
- Playtest: `P-VGS-13` describes rows as "O <host> back to front 20s".

## Design

Phases of one timer with end E (all in ns, `now` on the session's epoch clock), constants in `shell/voice_timers.hpp`:

| Constant | Value | Source |
|---|---|---|
| `k_voice_timer_bright_ns` | 5'000'000'000 | draft: "thick and bright 5s before the grab" |
| `k_voice_timer_blink_ns` | 3'000'000'000 | draft: "blink for 3s before and after the 0" |
| `k_voice_timer_blink_half_ns` | 250'000'000 | developer's choice: 2 Hz, 250 ms on / 250 ms dim |
| `k_voice_timer_fade_ns` | 1'000'000'000 | existing |

- Row exists while `now < E + blink + fade`.
- `bright = (E - now) <= bright_ns` (true through blink and fade).
- `blink_off`: for `E - blink <= now < E + blink`, `k = (now - (E - blink)) / blink_half` (integer division), `blink_off = k` odd; false outside. So each window starts "on", the zero itself falls on an "on" half (k = 12), the last half before E + blink is "off" (k = 23).
- `alpha` = 1 while `now < E + blink`, then `1 - (now - E - blink) / fade` in (0, 1].
- `remaining_ns = E - now` (unchanged meaning; <= 0 after the zero, drawn "0s").
- Fold rule (1) becomes: a timer with `end_ns + k_voice_timer_blink_ns + k_voice_timer_fade_ns <= s` leaves, so a row blinking after its zero is not dropped by another speaker's call.
- Marks, offense rows only: `voiceTimerRows` takes `mark_of(speaker)` and copies its status and flag team into the row; defense rows have `k_none` and `mark_of` is not called for them. `voiceTimerMark(has_body, flags, speaker)`: `k_dead` when `!has_body`; else `k_flag` with the team of the first flag (in `flags` order) with `live.phase == k_carried && live.holder == speaker`; else `k_none`. main.cpp's `has_body` for a speaker: `local_view.has_body && snapshot.spawn.agent_id == speaker`, or any `bots` entry with that `spawn.agent_id`. This is the spectator rows' rule.
- Drawing (`drawVoiceTimersElement`), every size and both boxes:
  - No side letter in either box.
  - Offense box: a mark cell `font_px` wide at `rect.x + pad`; the name starts at `rect.x + pad + font_px + 6`. Defense box: the name starts at `rect.x + pad`. Seconds, `what` and the ellipsis rules are unchanged apart from that text start.
  - Text colour: `bright` → white (255,255,255); else light grey (200,200,200). Text alpha = `row.alpha * (blink_off ? 0.3 : 1)` (0.3: developer's choice). The mark draws at the same alpha.
  - `bright` text is faux-bold: each of name, what and seconds is drawn twice, at x and x + 1 px; the seconds' right alignment uses width + 1 so the bold seconds end at `right`.
  - Skull: `drawSkullSymbol` centred in the mark cell (cell centre x, `y + font_px / 2`), size `0.8 * font_px`, in the row's text colour and alpha. Flag: `drawOverviewFlagSymbol`, height `0.9 * font_px`, base `(cx - 0.375 * h, cy + 0.5 * h)`, scale 1, `paletteTeam(palette, flag_team).effect`, filled, at the row's text alpha.
  - Box fill and outline: unchanged (largest row alpha; blinking does not flicker the box).
- Dependencies: `//src/unbound/shell:voice_timers` gains `//unbound/state:flag` (shell → state is allowed, `scripts/dependency_rules.txt` line 634) and `//src/unbound/render:spectator_row` (allowed, line 642). No new module edge.
- Scene viewer: `--voice-timer <side>:<name>:<what>:<seconds>[:<marks>]`; `marks` is a comma-separated list of distinct tokens from `bright`, `dim`, `dead`, `flag<t>` (t one digit 0..k_max_teams). `bright` sets `bright`, `dim` sets `blink_off`, `dead` sets `mark = k_dead`, `flag<t>` sets `mark = k_flag` and `flag_team = t`. Errors (exit 2, "invalid --voice-timer '<v>'"): an empty marks field, an unknown or repeated token, `dead` with a `flag<t>`, t out of range, more than five fields. Without marks a row is as today (not bright, not dim, no mark).

### Public API sketch

```cpp
// src/unbound/render/view_state.hpp
/// \brief One voice-timer row as the HUD draws it (shell::voiceTimerRows).
struct HudVoiceTimer {
    std::uint64_t speaker = 0;
    std::string speaker_name;       ///< the roster name; may be empty
    std::string what;               ///< "back to front", "exit west", "grab", "incoming"
    std::int64_t remaining_ns = 0;  ///< end - now: > 0 counting, <= 0 after the zero
    float alpha = 1.0f;             ///< 1 until the fade, then down to 0 over the fade
    bool bright = false;            ///< drawn bold and white (the last seconds and after)
    bool blink_off = false;         ///< this blink half draws the row's text dimmed
    SpectatorStatus mark = SpectatorStatus::k_none;  ///< the speaker's skull or carried flag
    std::uint8_t flag_team = 0;     ///< the carried flag's team; meaningful only for k_flag
    bool operator==(HudVoiceTimer const&) const = default;
};

// src/unbound/shell/voice_timers.hpp
/// \brief How long before its zero a row turns bright, ns.
inline constexpr std::int64_t k_voice_timer_bright_ns = 5'000'000'000;
/// \brief How long before and after its zero a row blinks, ns.
inline constexpr std::int64_t k_voice_timer_blink_ns = 3'000'000'000;
/// \brief One blink half (on or dim), ns.
inline constexpr std::int64_t k_voice_timer_blink_half_ns = 250'000'000;
/// \brief How long a row fades after its blink ends, ns.
inline constexpr std::int64_t k_voice_timer_fade_ns = 1'000'000'000;

/// \brief The status mark of a timer's speaker.
struct VoiceTimerMark {
    render::SpectatorStatus status = render::SpectatorStatus::k_none;
    std::uint8_t flag_team = 0;  ///< meaningful only for k_flag
    bool operator==(VoiceTimerMark const&) const = default;
};

/// \brief The mark of `speaker`: {k_dead, 0} when !has_body; else {k_flag, spawn.team_id of the
///   first flag of `flags` whose live.phase is k_carried and live.holder == speaker}; else
///   {k_none, 0}. A flag in any other phase never marks, whatever its holder field. Pure.
/// \detail has_body: whether the client's world holds a body with that agent id (the
///   spectator rows' "dead" rule).
[[nodiscard]] VoiceTimerMark voiceTimerMark(bool has_body, std::span<FlagState const> flags,
                                            std::uint64_t speaker);

/// foldVoiceTimers \detail rule (1) becomes: every timer with
///   end_ns + k_voice_timer_blink_ns + k_voice_timer_fade_ns <= s leaves. (rest unchanged)

/// \brief The rows of `side` at `now_ns`, soonest end first (admission order on a tie). Pure.
/// \detail One row per timer with now_ns < end_ns + k_voice_timer_blink_ns +
///   k_voice_timer_fade_ns: speaker; speaker_name = name_of(speaker); what as before ("grab" for
///   k_grab_time); remaining_ns = end_ns - now_ns; bright = remaining_ns <=
///   k_voice_timer_bright_ns; blink_off = for end_ns - k_voice_timer_blink_ns <= now_ns <
///   end_ns + k_voice_timer_blink_ns, ((now_ns - (end_ns - k_voice_timer_blink_ns)) /
///   k_voice_timer_blink_half_ns) is odd (integer division), else false; alpha = 1 while now_ns <
///   end_ns + k_voice_timer_blink_ns, else 1 - (now_ns - end_ns - k_voice_timer_blink_ns) /
///   k_voice_timer_fade_ns. k_offense rows: mark and flag_team from mark_of(speaker), called
///   once per row; k_defense rows: k_none and 0, mark_of not called.
/// \pre now_ns and the timers' stamps are on the same clock (the session's nowNs epoch).
[[nodiscard]] std::vector<HudVoiceTimer> voiceTimerRows(
    VoiceTimerState const& state, VoiceTimerSide side, std::int64_t now_ns,
    std::function<std::string(std::uint64_t)> const& name_of,
    std::function<VoiceTimerMark(std::uint64_t)> const& mark_of);
```

`render/hud.hpp` drawHudLayout's `voice_timers` paragraph is rewritten to the drawing rules in Design (no side letter; offense mark cell; grey/white; faux bold; dim 0.3 on `blink_off`; skull and flag geometry). `tools/scene_viewer/scene_script.hpp` `offense_timers` doc takes the grammar in Design.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/render/view_state.hpp` | `//src/unbound/render:api` | 286 |
| `src/unbound/render/hud.hpp` (doc only) | `//src/unbound/render:hud` | 22 |
| `src/unbound/shell/voice_timers.hpp` | `//src/unbound/shell:voice_timers` | 16 |
| `tools/scene_viewer/scene_script.hpp` | `//tools/scene_viewer:scene_script` | 54 |

view_state.hpp gets four defaulted fields, in step 1 on its own; the struct stays aggregate and every existing initializer still compiles. Size: 11 files (view_state.hpp, voice_timers.hpp/.cpp, shell BUILD, hud.hpp, hud.cpp, main.cpp, scene_script.hpp/.cpp, vgs_timers.sh, plus the app BUILD only if a dep is missing), modules render, shell, app, tools/scene_viewer. That is more than three modules, but app and the scene viewer each get only a call-site or parser change. About 80 coder turns.

### Derived data

None. No snapshot, wire, kernel, layout or HUD config change: `configs/default.hud.cfg` and `defaultHudLines()` keep their elements and sizes. A shorter text area in the offense box (mark cell `font_px` instead of the letter width) only moves where `fitTextWithEllipsis` cuts.

## Acceptance criteria

- `drawVoiceTimersElement` draws no "O" or "D" (grep: neither literal remains in it).
- `voiceTimerRows` implements the phase table exactly. For a timer with any end E the boundaries hold: bright from E - 5 s inclusive; blink window [E - 3 s, E + 3 s); the row disappears at E + 4 s.
- Only offense rows carry marks; `voiceTimerMark` is the one place the dead/carrier rule is evaluated for the clock (main.cpp only computes `has_body`).
- `vgs_timers.sh` adds the shots `phases`, `blink_dim` and `marks` (flags as in Test contract) at both sizes, and the existing six still run.
- `tools/run_tests.sh` and the four merge-gate scripts pass.

## Test contract

- `voiceTimerRows`, one timer at E (from a k_grab_time tag at time_step 4, so E = start + 20 s); sample `now` at:
  - E - 5 s - 1: bright false, blink_off false, alpha 1. E - 5 s: bright true.
  - E - 3 s - 1: blink_off false. E - 3 s: blink_off false. E - 3 s + 250 ms - 1: false. E - 3 s + 250 ms: true. E - 3 s + 500 ms: false.
  - E: blink_off false, remaining_ns 0, bright true, alpha 1. E + 3 s - 1: blink_off true, alpha 1. E + 3 s: blink_off false, alpha 1.
  - E + 3 s + 500 ms: alpha 0.5 (within 1e-6). E + 4 s - 1: a row with alpha > 0 and < 0.001. E + 4 s: no row.
  - Relations, not literals: these use the four constants by name, so a test reads `E - k_voice_timer_bright_ns`, not "15 s".
- Marks: offense rows take `mark_of(speaker)`'s status and team; a counting `mark_of` is called once per offense row and never for defense rows; defense rows are k_none / 0.
- `voiceTimerMark`: !has_body with no flags → k_dead; !has_body while a flag is k_carried by the speaker → k_dead (dead wins); has_body, no flags → k_none; has_body, a k_carried flag held by another id → k_none; has_body, a k_dropped flag whose holder field equals the speaker → k_none; has_body, two carried flags, the speaker holds the second → k_flag with the second's team.
- `foldVoiceTimers`: speaker A's timer ending at E; speaker B admitted at E + 3 s + 1 s - 1 → A stays (two rows); admitted at E + 4 s → A leaves. Rules (2)-(4) as before.
- `parseVoiceTimer` (through the scene script parser): `offense:a:grab:4:bright,dead` → bright, mark k_dead; `offense:a:grab:4:dim,flag2` → blink_off, k_flag, flag_team 2; four fields → as today; errors (exit 2 message) for `offense:a:grab:4:` (empty marks), `...:4:shiny`, `...:4:bright,bright`, `...:4:dead,flag2`, `...:4:flag5` (t > k_max_teams), `...:4:bright:x` (six fields).
- Smoke (the app's sequence, without the app): a chat ring with one ChatLineTag carrying a k_grab_time call at time_step 1 from agent 7 is folded; `voiceTimerRows(k_offense, start + 1 s, name_of, mark_of)` with `mark_of = voiceTimerMark(true, flags, id)` (agent 7 alive, no flag carried) gives one row, bright (4 s left), mark k_none; the same at start + 2 s with `has_body` false gives mark k_dead; with a k_carried flag of team 2 held by 7 and `has_body` true gives k_flag, flag_team 2.
- Do not test: the pixel geometry or colours of `drawVoiceTimersElement` (the art critic judges the `vgs_timers.sh` batch), the 0.3 dim factor, the grey value.

## Playtest steps

`P-VGS-17` (supersedes `P-VGS-13`; the orchestrator deletes P-VGS-13): Voice clock (listen host `./play --host`, ctf, a second `./play --connect 127.0.0.1` on the same team, a third client on the other team; 3D; 1280x720 windowed, then borderless 1920x1080; fresh `UNBOUND_CONFIG_DIR` so the shipped HUD set installs):
  1. Host picks capper, presses V R 2. Correct: both teammates see a box under the score, left, with one row "<host> grab 10s", no letter before the name. Light grey for the first 5 s, then bold white; from "3s" the row blinks about twice a second until 3 s after it shows "0s", then fades out within about a second. The other team sees nothing.
  2. Host V R W S 4, then V R Q 2 within those 20 s: the row is replaced ("exit west 10s"), still one row.
  3. Joiner picks defense, V R 3: a box right of centre, "<joiner> incoming 15s", no letter, no mark cell; both boxes at once.
  4. Joiner switches to capper and calls V R 4, then dies (fall or `/kill`) during the count. Correct on the host: a white skull left of the joiner's name within a second of the death, blinking with the row near zero. The joiner respawns before the zero: the skull goes.
  5. Host calls V R 6 and grabs the enemy flag before the zero. Correct on the joiner: a small flag in the enemy team's colour left of the host's name, staying until the row fades.
  6. Wrong: an "O" or "D" anywhere in the boxes; the blink so fast or so dim the seconds cannot be read; the box frame flickering with the blink; a skull on a living capper or a flag on a capper who has none; a mark in the defense box. Over-corrected: the bold so heavy that the name runs into the call at 1280x720; the bright row as loud as the score.

## Sequencing

1. `render/view_state.hpp`: the four `HudVoiceTimer` fields. Builds alone.
2. `shell/voice_timers.hpp/.cpp` and its BUILD deps: constants, `VoiceTimerMark`, `voiceTimerMark`, the new `voiceTimerRows` signature and phases, fold rule (1). `app/main.cpp` passes the `mark_of` lambda in the same step so the tree stays green.
3. `render/hud.cpp` drawing and `render/hud.hpp` doc.
4. `tools/scene_viewer/scene_script.hpp/.cpp` grammar; `vgs_timers.sh`: header comment lists the new shots; `phases` = `--voice-timer "offense:tumi:grab:20" --voice-timer "offense:Larkspur:back to front:4:bright" --voice-timer "defense:Mags:incoming:15"`; `blink_dim` = `--voice-timer "offense:tumi:grab:2:bright,dim"`; `marks` = `--voice-timer "offense:tumi:grab:4:bright,dead" --voice-timer "offense:Larkspur:exit west:15:flag2" --voice-timer "defense:Mags:incoming:15"` (ego team 1, so flag 2 is the enemy's).

Not parallel with PLAN-vgs-grab-call-line (same shell files); parallel with PLAN-vgs-grab-timing-points.

## Open questions

None.
