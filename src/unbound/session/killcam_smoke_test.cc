/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Kill-cam smoke: a GameHost (the host's ego, one bot, one joiner) feeds a client-role
// RecordingSession with a live buffer, as in live_spooling_smoke_test. The joiner is the local
// player whose kill-cam runs: another player (the host's ego, the one agent a test can make fire
// through GameHost's public API) guns it down. The kill event starts a kill-cam through
// localDeathCause/killCamViewer/startKillCam (the lead of a 3 s respawn delay), and
// nextSpoolState plus a SpoolPublisher are stepped by hand with one physics tick of wall time per
// iteration. Then the joiner re-spawns held until release, SPAWN NOW readiness is read through
// SessionViewBuilder::setWorld, and k_spawn_release frees it.
namespace unbound {
namespace {

constexpr std::int64_t k_now = 1'700'000'000;
constexpr std::int64_t k_s = 1'000'000'000;
constexpr std::int64_t k_hold_ns = 500'000'000;

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

/// \brief The host's respawn delay (GameHost::setRespawnDelay) in these matches.
constexpr double k_respawn_delay_s = 3.0;

/// \brief The kill-cam lead of the host's respawn delay.
NanosecondI64 lead() {
    return app::killCamLead(at(static_cast<std::int64_t>(k_respawn_delay_s) * k_s));
}

struct KillCamMatch {
    LoopbackLink link;
    GameHost host;
    replay::RecordingSession session;
    ReliableStream stream;
    std::int64_t stream_ticks = 0;
    std::uint64_t me = k_unspawned_agent_id;
    SpoolState spool;
    SpoolPublisher publisher;
    SessionViewBuilder view;
    SoundQueue sounds;
    SoundSceneQueue loops;
    std::uint64_t spooled_jumps = 0;
    std::int64_t wall_ns = 0;
    bool published = false;
    std::optional<MatchEventData> my_death;  // the kill that started a kill-cam

    static replay::Settings liveSettings() {
        replay::Settings s;
        s.live_buffer = true;
        return s;
    }

    static WorldState withEgo() {
        WorldState w;
        w.agents = {makeAgent(3000.0, 5000.0, k_ego_agent_id)};  // chaingun-armed
        return w;
    }

    KillCamMatch()
        : host(
              makeFlatMap(), withEgo(), &link.server(),
              [](Loadout const& loadout, double x, double /*y*/) {
                  PlayerState p = makeAgent(x, 5000.0, 0);  // level with the ego
                  p.spawn.suit_type = loadout.suit;
                  p.spawn.loadout.weapons = loadout.weapons;
                  p.live.vitals.spawn_hold_remaining_ns = k_hold_ns * ns;
                  return p;
              },
              256, 5),
          session(replay::Role::k_client, liveSettings()) {
        (void)host.addBot(makeAgent(-6000.0, 5000.0, 0, suit::SuitType::k_heavy));
        host.setRecordFeed(true);
        host.setRespawnDelay(k_respawn_delay_s);
        session.beginMap("flat", k_now);
    }

    [[nodiscard]] PlayerState const* agent(std::uint64_t id) const {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id == id) return &a;
        }
        return nullptr;
    }

    void pumpJoiner() {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte>& out : stream.drainOutgoing(++stream_ticks))
            link.client().send(std::move(out));
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id && me == k_unspawned_agent_id) {
                link.client().send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 800, 0}));
            } else if (id != k_unspawned_agent_id) {
                me = id;
            }
        }
    }

    // One live-thread iteration: the match moves on one tick, the buffer records it, a kill of
    // `me` by another starts a kill-cam at the buffer's head, the spool state steps with no
    // command, and a spooled state publishes from the live reader.
    void iterate(std::optional<PlayerInputState> const& ego_input = std::nullopt) {
        if (ego_input) host.setLocalInput(*ego_input);
        link.advance();
        host.poll();
        host.tick();
        pumpJoiner();
        if (wall_ns > 0) session.clientTick();
        for (std::vector<std::byte> const& m : host.takeRecordFeed()) session.clientMessage(m);
        session.clientWorld(host.state());
        wall_ns += k_physics_tick_ns;
        replay::ReplayReader* reader = session.liveReader();
        ASSERT_NE(reader, nullptr);
        bool started = false;
        if (me != k_unspawned_agent_id && !my_death) {
            for (MatchEventData const& e : host.matchEvents()) {
                if (app::localDeathCause(e, me, false) == app::DeathCause::k_killed &&
                    app::killCamViewer(app::DeathCause::k_killed, e).has_value()) {
                    my_death = e;
                    spool = startKillCam(reader->start(), session.liveHead(), session.liveHead(),
                                         lead());
                    death_ns = toNanos(session.liveHead());
                    started = true;
                }
            }
        }
        if (!started) {
            spool = nextSpoolState(spool, std::nullopt, /*watching=*/false, reader->start(),
                                   session.liveHead(), at(k_physics_tick_ns));
        }
        published = false;
        if (!spool.clock) return;
        bool const jumped = started || spool.clock->jumps() != spooled_jumps;
        spooled_jumps = spool.clock->jumps();
        publisher.publish(*reader, *spool.clock, jumped, /*live=*/true, /*at_live=*/false, "live",
                          wall_ns, &view, &sounds, &loops);
        published = true;
    }

    // The local player as the joiner's thread would publish it from the live world.
    [[nodiscard]] LocalPlayerView live() const {
        SessionViewBuilder b;
        b.setWorld(host.state(), me, Vec3i{}, ui::BodilessKind::k_owed, 0);
        return b.current().local;
    }

    [[nodiscard]] bool publishedHas(std::uint64_t id) const {
        auto const& others = *view.current().others;
        return std::any_of(others.begin(), others.end(),
                           [&](PlayerState const& a) { return a.spawn.agent_id == id; });
    }

    std::int64_t death_ns = 0;
};

