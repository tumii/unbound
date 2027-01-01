/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_replay/scene_replay_args.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/server/flag_presence.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/game/voice_line.hpp"

namespace unbound::tools {

namespace {

/// \brief The mode a scene may run under named `text` (`modeName` spelling of roam, ffa, tdm or
///   ctf); nullopt for any other text.
[[nodiscard]] std::optional<ModeKind> sceneMode(std::string_view text) {
    for (ModeKind const kind :
         {ModeKind::k_roam, ModeKind::k_ffa, ModeKind::k_tdm, ModeKind::k_ctf}) {
        if (modeName(kind) == text) return kind;
    }
    return std::nullopt;
}

/// \brief The option name of the first staging option `script` sets (step 5 of
///   parseSceneReplayArgs' refusal list), or nullopt when it sets none.
[[nodiscard]] std::optional<std::string_view> firstStagingOption(SceneScript const& script) {
    std::array<std::pair<bool, std::string_view>, 11> const checks{{
        {script.flags, "--flags"},
        {script.flag_dropped, "--flag-dropped"},
        {script.flag_ahead_mm.has_value(), "--flag-ahead"},
        {script.zone_owner.has_value(), "--zone-owner"},
        {script.box_ahead_mm.has_value(), "--box"},
        {script.pole.has_value(), "--pole"},
        {!script.structures.empty(), "--structure"},
        {!script.rubber_patches.empty(), "--rubber-patch"},
        {script.deployables, "--deployables"},
        {script.match, "--match"},
        {script.verify_determinism, "--verify-determinism"},
    }};
    for (auto const& [set, name] : checks) {
        if (set) return name;
    }
    return std::nullopt;
}

/// \brief `text` as a decimal std::int64_t (an optional leading `-`, nothing else around it);
///   nullopt otherwise.
[[nodiscard]] std::optional<std::int64_t> decimal(std::string_view text) {
    std::int64_t value = 0;
    char const* const first = text.data();
    char const* const last = first + text.size();
    auto const [end, ec] = std::from_chars(first, last, value);
    if (ec != std::errc{} || end != last || text.empty()) return std::nullopt;
    return value;
}

/// \brief The role `--role` names by `word` (`flex`, `capper`, `offense`, `defense`,
///   `on_flag`); nullopt for any other text.
[[nodiscard]] std::optional<PlayerRole> roleWord(std::string_view word) {
    static constexpr std::array<std::pair<std::string_view, PlayerRole>, 5> k_words{{
        {"flex", PlayerRole::k_flex},
        {"capper", PlayerRole::k_capper},
        {"offense", PlayerRole::k_offense},
        {"defense", PlayerRole::k_defense},
        {"on_flag", PlayerRole::k_on_flag},
    }};
    for (auto const& [name, role] : k_words) {
        if (name == word) return role;
    }
    return std::nullopt;
}

/// \brief `text` split at its first `=` into a decimal index and the rest; nullopt without `=`
///   or with a non-decimal index.
[[nodiscard]] std::optional<std::pair<std::int64_t, std::string_view>> indexed(
    std::string_view text) {
    std::size_t const eq = text.find('=');
    if (eq == std::string_view::npos) return std::nullopt;
    std::optional<std::int64_t> const index = decimal(text.substr(0, eq));
    if (!index) return std::nullopt;
    return std::pair{*index, text.substr(eq + 1)};
}

/// \brief `text` as a finite decimal number (std::from_chars over the whole text); nullopt
///   otherwise.
[[nodiscard]] std::optional<double> finiteNumber(std::string_view text) {
    double value = 0.0;
    char const* const first = text.data();
    char const* const last = first + text.size();
    auto const [end, ec] = std::from_chars(first, last, value);
    if (ec != std::errc{} || end != last || text.empty() || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

/// \brief Whether `index` names one of `count` agents.
[[nodiscard]] bool isAgent(std::int64_t index, std::size_t count) {
    return index >= 0 && static_cast<std::uint64_t>(index) < count;
}

}  // namespace

ModeRules optionRules(SceneReplayOptions const& options) {
    ModeRules const rules = rulesFor(options.mode);
    if (!options.preset) return rules;
    return withModePreset(rules, *findModePreset(*options.preset));
}

std::string modeLabel(SceneReplayOptions const& options) {
    return options.preset ? *options.preset : std::string(modeName(options.mode));
}

std::optional<VoiceCall> sceneVoiceCall(SceneReplayOptions const& options, int agent,
                                        std::string_view path) {
    if (path.size() < 2 || path.front() != 'V') return std::nullopt;
    ui::VoiceMenuAvailability available;
    if (modeHasRoles(options.mode)) {
        auto const found = options.roles.find(agent);
        available.role = found == options.roles.end() ? PlayerRole::k_flex : found->second;
    }
    std::string page(1, 'V');
    for (std::size_t i = 1; i < path.size(); ++i) {
        ui::VoiceMenuStep const step = ui::stepVoiceMenu(page, path[i], available);
        bool const last = i + 1 == path.size();
        if (last) {
            auto const* const say = std::get_if<ui::VoiceMenuSay>(&step);
            if (say == nullptr) return std::nullopt;
            return say->call;
        }
        auto const* const descend = std::get_if<ui::VoiceMenuDescend>(&step);
        if (descend == nullptr) return std::nullopt;
        page = descend->path;
    }
    return std::nullopt;
}

std::variant<SceneReplayArgs, std::string> parseSceneReplayArgs(
    std::vector<std::string_view> const& args) {
    std::optional<std::string_view> mode_text;
    std::optional<std::string_view> viewer_text;
    std::optional<std::string_view> clock_text;
    std::vector<std::string_view> score_texts;
    std::vector<std::string_view> route_texts;
    std::vector<std::string_view> role_texts;
    std::vector<std::string_view> speed_texts;
    std::vector<std::string_view> stats_texts;
    std::optional<std::string_view> merc_text;
    std::vector<std::string_view> voice_texts;
    std::vector<std::string_view> place_texts;
    std::vector<std::string_view> scene_args;
    scene_args.reserve(args.size());
    for (std::size_t i = 0; i < args.size(); ++i) {
        std::string_view const arg = args[i];
        if (arg == "--mode" || arg == "--viewer") {
            if (i + 1 >= args.size()) return std::string(arg) + " needs a value";
            (arg == "--mode" ? mode_text : viewer_text) = args[i + 1];
            ++i;
            continue;
        }
        if (arg == "--route-agent" || arg == "--role" || arg == "--speed" || arg == "--stats" ||
            arg == "--voice" || arg == "--place") {
            if (i + 1 >= args.size()) return std::string(arg) + " needs a value";
            std::vector<std::string_view>& texts = arg == "--route-agent" ? route_texts
                                                   : arg == "--role"      ? role_texts
                                                   : arg == "--speed"     ? speed_texts
                                                   : arg == "--stats"     ? stats_texts
                                                   : arg == "--voice"     ? voice_texts
                                                                          : place_texts;
            texts.push_back(args[i + 1]);
            ++i;
            continue;
        }
        if (arg == "--merc-flag") {
            if (i + 1 >= args.size()) return std::string(arg) + " needs a value";
            merc_text = args[i + 1];
            ++i;
            continue;
        }
        if (arg == "--team-score" || arg == "--clock-left") {
            if (i + 1 >= args.size()) return std::string(arg) + " needs a value";
            if (arg == "--team-score") {
                score_texts.push_back(args[i + 1]);
            } else {
                clock_text = args[i + 1];
            }
            ++i;
            continue;
        }
        scene_args.push_back(arg);
    }

    std::variant<SceneScript, std::string> parsed = parseSceneArgs(scene_args);
    if (std::string* error = std::get_if<std::string>(&parsed)) return std::move(*error);

    SceneReplayArgs out;
    out.script = std::move(std::get<SceneScript>(parsed));
    SceneScript const& script = out.script;

    if (mode_text) {
        std::optional<ModeKind> const mode = sceneMode(*mode_text);
        ModePreset const* const preset = findModePreset(*mode_text);
        if (!mode && preset == nullptr) {
            return "unsupported --mode '" + std::string(*mode_text) + "'";
        }
        if (mode) {
            out.options.mode = *mode;
        } else {
            out.options.mode = preset->kind;
            out.options.preset = std::string(preset->name);
        }
    }
    if (script.map_name.empty() || script.map_name == "flat" ||
        script.map_name.ends_with(k_map_file_suffix)) {
        return std::string("--map must be a catalogue map stem");
    }
    if (std::optional<std::string_view> const option = firstStagingOption(script)) {
        return "scene_replay does not take " + std::string(*option);
    }
    if (!script.out_dir.ends_with(k_replay_file_suffix)) {
        return "--out must end in " + std::string(k_replay_file_suffix);
    }

    ModeRules const rules = optionRules(out.options);
    std::string const mode_name = modeLabel(out.options);
    int const team_count = rules.team_count;
    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        int const team = script.agents[i].team;
        if (team > team_count) {
            return "agent " + std::to_string(i) + ": team " + std::to_string(team) + " is beyond " +
                   mode_name + "'s " + std::to_string(team_count) + " teams";
        }
    }

    if (viewer_text) {
        int viewer = -1;
        char const* const first = viewer_text->data();
        char const* const last = first + viewer_text->size();
        auto const [end, ec] = std::from_chars(first, last, viewer);
        if (ec != std::errc{} || end != last || viewer < 0 ||
            static_cast<std::size_t>(viewer) >= script.agents.size()) {
            return "invalid --viewer '" + std::string(*viewer_text) + "'";
        }
        out.options.viewer = viewer;
    }

    for (std::string_view const text : score_texts) {
        std::size_t const eq = text.find('=');
        std::optional<std::int64_t> const team =
            eq == std::string_view::npos ? std::nullopt : decimal(text.substr(0, eq));
        std::optional<std::int64_t> const value =
            eq == std::string_view::npos ? std::nullopt : decimal(text.substr(eq + 1));
        if (!team || !value) return "invalid --team-score '" + std::string(text) + "'";
        if (*team < 1 || *team > team_count) {
            return "--team-score: team " + std::to_string(*team) + " is beyond " + mode_name +
                   "'s " + std::to_string(team_count) + " teams";
        }
        bool const lives = rules.scoring == ScoringKind::k_lives;
        std::int64_t const lo = lives ? 1 : 0;
        std::int64_t const hi = lives ? static_cast<std::int64_t>(rules.score_limit)
                                      : static_cast<std::int64_t>(rules.score_limit) - 1;
        if (*value < lo || *value > hi) {
            return "--team-score " + std::to_string(*team) + "=" + std::to_string(*value) +
                   " is outside " + std::to_string(lo) + ".." + std::to_string(hi) + " for " +
                   mode_name;
        }
        out.options.team_scores[static_cast<std::size_t>(*team)] = *value;
    }

    if (clock_text) {
        std::optional<std::int64_t> const clock = decimal(*clock_text);
        if (!clock) return "invalid --clock-left '" + std::string(*clock_text) + "'";
        if (rules.time_limit_s == 0) return "--clock-left: " + mode_name + " has no live clock";
        if (*clock < 1 || *clock > static_cast<std::int64_t>(rules.time_limit_s)) {
            return "--clock-left " + std::to_string(*clock) + " is outside 1.." +
                   std::to_string(rules.time_limit_s) + " for " + mode_name;
        }
        out.options.clock_left_s = *clock;
    }

    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        int const flag_team = script.agents[i].flag_team;
        if (flag_team == 0) continue;
        std::string const agent = "agent " + std::to_string(i) + ": ";
        if (flag_team > team_count) {
            return agent + "flag team " + std::to_string(flag_team) + " is beyond " + mode_name +
                   "'s " + std::to_string(team_count) + " teams";
        }
        if (flag_team == script.agents[i].team) return agent + "cannot carry its own team's flag";
        for (std::size_t j = 0; j < i; ++j) {
            if (script.agents[j].flag_team == flag_team) {
                return agent + "team " + std::to_string(flag_team) +
                       "'s flag is already carried by agent " + std::to_string(j);
            }
        }
    }

