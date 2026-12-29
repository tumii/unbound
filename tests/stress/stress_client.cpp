/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tests/stress/stress_client.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <thread>
#include <utility>

#include "src/unbound/client/input_lead.hpp"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/host_tag.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/welcome.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound {

namespace {
constexpr std::int64_t k_tick_ns = 10'000'000;
constexpr auto k_hello_interval = std::chrono::milliseconds(500);
constexpr auto k_spawn_retry_interval = std::chrono::milliseconds(500);
constexpr auto k_ping_interval = std::chrono::milliseconds(500);
/// \brief The most ticks one loop iteration predicts while the client catches up; the bound the
///   game's client session uses.
constexpr int k_max_predict_steps_per_loop = 4;
constexpr double k_pi = 3.14159265358979323846;
// Predicted ticks the client keeps for reconciliation replay (well past the input lead).
constexpr std::size_t k_input_log_capacity = 256;

/// \brief `world` without every agent but `agent_id` (none left when it holds no such agent);
///   everything else is unchanged.
WorldState withOnlyAgent(WorldState world, std::uint64_t agent_id) {
    std::erase_if(world.agents,
                  [agent_id](PlayerState const& a) { return a.spawn.agent_id != agent_id; });
    return world;
}
}  // namespace

weapon::WeaponType weaponForSuit(suit::SuitType suit) {
    Loadout const loadout = defaultLoadout(suit);
    return loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)];
}

int fireCooldownTicks(weapon::WeaponType weapon) {
    std::int64_t const ticks = toNanos(weapon::describe(weapon).cooldown) / k_tick_ns;
    return static_cast<int>(std::max<std::int64_t>(1, ticks));
}

StressClient::StressClient(StressClientConfig config)
    : m_config(std::move(config)),
      m_link(0),
      m_down(m_config.link, m_config.input_seed),
      m_up(m_config.link, m_config.input_seed ^ 0x9e3779b9U) {
    m_link.connectTo(m_config.host_address, m_config.port);
    m_link.setHostTags(k_untagged_host_messages);
    m_joiner_link.hello_nonce = static_cast<std::uint32_t>(m_config.client_index);
    static_cast<void>(beginHelloEpisode(m_joiner_link));
    m_weapon = weaponForSuit(m_config.suit);
    m_energy_max = suit::describe(m_config.suit).energy;
    m_energy = m_energy_max;
}

PlayerInputState StressClient::buildInput() {
    PlayerInputState in;
    int const ticks_since_sync = m_tick - m_tick_at_sync;
    in.controls.tick = tickFromNanos(
        m_server_tick_ns + (ticks_since_sync + stampTicksAfterSnapshot(m_round_trip)) * k_tick_ns);

    // Circle-strafe: forward + strafe, yaw rotates at ~1 rev / 5s.
    // Team 1 clockwise, team 2 counter-clockwise.
    double const base_angle = static_cast<double>(m_config.input_seed % 65536);
    double const dir = (m_config.team_id == 1) ? 1.0 : -1.0;
    double const yaw_per_tick = dir * 65536.0 / 500.0;
    auto const raw = static_cast<std::int64_t>(base_angle + m_tick * yaw_per_tick);
    in.controls.view_yaw = static_cast<std::uint16_t>(((raw % 65536) + 65536) % 65536);
    in.controls.move_forward = true;
    if (m_config.team_id == 1)
        in.controls.move_right = true;
    else
        in.controls.move_left = true;

    // Energy-driven movement phases:
    //   jet until energy empty → ski until energy full → jump+jet → repeat
    switch (m_move_phase) {
        case MovePhase::k_jet:
            in.controls.jet_held = true;
            if (m_energy <= 0) m_move_phase = MovePhase::k_ski;
            break;
        case MovePhase::k_ski:
            in.controls.ski_held = true;
            in.controls.attach_held = true;
            if (m_energy >= m_energy_max) {
                m_move_phase = MovePhase::k_jump;
                m_jump_ticks_left = 2;
            }
            break;
        case MovePhase::k_jump:
            // Only the first of the two ticks is a rising edge -- step() no
            // longer edge-detects jump_pressed itself (input/keymap.hpp does).
            if (m_jump_ticks_left == 2) in.intents.jump_pressed = true;
            --m_jump_ticks_left;
            if (m_jump_ticks_left <= 0) m_move_phase = MovePhase::k_jet;
            break;
    }

    // The small-slot weapon the spawn actually holds (weaponForSuit until the first Welcome):
    // hold fire if it's automatic (a chaingun, which must spin up), otherwise fire once per
    // cooldown, gated on the server's own fire-event ack (m_last_fire_ack_tick) rather than the
    // locally predicted tick.
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    if (weapon::describe(m_weapon).firing.automatic) {
        in.controls.fire_held = true;
    } else {
        int const cooldown = fireCooldownTicks(m_weapon);
        int const ticks_since_fire = m_tick - m_last_fire_ack_tick;
        if (!m_fire_pending && ticks_since_fire >= cooldown + 2) {
            in.controls.fire_held = true;
            in.intents.fire_pressed = true;
            m_fire_pending = true;
        } else if (m_fire_pending) {
            in.controls.fire_held = false;
            m_fire_pending = false;
        }
    }

    // Aim at map center (0,0,0) — projectiles converge on the arena.
    in.controls.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    return in;
}