TEST(KillCamSmokeTest, AKillByAnotherPlaysTheLeadThenEndsItselfAndSpawnNowReleasesTheHold) {
    KillCamMatch match;
    match.link.client().send(encodeHello());
    // 4 s of match before anyone fires: more than the lead, so the kill-cam is not clamped.
    while (match.wall_ns < 4 * k_s) match.iterate();
    ASSERT_NE(match.me, k_unspawned_agent_id) << "the joiner never spawned";
    ASSERT_NE(match.agent(match.me), nullptr);
    ASSERT_FALSE(match.spool.clock.has_value());

    // The host's ego guns the joiner down, aiming at it every tick.
    std::int64_t const fire_deadline = match.wall_ns + (30 * k_s);
    while (!match.my_death && match.wall_ns < fire_deadline) {
        PlayerInputState fire;
        fire.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        fire.controls.fire_held = true;
        if (PlayerState const* target = match.agent(match.me)) {
            fire.controls.aim_target = target->live.body.position;
        }
        match.iterate(fire);
    }
    ASSERT_TRUE(match.my_death.has_value()) << "the joiner was never killed by another";
    EXPECT_EQ(match.my_death->other_agent, k_ego_agent_id);

    // The first kill-cam frame: the lead before the death, killer and victim in the world.
    ASSERT_TRUE(match.published);
    ASSERT_TRUE(match.spool.killcam.has_value());
    PlaybackView const first = match.view.current().replay_playback;
    EXPECT_EQ(first.position_ns, match.death_ns - toNanos(lead()));
    EXPECT_TRUE(match.publishedHas(k_ego_agent_id)) << "the killer is in the published world";
    EXPECT_TRUE(match.publishedHas(match.me)) << "the victim's past self is visible";

    // Left alone it plays forward and ends by itself at the death plus the tail.
    std::int64_t last_position = first.position_ns;
    bool ended = false;
    std::int64_t const end_deadline = match.wall_ns + (10 * k_s);
    while (match.wall_ns < end_deadline) {
        match.iterate();
        if (match.spool.killcam_ended) {
            ended = true;
            break;
        }
        ASSERT_TRUE(match.spool.clock.has_value()) << "live before its end, without the signal";
        PlaybackView const p = match.view.current().replay_playback;
        EXPECT_GE(p.position_ns, last_position);
        EXPECT_LT(p.position_ns, match.death_ns + app::k_killcam_tail_ns);
        last_position = p.position_ns;
    }
    ASSERT_TRUE(ended) << "the kill-cam never ended by itself";
    EXPECT_FALSE(match.spool.clock.has_value());
    EXPECT_GE(last_position + k_physics_tick_ns, match.death_ns + app::k_killcam_tail_ns - k_s / 10)
        << "it ran up to about its end";

    // The spawn screen's pick: a re-spawn held until release.
    SpawnRequestData respawn{defaultLoadout(suit::SuitType::k_light), -800, 0};
    respawn.hold_until_release = true;
    match.link.client().send(encodeSpawnRequest(respawn));
    std::int64_t const respawn_at = match.wall_ns;
    std::optional<std::int64_t> ready_at;
    while (match.wall_ns < respawn_at + (3 * k_s)) {
        match.iterate();
        LocalPlayerView const local = match.live();
        if (!local.has_body) continue;
        if (local.spawn_release_ready) {
            if (!ready_at) ready_at = match.wall_ns;
        } else {
            EXPECT_FALSE(ready_at.has_value()) << "readiness came and went without a release";
        }
    }
    ASSERT_TRUE(ready_at.has_value()) << "SPAWN NOW never became ready";
    EXPECT_GE(*ready_at - respawn_at, k_hold_ns - k_physics_tick_ns)
        << "ready only once the hold has run";
    ASSERT_TRUE(match.live().spawn_release_ready) << "it waits for the release";

    // SPAWN NOW: k_spawn_release on the joiner's reliable stream.
    match.stream.send(encodeSpawnRelease());
    for (std::vector<std::byte>& dg : match.stream.drainOutgoing(++match.stream_ticks))
        match.link.client().send(std::move(dg));
    match.iterate();  // the release arrives; this tick is the last held one
    ASSERT_NE(match.agent(match.me), nullptr);
    EXPECT_FALSE(match.agent(match.me)->spawn.hold_until_release);
    EXPECT_FALSE(match.live().spawn_release_ready);
    match.iterate();  // live
    ASSERT_NE(match.agent(match.me), nullptr);
    EXPECT_QUANTITY_EQ(match.agent(match.me)->live.vitals.spawn_hold_remaining_ns,
                       NanosecondI64{0 * ns});
}

