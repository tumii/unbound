/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>

#include "src/unbound/shell/session_datums.hpp"

namespace unbound::loopback {

/// \brief What one player's published view presents, as text, one fact per line, each line
///   ended by '\n', in this order:
///   1. `session map=<session.map_name> connected=<0|1> refusal=<int(connect.refusal)>`
///   2. `match mode=<modeName(match.mode)> phase=<warmup|live|intermission> round=<round_index>
///      teams=<match.team_count> scores=<s1>,...,<sN>` (one line) where N = match.team_count and
///      s_i = match.team_scores[i]; `scores=-` when team_count is 0.
///   3. `local agent=<id|-> body=<0|1> team=<local.server_team> forced=<forced_team_moves>
///      modes=<mode_changes> deaths=<local_death.count> killcam=<0|1>
///      spawn_ready=<0|1>` (one line); `-` when local.agent_id is empty.
///   4. only with local.has_body: `self pos_mm=<x>,<y>,<z> armor=<a> energy=<e> slot=<s>` from
///      local.state (position as toMillimeters of each axis, live.vitals.armor/energy,
///      live.slots.current).
///   5. per roster entry, ascending agent_id: `roster <agent_id> <name>`.
///   6. per `others` entry, ascending spawn.agent_id: `agent <id> team=<spawn.team_id>
///      suit=<suit::name> pos_mm=<x>,<y>,<z> armor=<a> slot=<s>`.
///   7. `counts projectiles=<n> explosions=<n> deployables=<n> flags=<n>` (sizes of those lists).
///   8. per chat line, in view order (oldest first): `chat <from_agent> <all|team> <text>`.
///   9. per match.events entry, in view order: `event kind=<int(kind)> subject=<subject_agent>
///      other=<other_agent> team=<winner_team> value=<value>`.
///   10. `poll vote=<0|1>` (poll.state.vote engaged), plus ` yes=<y> no=<n> own=<int(own)>` when
///      engaged.
///   Integers in decimal; booleans 0/1; text fields verbatim (a name or chat text may hold
///   spaces; it is always the line's last field).
/// \detail Pure. A default-constructed SessionView gives exactly lines 1, 2, 3, 7 and 10 (no
///   self, roster, agent, chat or event line).
[[nodiscard]] std::string formatPresentedView(SessionView const& view);

}  // namespace unbound::loopback