void StressClient::run(std::atomic<bool> const& stop) {
    m_start_time = std::chrono::steady_clock::now();
    m_last_hello = m_start_time;
    m_last_ping = m_start_time - k_ping_interval;
    m_last_spawn_request = m_start_time;

    sendHello();

    auto next_tick = std::chrono::steady_clock::now();
    constexpr auto k_tick_period = std::chrono::nanoseconds(k_tick_ns);

    while (!stop.load(std::memory_order_relaxed) && m_state != State::k_done) {
        auto const now = std::chrono::steady_clock::now();
        if (now < next_tick) {
            std::this_thread::sleep_until(next_tick);
        }
        next_tick += k_tick_period;
        ++m_reliable_now_ticks;

        processDatagrams();

        auto const loop_now = std::chrono::steady_clock::now();

        switch (m_state) {
            case State::k_connecting:
                if (loop_now - m_last_hello >= k_hello_interval) {
                    sendHello();
                    m_last_hello = loop_now;
                }
                break;

            case State::k_joining:
                break;

            case State::k_spawning:
                if (loop_now - m_last_spawn_request >= k_spawn_retry_interval) {
                    sendSpawnRequest();
                    m_last_spawn_request = loop_now;
                }
                break;

            case State::k_playing: {
                ++m_tick;
                ++m_metrics.ticks_played;

                PlayerInputState in = buildInput();
                // Predict up to the input lead over the last known server tick (at most
                // k_max_predict_steps_per_loop steps while the client catches up), authoring the
                // tick's actions; an edge intent acts on the first step only.
                for (int steps = 0; steps < k_max_predict_steps_per_loop && m_client &&
                                    m_client->tick() < in.controls.tick;
                     ++steps) {
                    PredictedTick const predicted = m_client->predict(in);
                    m_input_history.push_back(predicted.controls);
                    while (std::cmp_greater(m_input_history.size(),
                                            inputRedundancyTicks(m_round_trip))) {
                        m_input_history.pop_front();
                    }
                    m_outbox.add(predicted.actions);
                    in.intents.jump_pressed = false;
                    in.intents.dash_pressed = false;
                    in.intents.fire_pressed = false;
                }

                if (!m_input_history.empty()) {
                    UplinkAcks const acks{.reliable = m_reliable.takeAck(m_reliable_now_ticks),
                                          .snapshot_tick_ns = m_intake.newestRemembered()};
                    sendUp(encodeInputs(
                        std::vector<PlayerControls>(m_input_history.begin(), m_input_history.end()),
                        m_outbox.held(), m_joiner_link.map_generation, acks));
                }

                if (m_tick >= m_config.duration_ticks) m_state = State::k_done;
                break;
            }

            case State::k_respawning:
                if (loop_now - m_last_spawn_request >= k_spawn_retry_interval) {
                    sendSpawnRequest();
                    m_last_spawn_request = loop_now;
                }
                break;

            case State::k_done:
                break;
        }

        // As the game's client does, from the loop that takes in the first Welcome on: the first
        // round trip is measured while the first spawn request is on its way.
        if (m_state != State::k_connecting && m_state != State::k_done &&
            loop_now - m_last_ping >= k_ping_interval) {
            sendUp(encodePing(
                std::chrono::duration_cast<std::chrono::nanoseconds>(loop_now.time_since_epoch())
                    .count()));
            m_last_ping = loop_now;
        }

        for (auto& dg : m_reliable.drainOutgoing(m_reliable_now_ticks)) {
            sendUp(std::move(dg));
        }
        flushUp();
    }

    m_metrics.bytes_sent = static_cast<std::int64_t>(m_link.bytesSent());
    m_metrics.bytes_received = static_cast<std::int64_t>(m_link.bytesReceived());
    m_metrics.host_tag_drops = m_link.hostTagDrops();
    if (m_rtt_count > 0) m_metrics.avg_rtt_ms = m_rtt_sum / m_rtt_count;
}