// The kill-cam a host started ignores a skip key until it has been on screen
// for killCamSkipDelay, then skips; the death's held re-spawn lands in play. The respawn delay is
// a stand-in for the server's (3 s, the default); the main.cpp wiring is untested.
TEST(KillCamSmokeTest, ASkipKeyIsIgnoredUntilTheGateThenSkipsAndTheHeldRespawnLandsInPlay) {
    KillCamMatch match;
    match.link.client().send(encodeHello());
    while (match.wall_ns < 4 * k_s) match.iterate();
    ASSERT_NE(match.me, k_unspawned_agent_id) << "the joiner never spawned";

    std::int64_t const fire_deadline = match.wall_ns + (30 * k_s);
    while (!match.my_death && match.wall_ns < fire_deadline) {
        PlayerInputState fire;
        fire.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        fire.controls.fire_held = true;
        if (PlayerState const* target = match.agent(match.me)) {
            fire.controls.aim_target = target->live.body.position;
        }
        match.iterate(fire);
    }
    ASSERT_TRUE(match.my_death.has_value()) << "the joiner was never killed by another";
    ASSERT_TRUE(match.spool.killcam.has_value());

    NanosecondI64 const gate = app::killCamSkipDelay(NanosecondI64{3 * k_s * ns});
    std::int64_t const gate_ns = toNanos(gate);
    ASSERT_GT(gate_ns, 0) << "a 3 s respawn delay gates the kill-cam";
    app::KillCamBindings bindings;
    bindings.screens = {41};
    app::KillCamInputEvent const skip_key{app::KillCamInputKind::k_key_down, 4, false, false,
                                          app::KillCamMouseButton::k_none};
    std::int64_t const shown_at = match.wall_ns;
    bool saw_before = false;
    bool skipped = false;
    while (match.spool.clock.has_value() && !match.spool.killcam_ended) {
        std::int64_t const on_screen = match.wall_ns - shown_at;
        bool const allowed = on_screen >= gate_ns;
        app::KillCamInput const verdict = app::classifyKillCamInput(
            skip_key, bindings, false, false, false, /*body_held=*/false, allowed);
        if (!allowed) {
            saw_before = true;
            EXPECT_EQ(verdict, app::KillCamInput::k_gated) << on_screen;
        } else {
            EXPECT_EQ(verdict, app::KillCamInput::k_skip) << on_screen;
            skipped = true;
            break;
        }
        match.iterate();
    }
    EXPECT_TRUE(saw_before) << "the kill-cam ran before the gate opened";
    ASSERT_TRUE(skipped) << "the kill-cam ended before the gate opened";

    // ISSUE 26-10-01-17 Respawn flow smoke test: tautological second half
    // The death's held re-spawn at the remembered spot: published, so the shell lands in play.
    SpawnRequestData respawn{defaultLoadout(suit::SuitType::k_light), -800, 0};
    respawn.hold_until_release = true;
    match.link.client().send(encodeSpawnRequest(respawn));
    bool held = false;
    std::int64_t const deadline = match.wall_ns + (3 * k_s);
    while (!held && match.wall_ns < deadline) {
        match.iterate();
        PlayerState const* a = match.agent(match.me);
        held = a != nullptr && a->spawn.hold_until_release;
    }
    ASSERT_TRUE(held) << "the held re-spawn was never published";
    EXPECT_EQ(app::afterDeathView(held), app::AfterDeathView::k_held_play);
}

