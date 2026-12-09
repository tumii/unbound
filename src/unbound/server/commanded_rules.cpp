/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/commanded_rules.hpp"

namespace unbound {

ModeRules rulesForCommandedMode(ModeKind kind, ModeRules const& configured,
                                std::int32_t ctf_overtime_min) {
    ModeRules rules = rulesFor(kind);
    rules.friendly_fire = configured.friendly_fire;
    rules.flag_return_s = configured.flag_return_s;
    rules.flag_kill_holder = configured.flag_kill_holder;
    rules.flag_kill_others = configured.flag_kill_others;
    rules.flag_hold_score = configured.flag_hold_score;
    if (kind == ModeKind::k_ctf) rules.overtime_min = ctf_overtime_min;
    return rules;
}

ModeRules rulesForModeChange(ModeKind kind, std::string_view preset, ModeRules const& configured,
                             std::int32_t ctf_overtime_min, RuleOverlay const& overlay) {
    ModeRules rules = rulesForCommandedMode(kind, configured, ctf_overtime_min);
    if (ModePreset const* const named = findModePreset(preset))
        rules = withModePreset(rules, *named);
    return withRuleOverlay(rules, overlay);
}

}  // namespace unbound