void StressClient::sendUp(std::vector<std::byte> message) {
    auto const now = std::chrono::steady_clock::now();
    auto const stall_start = m_start_time + std::chrono::seconds(10);
    if (now >= stall_start &&
        now < stall_start + std::chrono::milliseconds(m_config.stall_uplink_ms))
        return;
    m_up.push(now, std::move(message));
}

void StressClient::flushUp() {
    for (std::vector<std::byte>& message : m_up.release(std::chrono::steady_clock::now())) {
        if (!message.empty()) {
            MessageTally& sent =
                m_metrics.traffic.sent_by_type[std::to_integer<std::uint8_t>(message[0])];
            ++sent.messages;
            sent.bytes += static_cast<std::int64_t>(message.size());
        }
        m_link.send(std::move(message));
    }
}

void StressClient::recordSnapshot(std::vector<std::byte> const& datagram,
                                  SnapshotKind snapshot_kind) {
    auto const kind = static_cast<std::size_t>(snapshot_kind);
    TrafficTally& traffic = m_metrics.traffic;
    traffic.snapshot_sizes[kind].push_back(datagram.size());
    traffic.snapshot_datagrams[kind] +=
        static_cast<std::int64_t>(fragmentPayload(datagram, 0).size());
}

void StressClient::tallyDelta(SnapshotPartHeader const& header, ReceivedSnapshot const& received) {
    TrafficTally& traffic = m_metrics.traffic;
    SnapshotRecords target =
        snapshotRecords(received.world, received.sections, nullptr, received.owner);
    auto const base =
        header.base_tick_ns ? m_tally_records.find(*header.base_tick_ns) : m_tally_records.end();
    if (base != m_tally_records.end()) {
        auto const parts = deltaPartBytes(base->second, target);
        for (std::size_t i = 0; i < parts.size(); ++i) {
            traffic.delta_part_bytes[i] += static_cast<std::int64_t>(parts[i]);
        }
        auto const entries = deltaEntryBytes(base->second, target, RecordSection::k_agents);
        auto const& agents = target.sections[static_cast<std::size_t>(RecordSection::k_agents)];
        for (std::size_t i = 0; i < entries.size(); ++i) {
            auto const bytes = static_cast<std::int64_t>(entries[i]);
            if (received.owner && agents[i].key == *received.owner) {
                ++traffic.owner_entry_count;
                traffic.owner_entry_bytes += bytes;
            } else {
                ++traffic.public_entry_count;
                traffic.public_entry_bytes += bytes;
            }
        }
    }
    m_tally_records[toNanos(received.world.tick)] = std::move(target);
    while (m_tally_records.size() > SnapshotBaselines::k_capacity) {
        m_tally_records.erase(m_tally_records.begin());
    }
}

void StressClient::applyReceived(ReceivedSnapshot const& received) {
    TrafficTally& traffic = m_metrics.traffic;
    WorldState const& world = received.world;
    std::int64_t const snap_ns = toNanos(world.tick);
    if (snap_ns <= m_server_tick_ns) return;
    auto const applied_at = std::chrono::steady_clock::now();
    ++traffic.snapshots_applied;
    if (!received.complete) ++traffic.partial_applied;
    if (m_last_applied_at) {
        double const gap_ms =
            std::chrono::duration<double, std::milli>(applied_at - *m_last_applied_at).count();
        traffic.max_snapshot_gap_ms = std::max(traffic.max_snapshot_gap_ms, gap_ms);
    }
    m_last_applied_at = applied_at;
    m_server_tick_ns = snap_ns;
    m_tick_at_sync = m_tick;
    if (m_client && m_client->tick() >= world.tick) {
        bool const has_rounds = hasSection(received.sections, SnapshotSections::k_projectiles);
        if (m_config.light) {
            m_client->applySnapshot(withOnlyAgent(world, m_joiner_link.local_id), has_rounds,
                                    received.actions_received, received.complete);
        } else {
            m_client->applySnapshot(world, has_rounds, received.actions_received,
                                    received.complete);
        }
        m_outbox.acknowledge(received.actions_received);
        m_outbox.expire(world.tick);
    }
    if (m_state == State::k_playing && m_joiner_link.local_id != k_unspawned_agent_id) {
        bool found = false;
        for (PlayerState const& a : world.agents) {
            if (a.spawn.agent_id == m_joiner_link.local_id) {
                m_energy = a.live.vitals.energy;
                found = true;
                break;
            }
        }
        // A partial tick may lack the agent only because its part was lost.
        if (!found && received.complete) {
            ++m_metrics.deaths;
            m_state = State::k_respawning;
            sendSpawnRequest();
            m_last_spawn_request = std::chrono::steady_clock::now();
        }
    }
}