    std::vector<bool> follows(script.agents.size(), false);
    for (std::string_view const text : route_texts) {
        std::size_t const eq = text.find('=');
        std::optional<std::int64_t> const index =
            eq == std::string_view::npos ? std::nullopt : decimal(text.substr(0, eq));
        if (!index || eq + 1 >= text.size()) {
            return "invalid --route-agent '" + std::string(text) + "'";
        }
        if (*index < 0 || static_cast<std::uint64_t>(*index) >= script.agents.size()) {
            return "--route-agent: no agent " + std::to_string(*index);
        }
        std::size_t const agent = static_cast<std::size_t>(*index);
        if (follows[agent]) {
            return "--route-agent: agent " + std::to_string(agent) + " already follows a route";
        }
        follows[agent] = true;
        out.options.route_agents.push_back(
            SceneRouteAgentArg{static_cast<int>(agent), std::string(text.substr(eq + 1))});
    }
    for (SceneAction const& action : script.actions) {
        if (action.agent >= 0 && static_cast<std::size_t>(action.agent) < follows.size() &&
            follows[static_cast<std::size_t>(action.agent)]) {
            return "agent " + std::to_string(action.agent) +
                   " follows a route and takes no --do actions";
        }
    }
    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        if (follows[i] && script.agents[i].flag_team != 0) {
            return "agent " + std::to_string(i) + " follows a route and cannot start with a flag";
        }
    }

