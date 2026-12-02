/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test, through GameServer as the local and host paths run it: shooter A (medium,
// disc launcher M) on the ground, target B (light, one-hit armor) and one disc of A's in flight.
//   1. B 5 m up, the disc straight at B: a midair k_projectile hit, a k_kill with
//      k_kill_value_midair, one midair in A's stats, a "(midair ...)"-prefixed feed line and the
//      ka-tching.
//   2. B standing, and 3. B airborne with the disc driven into the ground beside it: none of that,
//      the plain kill line with no bonus and the pling.
// Plus GameServer's midair stat and kill-value rules. Relations only: no speed, radius or
// hitpoint literal is pinned beyond "one hit kills".
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/render/feed_glyph.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/event_log.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_a = 1;
constexpr std::uint64_t k_b = 2;
constexpr std::uint64_t k_c = 3;
constexpr WeaponType k_disc = WeaponType::k_disc_launcher_m;
constexpr std::int64_t k_epoch = 1'000;

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

ExactSpeed discSpeed() {
    return static_cast<std::int64_t>(
               std::llround(weapon::describe(k_disc).launch_speed.numerical_value_in(mm / s))) *
           mm / s;
}

PlayerState agentAt(std::uint64_t id, suit::SuitType suit, double x_mm, double y_mm, double z_mm,
                    bool grounded, std::int32_t armor) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.shield = 0;
    p.live.vitals.armor = armor;
    p.live.body.position = pointAt(x_mm, y_mm, z_mm);
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = grounded;
    return p;
}

double chestMm(PlayerState const& p) {
    return toMillimetersF64(p.live.body.position.z) +
           toMillimetersF64(suit::describe(p.spawn.suit_type).height) / 2.0;
}

ProjectileState disc(std::uint64_t owner, std::uint64_t id, Vec3Point<ExactLength> at,
                     Vec3<ExactSpeed> v) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    p.spawn.weapon = k_disc;
    p.spawn.spawn_timestamp = tickFromNanos(0) - 20 * k_physics_tick_ns * ns;
    p.live.position = at;
    p.live.prev_position = at;
    p.live.velocity = v;
    return p;
}

// A disc a short way in front of `target`'s chest, flying +x into it.
ProjectileState discAt(PlayerState const& target, std::uint64_t owner, std::uint64_t id,
                       double y_offset_mm = 0.0) {
    return disc(
        owner, id,
        pointAt(toMillimetersF64(target.live.body.position.x) - 800.0,
                toMillimetersF64(target.live.body.position.y) + y_offset_mm, chestMm(target)),
        Vec3<ExactSpeed>{discSpeed(), 0 * mm / s, 0 * mm / s});
}

struct Seen {
    std::vector<DamageEvent> a_on_b;
    std::optional<MatchEventData> kill;
    std::vector<SoundEvent> hit_sounds;
    bool b_dead = false;
    PlayerStats a_stats;
    std::string a_name;
    std::string b_name;
};

Seen runUntilBDies(WorldState initial) {
    initial.rules.constraint = freeHeading();
    GameServer server(flatFloor(), initial, 64);
    Seen seen;
    seen.a_name = server.nameOf(k_a);
    seen.b_name = server.nameOf(k_b);
    for (int t = 0; t < 30 && !seen.b_dead; ++t) {
        server.tick();
        bool hit_tick = false;
        for (DamageEvent const& d : server.events().damage) {
            if (d.source_owner == k_a && d.target_agent == k_b && d.amount > 0) {
                seen.a_on_b.push_back(d);
                hit_tick = true;
            }
        }
        if (hit_tick && seen.hit_sounds.empty()) {
            seen.hit_sounds = authoritativeHitSounds(server.events(), k_a, 5'000, k_epoch);
        }
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_kill && e.subject_agent == k_b) {
                seen.kill = e;
                seen.b_dead = true;
            }
        }
    }
    if (server.stats().count(k_a) == 1) seen.a_stats = server.stats().at(k_a);
    return seen;
}

