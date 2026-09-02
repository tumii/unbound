#include "tests/stress/stress_client.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <thread>

#include "src/unbound/core/units.hpp"

namespace unbound {

namespace {
constexpr std::int64_t k_tick_ns = 10'000'000;
constexpr std::size_t k_input_redundancy = 8;
constexpr auto k_hello_interval = std::chrono::milliseconds(500);
constexpr auto k_spawn_retry_interval = std::chrono::milliseconds(500);
constexpr auto k_ping_interval = std::chrono::milliseconds(500);
constexpr double k_pi = 3.14159265358979323846;
constexpr int k_input_lead_ticks = 3;
constexpr int k_chaingun_hold_ticks = 300;
}  // namespace

WeaponType weaponForSuit(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return WeaponType::k_disc_launcher;
        case SuitType::k_medium:
            return WeaponType::k_grenade_launcher;
        case SuitType::k_heavy:
            return WeaponType::k_mortar;
    }
    return WeaponType::k_disc_launcher;
}

int fireCooldownTicks(WeaponType weapon) {
    switch (weapon) {
        case WeaponType::k_disc_launcher:
            return 67;
        case WeaponType::k_grenade_launcher:
            return 67;
        case WeaponType::k_mortar:
            return 150;
        case WeaponType::k_chaingun:
            return 1;
        case WeaponType::k_melee:
            return 1;
    }
    return 67;
}

StressClient::StressClient(StressClientConfig config) : m_config(std::move(config)), m_link(0) {
    m_link.connectTo(m_config.host_address, m_config.port);
    m_cycle_direction = (m_config.input_seed & 1u) ? 1 : -1;
    WeaponType start = WeaponType::k_melee;
    int const steps = static_cast<int>((m_config.input_seed >> 1) % k_weapon_type_count);
    for (int i = 0; i < steps; ++i)
        start = nextAvailableWeapon(start, m_config.suit, m_cycle_direction);
    m_weapon = start;
    switch (m_config.suit) {
        case SuitType::k_light:
            m_energy_max = 1000;
            break;
        case SuitType::k_medium:
            m_energy_max = 2000;
            break;
        case SuitType::k_heavy:
            m_energy_max = 4000;
            break;
    }
    m_energy = m_energy_max;
}

PlayerInputState StressClient::buildInput() {
    PlayerInputState in;
    int const ticks_since_sync = m_tick - m_tick_at_sync;
    in.timestamp =
        tickFromNanos(m_server_tick_ns + (ticks_since_sync + k_input_lead_ticks) * k_tick_ns);

    // Circle-strafe: forward + strafe, yaw rotates at ~1 rev / 5s.
    // Team 1 clockwise, team 2 counter-clockwise.
    double const base_angle = static_cast<double>(m_config.input_seed % 65536);
    double const dir = (m_config.team_id == 1) ? 1.0 : -1.0;
    double const yaw_per_tick = dir * 65536.0 / 500.0;
    auto const raw = static_cast<std::int64_t>(base_angle + m_tick * yaw_per_tick);
    in.view_yaw = static_cast<std::uint16_t>(((raw % 65536) + 65536) % 65536);
    in.move_forward = true;
    if (m_config.team_id == 1)
        in.move_right = true;
    else
        in.move_left = true;

    // Energy-driven movement phases:
    //   jet until energy empty → ski until energy full → jump+jet → repeat
    switch (m_move_phase) {
        case MovePhase::k_jet:
            in.jet_held = true;
            if (m_energy <= 0) m_move_phase = MovePhase::k_ski;
            break;
        case MovePhase::k_ski:
            in.ski_held = true;
            in.attach_held = true;
            if (m_energy >= m_energy_max) {
                m_move_phase = MovePhase::k_jump;
                m_jump_ticks_left = 2;
            }
            break;
        case MovePhase::k_jump:
            // Only the first of the two ticks is a rising edge -- step() no
            // longer edge-detects jump_pressed itself (input/keymap.hpp does).
            if (m_jump_ticks_left == 2) in.jump_pressed = true;
            --m_jump_ticks_left;
            if (m_jump_ticks_left <= 0) m_move_phase = MovePhase::k_jet;
            break;
    }

    // Weapon cycling: fire once per semi-auto weapon then switch; hold
    // chaingun for 3 seconds then switch. Direction and starting weapon
    // are randomized per client from input_seed.
    in.desired_weapon = m_weapon;
    if (m_weapon == WeaponType::k_chaingun) {
        in.fire_held = true;
        if (m_tick - m_chaingun_hold_start >= k_chaingun_hold_ticks) {
            m_weapon = nextAvailableWeapon(m_weapon, m_config.suit, m_cycle_direction);
            m_weapon_fired = false;
            m_fire_pending = false;
            m_last_fire_ack_tick = m_tick;
        }
    } else {
        int const cooldown = fireCooldownTicks(m_weapon);
        int const ticks_since_fire = m_tick - m_last_fire_ack_tick;
        if (!m_fire_pending && ticks_since_fire >= cooldown + 2) {
            in.fire_held = true;
            in.fire_pressed = true;
            m_fire_pending = true;
        } else if (m_fire_pending) {
            in.fire_held = false;
            m_fire_pending = false;
        }
        if (m_weapon_fired) {
            m_weapon = nextAvailableWeapon(m_weapon, m_config.suit, m_cycle_direction);
            m_weapon_fired = false;
            m_fire_pending = false;
            m_last_fire_ack_tick = m_tick;
            if (m_weapon == WeaponType::k_chaingun) m_chaingun_hold_start = m_tick;
        }
    }

    // Aim at map center (0,0,0) — projectiles converge on the arena.
    in.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    return in;
}