    for (std::string_view const text : role_texts) {
        auto const parsed_role = indexed(text);
        std::optional<PlayerRole> const role =
            parsed_role ? roleWord(parsed_role->second) : std::nullopt;
        if (!role) return "invalid --role '" + std::string(text) + "'";
        std::int64_t const index = parsed_role->first;
        if (!isAgent(index, script.agents.size())) {
            return "--role: no agent " + std::to_string(index);
        }
        if (!modeHasRoles(out.options.mode)) return "--role: " + mode_name + " has no roles";
        int const team = script.agents[static_cast<std::size_t>(index)].team;
        if (team < 1 || team > team_count) {
            return "agent " + std::to_string(index) + ": a role needs a numbered team";
        }
        out.options.roles[static_cast<int>(index)] = *role;
    }

    for (std::string_view const text : speed_texts) {
        auto const parsed_speed = indexed(text);
        std::optional<std::int64_t> const kmh =
            parsed_speed ? decimal(parsed_speed->second) : std::nullopt;
        if (!kmh || *kmh < 0 || *kmh > 400) return "invalid --speed '" + std::string(text) + "'";
        std::int64_t const index = parsed_speed->first;
        if (!isAgent(index, script.agents.size())) {
            return "--speed: no agent " + std::to_string(index);
        }
        if (follows[static_cast<std::size_t>(index)]) {
            return "agent " + std::to_string(index) + " follows a route and takes no --speed";
        }
        out.options.speeds_kmh[static_cast<int>(index)] = static_cast<int>(*kmh);
    }

