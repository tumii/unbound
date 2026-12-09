/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The flag-mode gate end to end in local play: a session on the one-flag ubd_rabbit_hole under
// the rabbit preset, its typed lines routed as local play routes them (handleChatOrCommand,
// localCommandReply, executeLocalCommand). A two-flag mode is refused as it is typed, a map change
// to a two-flag map with ctf is accepted and seeds the team flags, and a flagless mode seeds none.
// Below it, the flags catalogue maps seed under the modes they are played in.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/platform/paths.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/chat_commands.hpp"
#include "src/unbound/server/flag_presence.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/local_commands.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr char const* k_one_flag_stem = "ubd_rabbit_hole";
constexpr char const* k_two_flag_stem = "raindance_ta";
constexpr std::int32_t k_overtime_min = 7;

GameMap loadStem(std::string const& stem) {
    return loadMap(platform::resolveRuntimePath(mapPathForStem(stem)));
}

ModeRules rabbitRules() {
    ModePreset const* preset = findModePreset("rabbit");
    EXPECT_NE(preset, nullptr);
    return preset == nullptr ? ModeRules{} : withModePreset(rulesFor(preset->kind), *preset);
}

std::vector<std::uint8_t> sortedFlagTeams(WorldState const& w) {
    std::vector<std::uint8_t> teams;
    for (FlagState const& f : w.flags) teams.push_back(f.spawn.team_id);
    std::ranges::sort(teams);
    return teams;
}

/// Local play's command state on the one-flag map, started under the rabbit preset.
class FlagModeGateSmoke : public ::testing::Test {
   protected:
    FlagModeGateSmoke()
        : m_map(loadStem(k_one_flag_stem)),
          m_server(m_map,
                   makeWorld(makeAgent(0, 0, k_ego_agent_id), Slice{}, m_constraint, m_map,
                             m_bot_rng, {}, NanosecondI64{}),
                   256),
          m_catalog(discoverMapCatalog(platform::resolveRuntimePath("maps"))) {
        m_server.setModeRules(m_mode_rules);
    }

    struct Typed {
        std::vector<std::string> lines;
        std::optional<LocalCommandOutcome> outcome;
    };

    /// Types `text` as the local ego: the chat entry point, local play's reply rewrite, then the
    /// executor for a command.
    Typed type(std::string_view text) {
        CommandContext const context{
            .map_names = m_catalog.listed,
            .all_map_names = m_catalog.all,
            .players = {},
            .rules = m_mode_rules,
            .phase = m_server.match().phase,
            .bot_count = m_roster.size(),
            .map_hosts_slice_wars = mapHostsSliceWars(*m_active_map),
            .rights = CommandRights::k_host,
            .rule_overlay = m_rule_overlay,
            .running_preset = m_running_preset,
            .configured_rules = m_configured_rules,
            .ctf_overtime_min = k_overtime_min,
            .active_map_flag_modes = m_active_map->flag_modes,
            .active_map_stem = stemOfMapPath(m_loaded_map_name),
            .map_flag_modes = &m_catalog.flag_modes,
        };
        auto routed =
            handleChatOrCommand(m_server, k_ego_agent_id, ChatScope::k_all, text, context);
        Typed out;
        CommandReply const* reply = std::get_if<CommandReply>(&routed);
        EXPECT_NE(reply, nullptr) << text << " was not read as a command";
        if (reply == nullptr) return out;
        CommandReply const local = localCommandReply(*reply);
        out.lines = local.lines;
        if (local.command.has_value()) {
            out.outcome = executeLocalCommand(m_target, *local.command);
            out.lines.insert(out.lines.end(), out.outcome->lines.begin(), out.outcome->lines.end());
        }
        return out;
    }

    GameMap const m_map;
    MovementConstraint m_constraint{};
    std::mt19937 m_bot_rng{7};
    ModeRules const m_configured_rules = rulesFor(ModeKind::k_ffa);
    RuleOverlay m_rule_overlay;
    std::string m_running_preset = "rabbit";
    ModeRules m_mode_rules = rabbitRules();
    GameServer m_server;
    MapCatalog const m_catalog;
    std::vector<BotEntry> m_roster;
    std::optional<GameMap> m_owned_map;
    GameMap const* m_active_map = &m_map;
    std::string m_loaded_map_name = mapPathForStem(k_one_flag_stem);
    LocalCommandTarget m_target{
        .server = m_server,
        .roster = m_roster,
        .owned_map = m_owned_map,
        .active_map = m_active_map,
        .loaded_map_name = m_loaded_map_name,
        .mode_rules = m_mode_rules,
        .configured_rules = m_configured_rules,
        .ctf_overtime_min = k_overtime_min,
        .rule_overlay = m_rule_overlay,
        .running_preset = m_running_preset,
        .constraint = m_constraint,
        .bot_rng = m_bot_rng,
        .spawn_hold = NanosecondI64{},
    };
};