std::string feedLine(Seen const& seen) {
    ui::EventActors const actors{seen.b_name, seen.a_name, 0, 0, ""};
    std::optional<ui::EventLogLine> const line =
        ui::eventLogLineFor(*seen.kill, 0, 0, actors, render::SpeedUnit::k_kmh);
    if (!line) return "";
    std::string text;
    for (ui::TextSegment const& segment : line->segments) text += segment.text;
    return text;
}

render::FeedGlyph lastGlyph(Seen const& seen) {
    ui::EventActors const actors{seen.b_name, seen.a_name, 0, 0, ""};
    std::optional<ui::EventLogLine> const line =
        ui::eventLogLineFor(*seen.kill, 0, 0, actors, render::SpeedUnit::k_kmh);
    if (!line || line->segments.empty()) return render::FeedGlyph::k_none;
    return line->segments.back().glyph;
}

std::vector<SoundKind> kindsOf(std::vector<SoundEvent> const& sounds) {
    std::vector<SoundKind> out;
    for (SoundEvent const& e : sounds) out.push_back(e.kind);
    return out;
}

PlayerState shooterA() {
    return agentAt(k_a, suit::SuitType::k_medium, -6000.0, 0.0, 0.0, true, 1'000);
}

// ISSUE 26-09-23-01 Midair and physical-damage test gaps
TEST(MidairSmokeTest, DirectDiscOnAnAirborneTargetIsAMidairKill) {
    PlayerState const b = agentAt(k_b, suit::SuitType::k_light, 0.0, 0.0, 5000.0, false, 1);
    WorldState w;
    w.agents = {shooterA(), b};
    w.projectiles = {discAt(b, k_a, 11)};
    Seen const seen = runUntilBDies(w);
    ASSERT_TRUE(seen.b_dead);
    bool midair_direct = false;
    for (DamageEvent const& d : seen.a_on_b) {
        midair_direct = midair_direct || (d.source == DamageSource::k_projectile && d.midair);
    }
    EXPECT_TRUE(midair_direct);
    EXPECT_EQ(seen.kill->value, k_kill_value_midair);
    EXPECT_EQ(seen.a_stats.midairs, 1);
    std::string const line = feedLine(seen);
    EXPECT_EQ(line.rfind("(midair", 0), 0u) << line;
    EXPECT_NE(line.find(seen.a_name + " "), std::string::npos) << line;
    EXPECT_NE(line.find(" " + std::string(weapon::displayName(k_disc)) + " "), std::string::npos)
        << line;
    EXPECT_EQ(lastGlyph(seen), render::FeedGlyph::k_skull);
    EXPECT_EQ(kindsOf(seen.hit_sounds),
              (std::vector<SoundKind>{SoundKind::k_hit_local, SoundKind::k_hit_midair}));
}

void expectPlainKill(Seen const& seen) {
    ASSERT_TRUE(seen.b_dead);
    for (DamageEvent const& d : seen.a_on_b) EXPECT_FALSE(d.midair);
    EXPECT_EQ(seen.kill->value, 0);
    EXPECT_EQ(seen.a_stats.midairs, 0);
    // No bonus: the line starts with the killer's name and ends in the victim's name and a skull.
    std::string const line = feedLine(seen);
    std::string const tag = " " + std::string(weapon::displayName(k_disc)) + " ";
    EXPECT_EQ(line, seen.a_name + " " + tag + " " + seen.b_name);
    EXPECT_EQ(lastGlyph(seen), render::FeedGlyph::k_skull);
    EXPECT_EQ(kindsOf(seen.hit_sounds),
              (std::vector<SoundKind>{SoundKind::k_hit_local, SoundKind::k_hit_confirmed}));
}

TEST(MidairSmokeTest, DirectDiscOnAStandingTargetIsAPlainKill) {
    PlayerState const b = agentAt(k_b, suit::SuitType::k_light, 0.0, 0.0, 0.0, true, 1);
    WorldState w;
    w.agents = {shooterA(), b};
    w.projectiles = {discAt(b, k_a, 11)};
    expectPlainKill(runUntilBDies(w));
}

TEST(MidairSmokeTest, GroundSplashUnderAnAirborneTargetIsAPlainKill) {
    PlayerState const b = agentAt(k_b, suit::SuitType::k_light, 0.0, 0.0, 800.0, false, 1);
    double const beside = toMillimetersF64(suit::describe(b.spawn.suit_type).radius) + 600.0;
    WorldState w;
    w.agents = {shooterA(), b};
    w.projectiles = {disc(k_a, 11, pointAt(beside, 0.0, 300.0),
                          Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -discSpeed()})};
    Seen const seen = runUntilBDies(w);
    for (DamageEvent const& d : seen.a_on_b) {
        EXPECT_EQ(d.source, DamageSource::k_explosion) << "setup: only the blast may reach B";
    }
    expectPlainKill(seen);
}