void StressClient::applySnapshotParts() {
    if (std::optional<ReceivedSnapshot> const received = m_intake.takeNewest(m_server_tick_ns)) {
        applyReceived(*received);
    }
    std::vector<std::int64_t> const remembered = m_intake.rememberComplete();
    if (!m_config.tally) return;
    for (std::int64_t const tick : remembered) {
        auto const parts = m_tally_parts.find(tick);
        if (parts == m_tally_parts.end()) continue;
        try {
            if (std::optional<ReceivedSnapshot> const decoded =
                    m_intake.baselines().decodeParts(parts->second)) {
                tallyDelta(decodeSnapshotPartHeader(parts->second.front()), *decoded);
            }
        } catch (std::exception const&) {
        }
    }
    std::vector<std::int64_t> const held = m_intake.heldTicks();
    std::erase_if(m_tally_parts, [&held](auto const& entry) {
        return !std::ranges::binary_search(held, entry.first);
    });
}

void StressClient::sendHello() { sendUp(encodeHello(k_game_version, m_joiner_link.hello_nonce)); }

void StressClient::sendSpawnRequest() {
    double const angle =
        k_pi * 2.0 * m_config.client_index / 64.0 + static_cast<double>(m_metrics.deaths) * 0.5;
    double const radius = 50000.0 + (m_config.client_index % 8) * 10000.0;
    auto const x = static_cast<std::int64_t>(std::cos(angle) * radius);
    auto const y = static_cast<std::int64_t>(std::sin(angle) * radius);
    sendUp(encodeSpawnRequest(SpawnRequestData{defaultLoadout(m_config.suit), x, y}));
}