TEST_F(FlagModeGateSmoke, CtfIsRefusedThenAMapChangeHostsItThenDuelClearsTheFlags) {
    ASSERT_TRUE(m_map.flag_modes.one_flag);
    ASSERT_FALSE(m_map.flag_modes.two_flag) << "test setup: a one-flag-only map";
    ASSERT_EQ(sortedFlagTeams(m_server.state()), (std::vector<std::uint8_t>{0}));

    // 1. /mode ctf on the one-flag map: refused as it is typed, before any announcement; the
    // single team-0 flag stays.
    Typed const refused = type("/mode ctf");
    std::optional<std::string> const want = flagModeRefusal(
        rulesForModeChange(ModeKind::k_ctf, "", m_configured_rules, k_overtime_min, m_rule_overlay),
        modeName(ModeKind::k_ctf), m_map.flag_modes, k_one_flag_stem);
    ASSERT_TRUE(want.has_value());
    EXPECT_FALSE(refused.outcome.has_value()) << "the parser refuses; no command runs";
    EXPECT_EQ(refused.lines, (std::vector<std::string>{*want}));
    EXPECT_EQ(m_mode_rules, rabbitRules());
    EXPECT_EQ(m_running_preset, "rabbit");
    EXPECT_EQ(sortedFlagTeams(m_server.state()), (std::vector<std::uint8_t>{0}));

    // 2. /map raindance_ta ctf: accepted, two team flags.
    Typed const moved = type(std::string("/map ") + k_two_flag_stem + " ctf");
    ASSERT_TRUE(moved.outcome.has_value()) << "no command for /map";
    EXPECT_TRUE(moved.outcome->world_rebuilt);
    EXPECT_EQ(m_mode_rules.kind, ModeKind::k_ctf);
    ASSERT_TRUE(m_owned_map.has_value());
    EXPECT_EQ(m_active_map, &*m_owned_map);
    EXPECT_EQ(sortedFlagTeams(m_server.state()), (std::vector<std::uint8_t>{1, 2}));

    // 3. /mode duel: accepted, no flags.
    Typed const duel = type("/mode duel");
    ASSERT_TRUE(duel.outcome.has_value()) << "no command for /mode duel";
    EXPECT_TRUE(duel.outcome->world_rebuilt);
    EXPECT_EQ(m_mode_rules.kind, ModeKind::k_duel);
    EXPECT_TRUE(m_server.state().flags.empty());
}

// --- Catalogue seeding ----------------------------------------------------------------------

std::vector<std::uint8_t> sortedTeams(std::vector<FlagState> const& flags) {
    std::vector<std::uint8_t> teams;
    for (FlagState const& f : flags) teams.push_back(f.spawn.team_id);
    std::ranges::sort(teams);
    return teams;
}

ModeRules presetRules(std::string_view name) {
    ModePreset const* preset = findModePreset(name);
    EXPECT_NE(preset, nullptr) << name;
    return preset == nullptr ? ModeRules{} : withModePreset(rulesFor(preset->kind), *preset);
}

TEST(FlagSeedingCatalogue, TheTutorialUnderFreePlaySeedsTheFlagsOfTeamsOneAndTwo) {
    EXPECT_EQ(sortedTeams(seededFlags(loadStem("ubd_tutorial"), rulesFor(ModeKind::k_roam))),
              (std::vector<std::uint8_t>{1, 2}));
}

TEST(FlagSeedingCatalogue, ATwoFlagMapSeedsNoFlagUnderAFlaglessMode) {
    GameMap const map = loadStem(k_two_flag_stem);
    ASSERT_TRUE(map.flag_modes.two_flag) << "test setup: a map with team flag stands";
    for (ModeKind const kind : {ModeKind::k_tdm, ModeKind::k_duel, ModeKind::k_ffa}) {
        EXPECT_TRUE(seededFlags(map, rulesFor(kind)).empty()) << modeName(kind);
    }
}

TEST(FlagSeedingCatalogue, TheOneFlagMapUnderFtdmSeedsOnlyTheMercFlag) {
    EXPECT_EQ(sortedTeams(seededFlags(loadStem(k_one_flag_stem), presetRules("ftdm"))),
              (std::vector<std::uint8_t>{k_merc_team}));
}

}  // namespace
}  // namespace unbound