// --- GameServer's midair stat and kill value ---

TEST(GameServerMidairTest, TwoShootersEachLandingAMidairOnOneTargetInOneTickEachGetOne) {
    PlayerState const b = agentAt(k_b, suit::SuitType::k_heavy, 0.0, 0.0, 5000.0, false, 100'000);
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents = {shooterA(), b,
                agentAt(k_c, suit::SuitType::k_medium, -6000.0, 3000.0, 0.0, true, 1'000)};
    w.projectiles = {discAt(b, k_a, 11, -150.0), discAt(b, k_c, 12, 150.0)};
    GameServer server(flatFloor(), w, 64);
    std::optional<int> a_tick;
    std::optional<int> c_tick;
    for (int t = 0; t < 10; ++t) {
        server.tick();
        for (DamageEvent const& d : server.events().damage) {
            if (d.target_agent != k_b || !d.midair || d.source != DamageSource::k_projectile) {
                continue;
            }
            if (d.source_owner == k_a && !a_tick) a_tick = t;
            if (d.source_owner == k_c && !c_tick) c_tick = t;
        }
    }
    ASSERT_TRUE(a_tick.has_value());
    ASSERT_TRUE(c_tick.has_value());
    EXPECT_EQ(*a_tick, *c_tick) << "setup: both midairs must land on the same tick";
    ASSERT_EQ(server.stats().count(k_a), 1u);
    ASSERT_EQ(server.stats().count(k_c), 1u);
    EXPECT_EQ(server.stats().at(k_a).midairs, 1);
    EXPECT_EQ(server.stats().at(k_c).midairs, 1);
}

TEST(GameServerMidairTest, SelfKillCarriesValueZero) {
    PlayerState const a = agentAt(k_a, suit::SuitType::k_medium, 0.0, 0.0, 0.0, true, 1);
    double const beside = toMillimetersF64(suit::describe(a.spawn.suit_type).radius) + 400.0;
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents = {a, agentAt(k_b, suit::SuitType::k_light, 7000.0, 0.0, 0.0, true, 1'000)};
    w.projectiles = {disc(k_a, 11, pointAt(beside, 0.0, 300.0),
                          Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -discSpeed()})};
    GameServer server(flatFloor(), w, 64);
    std::optional<MatchEventData> kill;
    for (int t = 0; t < 20 && !kill; ++t) {
        server.tick();
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_kill) kill = e;
        }
    }
    ASSERT_TRUE(kill.has_value()) << "setup: the own blast must kill";
    EXPECT_EQ(kill->subject_agent, k_a);
    EXPECT_EQ(kill->other_agent, k_a);
    EXPECT_EQ(kill->value, 0);
}

TEST(FoldStatsTest, MidairsAdd) {
    PlayerStats into;
    into.midairs = 3;
    PlayerStats from;
    from.midairs = 4;
    foldStats(into, from);
    EXPECT_EQ(into.midairs, 7);
}

}  // namespace
}  // namespace unbound