// Smoke: the joiner's own suicide request (K) through
// GameHost. Its k_kill is a suicide with the request flag (no replay) and a crater without it,
// whose replay follows the victim's own past body out of the live buffer.
TEST(KillCamSmokeTest, ASuicideRequestIsASuicideAndTheSameKillWithoutTheFlagReplaysTheVictim) {
    KillCamMatch match;
    match.link.client().send(encodeHello());
    while (match.wall_ns < 4 * k_s) match.iterate();
    ASSERT_NE(match.me, k_unspawned_agent_id) << "the joiner never spawned";
    ASSERT_NE(match.agent(match.me), nullptr);

    match.stream.send(encodeSuicideRequest());
    for (std::vector<std::byte>& dg : match.stream.drainOutgoing(++match.stream_ticks))
        match.link.client().send(std::move(dg));
    std::optional<MatchEventData> death;
    std::int64_t const deadline = match.wall_ns + (3 * k_s);
    while (!death && match.wall_ns < deadline) {
        match.iterate();
        for (MatchEventData const& e : match.host.matchEvents()) {
            if (e.kind == MatchEventKind::k_kill && e.subject_agent == match.me) death = e;
        }
    }
    ASSERT_TRUE(death.has_value()) << "the suicide request never killed the joiner";
    EXPECT_FALSE(match.spool.clock.has_value()) << "a self-kill started no kill-cam by itself";

    EXPECT_EQ(app::localDeathCause(*death, match.me, true), app::DeathCause::k_suicide);
    EXPECT_FALSE(app::killCamViewer(app::DeathCause::k_suicide, *death).has_value());

    ASSERT_EQ(app::localDeathCause(*death, match.me, false), app::DeathCause::k_crater);
    EXPECT_EQ(app::killCamViewer(app::DeathCause::k_crater, *death), match.me);

    replay::ReplayReader* reader = match.session.liveReader();
    ASSERT_NE(reader, nullptr);
    NanosecondI64 const head = match.session.liveHead();
    match.spool = startKillCam(reader->start(), head, head, lead());
    ASSERT_TRUE(match.spool.clock.has_value());
    EXPECT_QUANTITY_EQ(head - lead(), match.spool.clock->position());
    match.iterate();
    ASSERT_TRUE(match.published) << "the crater replay published nothing";
    EXPECT_TRUE(match.publishedHas(match.me)) << "the victim's past body is in the replay";
}

