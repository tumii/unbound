#include "src/unbound/server/flag_presence.hpp"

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

std::vector<FlagState> seededFlags(GameMap const& map, ModeRules const& rules) {
    std::vector<FlagState> flags = initialFlags(map);
    if (!flagScoringOn(rules)) {
        std::erase_if(flags,
                      [](FlagState const& flag) { return flag.spawn.team_id == k_merc_team; });
    }
    return flags;
}

}  // namespace unbound
