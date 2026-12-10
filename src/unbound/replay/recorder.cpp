/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/recorder.hpp"

#include <algorithm>
#include <exception>
#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/byte_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::replay {

namespace {

/// \brief The 8-byte little-endian payload of `agent_id`.
std::vector<std::byte> agentIdPayload(std::uint64_t agent_id) {
    std::vector<std::byte> payload;
    payload.reserve(8);
    for (int i = 0; i < 8; ++i) {
        payload.push_back(static_cast<std::byte>((agent_id >> (8 * i)) & 0xFFu));
    }
    return payload;
}

/// \brief The message type of `datagram`; nullopt when messageType throws on it.
std::optional<MessageType> typeOf(std::vector<std::byte> const& datagram) {
    try {
        return messageType(datagram);
    } catch (std::exception const&) {
        return std::nullopt;
    }
}

}  // namespace

TickBytes::TickBytes(WorldState const& world, WorldPresentation const& presentation,
                     WorldInput const* input)
    : m_world(world), m_presentation(presentation), m_input(input) {}

std::vector<std::byte> const& TickBytes::world() {
    if (!m_world_bytes) {
        m_world_bytes =
            serializeWorldState(m_world,
                                SnapshotSections::k_full | SnapshotSections::k_loadouts |
                                    SnapshotSections::k_presentation,
                                &m_presentation);
    }
    return *m_world_bytes;
}

std::vector<std::byte> const& TickBytes::input() {
    if (!m_input_bytes) m_input_bytes = serializeWorldInput(*m_input);
    return *m_input_bytes;
}

Recorder::Recorder(Role role, Fidelity fidelity) : m_role(role), m_fidelity(fidelity) {}

NanosecondI64 Recorder::now() const {
    return (m_tick_calls == 0 ? 0 : tickIndex() * k_physics_tick_ns) * ns;
}

bool Recorder::worldDue() const {
    std::int64_t const period = m_fidelity == Fidelity::k_high ? 1 : k_low_period_ticks;
    return tickIndex() % period == 0;
}

void Recorder::push(RecordKind kind, std::vector<std::byte> payload) {
    m_records.push_back(Record{kind, now(), std::move(payload)});
}

bool Recorder::writeChain(ChainState& chain, RecordKind key_kind, RecordKind delta_kind,
                          std::vector<std::byte> full_bytes) {
    std::int64_t const n = tickIndex();
    bool const is_key = !chain.previous.has_value() ||
                        n / k_keyframe_period_ticks > chain.last_key_tick / k_keyframe_period_ticks;
    if (is_key) {
        chain.last_key_tick = n;
        push(key_kind, full_bytes);
    } else {
        push(delta_kind, encodeByteDelta(*chain.previous, full_bytes));
    }
    chain.previous = std::move(full_bytes);
    return is_key;
}

void Recorder::recordWorld(TickBytes& bytes, StreamMemory const& memory) {
    bool const key = writeChain(m_world_chain, RecordKind::k_world_key, RecordKind::k_world_delta,
                                bytes.world());
    if (!key) return;
    for (std::vector<std::byte>& datagram : memory.convergentMessages()) {
        push(RecordKind::k_message, std::move(datagram));
    }
    if (std::optional<std::uint64_t> const viewer = memory.viewer()) {
        push(RecordKind::k_viewer, agentIdPayload(*viewer));
    }
}

void Recorder::recordServerTick(WorldState const& world, WorldInput const* applied_input,
                                std::span<std::vector<std::byte> const> messages,
                                StreamMemory const& memory, WorldPresentation const& presentation) {
    TickBytes bytes(world, presentation, applied_input);
    recordServerTick(bytes, messages, memory);
}

void Recorder::recordServerTick(TickBytes& bytes, std::span<std::vector<std::byte> const> messages,
                                StreamMemory const& memory) {
    advanceClock();
    if (worldDue()) recordWorld(bytes, memory);
    if (m_fidelity == Fidelity::k_high && bytes.appliedInput() != nullptr) {
        (void)writeChain(m_input_chain, RecordKind::k_input_key, RecordKind::k_input_delta,
                         bytes.input());
    }
    for (std::vector<std::byte> const& datagram : messages) {
        std::optional<MessageType> const type = typeOf(datagram);
        if (type && isRecordedMessage(m_role, *type)) push(RecordKind::k_message, datagram);
    }
}

void Recorder::beginClientTick() { advanceClock(); }

void Recorder::recordPresentedWorld(WorldState const& world, StreamMemory const& memory,
                                    WorldPresentation const& presentation) {
    TickBytes bytes(world, presentation);
    recordPresentedWorld(bytes, memory);
}

void Recorder::recordPresentedWorld(TickBytes& bytes, StreamMemory const& memory) {
    if (worldDue()) recordWorld(bytes, memory);
}

void Recorder::recordReceivedMessage(std::vector<std::byte> const& datagram) {
    std::optional<MessageType> const type = typeOf(datagram);
    if (type && isRecordedMessage(m_role, *type)) push(RecordKind::k_message, datagram);
}

void Recorder::forceWorldKey() { m_world_chain.previous.reset(); }

void Recorder::recordViewer(std::uint64_t agent_id) {
    push(RecordKind::k_viewer, agentIdPayload(agent_id));
}

void Recorder::recordOwnTick(std::span<PlayerControls const> controls,
                             std::span<AgentAction const> actions) {
    if (m_fidelity != Fidelity::k_high) return;
    if (!controls.empty()) {
        push(RecordKind::k_own_controls, serializePlayerControls(std::vector<PlayerControls>(
                                             controls.begin(), controls.end())));
    }
    for (std::size_t first = 0; first < actions.size(); first += k_max_actions_per_message) {
        std::size_t const last = std::min(first + k_max_actions_per_message, actions.size());
        push(RecordKind::k_message, encodeActions(std::vector<AgentAction>(
                                        actions.begin() + static_cast<std::ptrdiff_t>(first),
                                        actions.begin() + static_cast<std::ptrdiff_t>(last))));
    }
}

std::vector<Record> Recorder::takeRecords() { return std::exchange(m_records, {}); }

}  // namespace unbound::replay