// The slow motion end to end through the shell's pure entry points: a disc round fired 1.5 s
// before the kill and despawned at it, found by fatalShotTime, slows the kill-cam into the shot.
TEST(KillCamSmokeTest, ADiscKillSlowsIntoTheShotAndRecoversAfterTheDeath) {
    constexpr std::uint64_t k_killer = 3;
    constexpr std::uint64_t k_round = 41;
    constexpr weapon::WeaponType k_disc = weapon::WeaponType::k_disc_launcher_s;
    NanosecondI64 const start = at(0);
    NanosecondI64 const death = at(20 * k_s);
    NanosecondI64 const fired = death - at(1'500'000'000);

    NetGameEvent fire;
    fire.kind = NetEventKind::k_fire;
    fire.owner = k_killer;
    fire.projectile_id = k_round;
    fire.weapon = k_disc;
    NetGameEvent despawn = fire;
    despawn.kind = NetEventKind::k_despawn;
    MatchEventData kill;
    kill.kind = MatchEventKind::k_kill;
    kill.subject_agent = k_killer + 1;
    kill.other_agent = k_killer;
    kill.detail = static_cast<std::uint8_t>(k_disc);
    std::vector<replay::TimedMessage> const one_shots = {
        replay::TimedMessage{fired, encodeGameEvents({fire})},
        replay::TimedMessage{death, encodeGameEvents({despawn})},
        replay::TimedMessage{death, encodeMatchEvent(kill)}};

    NanosecondI64 const shot = fatalShotTime(one_shots, k_killer, kill.detail, death);
    EXPECT_QUANTITY_EQ(fired, shot);

    SpoolState spool = startKillCam(start, death, death, lead(), shot);
    ASSERT_TRUE(spool.clock.has_value());
    ASSERT_TRUE(spool.killcam.has_value());
    NanosecondI64 const span = spool.killcam->end - spool.clock->position();
    NanosecondI64 const far_head = spool.killcam->end + at(10 * k_s);
    NanosecondI64 const wall_step = at(k_s / 100);

    std::int64_t wall_steps = 0;
    int prev_before_shot = spool.clock->percent();
    bool saw_shot = false;
    while (spool.clock && wall_steps < 100'000) {
        spool = nextSpoolState(std::move(spool), std::nullopt, true, start, far_head, wall_step);
        ++wall_steps;
        if (!spool.clock) break;
        NanosecondI64 const p = spool.clock->position();
        int const percent = spool.clock->percent();
        if (p < shot) {
            EXPECT_LE(percent, prev_before_shot) << "the speed never rises before the shot";
            prev_before_shot = percent;
        } else if (!saw_shot) {
            saw_shot = true;
            EXPECT_EQ(percent, app::k_killcam_slow_percent) << "first step at the shot";
        }
        if (p >= death + app::k_killcam_slow_ramp_up_ns) EXPECT_EQ(percent, 100);
    }
    EXPECT_TRUE(saw_shot);
    EXPECT_TRUE(spool.killcam_ended) << "the kill-cam ends on its own";
    EXPECT_GT(wall_step * wall_steps, span);
}

}  // namespace
}  // namespace unbound
