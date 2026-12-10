/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/flag_presence.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/physics/flag.hpp"

namespace unbound {

bool flagScoringOn(ModeRules const& rules) {
    bool const per_kill =
        (rules.scoring == ScoringKind::k_kills || rules.scoring == ScoringKind::k_lives) &&
        rules.flag_kill_holder != rules.flag_kill_others;
    bool const hold =
        rules.scoring == ScoringKind::k_kills && rules.team_count == 0 && rules.flag_hold_score > 0;
    return per_kill || hold;
}

FlagModeNeed flagModeNeed(ModeRules const& rules) {
    if (rules.kind == ModeKind::k_ctf || rules.kind == ModeKind::k_slice_wars) {
        return FlagModeNeed::k_two_flag;
    }
    return flagScoringOn(rules) ? FlagModeNeed::k_one_flag : FlagModeNeed::k_none;
}

std::optional<std::string> flagModeRefusal(ModeRules const& rules, std::string_view mode_name,
                                           MapFlagModes offered, std::string_view map_stem) {
    std::string_view kind;
    switch (flagModeNeed(rules)) {
        case FlagModeNeed::k_two_flag:
            if (offered.two_flag) return std::nullopt;
            kind = "two-flag";
            break;
        case FlagModeNeed::k_one_flag:
            if (offered.one_flag) return std::nullopt;
            kind = "one-flag";
            break;
        case FlagModeNeed::k_none:
            return std::nullopt;
    }
    return std::string(mode_name) + " needs a " + std::string(kind) + " map; " +
           std::string(map_stem) + " is not one";
}

FlagSeed flagSeedFor(ModeRules const& rules) {
    switch (flagModeNeed(rules)) {
        case FlagModeNeed::k_two_flag:
            return FlagSeed::k_numbered;
        case FlagModeNeed::k_one_flag:
            return FlagSeed::k_merc;
        case FlagModeNeed::k_none:
            break;
    }
    return rules.kind == ModeKind::k_roam ? FlagSeed::k_numbered : FlagSeed::k_none;
}

std::vector<FlagState> seededFlags(GameMap const& map, ModeRules const& rules) {
    std::vector<FlagState> flags = initialFlags(map);
    FlagSeed const seed = flagSeedFor(rules);
    std::erase_if(flags, [seed](FlagState const& flag) {
        bool const merc = flag.spawn.team_id == k_merc_team;
        return seed == FlagSeed::k_none || (seed == FlagSeed::k_merc) != merc;
    });
    return flags;
}

}  // namespace unbound
