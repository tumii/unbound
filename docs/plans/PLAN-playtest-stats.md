# PLAN-playtest-stats: playtest statistics from the 12-15 recordings, as a card in video 17

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-improve-17.md
Concept sources: none (presentation data, replay analysis)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First of two plans from the backlog item; the second, `PLAN-advent-17-shenanigans.md`, runs after this one is merged (it rewrites the same `series.json` entry and `17/README.md`).

## Goal

The backlog asks for a statistics page in video 17, between the gameplay and the shenanigans:

> * between the mortar and the shenangians, add a statistics page:
>   * most popular weapons: A/B/C (a%/b%/c%)
>   * most popular suits: A/B/C (a%/b%/c%)
>   * chaingun rounds fired: large number
>   * longest midair: distance and shooter (we can do better!) <= use kill, not hit
>   * fastest grab: speed and grabber (we can do better!)
>   * longest pass: airtime and from -> to (we can do better!)

This plan makes the numbers reproducible from the recordings: `replay_info --facts` lists one replay's raw facts as JSON lines, `tools/capture/advent/playtest_stats.py` turns the facts of several replays into the six rows and renders them as a 9 s silent clip in the lesson summary layout (`stats.mp4`, with a silent audio track, so the reel takes it as an ordinary footage file).

Decisions from the planning session: the "(we can do better!)" is not repeated per row but is one line below the rows, in the logo lettering, whose glow runs through the logo pulse colours while the last three rows (longest midair, fastest grab, longest pass) are revealed one after another; the first three rows show from the start; a tie at third place in "top weapons" lists every tied family; the fastest grab is also given in km/h and mph; weapon popularity is the share of enemy kills per weapon family (S/M/L sizes are one family); suit popularity is the share of spawns; the playtest is the six 12-15 evening server recordings (19:29 rabbit hole, 20:27 drop, 20:44 arx novena, 21:55 drop, 22:06 dangerous crossing t1, 23:19 dangerous crossing ta); the longest midair counts kills, not hits.

## Scope

- In: `src/unbound/replay/playtest_facts.{hpp,cpp}` and its target; `replay_info --facts FILE`; `tools/capture/advent/playtest_stats.py` (aggregation, fit check, the animated card as `stats.mp4`); `tools/capture/advent/17/stats.sh`; video 17's reel gets `"stats.mp4"` after `gameplay.mp4`; a "Statistics" section in `17/README.md` with the measured rows.
- Out: the thanks card, the shenanigans scene, removing s5 and the mortar replay (all `PLAN-advent-17-shenanigans.md`); stats in the game's own match summary; any other video; per-player stats pages.

## Current state

- `src/unbound/replay/kill_list.hpp` (`:kill_list`): `findKills(ReplayReader&)`, `killWeaponToken(detail)` (weapon::name for a weapon byte, else "melee", "environment", "collision", "crater", "unknown"), `formatKillLine`. `highlights.hpp` (`:highlights`) reads one-shots the same way. `replay_info_main.cpp` (`:replay_info`): `replay_info FILE`, `--highlights FILE`, `--kills FILE`; usage `usage: replay_info [--highlights|--kills] FILE`, exit 2; unreadable file exit 1. `replay_info_kills_test` runs the binary (`REPLAY_INFO` env, `data = [":replay_info"]`).
- `ReplayReader` (`reader.hpp`): `worldAt(t)`, `convergentAt(t)` (latest datagram per convergent type; the roster `k_roster` is one), `oneShotsBetween(from, to)`, `start()`, `end()`. Recorded one-shots hold `k_match_event` (`decodeMatchEvent`) and `k_game_events` (`decodeGameEvents`, one `NetGameEvent` per fired round, `k_fire` with `weapon`).
- `unbound/game/match_event.hpp`: `k_flag_taken` (subject = grabber, winner_team = the flag's team, value = grabber speed mm/s, detail 0 stand / 1 ground / 2 caught in the air), `k_flag_dropped` (subject = the agent the flag left, detail 0 dropped / 1 thrown), `k_flag_returned`, `k_flag_captured`, `k_kill` (subject victim, other killer, detail weapon byte or k_kill_detail_*, value k_kill_value_midair, distance_mm the midair round's flight).
- `src/unbound/server/game_server.hpp:92`: every agent is removed from the world on death, so a spawn is an agent id that appears in the world.
- `unbound/common/weapon/weapons.hpp`: `describe(w).family` ("disc_launcher", "chaingun", ..., "arm" for every grenade and mine, "flag"); `unbound/common/suit/suits.hpp` `suit::name(t)` ("light", "medium", "heavy").
- `tools/capture/advent/lesson.py`: `summary_svg(title, rows)` draws the 1920x1080 summary card (heading "<title> in Unbound", up to six key/body rows); `SUMMARY_KEY` (19 chars, 520 px at 48 px bold), `SUMMARY_BODY` (52 chars, 1000 px at 38 px), `text_width(text, px, bold)`. `speed_mark.py` is the pattern for a tool that renders a lesson SVG through `rsvg-convert`.
- `tools/logo/make_message.py` (`//tools/logo:make_message`): `cycle_rgb(share, palette)` (the glow colour at a share of one run: make_logo.GLOW, then the MERC, CORE, DEEP effect colours, then GLOW; linear between keys), the palette from `logo_anim.faction_effect_rgb(logo_anim.PALETTE_HEADER.read_text())`, and `_write_video` (one PNG per frame by `rsvg-convert` in a thread pool, then ffmpeg H.264 yuv420p crf 18). `tools/logo/make_title.py`: `line_svg(text, uid, box, scale, outline, colour)` draws one line in the logo lettering with its glow rect in `colour`, `line_box`, `PX_PER_UNIT_AT_1080` 2.4, `TAGLINE_SCALE` 0.45, `BOX_TOP`/`BOX_BOTTOM` (-56.5 / 34 letter units); `alphabet.layout(text, 0, 0)[1]` is a line's width in letter units.
- `tools/capture/advent/assemble.py`: a reel footage file (`.mp4` in `--sections`) is measured with ffprobe and played with `"audio": true`; captures carry 48 kHz stereo AAC (ffprobe of `generated/advent/17/gameplay.mp4`). `series.json` video 17: `{"logo_from": "deep.player", "reel": ["gameplay.mp4"]}`.