void StressClient::processDatagrams() {
    std::vector<std::vector<std::byte>> datagrams;
    auto const received_at = std::chrono::steady_clock::now();
    for (auto& [from, raw] : m_link.receive()) {
        m_down.push(received_at, std::move(raw));
    }
    TrafficTally& traffic = m_metrics.traffic;
    for (std::vector<std::byte>& raw : m_down.release(received_at)) {
        if (raw.empty()) continue;
        auto const first = std::to_integer<std::uint8_t>(raw[0]);
        ++traffic.by_type[first].messages;
        traffic.by_type[first].bytes += static_cast<std::int64_t>(raw.size());
        std::size_t const before = datagrams.size();
        std::uint64_t const delivered_before = m_reliable.deliveredSeq();
        std::uint64_t const early_before = m_reliable.earlyDeliveredCount();
        try {
            if (first == static_cast<std::uint8_t>(MessageType::k_reliable)) {
                traffic.reliable_entries +=
                    static_cast<std::int64_t>(decodeReliableBundle(raw).entries.size());
            }
            if (first == static_cast<std::uint8_t>(MessageType::k_welcome)) {
                std::uint32_t const epoch = decodeWelcomeStreamEpoch(raw);
                if (welcomeRestartsStream(m_joiner_link, epoch) && m_reliable.epoch() != epoch) {
                    m_reliable.reset(epoch);
                }
            }
            m_reliable.unwrap(std::move(raw), &datagrams);
        } catch (std::exception const&) {
        }
        traffic.reliable_seqs +=
            static_cast<std::int64_t>(m_reliable.deliveredSeq() - delivered_before);
        traffic.reliable_early +=
            static_cast<std::int64_t>(m_reliable.earlyDeliveredCount() - early_before);
        if (first == static_cast<std::uint8_t>(MessageType::k_reliable)) {
            for (std::size_t i = before; i < datagrams.size(); ++i) {
                if (datagrams[i].empty()) continue;
                auto const inner = std::to_integer<std::uint8_t>(datagrams[i][0]);
                ++traffic.inner_by_type[inner].messages;
                traffic.inner_by_type[inner].bytes +=
                    static_cast<std::int64_t>(datagrams[i].size());
            }
        }
    }

    for (std::vector<std::byte> const& datagram : datagrams) {
        try {
            MessageType const type = messageType(datagram);
            switch (type) {
                case MessageType::k_welcome: {
                    std::uint64_t const id = decodeWelcomeAgentId(datagram);
                    WorldState world = decodeWelcomeWorld(datagram);
                    std::optional<WelcomeAdoption> const adoption = adoptWelcome(
                        m_joiner_link,
                        WelcomeFacts{id, decodeWelcomeMapGeneration(datagram), toNanos(world.tick),
                                     decodeWelcomeStreamEpoch(datagram)});
                    if (!adoption) break;
                    // A new map restarts the host's clock and acks: the intake's new generation
                    // forgets held parts and baselines and ignores old-map parts. Any other
                    // Welcome keeps them.
                    m_intake.setMapGeneration(m_joiner_link.map_generation);
                    if (!adoption->keepsWorld()) m_outbox.clear();
                    if (adoption->was_map_change) {
                        m_tally_parts.clear();
                        m_tally_records.clear();
                        m_agent_loadouts.clear();
                    }
                    if (id == k_unspawned_agent_id) {
                        if (m_state == State::k_connecting) {
                            m_state = State::k_joining;
                            sendUp(encodePlayerInfo(
                                AgentIdentity{.name = m_config.player_name,
                                              .body_color = {200, 50, 50, 255},
                                              .effect_color = {255, 100, 50, 255}}));
                            TeamRequestData team_req;
                            team_req.kind = TeamRequestKind::k_join_team;
                            team_req.team_id = m_config.team_id;
                            m_reliable.send(encodeTeamRequest(team_req));
                            for (auto& dg : m_reliable.drainOutgoing(m_reliable_now_ticks)) {
                                sendUp(std::move(dg));
                            }
                            m_state = State::k_spawning;
                            sendSpawnRequest();
                            m_last_spawn_request = std::chrono::steady_clock::now();
                        } else if (m_state == State::k_playing) {
                            ++m_metrics.deaths;
                            m_state = State::k_respawning;
                            sendSpawnRequest();
                            m_last_spawn_request = std::chrono::steady_clock::now();
                        }
                    } else {
                        for (PlayerState const& a : world.agents) {
                            if (a.spawn.agent_id == id) {
                                m_weapon = a.spawn.loadout.weapons[static_cast<std::size_t>(
                                    InventorySlot::k_weapon_2)];
                            }
                        }
                        m_server_tick_ns = toNanos(world.tick);
                        if (m_client) m_next_action_seq = m_client->nextActionSeq();
                        m_next_action_seq =
                            std::max(m_next_action_seq, decodeWelcomeActionSeqFloor(datagram));
                        // The Welcome carries only the own agent and the flags: within the same
                        // map every other agent, deployable and rubber patch carries over from
                        // the last snapshot.
                        WorldState rebuilt =
                            m_client && adoption->keepsWorld()
                                ? mergeWelcomeWorld(world, m_client->lastSnapshot()
                                                               ? *m_client->lastSnapshot()
                                                               : m_client->state())
                                : world;
                        if (m_config.light) rebuilt = withOnlyAgent(std::move(rebuilt), id);
                        m_client.emplace(m_config.map, id, rebuilt, k_input_log_capacity,
                                         m_next_action_seq);
                        m_client->setRemoteRoundSource(RemoteRoundSource::k_feed);
                        for (auto const& [agent_id, loadout] : m_agent_loadouts) {
                            if (!std::ranges::any_of(world.agents, [&](PlayerState const& a) {
                                    return a.spawn.agent_id == agent_id;
                                })) {
                                m_client->setAgentLoadout(agent_id, loadout);
                            }
                        }
                        for (PlayerState const& a : world.agents) {
                            m_agent_loadouts[a.spawn.agent_id] = a.spawn.loadout;
                        }
                        if (m_constraint) m_client->setConstraintOverride(*m_constraint);
                        if (m_sim_rules) {
                            m_client->setMatchOverride(m_sim_rules->friendly_fire);
                        }
                        if (m_state == State::k_spawning || m_state == State::k_respawning) {
                            if (m_metrics.connect_time_ms == 0.0) {
                                auto const elapsed =
                                    std::chrono::steady_clock::now() - m_start_time;
                                m_metrics.connect_time_ms =
                                    std::chrono::duration<double, std::milli>(elapsed).count();
                            }
                            m_state = State::k_playing;
                            m_tick = 0;
                            m_tick_at_sync = 0;
                            m_input_history.clear();
                            m_move_phase = MovePhase::k_jet;
                            m_energy = m_energy_max;
                            m_last_fire_ack_tick = -1000;
                            m_fire_pending = false;
                        }
                    }
                    break;
                }

                case MessageType::k_snapshot_part: {
                    ++m_metrics.snapshots_received;
                    SnapshotPartHeader header;
                    try {
                        header = decodeSnapshotPartHeader(datagram);
                    } catch (std::exception const&) {
                        recordSnapshot(datagram, SnapshotKind::k_undecoded);
                        break;
                    }
                    bool const has_base = header.base_tick_ns.has_value();
                    recordSnapshot(datagram, snapshotKind(has_base));
                    if (header.index == 0) traffic.parts_per_tick.push_back(header.count);
                    m_intake.add(datagram);
                    // A part of another map generation is ignored by the intake; the tally
                    // skips it too.
                    if (m_config.tally && header.map_generation == m_intake.mapGeneration()) {
                        std::vector<std::vector<std::byte>>& held = m_tally_parts[header.tick_ns];
                        bool const duplicate = std::ranges::any_of(
                            held, [&header](std::vector<std::byte> const& part) {
                                return decodeSnapshotPartHeader(part).index == header.index;
                            });
                        if (!duplicate) held.push_back(datagram);
                    }
                    break;
                }

                case MessageType::k_agent_loadouts:
                    for (AgentLoadoutEntryData const& entry : decodeAgentLoadouts(datagram)) {
                        m_agent_loadouts[entry.agent_id] = entry.loadout;
                        if (m_client) m_client->setAgentLoadout(entry.agent_id, entry.loadout);
                    }
                    break;

                case MessageType::k_action_verdicts: {
                    // Each verdict also acknowledges: the host took that run.
                    std::vector<ActionVerdict> const verdicts = decodeActionVerdicts(datagram);
                    for (ActionVerdict const& verdict : verdicts) m_outbox.acknowledge(verdict.seq);
                    if (m_client) m_client->applyVerdicts(verdicts);
                    break;
                }

                case MessageType::k_session_info:
                    m_constraint = decodeSessionInfo(datagram).constraint;
                    if (m_client) m_client->setConstraintOverride(*m_constraint);
                    break;

                case MessageType::k_sim_rules:
                    m_sim_rules = decodeSimRules(datagram);
                    if (m_client) {
                        m_client->setMatchOverride(m_sim_rules->friendly_fire);
                    }
                    break;

                case MessageType::k_game_events: {
                    std::uint32_t const generation = decodeGameEventsMapGeneration(datagram);
                    if (!acceptsGameEvents(m_joiner_link, generation)) break;
                    std::vector<NetGameEvent> const delivered = decodeGameEvents(datagram);
                    m_metrics.events_received += static_cast<int>(delivered.size());
                    for (NetGameEvent const& e : delivered) {
                        if (e.kind == NetEventKind::k_fire && e.owner == m_joiner_link.local_id) {
                            m_last_fire_ack_tick = m_tick;
                        }
                    }
                    break;
                }

                case MessageType::k_pong: {
                    std::int64_t const stamp = decodePong(datagram);
                    auto const sent =
                        std::chrono::steady_clock::time_point(std::chrono::nanoseconds(stamp));
                    auto const now = std::chrono::steady_clock::now();
                    double const rtt_ms =
                        std::chrono::duration<double, std::milli>(now - sent).count();
                    std::int64_t const sample_ns =
                        std::chrono::duration_cast<std::chrono::nanoseconds>(now - sent).count();
                    if (sample_ns >= 0) {
                        m_round_trip = nextRoundTripNs(m_round_trip, sample_ns);
                        m_reliable.addRttSample(pingRttTicks(sample_ns));
                    }
                    m_rtt_sum += rtt_ms;
                    ++m_rtt_count;
                    if (rtt_ms > m_metrics.max_rtt_ms) m_metrics.max_rtt_ms = rtt_ms;
                    break;
                }

                default:
                    break;
            }
        } catch (std::exception const&) {
        }
    }
    applySnapshotParts();
}

}  // namespace unbound