    bool const teamless_kills = team_count == 0 && rules.scoring == ScoringKind::k_kills;
    for (std::string_view const text : stats_texts) {
        auto const parsed_stats = indexed(text);
        std::vector<std::int64_t> fields;
        bool valid = parsed_stats.has_value();
        if (valid) {
            std::string_view rest = parsed_stats->second;
            while (valid) {
                std::size_t const colon = rest.find(':');
                std::optional<std::int64_t> const field = decimal(rest.substr(0, colon));
                if (!field || *field < 0) valid = false;
                if (valid) fields.push_back(*field);
                if (colon == std::string_view::npos) break;
                rest = rest.substr(colon + 1);
            }
        }
        bool const extended = fields.size() == 5 || fields.size() == 6;
        if (valid && extended && fields[4] > std::numeric_limits<std::int32_t>::max())
            valid = false;
        if (!valid || fields.size() < 3 || fields.size() > 6) {
            return "invalid --stats '" + std::string(text) + "'";
        }
        std::int64_t const index = parsed_stats->first;
        if (!isAgent(index, script.agents.size())) {
            return "--stats: no agent " + std::to_string(index);
        }
        bool const has_banked = fields.size() == 4 || fields.size() == 6;
        if (teamless_kills && !has_banked) return "--stats: " + mode_name + " needs a banked score";
        if (!teamless_kills && has_banked) return "--stats: " + mode_name + " has no banked score";
        SceneStatsArg row{fields[0], fields[1], fields[2], 0, 0, std::nullopt};
        if (extended) {
            row.damage_taken = fields[3];
            row.top_speed_mm_s = fields[4];
        }
        if (has_banked) {
            std::int64_t const hi = static_cast<std::int64_t>(rules.score_limit) - 1;
            if (rules.score_limit != 0 && fields.back() > hi) {
                return "--stats " + std::string(text) + " is outside 0.." + std::to_string(hi) +
                       " for " + mode_name;
            }
            row.banked = fields.back();
        }
        out.options.stats[static_cast<int>(index)] = row;
    }