## Design

### Facts (probes advent17-stats-1, BASE 6e5f27a91, and advent17-stats-2, BASE b1bdbfc2d; every sanity line passed; the only fixes were a compile rename `rawNs` → `toNanos` and an absolute map path, neither moves a number; `probes/advent17-stats-{1,2}/`)

Per file (kills = killer != victim; fires of chaingun_s/m/l):

| file | enemy kills | spawns L/M/H | chaingun fires | longest midair kill | fastest stand grab | passes |
|---|---|---|---|---|---|---|
| 192925 rabbit hole | 53 | 10/26/2 | 121 | tumi 131907 mm | Busch 24.0 m/s | none |
| 202700 drop | 72 | 4/20/24 | 7166 | imot 83089 mm | tumi 32.6 m/s | imot -> Busch 170 ms |
| 204411 arx novena | 110 | 74/47/58 | 10814 | Busch 51564 mm | imot 61.7 m/s | see below |
| 215501 drop | 18 | 27/1/2 | 0 | Katar 40708 mm | none | none |
| 220625 dc t1 | 32 | 64/1/9 | 1051 | Busch 38350 mm | vorpalkitty 64.1 m/s | none |
| 231945 dc ta | 0 | 1/0/0 | 0 | none | none | none |

Kill families over all six: disc_launcher 138, chaingun 46, pistol 19, speed_lance 19, shuriken_launcher 15, mortar 9, revolver 9, impaler 9, shock_baton 5, shotgun 5, imploder 3, boom_blaster 3, thumper 3, sword 2 (total 285). Arx throw/catch pairs: imot -> Katar 28260 ms, tumi -> Busch 1420 ms, tumi -> Busch 0 ms, tumi -> Busch 3660 ms (the 3606870 throw caught at 3610530, the pass of video 17's s5). Run time: under 0.5 s per file, the 100 ms spawn sampling included.

Expected rows from these facts (the rules below applied by hand; the README records what the tool prints):

| key | body |
|---|---|
| top weapons | disc/chaingun/pistol/speed lance (48%/16%/7%/7%) |
| top suits | light/medium/heavy (49%/26%/26%) |
| chaingun rounds | 19,152 fired |
| longest midair | 131.9 m, tumi |
| fastest grab | 64.1 m/s (231 km/h, 143 mph), vorpalkitty |
| longest pass | 3.66 s, tumi -> Busch |

and below them the line "we can do better!".

(pistol and speed_lance tie at 19 for third place, so both are listed, by the developer's decision; that body is 48 characters and 920 px wide by `lesson.text_width` at 38 px, inside the 52 / 1000 px limit; the grab body is 41 characters and 741 px. Medium and heavy tie at 95 of 370 spawns.)

The flight rule (advent17-stats-2): of the arx pairs, imot -> Katar 28260 ms has the flag off flight in 520 of 564 samples at 50 ms (first at 1644480: it lay on the ground and was caught after a later launch), so it is no pass; tumi -> Busch 3660 ms (72 samples), 1420 ms (27) and 0 ms (none) and the drop pair imot -> Busch 170 ms (2) fly the whole way. Without the rule the longest pass would read 28.26 s.

The keys are shorter than the draft's ("most popular weapons" is 20 characters; the summary layout allows 19): "top weapons", "top suits", "chaingun rounds", "longest midair", "fastest grab", "longest pass". The card heading is "the playtest in Unbound", drawn as `lesson.summary_svg` draws its heading.

### Card layout and timing (engineering choices; geometry from `lesson.py` and `make_title.py`)

1920x1080 at 60 fps, `STATS_MS` 9000 (540 frames), black. Heading as `lesson.summary_svg`'s. Row k (0-based) at baseline `ROW_FIRST + k * ROW_PITCH` = 300 + k * 120 (300 ... 900), with `summary_svg`'s rule (1600 x 2 at x 160, `round(120 * 7 / 18)` = 47 px above the baseline, #303840), key (x 200, 48 px bold, green) and body (x 760, 38 px, white). The six rows use 120 px, not `summary_svg`'s 132, to leave room for the brag line. The brag line "we can do better!" is in the logo lettering at the heading's scale (2.4 x 0.45 = 1.08 px per letter unit), centred on x 960, baseline `BRAG_BASELINE` 1000: its box runs from 1000 - 56.5 x 1.08 = 939 to 1000 + 34 x 1.08 = 1037, under row 6's body (baseline 900) and 43 px above the frame's bottom.

Reveal: rows 0-2 are at full opacity from frame 0. Row 3 + j (j = 0, 1, 2) has opacity clamp((t - `REVEAL_START_MS` - j * `REVEAL_STEP_MS`) / `REVEAL_FADE_MS`, 0, 1) with 1500, 1500 and 600 ms: row 3 fades in over 1500-2100 ms, row 4 over 3000-3600, row 5 over 4500-5100. The brag line has row 3's opacity; its glow colour is `make_message.cycle_rgb(clamp((t - 1500) / 3600, 0, 1), palette)`: one run from green through MERC, CORE, DEEP back to green between 1500 and 5100 ms, green after. From 5100 to 9000 ms (3.9 s) the finished card holds. Frame k's time is t = k x 1000 / 60 ms.

### Module split

- `src/unbound/replay/playtest_facts.{hpp,cpp}`, new target `//src/unbound/replay:playtest_facts` (deps `:playback`, `:kill_list` for `killWeaponToken`, `//src/unbound/net:messages`, `//src/unbound/net:game_events`, `//unbound/common:suit`, `//unbound/common:types`, `//unbound/common:units`, `//unbound/common:weapon`, `//unbound/game:flag`, `//unbound/game:match_event`, `//unbound/state:world`; every edge already exists from `replay` targets: `highlights` reads net, suit, weapon, match_event; `:playtest_facts` adds `//unbound/game:flag`, the same `replay -> game` rule). `:replay_info` gains the dep.
- `tools/capture/advent/playtest_stats.py`, `py_library` `:playtest_stats` (deps `:lesson`, `//tools/logo:make_message`, `//tools/logo:make_title`; both are visible to `//tools/capture/advent:__pkg__`, and their srcs carry `logo_anim.py`, `make_logo.py` and `alphabet.py`, plus `team_palette.hpp` as data for the palette), with a `main` like `speed_mark.py`.
- `series.json`: one item. `17/stats.sh`: the run recipe (shell, no target). No change to `assemble.py`.

### Public API sketch

`src/unbound/replay/playtest_facts.hpp`:

```cpp
/// \brief A kill of one agent by another (k_kill with killer != victim). Times are recording ms
///   (the message's recording ns / 1'000'000, truncated toward zero).
struct KillFact {
    std::int64_t time_ms = 0;
    std::string killer;       ///< agentName at the kill
    std::string victim;       ///< agentName at the kill
    std::string family;       ///< weapon::describe(w).family for a weapon byte, else killWeaponToken(detail)
    bool midair = false;      ///< value == k_kill_value_midair
    std::int32_t flight_mm = 0;  ///< MatchEventData::distance_mm
    bool operator==(KillFact const&) const = default;
};

/// \brief An agent that appears in the sampled world.
struct SpawnFact {
    std::int64_t time_ms = 0;  ///< the sample time
    std::string agent;
    suit::SuitType suit = suit::SuitType::k_light;  ///< spawn.suit_type in that sample
    bool operator==(SpawnFact const&) const = default;
};

/// \brief A flag taken from its stand (k_flag_taken detail 0).
struct GrabFact {
    std::int64_t time_ms = 0;
    std::string agent;
    std::int32_t speed_mm_s = 0;  ///< MatchEventData::value
    bool operator==(GrabFact const&) const = default;
};

/// \brief A thrown flag caught in the air by another agent while it flew the whole way.
struct PassFact {
    std::int64_t throw_ms = 0;
    std::int64_t catch_ms = 0;
    std::string thrower;
    std::string catcher;
    bool operator==(PassFact const&) const = default;
};

/// \brief Every fact findPlaytestFacts reads from one replay.
struct PlaytestFacts {
    std::vector<KillFact> kills;    ///< file order
    std::vector<SpawnFact> spawns;  ///< time order, then world agent order
    std::vector<GrabFact> grabs;    ///< file order
    std::vector<PassFact> passes;   ///< catch order
    /// \brief Fired rounds per weapon: index = toUnderlying(WeaponType).
    std::array<std::int64_t, static_cast<std::size_t>(weapon::WeaponType::k_count)> fires{};
    bool operator==(PlaytestFacts const&) const = default;
};

/// \brief The spawn sampling step: worlds are read every this many ms from reader.start().
inline constexpr std::int64_t k_spawn_sample_ms = 100;
/// \brief The flight check step between a throw and a catch, ms.
inline constexpr std::int64_t k_pass_sample_ms = 50;

/// \brief The name of agent `id` at recording time `t`: its row in the k_roster datagram of
///   reader.convergentAt(t), else "#<id>" (no roster, an undecodable one, or no row for id).
[[nodiscard]] std::string agentName(ReplayReader& reader, NanosecondI64 t, std::uint64_t id);

/// \brief The kill, spawn, grab, pass and fire facts of the replay `reader` holds.
/// \pre reader.hasWorld().
/// \detail One-shots are read once, oneShotsBetween(reader.start() - 1 ns, reader.end()), in
///   file order; a datagram that fails to decode is skipped (findKills' rule). Times are the
///   message's recording ms. Names come from agentName at the message time.
///   - Kills: each k_kill with other_agent != subject_agent; self-kills (craters and suicides)
///     give none.
///   - Grabs: each k_flag_taken with detail 0, speed_mm_s = value.
///   - Passes: per flag team (MatchEventData::winner_team) a pending throw: a k_flag_dropped with
///     detail 1 sets it to (time, subject); a k_flag_dropped with detail 0, every k_flag_taken,
///     k_flag_returned and k_flag_captured of that team clears it after it is read. A k_flag_taken
///     with detail 2 whose team has a pending throw is a pass when the catcher (subject) differs
///     from the thrower and, for every t = throw + k_pass_sample_ms, throw + 2 * k_pass_sample_ms,
///     ... with t <= catch - k_pass_sample_ms, the first flag of worldAt(t) whose spawn.team_id
///     equals the team has live.phase == FlagPhase::k_flying (no such flag in a sample: not a
///     pass). A catch less than 2 * k_pass_sample_ms after its throw has no samples and is a
///     pass.
///   - Fires: every NetGameEvent of kind k_fire in k_game_events messages adds 1 to
///     fires[weapon].
///   - Spawns: for t = start, start + k_spawn_sample_ms, ... while t <= end, each agent of
///     worldAt(t) whose id was not in the previous sample's world (every agent of the first
///     sample) is one SpawnFact (t, agentName(t), its spawn.suit_type). A life shorter than the
///     step can be missed; a death and respawn within one step is one spawn.
///   A file without such messages gives empty lists and zero fires.
[[nodiscard]] PlaytestFacts findPlaytestFacts(ReplayReader& reader);

/// \brief `text` as a JSON string literal: in double quotes, `"` as `\"`, `\` as `\\`, every
///   byte below 0x20 as `\u00XX` (two lowercase hex digits); every other byte verbatim. Pure.
[[nodiscard]] std::string jsonQuoted(std::string_view text);

/// \brief One `replay_info --facts` line per fact, no trailing newline, no spaces outside
///   strings, keys in this order, strings by jsonQuoted, integers in decimal:
///   kills first: {"fact":"kill","time_ms":T,"killer":K,"victim":V,"family":F,"midair":true|false,"flight_mm":N};
///   then spawns: {"fact":"spawn","time_ms":T,"agent":A,"suit":S} with S = suit::name;
///   then grabs: {"fact":"grab","time_ms":T,"agent":A,"speed_mm_s":N};
///   then passes: {"fact":"pass","throw_ms":T,"catch_ms":C,"thrower":A,"catcher":B};
///   then per weapon with fires > 0, in WeaponType order:
///   {"fact":"fires","weapon":W,"family":F,"count":N} with W = weapon::name, F = its family.
///   Each list keeps its PlaytestFacts order. Pure.
[[nodiscard]] std::vector<std::string> formatPlaytestFacts(PlaytestFacts const& facts);
```

`replay_info_main.cpp` contract (its file comment): `replay_info --facts FILE` prints each formatPlaytestFacts line followed by a newline and exits 0 (nothing for a file without a world); the usage line becomes `usage: replay_info [--highlights|--kills|--facts] FILE`; errors as today.

`tools/capture/advent/playtest_stats.py`:

```python
TITLE = "the playtest"
KEYS = ("top weapons", "top suits", "chaingun rounds", "longest midair", "fastest grab",
        "longest pass")
BRAG = "we can do better!"
STATS_MS = 9000
FPS = 60
ROW_FIRST = 300
ROW_PITCH = 120
BRAG_BASELINE = 1000
REVEAL_START_MS = 1500
REVEAL_STEP_MS = 1500
REVEAL_FADE_MS = 600
NON_WEAPON = ("melee", "environment", "collision", "crater", "unknown")
FAMILY_LABELS = {"disc_launcher": "disc", "shuriken_launcher": "shuriken",
                 "grenade_launcher": "grenade launcher", "ball_launcher": "ball launcher",
                 "arm": "throwables"}
SUIT_ORDER = ("light", "medium", "heavy")

class StatsError(Exception):
    """A bad facts file or a row that does not fit; str() is the message after "playtest_stats: "."""

def parse_facts(text, where):
    r"""\brief The facts of one `replay_info --facts` output, as a list of dicts in line order.
    \detail Blank lines are skipped. A line that is not a JSON object with a string "fact"
    raises StatsError("<where>:<n>: not a fact line"), n the 1-based line number. Pure."""

def percent(n, total):
    r"""\brief floor(100 * n / total + 0.5) as an int (half rounds up). \pre total > 0. Pure."""

def family_label(family):
    r"""\brief FAMILY_LABELS[family] when present, else family with "_" replaced by " ". Pure."""

def stats_rows(facts):
    r"""\brief The six card rows, [{"key": KEYS[i], "body": ...}] in KEYS order, from the facts
    of all files together.
    \detail
    - top weapons: kill facts whose family is not in NON_WEAPON, counted per family, sorted by
      count descending, then family token ascending; the first three, plus every further family
      whose count equals the third's (a tie at third place lists all tied families); body
      "<l1>/<l2>/.../<ln> (<p1>%/<p2>%/.../<pn>%)" with l = family_label, p = percent(count, all
      counted kills); fewer families give fewer entries in both lists; none gives "none".
    - top suits: spawn facts counted per suit; suits with a count, largest first, ties in
      SUIT_ORDER (at most three suits, so all are listed); the same body shape with the suit
      token as label; none gives "none".
    - chaingun rounds: the sum of "count" over fires facts whose family is "chaingun"; body
      "<n> fired" with a comma every three digits ("{:,}"), also "0 fired".
    - longest midair: the kill fact with midair true and the largest flight_mm > 0, the first
      in input order on ties; body "<m> m, <killer>", m = flight_mm / 1000 with one decimal;
      none gives "none".
    - fastest grab: the grab fact with the largest speed_mm_s, first on ties; body
      "<v> m/s (<k> km/h, <p> mph), <agent>", v = speed_mm_s / 1000 with one decimal,
      k = floor(speed_mm_s * 3.6 / 1000 + 0.5), p = floor(speed_mm_s / 447.04 + 0.5)
      (1 mph = 0.44704 m/s), both from speed_mm_s, not from v; none gives
      "none". (64100 mm/s gives "64.1 m/s (231 km/h, 143 mph)".)
    - longest pass: the pass fact with the largest catch_ms - throw_ms, first on ties; body
      "<s> s, <thrower> -> <catcher>", s = (catch_ms - throw_ms) / 1000 with two decimals;
      none gives "none".
    No body carries BRAG.
    \pre every fact passed parse_facts. Pure."""

def check_rows(rows):
    r"""\brief None when every row fits the card, else the first violation:
    "<key>: body is longer than 52 characters" / "<key>: body is wider than 1000 px" (limits
    lesson.SUMMARY_BODY "chars" and "width" at its "px", text_width regular), and the same for
    the key against lesson.SUMMARY_KEY ("<key>: key is ..."), bold; a body outside printable
    ASCII gives "<key>: body is not printable ASCII". Pure."""

def reveal(t_ms, j):
    r"""\brief The opacity of revealed row 3 + j at time t_ms: clamp((t_ms - REVEAL_START_MS -
    j * REVEAL_STEP_MS) / REVEAL_FADE_MS, 0, 1). \pre j in (0, 1, 2). Pure."""

def brag_share(t_ms):
    r"""\brief The share of the brag line's colour run at t_ms: clamp((t_ms - REVEAL_START_MS)
    / (2 * REVEAL_STEP_MS + REVEAL_FADE_MS), 0, 1); 0 up to 1500 ms, 1 from 5100 ms. Pure."""

def stats_svg(rows, t_ms, palette):
    r"""\brief The card at t_ms as an SVG document string (1920x1080, black).
    \detail The heading exactly as lesson.summary_svg draws it for TITLE. Row k at baseline
    ROW_FIRST + k * ROW_PITCH with summary_svg's rule, key and body styles and x positions
    (rule y = baseline - round(ROW_PITCH * 7 / 18)); rows 0-2 at full opacity; row 3 + j (rule,
    key and body) in a group of opacity reveal(t_ms, j), written with three decimals; a group
    of opacity 0 is still written. The brag line: make_title.line_svg(BRAG, "brag", box, scale,
    make_logo.SMALL_OUTLINE, colour) with scale = make_title.PX_PER_UNIT_AT_1080 *
    make_title.TAGLINE_SCALE, its visible span centred on x 960 at baseline BRAG_BASELINE (as
    summary_svg centres its heading), in a group of opacity reveal(t_ms, 0), colour =
    "#rrggbb" of make_message.cycle_rgb(brag_share(t_ms), palette). Equal (rows, opacities,
    colour) give equal documents.
    \pre len(rows) == 6 and check_rows(rows) is None; palette as make_message.cycle_rgb's. Pure."""

def frame_times(duration_ms=STATS_MS, fps=FPS):
    r"""\brief [k * 1000 / fps for k in range(duration_ms * fps // 1000)] (540 entries for the
    defaults). Pure."""

def main(argv):
    r"""\brief CLI OUT.mp4 FACTS [FACTS ...]: reads every FACTS file (utf-8), computes
    stats_rows over all their facts, prints the rows as JSON (json.dumps, indent 2) to stdout,
    renders stats_svg for every frame_times entry (each distinct document once, through
    rsvg-convert -w 1920 -h 1080 in a thread pool of os.cpu_count() workers, as make_message
    does) into a temporary directory and encodes OUT: H.264 yuv420p crf 18 at FPS from the
    frames, plus a silent 48 kHz stereo AAC track of the same length (ffmpeg lavfi
    anullsrc=r=48000:cl=stereo, -shortest, 192 kb/s), -movflags +faststart; creates OUT's parent
    directory; returns 0. OUT measures STATS_MS (9000 ms, 540 frames).
    \detail Exit 2 with "usage: playtest_stats.py OUT.mp4 FACTS [FACTS ...]" on stderr for
    fewer than two arguments or an OUT not ending in ".mp4"; exit 2 with "playtest_stats:
    <message>" on stderr for an unreadable file ("<path>: cannot read"), a StatsError or a
    check_rows violation, before anything is rendered; exit 1 with "playtest_stats: <tool> not
    found" (rsvg-convert, then ffmpeg) or "playtest_stats: <tool> failed (<code>)". The palette
    is logo_anim.faction_effect_rgb(logo_anim.PALETTE_HEADER.read_text()) as in make_message."""
```

### `17/stats.sh` and video 17

`tools/capture/advent/17/stats.sh` (bash, `set -euo pipefail`, repo root by `git rev-parse --show-toplevel`, replays from the main checkout's `replays/` as `gameplay.sh` does): `bazel build //src/unbound/replay:replay_info`; for each of the six files (`20261215-192925-ubd_rabbit_hole`, `-202700-ubd_drop`, `-204411-arx_novena_ta`, `-215501-ubd_drop`, `-220625-dangerous_crossing_t1`, `-231945-dangerous_crossing_ta`, each `-server-low.replay.ubd`) write `bazel-bin/src/unbound/replay/replay_info --facts FILE` to `generated/advent/17/facts/<stem>.jsonl`; then `python3 tools/capture/advent/playtest_stats.py generated/advent/17/stats.mp4 generated/advent/17/facts/*.jsonl`; then three stills of `stats.mp4` with `gameplay.sh`'s `still` pattern: frame 60 → `stats_1000` (three rows), frame 240 → `stats_4000` (five rows, brag mid-run), frame 539 → `stats_8983` (all six, brag green). No display needed.

`series.json` video 17: `"reel": ["gameplay.mp4", "stats.mp4"]`. Video 17's length grows by 9000 - 300 = 8700 ms.

`17/README.md`: a section "Statistics" after "Captures": the six recordings, the two rules (weapons: share of kills by another agent, per family; suits: share of spawns, sampled every 100 ms), `stats.sh` as the command, and the six rows the run printed. If any printed row differs from the expected table above, the README states the printed one and the coder's hand-off names the difference.

### Blast radius

- `playtest_facts.hpp`: new leaf, dependents `:replay_info` and its tests only. `replay_info` binary: 2 dependents today (`rdeps` count 2 with itself: `replay_info_kills_test`).
- `playtest_stats.py`: new leaf library; no existing target changes in `tools/capture/advent/` or `tools/logo/`.
- Size: 9 files (4 C++ in `src/unbound/replay/`; `playtest_stats.py`, `BUILD.bazel`, `17/stats.sh`, `series.json`, `17/README.md`), two module subtrees, about 60-90 coder turns.

### Derived data

`generated/advent/17/stats.mp4`, `facts/`, the stats stills (new, git-ignored); `generated/advent/final/17.mp4` (re-assembled after merge). No wire, snapshot or map data.

## Acceptance criteria

- `bazel run //src/unbound/replay:replay_info -- --facts <arx file>` prints a line `{"fact":"pass","throw_ms":3606870,"catch_ms":3610530,"thrower":"tumi","catcher":"Busch"}` and a line `{"fact":"grab","time_ms":3381640,"agent":"imot","speed_mm_s":` followed by a value in 61000-62400 (README of video 17: imot grabs at 61.7 m/s).
- `tools/capture/advent/17/stats.sh` runs without a display and writes `generated/advent/17/stats.mp4`: 1920x1080, 60 fps, 540 frames, an audio stream (ffprobe), length 9000 ms ± 20; its printed rows are recorded in `17/README.md`.
- `series.json` video 17 holds exactly `["gameplay.mp4", "stats.mp4"]`; `python3 tools/capture/advent/assemble.py 17 --dry-run` lists the stats clip (`out_ms` about 9000, `audio` true) between the gameplay clip and the ad.
- No other video's entry in `series.json` changes; `assemble.py` and `ASSEMBLY.md` are unchanged.
- Stills (art critic): `stats_1000` shows the heading and the first three rows only; `stats_4000` five rows and the brag line in a faction colour; `stats_8983` all six rows and the brag line green, nothing clipped.

## Test contract

C++ (`src/unbound/replay/`, build replays with the existing `net_test_util`/recorder helpers as `kill_list_test.cc` and `highlights_test.cc` do):
- `agentName`: id in the roster → its name; id not in it → "#<id>"; no roster datagram before t → "#<id>"; the roster changing between two times gives the name valid at each.
- `findPlaytestFacts` kills: a kill by another agent → one KillFact with both names, family of the weapon byte (a disc_launcher_m kill → "disc_launcher"); a self-kill (crater) → none; a non-weapon detail (k_kill_detail_collision with killer != victim) → family "collision"; midair true only for value k_kill_value_midair; flight_mm copied.
- grabs: detail 0 → GrabFact with value; detail 1 and 2 → no GrabFact.
- passes: throw then catch by a teammate with the flag k_flying at every sample → one PassFact with both times and names; the flag k_dropped in one sample between → none; catcher == thrower → none; a catch with no earlier throw → none; a k_flag_returned (or a k_flag_dropped detail 0) between throw and catch → none; throws of two flag teams pending at once pair with their own catches; a catch 60 ms after the throw (no samples) → a pass.
- fires: n k_fire events of one weapon → fires[weapon] == n; k_explosion and k_bounce events add nothing.
- spawns: an agent present from the first sample → one spawn; absent for one sample and present again → a second spawn with the suit of the new life; an agent that never leaves → one spawn; the suit is the sample's.
- undecodable one-shots are skipped without throwing.
- `jsonQuoted`: plain text; `"` and `\`; a control byte 0x01 → `\u0001`; a UTF-8 multibyte name unchanged.
- `formatPlaytestFacts`: one line of each kind against the exact shapes above, the kind order kills, spawns, grabs, passes, fires; a weapon with zero fires prints no line; empty facts → no lines.
- `replay_info --facts` on a small recorded file (as `replay_info_kills_test` does): the lines equal formatPlaytestFacts of the same file; a missing file → exit 1; `--facts` without FILE → exit 2 and the new usage line.

Python (`tools/capture/advent/`):
- `parse_facts`: blank lines skipped; a non-JSON line, a JSON array and an object without "fact" each raise with the right line number.
- `percent`: an exact half rounds up; 0 of n → 0; n of n → 100.
- `stats_rows`: each row's rule on small fact lists: a tie at third place lists every tied family (four entries), a tie above third only orders by family token, a family below a strict third is left out; NON_WEAPON families ignored in numerator and denominator; fewer than three families; no kills → "none"; suit tie by SUIT_ORDER and a suit without spawns omitted; chaingun sum over sizes with the thousands separator, 0 → "0 fired"; midair ignores non-midair kills and flight 0; grab body with km/h and mph from speed_mm_s (64100 → "64.1 m/s (231 km/h, 143 mph)"; a value whose km/h lies exactly on .5 rounds up); grab and pass ties keep the first; the pass body's two decimals; no body contains BRAG.
- `check_rows`: a 53-character body, a body wider than 1000 px, a key over 19 characters, a non-ASCII body.
- `reveal`: before its start 0; at start + REVEAL_FADE_MS / 2 one half; from start + REVEAL_FADE_MS on 1; j shifts the start by REVEAL_STEP_MS. `brag_share`: 0 up to REVEAL_START_MS, 1 from REVEAL_START_MS + 2 * REVEAL_STEP_MS + REVEAL_FADE_MS on, linear between.
- `stats_svg`: at t 0 the three revealed groups carry opacity 0 and rows 0-2 none; at t 9000 all carry 1; the brag glow colour is make_logo.GLOW at t 0 and at t 9000 and the MERC colour of the palette at the run's first quarter (t = 1500 + 900); two times with equal opacities and colour give equal documents; the heading part equals summary_svg's heading for TITLE.
- `frame_times`: 540 entries for the defaults, the first 0, spacing 1000 / 60.
- `main`: usage with one argument and with an OUT not ending in .mp4; a bad facts file exits 2 before rendering (stub `subprocess.run` as `speed_mark_test.py` does); a missing or failing tool → 1.
- Smoke (`manual`, `smoke` tags like `speed_mark_smoke_test`): `playtest_stats.py` on two small hand-written facts files writes an mp4 of 540 frames at 1920x1080 with an audio stream; skips without rsvg-convert or ffmpeg.

Not tested: the six recordings' numbers (they are data, recorded in the README), FAMILY_LABELS beyond one entry, the sampling constants' values.

## Playtest steps

None of its own: the card is watched in the assembled video 17, step `P-REP-110` of `PLAN-advent-17-shenanigans.md`. The art critic judges the three stats stills (rows readable, nothing clipped); the reveal's pace and the brag line's colour run at frame rate are part of P-REP-110.

## Sequencing

1. `playtest_facts.{hpp,cpp}` and the `:playtest_facts` target; build.
2. `replay_info --facts` (main, BUILD dep, file comment); run it on the arx file and check the acceptance lines.
3. `playtest_stats.py` and its `py_library` in `tools/capture/advent/BUILD.bazel`.
4. `17/stats.sh`; run it; `series.json`; `17/README.md` "Statistics".

Steps 1-2 and 3 touch disjoint files. Every step builds on its own. Runs before `PLAN-advent-17-shenanigans.md` (same `series.json` entry and README).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probes advent17-stats-1 and -2, the backlog, lesson constants) and the expected rows were recomputed from the per-file facts.
- [x] Current state cited from `kill_list.hpp`, `highlights.hpp`, `reader.hpp`, `match_event.hpp`, `game_server.hpp`, `weapons.hpp`, `suits.hpp`, `lesson.py`, `make_message.py`, `make_title.py`, `assemble.py`, `series.json`.
- [x] The pass and spawn rules carry probe results with passed sanity lines.
- [x] No playtest step of its own; IDs n/a.
- [x] No new dependency rule: every edge of `:playtest_facts` already exists from `replay` targets.
- [x] Blast radius filled in; 9 files, two subtrees.
- [x] No sim, wire or thread change.
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty.
