/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tests/loopback/presented_view.hpp"

#include <algorithm>
#include <sstream>
#include <string_view>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound::loopback {
namespace {

/// \brief The dump's name of `phase`.
std::string_view phaseName(MatchPhase phase) {
    switch (phase) {
        case MatchPhase::k_warmup:
            return "warmup";
        case MatchPhase::k_live:
            return "live";
        case MatchPhase::k_intermission:
            return "intermission";
    }
    return "live";
}

/// \brief Writes `x,y,z` of `state`'s body position in whole millimetres.
void writePosition(std::ostringstream& out, PlayerState const& state) {
    auto const& p = state.live.body.position;
    out << toMillimeters(p.x) << ',' << toMillimeters(p.y) << ',' << toMillimeters(p.z);
}

}  // namespace

std::string formatPresentedView(SessionView const& view) {
    std::ostringstream out;
    out << "session map=" << view.session.map_name << " connected=" << int{view.connect.connected}
        << " refusal=" << static_cast<int>(view.connect.refusal) << '\n';

    MatchViewState const& match = view.match;
    out << "match mode=" << modeName(match.mode) << " phase=" << phaseName(match.phase)
        << " round=" << match.round_index << " teams=" << static_cast<int>(match.team_count)
        << " scores=";
    if (match.team_count == 0) {
        out << '-';
    } else {
        for (int team = 1; team <= match.team_count; ++team) {
            if (team > 1) out << ',';
            out << match.team_scores.at(static_cast<std::size_t>(team));
        }
    }
    out << '\n';

    LocalPlayerView const& local = view.local;
    out << "local agent=";
    if (local.agent_id) {
        out << *local.agent_id;
    } else {
        out << '-';
    }
    out << " body=" << int{local.has_body} << " team=" << static_cast<int>(local.server_team)
        << " forced=" << local.forced_team_moves << " modes=" << local.mode_changes
        << " deaths=" << view.local_death.count << " killcam=" << int{view.killcam.active}
        << " spawn_ready=" << int{local.spawn_release_ready} << '\n';

    if (local.has_body) {
        out << "self pos_mm=";
        writePosition(out, local.state);
        out << " armor=" << local.state.live.vitals.armor
            << " energy=" << local.state.live.vitals.energy
            << " slot=" << static_cast<int>(local.state.live.slots.current) << '\n';
    }

    std::vector<AgentIdentity> roster = *view.roster;
    std::ranges::stable_sort(roster, {}, &AgentIdentity::agent_id);
    for (AgentIdentity const& entry : roster) {
        out << "roster " << entry.agent_id << ' ' << entry.name << '\n';
    }

    std::vector<PlayerState> others = *view.others;
    std::ranges::stable_sort(others, {}, [](PlayerState const& s) { return s.spawn.agent_id; });
    for (PlayerState const& other : others) {
        out << "agent " << other.spawn.agent_id << " team=" << static_cast<int>(other.spawn.team_id)
            << " suit=" << suit::name(other.spawn.suit_type) << " pos_mm=";
        writePosition(out, other);
        out << " armor=" << other.live.vitals.armor
            << " slot=" << static_cast<int>(other.live.slots.current) << '\n';
    }

    out << "counts projectiles=" << view.projectiles->size()
        << " explosions=" << view.explosions->size() << " deployables=" << view.deployables->size()
        << " flags=" << view.flags->size() << '\n';

    for (ChatLineTag const& line : *view.chat) {
        out << "chat " << line.from_agent << ' '
            << (line.scope == ChatScope::k_team ? "team" : "all") << ' ' << line.text << '\n';
    }

    for (MatchEventTag const& tag : match.events) {
        MatchEventData const& event = tag.event;
        out << "event kind=" << static_cast<int>(event.kind) << " subject=" << event.subject_agent
            << " other=" << event.other_agent << " team=" << static_cast<int>(event.winner_team)
            << " value=" << event.value << '\n';
    }

    out << "poll vote=" << int{view.poll.state.vote.has_value()};
    if (view.poll.state.vote) {
        VotePoll const& vote = *view.poll.state.vote;
        out << " yes=" << static_cast<int>(vote.yes) << " no=" << static_cast<int>(vote.no)
            << " own=" << static_cast<int>(vote.own);
    }
    out << '\n';
    return out.str();
}

}  // namespace unbound::loopback