    if (merc_text) {
        std::optional<std::int64_t> const index = decimal(*merc_text);
        if (!index || !isAgent(*index, script.agents.size())) {
            return "invalid --merc-flag '" + std::string(*merc_text) + "'";
        }
        if (!flagScoringOn(rules)) return "--merc-flag: " + mode_name + " has no MERC flag";
        std::size_t const agent = static_cast<std::size_t>(*index);
        if (script.agents[agent].flag_team != 0) {
            return "agent " + std::to_string(agent) + ": carries a team flag already";
        }
        if (follows[agent]) {
            return "agent " + std::to_string(agent) +
                   " follows a route and cannot start with a flag";
        }
        out.options.merc_flag_agent = static_cast<int>(agent);
    }

    std::int64_t const last_ms = lastSceneTick(script) * k_scene_tick_ms;
    for (std::string_view const text : voice_texts) {
        std::size_t const at = text.rfind('@');
        auto const parsed_voice = indexed(text.substr(0, at));
        std::optional<std::int64_t> const time =
            at == std::string_view::npos ? std::nullopt : decimal(text.substr(at + 1));
        if (!parsed_voice || !time || parsed_voice->second.empty()) {
            return "invalid --voice '" + std::string(text) + "'";
        }
        std::int64_t const index = parsed_voice->first;
        if (!isAgent(index, script.agents.size())) {
            return "--voice: no agent " + std::to_string(index);
        }
        if (*time < 0 || *time % k_scene_tick_ms != 0 || *time > last_ms) {
            return "--voice: time " + std::to_string(*time) + " is not a scene tick";
        }
        std::string const path(parsed_voice->second);
        std::optional<VoiceCall> const call =
            sceneVoiceCall(out.options, static_cast<int>(index), path);
        if (!call) {
            return "--voice: '" + path + "' is not a line agent " + std::to_string(index) +
                   " can say in " + mode_name;
        }
        out.options.voices.push_back({static_cast<int>(index), path, *call, *time});
    }
    for (std::string_view const text : place_texts) {
        std::string const invalid = "invalid --place '" + std::string(text) + "'";
        std::size_t const at = text.rfind('@');
        auto const parsed_place = indexed(text.substr(0, at));
        std::optional<std::int64_t> const time =
            at == std::string_view::npos ? std::nullopt : decimal(text.substr(at + 1));
        if (!parsed_place || !time) return invalid;
        std::array<std::string_view, 6> fields{};
        std::string_view rest = parsed_place->second;
        for (std::size_t f = 0; f < 6; ++f) {
            std::size_t const comma = rest.find(',');
            if (f < 5 && comma == std::string_view::npos) return invalid;
            fields[f] = rest.substr(0, comma);
            if (f < 5)
                rest.remove_prefix(comma + 1);
            else if (comma != std::string_view::npos)
                return invalid;
        }
        std::optional<std::int64_t> const x = decimal(fields[0]);
        std::optional<std::int64_t> const y = decimal(fields[1]);
        std::optional<std::int64_t> const z = decimal(fields[2]);
        std::optional<double> const yaw = finiteNumber(fields[3]);
        std::optional<double> const pitch = finiteNumber(fields[4]);
        std::optional<std::int64_t> const kmh = decimal(fields[5]);
        if (!x || !y || !z || !yaw || !pitch || !kmh || *pitch < -89.0 || *pitch > 89.0 ||
            *kmh < 0 || *kmh > 400) {
            return invalid;
        }
        std::int64_t const index = parsed_place->first;
        if (!isAgent(index, script.agents.size())) {
            return "--place: no agent " + std::to_string(index);
        }
        if (follows[static_cast<std::size_t>(index)]) {
            return "agent " + std::to_string(index) + " follows a route and takes no --place";
        }
        if (*time <= 0 || *time % k_scene_tick_ms != 0 || *time > last_ms) {
            return "--place: time " + std::to_string(*time) + " is not a scene tick";
        }
        for (ScenePlaceArg const& earlier : out.options.places) {
            if (earlier.agent == index && earlier.at_ms == *time) {
                return "--place: agent " + std::to_string(index) + " is placed twice at " +
                       std::to_string(*time) + " ms";
            }
        }
        out.options.places.push_back(
            {static_cast<int>(index), *x, *y, *z, *yaw, *pitch, static_cast<int>(*kmh), *time});
    }
    return out;
}

}  // namespace unbound::tools
