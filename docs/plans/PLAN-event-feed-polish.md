# PLAN-event-feed-polish: event window placement, weapon-coloured kills, "dropped the flag", team-coloured "flag"

Status: ready
High pair: no
Sequence: 8 of 12 from `polishing-and-overcharge.md` (after PLAN-minimap-symbols).
Backlog source: docs/backlog/polishing-and-overcharge.md ("event window placement top y be only some percent below the bottom y of the score window, its bottom y still above the speedbar y top (for very small resolutions this will overlap by default, but the user can change. optimize for 1080p); event window kill messages shall color the weapon used in their respective color; event message missing: N dropped the flag; event message coloring: always just write flag (not enemy,...), but color the flag in the team color")
Concept sources: csvs/unbound - hud.csv event/kill feed row; csvs/unbound - gametypes.csv ctf row.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The right-hand event feed becomes readable at a glance: it sits directly under the score bar's height and ends above the speed bar, the killing weapon is printed in that weapon's projectile colour, flag lines say just "flag" with the word in the flag's team colour, and a drop or throw finally produces a line.

## Scope

- In: default `eventlog` rect; segment tints (projectile colour, team colour) through `ui::TextSegment` -> `HudTextSegment::color`; new `MatchEventKind::k_flag_dropped` from `FlagEventKind::k_dropped`/`k_thrown`; event-log texts; wire format bump.
- Out: the centre announcement texts (`ui/flag_announcement.hpp` keeps "your/enemy" — follow-up if wanted), the score bar's wording (ISSUES "CTF HUD leftovers" (a)), sounds for drops, migrating personal `*.hud.cfg` files (user data), resolution-relative HUD units (ISSUES "HUD elements are absolute pixels").

## Current state

- `configs/default.hud.cfg` and `render/hud_layout.cpp` `defaultHudLines`: `type=score anchor=top offset=0,8 size=440,56` (bottom y = 64); `type=bar name=speed anchor=right offset=-16,0 size=28,144 orientation=v` (at 1080p top y = 468); `type=eventlog anchor=top-right offset=-16,294 size=520,240` (bottom 534: overlaps the speed bar). `ping`/`fps` sit at top-right y 12/34, right-aligned text ~60 px wide.
- `ui/event_log.hpp`: `TextSegment{text, agent}`, `EventLogLine`, `EventActors`, `eventLogLineFor` (texts with `flagPossessive` "your|enemy|<colour word>"), `killWeaponName(detail)`. `main.cpp`/`ui/session_derivations` (`eventLogFrom`) resolve `TextSegment::agent` to a player colour into `render/view_state.hpp` `HudTextSegment{text, std::optional<color>}`; `render/hud.cpp` `segmentColorU32` draws it.
- Colours: `world/projectile_palette.hpp` (`:projectile_palette`, the projectile hue table), `world/team_palette.hpp` (`:team_palette`). `ui -> world` is an allowed edge.
- `server/game_server.cpp` L~678-692: `FlagEvent` -> `MatchEventData`; `k_dropped`/`k_thrown` "produce no announcement". `FlagEvent{kind, agent, flag_team, ...}` (`physics/events.hpp` L168-175).
- `net/messages.cpp` L660 rejects `kind > k_team_joined`. `sync/serialization.hpp` `k_snapshot_format_version` (31 at `d06d3c0`; the loadout-screen plan does not bump it — read the current value).
- `ui/flag_announcement.hpp` returns nullopt for kinds other than its three — a new kind is inert there.

## Design

Modules: `world` (`match_event.hpp`), `server`, `net` (range check), `sync` (version), `ui:event_log`, `ui:session_derivations`/`app` (tint resolution), `render:hud_layout` + `configs/` (default rect). BUILD: `ui:event_log` += `//src/unbound/world:projectile_palette`, `:team_palette` only where the resolver lives (put the resolver next to the existing agent-colour resolution; `event_log.hpp` itself stays palette-free and only names the tint).