void StressClient::run(std::atomic<bool> const& stop) {
    m_start_time = std::chrono::steady_clock::now();
    m_last_hello = m_start_time;
    m_last_ping = m_start_time;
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
                m_input_history.push_back(in);
                while (m_input_history.size() > k_input_redundancy) m_input_history.pop_front();

                m_link.send(encodeInputs(
                    std::vector<PlayerInputState>(m_input_history.begin(), m_input_history.end())));

                if (loop_now - m_last_ping >= k_ping_interval) {
                    m_link.send(encodePing(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                               loop_now.time_since_epoch())
                                               .count()));
                    m_last_ping = loop_now;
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

        for (auto const& dg : m_reliable.drainOutgoing(m_tick)) {
            m_link.send(dg);
        }
    }

    m_metrics.bytes_sent = static_cast<std::int64_t>(m_link.bytesSent());
    m_metrics.bytes_received = static_cast<std::int64_t>(m_link.bytesReceived());
    if (m_rtt_count > 0) m_metrics.avg_rtt_ms = m_rtt_sum / m_rtt_count;
}

void StressClient::sendHello() { m_link.send(encodeHello()); }

void StressClient::sendSpawnRequest() {
    double const angle =
        k_pi * 2.0 * m_config.client_index / 64.0 + static_cast<double>(m_metrics.deaths) * 0.5;
    double const radius = 50000.0 + (m_config.client_index % 8) * 10000.0;
    auto const x = static_cast<std::int64_t>(std::cos(angle) * radius);
    auto const y = static_cast<std::int64_t>(std::sin(angle) * radius);
    m_link.send(encodeSpawnRequest(SpawnRequestData{m_config.suit, x, y}));
}

void StressClient::processDatagrams() {
    std::vector<std::vector<std::byte>> datagrams;
    for (auto& [from, raw] : m_link.receive()) {
        try {
            m_reliable.unwrap(std::move(raw), &datagrams);
        } catch (std::exception const&) {
        }
    }

    for (std::vector<std::byte> const& datagram : datagrams) {
        try {
            switch (messageType(datagram)) {
                case MessageType::k_welcome: {
                    std::uint64_t const id = decodeWelcomeAgentId(datagram);
                    if (id == k_unspawned_agent_id) {
                        if (m_state == State::k_connecting) {
                            m_state = State::k_joining;
                            m_link.send(encodePlayerInfo(PlayerInfoData{m_config.player_name, 200,
                                                                        50, 50, 255, 100, 50, 0}));
                            TeamRequestData team_req;
                            team_req.kind = TeamRequestKind::k_join_team;
                            team_req.team_id = m_config.team_id;
                            m_reliable.send(encodeTeamRequest(team_req));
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
                        m_agent_id = id;
                        WorldState world = decodeWelcomeWorld(datagram);
                        m_server_tick_ns = toNanos(world.tick);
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
                            m_weapon_fired = false;
                            m_chaingun_hold_start = 0;
                        }
                    }
                    break;
                }

                case MessageType::k_snapshot: {
                    ++m_metrics.snapshots_received;
                    WorldState world = decodeSnapshot(datagram);
                    std::int64_t const snap_ns = toNanos(world.tick);
                    if (snap_ns > m_server_tick_ns) {
                        m_server_tick_ns = snap_ns;
                        m_tick_at_sync = m_tick;
                    }
                    m_link.send(encodeSnapshotAck(snap_ns));

                    if (m_state == State::k_playing && m_agent_id != k_unspawned_agent_id) {
                        bool found = false;
                        for (PlayerState const& a : world.agents) {
                            if (a.agent_id == m_agent_id) {
                                m_energy = a.energy;
                                found = true;
                                break;
                            }
                        }
                        if (!found) {
                            ++m_metrics.deaths;
                            m_state = State::k_respawning;
                            sendSpawnRequest();
                            m_last_spawn_request = std::chrono::steady_clock::now();
                        }
                    }
                    break;
                }

                case MessageType::k_delta_snapshot:
                    ++m_metrics.delta_snapshots_received;
                    break;

                case MessageType::k_events: {
                    auto const delivered = decodeDeliveredEvents(datagram, &m_event_receiver);
                    m_metrics.events_received += static_cast<int>(delivered.size());
                    for (NetGameEvent const& e : delivered) {
                        if (e.kind == NetEventKind::k_fire && e.owner == m_agent_id) {
                            m_last_fire_ack_tick = m_tick;
                            m_weapon_fired = true;
                        }
                    }
                    m_link.send(encodeEventAck(m_event_receiver.ackSeq()));
                    break;
                }

                case MessageType::k_pong: {
                    std::int64_t const stamp = decodePong(datagram);
                    auto const sent =
                        std::chrono::steady_clock::time_point(std::chrono::nanoseconds(stamp));
                    auto const now = std::chrono::steady_clock::now();
                    double const rtt_ms =
                        std::chrono::duration<double, std::milli>(now - sent).count();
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
}

}  // namespace unbound
