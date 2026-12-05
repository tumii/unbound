/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: a sword swing kills an enemy through stepWorld; stepMatch announces the kill and the
// event log names the sword, as the session feeds them.
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/feed_glyph.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/event_log.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_attacker = 1;
constexpr std::uint64_t k_target = 2;

PlayerState agentAt(std::uint64_t id, std::uint8_t team, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = team;
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    p.live.body.prev_position = p.live.body.position;
    return p;
}

TEST(MeleeKillFeedSmokeTest, ASwordKillCarriesTheSwordTagAndASkullInTheEventLog) {
    GameMap const map = verticalSideCavern();
    weapon::WeaponType const sword = weapon::WeaponType::k_sword;

    PlayerState attacker = agentAt(k_attacker, 1, 0);
    attacker.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = sword;
    auto const reach_mm =
        static_cast<std::int64_t>(meleeOf(sword).range.numerical_value_in(mm) / 2);
    PlayerState target = agentAt(k_target, 2, reach_mm);
    target.live.vitals.armor = 1;
    target.live.vitals.shield = 0;
    WorldState world;
    world.agents = {attacker, target};

    PlayerInputState swing;
    swing.intents.melee_pressed = true;
    swing.controls.melee_held = true;
    swing.controls.view_yaw = 0;  // facing +x, at the target
    PlayerInputState const idle;

    MatchState match;
    std::optional<MatchStep> kill_step;
    for (int t = 0; t < 120 && !kill_step; ++t) {
        WorldInput input;
        input.agent_inputs = {t == 0 ? swing : idle, idle};
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        MatchStep step = stepMatch(match, events, MatchContext{map, world});
        match = step.next;
        for (DeathEvent const& d : events.deaths) {
            if (d.victim == k_target && d.cause == DamageSource::k_melee) kill_step = step;
        }
    }
    ASSERT_TRUE(kill_step.has_value()) << "the sword never killed the target";

    std::optional<MatchEventData> kill;
    for (MatchEventData const& e : kill_step->events) {
        if (e.kind == MatchEventKind::k_kill && e.subject_agent == k_target) kill = e;
    }
    ASSERT_TRUE(kill.has_value()) << "stepMatch announced no k_kill for the target";
    EXPECT_EQ(kill->other_agent, k_attacker);

    ui::EventActors const actors{"target", "attacker", 2, 1, ""};
    std::optional<ui::EventLogLine> const line =
        ui::eventLogLineFor(*kill, k_attacker, 1, actors, render::SpeedUnit::k_kmh);
    ASSERT_TRUE(line.has_value());
    // The weapon tag " <Sword> " sits on the arrow, tinted by the sword's byte, and the line ends
    // in a skull.
    std::string const tag = " " + std::string(weapon::displayName(sword)) + " ";
    ui::TextSegment const* tag_segment = nullptr;
    for (ui::TextSegment const& s : line->segments) {
        if (s.text == tag) tag_segment = &s;
    }
    ASSERT_NE(tag_segment, nullptr);
    EXPECT_EQ(tag_segment->tint, ui::SegmentTint::k_weapon);
    EXPECT_EQ(tag_segment->tint_value, static_cast<std::uint8_t>(sword));
    ASSERT_FALSE(line->segments.empty());
    EXPECT_EQ(line->segments.back().glyph, render::FeedGlyph::k_skull);
}

}  // namespace
}  // namespace unbound
