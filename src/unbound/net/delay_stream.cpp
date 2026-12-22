/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/delay_stream.hpp"

#include <limits>
#include <span>
#include <stdexcept>
#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/varint.hpp"

namespace unbound {

namespace {

/// \brief The size of every k_delay_state datagram.
constexpr std::size_t k_delay_state_bytes = 6;

/// \brief Throws std::runtime_error when `datagram` is empty or not of type `want`.
void requireType(std::vector<std::byte> const& datagram, MessageType want) {
    if (messageType(datagram) != want) throw std::runtime_error("net message: unexpected type");
}

/// \brief Appends `bytes` behind their length as a varint.
void appendSized(std::vector<std::byte>& out, std::vector<std::byte> const& bytes) {
    appendVarint(out, bytes.size());
    out.insert(out.end(), bytes.begin(), bytes.end());
}

/// \brief The byte at `pos`, advancing `pos`.
/// \throws std::runtime_error when `pos` is at the end.
std::uint8_t readByte(std::vector<std::byte> const& datagram, std::size_t& pos) {
    if (pos >= datagram.size()) throw std::runtime_error("net message: truncated delay batch");
    return std::to_integer<std::uint8_t>(datagram[pos++]);
}

/// \brief The varint at `pos`, advancing `pos`.
/// \throws std::runtime_error ("net message: truncated delay batch") when the datagram ends inside
///   it, and as readVarint on a malformed one.
std::uint64_t readBatchVarint(std::vector<std::byte> const& datagram, std::size_t& pos) {
    std::size_t end = pos;
    for (std::size_t i = 0; i < k_max_varint_bytes; ++i) {
        if ((readByte(datagram, end) & 0x80U) == 0) break;
    }
    return readVarint(std::span<std::byte const>{datagram}, pos);
}

/// \brief The bytes appendSized wrote at `pos`, advancing `pos`.
/// \throws std::runtime_error as readBatchVarint, and on a length past the end of the datagram.
std::vector<std::byte> readSized(std::vector<std::byte> const& datagram, std::size_t& pos) {
    std::uint64_t const length = readBatchVarint(datagram, pos);
    std::span<std::byte const> const rest = std::span<std::byte const>{datagram}.subspan(pos);
    if (length > rest.size()) {
        throw std::runtime_error("net message: delay batch length past the end");
    }
    std::span<std::byte const> const bytes = rest.first(static_cast<std::size_t>(length));
    pos += bytes.size();
    return {bytes.begin(), bytes.end()};
}

/// \brief Appends `v` little-endian.
void appendU16(std::vector<std::byte>& out, std::uint16_t v) {
    out.push_back(static_cast<std::byte>(v & 0xFFU));
    out.push_back(static_cast<std::byte>(v >> 8U));
}

/// \brief The little-endian u16 at `pos`.
/// \pre pos + 2 <= datagram.size().
std::uint16_t u16At(std::vector<std::byte> const& datagram, std::size_t pos) {
    return static_cast<std::uint16_t>(std::to_integer<unsigned>(datagram[pos]) |
                                      (std::to_integer<unsigned>(datagram[pos + 1]) << 8U));
}

}  // namespace

std::vector<std::byte> encodeDelayBatch(DelayBatch const& batch) {
    std::vector<std::byte> out{static_cast<std::byte>(MessageType::k_delay_batch)};
    appendVarint(out, batch.first_tick);
    out.push_back(static_cast<std::byte>(batch.tick_count));
    appendVarint(out, batch.map_generation);
    out.push_back(static_cast<std::byte>(batch.key ? 1U : 0U));
    appendSized(out, batch.world_delta);
    appendVarint(out, batch.messages.size());
    for (DelayMessage const& message : batch.messages) {
        out.push_back(static_cast<std::byte>(message.tick_offset));
        appendSized(out, message.datagram);
    }
    return out;
}

DelayBatch decodeDelayBatch(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_delay_batch);
    std::size_t pos = 1;
    DelayBatch batch;
    batch.first_tick = readBatchVarint(datagram, pos);
    batch.tick_count = readByte(datagram, pos);
    if (batch.tick_count == 0 || batch.tick_count > k_delay_batch_max_ticks) {
        throw std::runtime_error("net message: delay batch tick count out of range");
    }
    std::uint64_t const map_generation = readBatchVarint(datagram, pos);
    if (map_generation > std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error("net message: delay batch map generation above u32");
    }
    batch.map_generation = static_cast<std::uint32_t>(map_generation);
    std::uint8_t const key = readByte(datagram, pos);
    if (key > 1) throw std::runtime_error("net message: delay batch key byte above 1");
    batch.key = key == 1;
    batch.world_delta = readSized(datagram, pos);
    std::uint64_t const message_count = readBatchVarint(datagram, pos);
    if (message_count > k_max_delay_batch_messages) {
        throw std::runtime_error("net message: too many delay batch messages");
    }
    std::uint8_t previous_offset = 0;
    for (std::uint64_t i = 0; i < message_count; ++i) {
        DelayMessage message;
        message.tick_offset = readByte(datagram, pos);
        if (message.tick_offset >= batch.tick_count || message.tick_offset < previous_offset) {
            throw std::runtime_error("net message: delay batch tick offset out of range");
        }
        previous_offset = message.tick_offset;
        message.datagram = readSized(datagram, pos);
        batch.messages.push_back(std::move(message));
    }
    if (pos != datagram.size()) {
        throw std::runtime_error("net message: bytes after a delay batch");
    }
    return batch;
}

std::vector<std::byte> encodeDelayState(DelayStateData const& state) {
    std::vector<std::byte> out{static_cast<std::byte>(MessageType::k_delay_state),
                               static_cast<std::byte>(state.delayed ? 1U : 0U)};
    appendU16(out, state.delay_s);
    appendU16(out, state.starts_in_s);
    return out;
}

DelayStateData decodeDelayState(std::vector<std::byte> const& datagram) {
    requireType(datagram, MessageType::k_delay_state);
    if (datagram.size() != k_delay_state_bytes) {
        throw std::runtime_error("net message: delay state of another size");
    }
    std::uint8_t const delayed = std::to_integer<std::uint8_t>(datagram[1]);
    if (delayed > 1) throw std::runtime_error("net message: delay state delayed byte above 1");
    return DelayStateData{
        .delayed = delayed == 1, .delay_s = u16At(datagram, 2), .starts_in_s = u16At(datagram, 4)};
}

std::optional<std::vector<std::byte>> DelayWorldDecoder::feed(DelayBatch const& batch) {
    if (!batch.key && (!m_records || batch.first_tick != m_next_tick)) return std::nullopt;
    SnapshotRecords const no_base;
    SnapshotRecords const& base = batch.key ? no_base : *m_records;
    SnapshotRecords records =
        decodeRecordDelta(base, batch.world_delta, AgentEntryCoding::k_fields);
    std::vector<std::byte> world = joinSnapshotRecords(records);
    m_records = std::move(records);
    m_next_tick = batch.first_tick + batch.tick_count;
    return world;
}

}  // namespace unbound
