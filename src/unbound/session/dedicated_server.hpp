/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The dedicated headless server: the whole `--serve` runnable.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "src/unbound/session/hosting.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {

/// \brief A dedicated server run's profile capture (`--profile-out`, `--profile-seconds`).
/// \detail `out` empty: no capture. `seconds`: the run stops by itself after that long (it still
///   stops on platform::stopRequested() first). `source` is the command line the capture's summary
///   names.
struct ServeProfile {
    std::filesystem::path out;
    std::optional<int> seconds;
    std::string source;
};

/// \brief The dedicated headless server -- the `--serve` runnable and the config panel's
///   Serve tab: the PURE authoritative side (no ego, no window; bots + joiners served over
///   UDP -- the first step toward full client/server separation).
/// \detail `session_constraint` is the served session's clamp (default free heading),
///   applied to the world and announced to joiners. `respawn_delay_s`
///   (GameConfig::respawn_delay_s) and `spawn_reservation_distance_m`
///   (GameConfig::spawn_reservation_distance_m) are captured once, like `mode_rules`, and
///   announced the same way (k_session_info) so every joiner's respawn countdown/picker
///   refusal matches. `bots`/`bot_team` (GameConfig::bots/bot_team) are plumbed to spawnBots,
///   with bot_team resolved against mode_rules.team_count here (spawnBots itself is dumb about
///   modes) -- NOT a ModeRules option; they seed the session's bot roster
///   (seedBotRoster(bots, bot_team clamped to [0, k_max_teams], k_ego_agent_id + 1)); every
///   rebuild places each entry on resolveBotTeam(its requested team, the running team_count),
///   and the roster keeps the requested team. Drains
///   `GameHost::takePendingCommands()` every loop and executes each command (run by
///   any joiner): `/map` loads the resolved map, composes a fresh bots-only world from the
///   roster and calls `GameHost::changeMap`, which re-Welcomes every joiner bodiless on it (a
///   load failure is logged, answered privately to the sender and changes nothing); `/restart`
///   and `/mode` rebuild on the active map the same way (`/mode` first applies rulesFor(kind)
///   keeping the configured friendly_fire and flag_return_s, with `ctf_overtime_min`
///   (GameConfig::ctf_overtime_min) as overtime_min when the new mode is ctf, and finishes with
///   `GameHost::resetTeamsForNewMode`); `/bot spawn` places and adds bots (GameHost::addBot) and
///   appends them to the roster, but never past k_max_bots: when the roster fills up first, only
///   the bots that fit are added and the sender privately gets "bot limit is 32 (<n> present)"
///   with n the roster size before the command; `/kick`, `/spec` and `/team` go through
///   `GameHost::kickAgent`/`forceSpectate`/`forceTeam` (a bot's `/team` is a kick plus one
///   same-suit bot on the new team). `GameHost::setCommandSessionFacts` is refreshed after every
///   roster or map change. `map`'s own copy is used only to build the FIRST world -- from then on
///   this thread reads its own freshly loaded copy for spawn placement. Runs until
///   platform::stopRequested() (platform/stop_signal.hpp: the caller installs the handlers, so
///   Ctrl-C or SIGTERM stops it), checked once per tick; it then logs "[serve] stopping" and
///   returns 0. `upnp_enabled` (GameConfig::upnp) starts a HostPortMapping right after `port` is
///   bound; returning releases that mapping (a kill that skips the handlers leaves it to expire
///   with its lease).
///   The out-of-band overview queries (live match and terrain) are answered through an
///   OverviewLog (session/overview_log.hpp) of serve_settings.spectator_delay_s: while
///   GameHost::matchDelayed() (a delay above 0 outside the ladder modes) the answer is as the
///   match was that long ago, and an empty frame until a kept frame is that old.
///   `resolveAdminPassword(serve_settings.admin_password, <random seed>)` goes to
///   GameHost::setAdminPassword before the first poll, and `adminPasswordLine` of it is printed
///   right after the hosting banner (prefix "[serve] ").
///   Replay recording: a server-role replay::RecordingSession over
///   `serve_settings.replay` with `ring` forced off. GameHost::setRecordFeed(true) runs before the
///   first tick; `beginMap(<stem of serve_settings.map_name>)` runs before the loop (so
///   `record_on_start` opens the first file, and "[serve] recording replays to <dir> (<fidelity>)"
///   is logged at start-up) and again after every `/map` that loaded; after every tick,
///   `serverTick(host.state(), host.lastAppliedInput(), host.takeRecordFeed())`. `/restart` and
///   `/mode` keep the file. A RecordCommand starts recording ("recording to <name>", or
///   "recording failed: <what>") or stops it ("saved <name>"; nothing when idle), answered
///   privately to its sender and logged as "[serve] <line>". GameHost::setRecordingStatus is set
///   at start and after every executed command. A file that cannot be created is logged as
///   "[serve] recording failed: <what>" and leaves recording off.
///   Pacing and load: the loop holds a platform::TimerResolutionRequest for its whole run and
///   sleeps until each next tick's absolute deadline (an overrun is caught up back to back). Every
///   iteration's work time and its backlog past the next deadline feed a TickLoadMeter
///   (session/tick_load.hpp); each completed window is logged as "[serve] <tickLoadLine>" while
///   a player is connected. Each completed window also closes the host's input-timing windows
///   (GameHost::takeJoinerInputTimings): the tick line carries their pooled slack, and each joiner
///   whose window shows late input (inputTimingLate) is logged as "[serve] <inputTimingLine>"
///   right after it, in join order. Each completed window also logs "[serve] <netStatsLine>"
///   (session/net_stats.hpp) with the window's channel deltas and
///   GameHost::takeVersionRefusals(), when a player is connected or the window admitted, dropped
///   or refused anyone. A window with sustainedOverrun also logs "[serve] warning:
///   falling behind the tick rate (<late> of <ticks> ticks late)", players or not. `capture`: with
///   a non-empty `capture.out` the loop records a "serve" ThreadProfile (capture retention and
///   warm-up, one frame per iteration with the scopes serve.poll, serve.tick, serve.record and
///   serve.commands, the tick as its budget) and writes it with profile::writeCapture to
///   `capture.out` after the loop ends, logging "[profile] wrote <out>/trace.json and
///   <out>/summary.json". `capture.seconds` ends the loop that long after it started, logged as
///   "[serve] --profile-seconds reached". Returns 0 after platform::stopRequested() or
///   `capture.seconds`. An std::exception escaping one loop iteration (poll, tick, record or
///   commands) ends the loop: "[serve] fatal: <what>" is printed instead of "[serve] stopping", an
///   active recording is stopped and saved
///   ("[serve] saved <name>"), the profile capture is written as on a normal stop, and 1 is
///   returned. Anything that is not an std::exception still terminates.
[[nodiscard]] int runDedicatedServer(GameMap const* map, ServeSettings serve_settings,
                                     std::uint16_t port, MovementConstraint session_constraint,
                                     ModeRules mode_rules, std::int32_t ctf_overtime_min,
                                     double respawn_delay_s, double spawn_reservation_distance_m,
                                     int bots, int bot_team, bool upnp_enabled,
                                     ServeProfile const& capture = {});

}  // namespace unbound
