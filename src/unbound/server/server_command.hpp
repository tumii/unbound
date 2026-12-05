/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "src/unbound/replay/replay_format.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {

/// \brief Load the map `stem` from the catalogue and restart the match on it (`/map`,
///   `/mode <mode> <map>`, a map vote); with `mode` set, switch to that mode on the new map as
///   `/mode` would.
struct ChangeMapCommand {
    std::string stem;
    std::optional<ModeKind> mode;  ///< unset = keep the current mode
    /// A k_mode_presets name; set only together with `mode`, which is then that preset's kind.
    std::optional<std::string> preset;
};

/// \brief Switch the running match to `kind` on the current map (`/mode`).
struct SetModeCommand {
    ModeKind kind = ModeKind::k_roam;
    std::optional<std::string> preset;  ///< a k_mode_presets name whose kind is `kind`
};

/// \brief Restart the match on the current map, teams kept (`/restart`).
struct RestartCommand {};

/// \brief Add `count` bots on `team`; `suit` unset rotates light, medium, heavy (`/bot spawn`).
struct SpawnBotsCommand {
    std::uint8_t team = 0;
    int count = 0;
    std::optional<suit::SuitType> suit;
};

/// \brief Remove `agent_id` from the session: disconnect a joiner, delete a bot (`/kick`).
struct KickCommand {
    std::uint64_t agent_id = 0;
};

/// \brief How long a kickban keeps a uid out, in seconds of host time.
inline constexpr std::int64_t k_kickban_duration_s = 600;

/// \brief Kick the joiner `agent_id` and ban its uid for k_kickban_duration_s (`/kickban`).
struct KickBanCommand {
    std::uint64_t agent_id = 0;
};

/// \brief Stop (`muted`) or resume routing the joiner `agent_id`'s chat lines and voice calls to
///   anyone (`/mute`, `/unmute`).
struct MuteCommand {
    std::uint64_t agent_id = 0;
    bool muted = true;
};

/// \brief Move the human `agent_id` to spectators (`/spec`).
struct SpectateCommand {
    std::uint64_t agent_id = 0;
};

/// \brief Move `agent_id` to `team`; a bot is replaced by one of its suit on `team` (`/team`).
struct MoveTeamCommand {
    std::uint64_t agent_id = 0;
    std::uint8_t team = 0;
};

/// \brief Give up the sender's duel slot during warmup (`/forfeit`).
struct ForfeitCommand {
    std::uint64_t agent_id = 0;  ///< the sender
};

/// \brief Toggle the sender's ready in warmup (`/ready`).
struct ReadyCommand {
    std::uint64_t agent_id = 0;  ///< the sender
};

/// \brief Count the warmup as ready (`/force ready`).
struct ForceReadyCommand {
    std::uint64_t agent_id = 0;  ///< the sender, named in the announcement
};

/// \brief Start or stop the server's replay recording (`/record`).
struct RecordCommand {
    enum class Action : std::uint8_t { k_start, k_stop };
    Action action = Action::k_start;
    std::optional<replay::Fidelity> fidelity;  ///< k_start only; unset = the configured one
};

/// \brief Make the joiner `agent_id` an admin (`/admin <password>` for the sender itself,
///   `/force admin <player>`); GameHost applies it at once, it is never queued.
struct GrantAdminCommand {
    std::uint64_t agent_id = 0;
};

/// \brief Set the match-rule setting `key` (a k_rule_settings key) to `value` from the next map
///   or mode change (`/force <key> <value>`, a settings vote).
struct SetRuleSettingCommand {
    std::string key;
    std::int64_t value = 0;
};

/// \brief What a vote may decide: the commands their `/force` twins yield.
using VoteProposal =
    std::variant<ChangeMapCommand, SetModeCommand, RestartCommand, KickCommand, SpectateCommand,
                 MoveTeamCommand, KickBanCommand, MuteCommand, SetRuleSettingCommand>;

/// \brief Call a vote on `proposal` (`/vote`); `question` names it in every vote line.
struct CallVoteCommand {
    std::uint64_t caller = 0;
    VoteProposal proposal;
    std::string question;
};

/// \brief One ballot on the running vote (`/y`, `/yes`, `/n`, `/no`).
struct CastVoteCommand {
    std::uint64_t agent_id = 0;
    bool yes = true;
};

/// \brief One resolved chat command, executed by the session thread between ticks.
using ServerCommand =
    std::variant<ChangeMapCommand, SetModeCommand, RestartCommand, SpawnBotsCommand, KickCommand,
                 SpectateCommand, MoveTeamCommand, RecordCommand, ForfeitCommand, ReadyCommand,
                 ForceReadyCommand, CallVoteCommand, CastVoteCommand, GrantAdminCommand,
                 KickBanCommand, MuteCommand, SetRuleSettingCommand>;

/// \brief A command awaiting execution on the session thread, with the agent that issued it
///   (the recipient of any execution-time reply).
struct PendingCommand {
    std::uint64_t from_agent = 0;
    ServerCommand command;
};

/// \brief One targetable player as the command parser sees it.
struct CommandPlayer {
    std::uint64_t agent_id = 0;
    std::string name;
    std::uint8_t team = 0;  ///< k_spectator_team while spectating
    bool is_bot = false;
    bool is_host = false;   ///< the listen host's or local player's own ego (k_ego_agent_id)
    bool is_admin = false;  ///< a joiner GameHost holds as admin
    bool is_muted = false;  ///< GameHost::isMuted
};

}  // namespace unbound