- Placement (1080p-optimised, draft rule): top = score bottom (64) + 2 % of 1080 ≈ 22 -> `offset=-16,88`; bottom must be < 468 -> `size=520,360` (bottom 448, 20 px clear). Both in `defaultHudLines` and `configs/default.hud.cfg`. At 720p the speed bar top is 288, so they overlap by default — accepted by the draft.
- Tint: `enum class SegmentTint : std::uint8_t { k_none, k_projectile, k_team }` and `std::uint8_t tint_value` on `TextSegment` (`k_projectile`: the `ProjectileKind` byte; `k_team`: the team id). `agent != 0` keeps meaning "player colour" and wins over a tint. The resolver maps `k_projectile` -> the projectile palette's colour, `k_team` -> the team palette's colour, `k_none` -> nullopt (tone colour).
- Kill line: "[other] killed [subject] with " + weapon segment; the weapon segment is tinted `k_projectile` when `detail < k_projectile_kind_count`, untinted for melee and "the world".
- Flag lines: "[subject] grabbed the " + "flag"(team tint = `event.winner_team`) + " with {speed} {unit}"; "[subject] returned|captured the " + "flag"(tint); timed return: "the " + "flag"(tint) + " returned". `flagPossessive` and `EventActors::flag_team_name`'s use for the flag kinds are removed (`k_team_joined` still uses the name). Tones unchanged.
- New kind `k_flag_dropped = 12`: subject = the dropping/throwing agent, winner_team = the flag's team, `detail` = 0 dropped (death, forced drop) / 1 thrown. Server emits it for `FlagEventKind::k_dropped` and `k_thrown` when `e.agent != 0`. Text: "[subject] dropped the flag" / "[subject] threw the flag" with the tinted "flag". Tone: from the viewer's team, a drop of the OWN flag is `k_good`, of an enemy flag `k_bad`, else neutral (same as `k_flag_returned`'s column in `detail::flagTone`: extend `own_is_bad` to be false for `k_flag_dropped`).
- Wire: `net/messages.cpp` upper bound -> `k_flag_dropped`; `k_snapshot_format_version` + 1; no back-compat reader (GUIDELINES).

### Public API sketch

```cpp
// ui/event_log.hpp
/// \brief What colour a segment asks for besides the line's tone: a projectile's palette colour
///   (`tint_value` = the `ProjectileKind` byte) or a team's palette colour (`tint_value` = team id).
enum class SegmentTint : std::uint8_t { k_none, k_projectile, k_team };

struct TextSegment {
    std::string text;
    std::uint64_t agent = 0;  ///< != 0: the player's own colour; wins over `tint`.
    SegmentTint tint = SegmentTint::k_none;
    std::uint8_t tint_value = 0;
};

/// \brief (changed texts) k_kill (not suicide/environment): segments [other][" killed "][subject]
///   [" with "][weapon], the weapon segment tinted `k_projectile` with the raw kind byte when
///   `detail < k_projectile_kind_count`, untinted otherwise. Flag kinds never print
///   "your"/"enemy"/a colour word: the single word "flag" is its own segment tinted `k_team` with
///   `event.winner_team`. k_flag_dropped: "[subject] dropped the flag" (`detail == 0`) or
///   "[subject] threw the flag" (`detail == 1`); nullopt when `subject_agent == 0`. Tones: as
///   before; k_flag_dropped is k_good for a viewer on the flag's team, k_bad for a numbered viewer
///   on another team, neutral otherwise.
[[nodiscard]] std::optional<EventLogLine> eventLogLineFor(MatchEventData const&, std::uint64_t,
                                                          std::uint8_t, EventActors const&,
                                                          render::SpeedUnit);
```

```cpp
// world/match_event.hpp
///   k_flag_dropped  subject = the agent the flag left (death, forced drop or throw),
///                   winner_team = the flag's own team, detail = 0 dropped / 1 thrown
k_flag_dropped = 12,
```

## Acceptance criteria

- Fresh default HUD: eventlog rect top 88, bottom 448 at any resolution; at 1920x1080 it does not intersect the speed bar or the score bar (`resolveHudRect` on the defaults).
- A disc kill line's weapon segment carries `k_projectile`/`k_disc`; a melee kill's carries `k_none`.
- No event-log text contains "your" or "enemy"; every flag line has exactly one segment "flag" with `k_team` and the flag's team.
- A carrier killed in ctf, a shock-forced drop and a throw each produce one `k_flag_dropped` match event on the server and one feed line on a joined client.
- Decoder accepts kind 12 and rejects 13; format version bumped; `default_config_files_test` green.

## Test contract

- `eventLogLineFor`: per kind × viewer class (own team, other numbered team, teamless/spectator): segment texts, tints, tone. k_flag_dropped × detail {0, 1} × subject {0, non-zero}. Kill × detail {projectile kind, melee, environment, suicide}.
- Tint resolver: `k_none` -> nullopt; `k_projectile` for every kind equals the palette entry; `k_team` for teams 1..`k_max_teams`; agent wins over tint.
- `messages` codec: round-trip k_flag_dropped; kind 13 rejected.
- `hud_layout`: default lines parse; eventlog/speed/score rects at 1920x1080 pairwise disjoint.
- Smoke: `net_session_test`-style ctf — grab then die: the client's match-event ring contains k_flag_taken then k_flag_dropped.
- Do not test: the pixel numbers beyond disjointness, palette RGB values.

## Playtest steps

1. 1080p ctf with a second client: the feed starts just under the score bar's height at the right edge and ends above the speed bar. 720p: overlap is expected.
2. Kill with disc, chaingun, grenade, melee: weapon word blue/yellow/orange as the projectiles; melee in the line's tone colour.
3. Grab, throw, grab, get killed: "X grabbed the flag with N km/h", "X threw the flag", "X dropped the flag"; "flag" in the flag's team colour for both teams' viewers and a spectator.

## Sequencing

1. `match_event.hpp` kind + doc; codec bound; version bump; codec test.
2. Server emission + server test.
3. `TextSegment` tint + `eventLogLineFor` texts + tests.
4. Resolver into `HudTextSegment::color` + test.
5. Default rect in `defaultHudLines` + `configs/default.hud.cfg` + layout test.

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief`; no real preconditions.
- [x] Numbers sourced (88/360 derived from the landed rects and the draft's rule, shown).
- [x] Edges: `ui -> world` palettes, allowed; no cycle.
- [x] Simulation untouched (server maps existing sim events).
- [x] Criteria and tests cover the four "In" items.
- [x] Open questions empty.
- Not checked: the exact function in `ui/session_derivations`/`main.cpp` that resolves agent colours today (the resolver goes beside it); whether `FlagEvent::agent` is set on a death drop (if it is 0 there, fill it in `advanceFlags` from the old holder — it has the id).
