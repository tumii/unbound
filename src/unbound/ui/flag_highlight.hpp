/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/world/team_palette.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/state/flag.hpp"

// Pure decision for the 3D backend's world-anchored flag markers (box corners + CAPTURE/RETURN
// text, render/hud_overlays_3d.hpp's drawFlagMarker3d): which flags a given viewer gets a marker
// for, and which word each one shows -- renderer-free, unit-tested.

namespace unbound::ui {

/// \brief Which word a flag marker shows: the player should go pick this flag up (k_capture,
///   drawn either on an off-stand enemy flag, on the MERC flag or a zone flag the viewer's team
///   does not own anywhere but in the viewer's own hands, or on the viewer's own empty stand while
///   the viewer already carries a flag), or should touch it to send it home (k_return, the viewer's
///   own off-stand flag, a zone flag its team owns included).
enum class FlagHighlightWord : std::uint8_t { k_capture, k_return };

/// \brief One marker: `flag_index` into the input vector; `at_stand` true = mark the stand
///   (`FlagSpawn::stand`), false = mark the flag itself (`position`, or the holder for k_carried).
struct FlagHighlight {
    std::size_t flag_index = 0;
    bool at_stand = false;
    FlagHighlightWord word = FlagHighlightWord::k_capture;
};

/// \brief Which flags a viewer (`viewer_agent_id` on `viewer_team`) gets a marker for. (z) A zone
///   flag (`isZoneFlag`) that the viewer's numbered team owns (`flagIsOwn`): k_return on the flag
///   while it is not k_home, nothing at home. Every other zone flag follows (n). Other neutral
///   flags (`spawn.team_id` not a numbered team, i.e. team 0): (n) a k_capture marker on the flag
///   in every phase (k_home, k_dropped, k_flying, k_carried), for every viewer, except a k_carried
///   flag whose `holder == viewer_agent_id` while `viewer_team != k_spectator_team` (the viewer
///   carries it: no marker). Numbered flags: (a) every flag of ANOTHER team that is not k_home and
///   is not held by the viewer -> k_capture on the flag; (b) every flag of the viewer's OWN team
///   that is not k_home -> k_return on the flag; (c) while the viewer holds a flag
///   (`flagIndexHeldBy(flags, viewer_agent_id)`), the viewer's own team's flag that IS k_home ->
///   k_capture at its stand (a zone flag's stand never, whoever owns it). A viewer on no numbered
///   team (0 / spectator) gets (a) for every off-stand numbered flag and never (z)/(b)/(c). Every
///   (z), (n) and (a)/(b) marker has `at_stand == false`. Output in `flags` index order, (c) last.
/// \detail Pure. A bodiless spectator is passed as agent 0 on `k_spectator_team`; agent 0 is
///   also the listen host, so the spectator test keeps (n) from hiding the host's carried flag.
[[nodiscard]] inline std::vector<FlagHighlight> flagHighlights(std::vector<FlagState> const& flags,
                                                               std::uint64_t viewer_agent_id,
                                                               std::uint8_t viewer_team) {
    bool const numbered_viewer = isNumberedTeam(viewer_team);
    std::vector<FlagHighlight> out;
    for (std::size_t i = 0; i < flags.size(); ++i) {
        FlagState const& flag = flags[i];
        bool const off_stand = flag.live.phase != FlagPhase::k_home;
        if (isZoneFlag(flag) && numbered_viewer && flagIsOwn(flag, viewer_team)) {
            if (off_stand) out.push_back(FlagHighlight{i, false, FlagHighlightWord::k_return});
            continue;
        }
        if (!isNumberedTeam(flag.spawn.team_id)) {
            bool const carried_by_viewer = flag.live.phase == FlagPhase::k_carried &&
                                           flag.live.holder == viewer_agent_id &&
                                           viewer_team != k_spectator_team;
            if (!carried_by_viewer) {
                out.push_back(FlagHighlight{i, false, FlagHighlightWord::k_capture});
            }
            continue;
        }
        if (!numbered_viewer) {
            if (off_stand) out.push_back(FlagHighlight{i, false, FlagHighlightWord::k_capture});
            continue;
        }
        bool const own_flag = flag.spawn.team_id == viewer_team;
        if (own_flag) {
            if (off_stand) out.push_back(FlagHighlight{i, false, FlagHighlightWord::k_return});
            continue;
        }
        bool const held_by_viewer =
            flag.live.phase == FlagPhase::k_carried && flag.live.holder == viewer_agent_id;
        if (off_stand && !held_by_viewer) {
            out.push_back(FlagHighlight{i, false, FlagHighlightWord::k_capture});
        }
    }
    if (numbered_viewer && flagIndexHeldBy(flags, viewer_agent_id).has_value()) {
        for (std::size_t i = 0; i < flags.size(); ++i) {
            if (flags[i].spawn.team_id == viewer_team && flags[i].live.phase == FlagPhase::k_home) {
                out.push_back(FlagHighlight{i, true, FlagHighlightWord::k_capture});
            }
        }
    }
    return out;
}

}  // namespace unbound::ui
