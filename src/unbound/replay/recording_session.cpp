/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/recording_session.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "src/unbound/replay/replay_codec.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::replay {

namespace {

/// \brief Whether `c` may stay in a file-name stem: [A-Za-z0-9_-].
bool isNameByte(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
           c == '-';
}

/// \brief Writes every byte of `bytes` to `stream`, unflushed.
void writeBytes(std::ofstream& stream, std::vector<std::byte> const& bytes) {
    stream.write(reinterpret_cast<char const*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
}

/// \brief A process-unique, non-zero RecordingSession id.
std::uint64_t nextSessionId() {
    static std::atomic<std::uint64_t> last_id{0};
    return ++last_id;
}

}  // namespace

std::string replayFileName(Header const& header, bool ring_save) {
    std::chrono::sys_seconds const time{std::chrono::seconds{header.started_unix_s}};
    std::chrono::sys_days const day = std::chrono::floor<std::chrono::days>(time);
    std::chrono::year_month_day const date{day};
    std::chrono::hh_mm_ss const clock{time - day};
    std::array<char, 64> stamp{};
    std::snprintf(stamp.data(), stamp.size(), "%04d%02u%02u-%02d%02d%02d",
                  static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                  static_cast<unsigned>(date.day()), static_cast<int>(clock.hours().count()),
                  static_cast<int>(clock.minutes().count()),
                  static_cast<int>(clock.seconds().count()));
    std::string stem = header.map_stem.empty() ? std::string("map") : header.map_stem;
    for (char& c : stem) {
        if (!isNameByte(c)) c = '_';
    }
    std::string name = std::string(stamp.data()) + "-" + stem + "-" +
                       std::string(roleName(header.role)) + "-" +
                       std::string(fidelityName(header.fidelity));
    if (ring_save) name += "-ring";
    return name + std::string(k_replay_file_suffix);
}

RecordingSession::RecordingSession(Role role, Settings settings)
    : m_role(role),
      m_settings(std::move(settings)),
      m_wanted(m_settings.record_on_start),
      m_wanted_fidelity(m_settings.fidelity),
      m_ring(k_ring_span_ticks * k_physics_tick_ns * ns),
      m_session_id(nextSessionId()) {
    if (m_settings.ring) m_ring_recorder = freshRecorder(Fidelity::k_high);
    if (m_settings.live_buffer) m_live_recorder = freshRecorder(Fidelity::k_low);
}

Recorder RecordingSession::freshRecorder(Fidelity fidelity) const {
    Recorder recorder(m_role, fidelity);
    if (m_role == Role::k_client) recorder.beginClientTick();
    return recorder;
}

std::pair<std::ofstream, std::string> RecordingSession::createFile(Header const& header,
                                                                   bool ring_save) const {
    std::error_code error;
    std::filesystem::create_directories(m_settings.directory, error);
    if (error) {
        throw std::runtime_error("cannot create " + m_settings.directory.string() + ": " +
                                 error.message());
    }
    std::string const base = replayFileName(header, ring_save);
    std::string const suffix(k_replay_file_suffix);
    std::string const base_stem = base.substr(0, base.size() - suffix.size());
    std::string name = base;
    for (int attempt = 2; std::filesystem::exists(m_settings.directory / name); ++attempt) {
        name = base_stem + "-" + std::to_string(attempt) + suffix;
    }
    std::filesystem::path const path = m_settings.directory / name;
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) throw std::runtime_error("cannot create " + path.string());
    writeBytes(stream, encodeHeader(header));
    if (!stream) throw std::runtime_error("cannot write " + path.string());
    return {std::move(stream), name};
}

void RecordingSession::openFile(Fidelity fidelity, std::int64_t now_unix_s) {
    Header const header{m_role, fidelity, m_map_stem.value_or(std::string{}), now_unix_s};
    auto [stream, name] = createFile(header, false);
    Recorder recorder(m_role, fidelity);
    if (m_role == Role::k_client) recorder.beginClientTick();
    m_file.emplace(OpenFile{std::move(stream), std::move(name), fidelity, std::move(recorder), 0});
}

void RecordingSession::beginMap(std::string const& map_stem, std::int64_t now_unix_s) {
    if (m_map_stem && *m_map_stem == map_stem) return;
    restartMap(map_stem, now_unix_s);
}

void RecordingSession::restartMap(std::string const& map_stem, std::int64_t now_unix_s) {
    bool const first_map = !m_map_stem.has_value();
    m_map_stem = map_stem;
    m_map_started_unix_s = now_unix_s;
    if (!first_map) {
        m_file.reset();
        m_ring.clear();
        if (m_settings.ring) m_ring_recorder = freshRecorder(Fidelity::k_high);
        clearLive();
    }
    if (!m_wanted) return;
    try {
        openFile(m_wanted_fidelity, now_unix_s);
    } catch (...) {
        m_wanted = false;
        throw;
    }
}

std::string RecordingSession::start(std::optional<Fidelity> fidelity, std::int64_t now_unix_s) {
    if (m_file) return m_file->name;
    Fidelity const chosen = fidelity.value_or(m_settings.fidelity);
    openFile(chosen, now_unix_s);
    m_wanted = true;
    m_wanted_fidelity = chosen;
    return m_file->name;
}

std::optional<std::string> RecordingSession::stop() {
    m_wanted = false;
    if (!m_file) return std::nullopt;
    std::string name = m_file->name;
    m_file.reset();
    ++m_saves;
    m_last_saved = name;
    return name;
}

std::string RecordingSession::saveRing(std::int64_t now_unix_s) {
    if (!m_settings.ring) throw std::runtime_error("replay ring is off");
    std::deque<Record> const& records = m_ring.records();
    bool const has_key = std::ranges::any_of(
        records, [](Record const& record) { return record.kind == RecordKind::k_world_key; });
    if (!has_key) throw std::runtime_error("replay ring is empty");
    Header const header{m_role, Fidelity::k_high, m_map_stem.value_or(std::string{}), now_unix_s};
    auto [stream, name] = createFile(header, true);
    for (Record const& record : records) writeBytes(stream, encodeRecord(record));
    stream.close();
    if (!stream) throw std::runtime_error("cannot write " + name);
    ++m_saves;
    m_last_saved = name;
    return name;
}

void RecordingSession::drainLive() {
    if (!m_live_recorder) return;
    std::vector<Record> records = m_live_recorder->takeRecords();
    if (m_live_reader) {
        m_live_reader->append(std::move(records));
        return;
    }
    // ISSUE 26-12-22-18 A hostile server can grow a delayed client's recording buffer
    m_live_pending.insert(m_live_pending.end(), std::make_move_iterator(records.begin()),
                          std::make_move_iterator(records.end()));
    bool const has_key = std::ranges::any_of(m_live_pending, [](Record const& record) {
        return record.kind == RecordKind::k_world_key;
    });
    if (!has_key) return;
    m_live_reader.emplace(
        Header{m_role, Fidelity::k_low, m_map_stem.value_or(std::string{}), m_map_started_unix_s});
    m_live_reader->append(std::exchange(m_live_pending, {}));
}

void RecordingSession::drainRecorders() {
    if (m_ring_recorder) m_ring.push(m_ring_recorder->takeRecords());
    drainLive();
    if (!m_file) return;
    for (Record const& record : m_file->recorder.takeRecords()) {
        writeBytes(m_file->stream, encodeRecord(record));
    }
    if (m_file->ticks_since_flush >= k_flush_period_ticks) {
        m_file->stream.flush();
        m_file->ticks_since_flush = 0;
    }
}

void RecordingSession::countTick() {
    if (m_file) ++m_file->ticks_since_flush;
}

void RecordingSession::serverTick(WorldState const& world, WorldInput const* applied_input,
                                  std::span<std::vector<std::byte> const> messages,
                                  WorldPresentation const& presentation) {
    for (std::vector<std::byte> const& datagram : messages) m_memory.observeMessage(datagram);
    if (m_live_recorder) m_live_sightings.observe(world);
    TickBytes bytes(world, presentation, applied_input);
    if (m_file) m_file->recorder.recordServerTick(bytes, messages, m_memory);
    if (m_ring_recorder) m_ring_recorder->recordServerTick(bytes, messages, m_memory);
    if (m_live_recorder) m_live_recorder->recordServerTick(bytes, messages, m_memory);
    countTick();
    drainRecorders();
}

void RecordingSession::setServerViewer(std::optional<std::uint64_t> agent_id) {
    m_memory.setViewer(agent_id);
}

void RecordingSession::clientTick() {
    if (m_file) m_file->recorder.beginClientTick();
    if (m_ring_recorder) m_ring_recorder->beginClientTick();
    if (m_live_recorder) m_live_recorder->beginClientTick();
    countTick();
    drainRecorders();
}

void RecordingSession::clientWorld(WorldState const& world, WorldPresentation const& presentation) {
    if (m_live_recorder) m_live_sightings.observe(world);
    TickBytes bytes(world, presentation);
    if (m_file) m_file->recorder.recordPresentedWorld(bytes, m_memory);
    if (m_ring_recorder) m_ring_recorder->recordPresentedWorld(bytes, m_memory);
    if (m_live_recorder) m_live_recorder->recordPresentedWorld(bytes, m_memory);
    drainRecorders();
}

void RecordingSession::clientMessage(std::vector<std::byte> const& datagram) {
    m_memory.observeMessage(datagram);
    if (m_file) m_file->recorder.recordReceivedMessage(datagram);
    if (m_ring_recorder) m_ring_recorder->recordReceivedMessage(datagram);
    if (m_live_recorder) m_live_recorder->recordReceivedMessage(datagram);
    drainRecorders();
}

void RecordingSession::clientViewer(std::uint64_t agent_id) {
    m_memory.setViewer(agent_id);
    if (m_file) m_file->recorder.recordViewer(agent_id);
    if (m_ring_recorder) m_ring_recorder->recordViewer(agent_id);
    if (m_live_recorder) m_live_recorder->recordViewer(agent_id);
    drainRecorders();
}

void RecordingSession::clearClientViewer() {
    m_memory.setViewer(std::nullopt);
    if (m_file) m_file->recorder.forceWorldKey();
    if (m_ring_recorder) m_ring_recorder->forceWorldKey();
    if (m_live_recorder) m_live_recorder->forceWorldKey();
}

void RecordingSession::clientOwnActions(std::span<AgentAction const> actions) {
    if (m_file) m_file->recorder.recordOwnActions(actions);
    if (m_ring_recorder) m_ring_recorder->recordOwnActions(actions);
    if (m_live_recorder) m_live_recorder->recordOwnActions(actions);
    drainRecorders();
}

Status RecordingSession::status() const {
    Status status;
    if (m_file) status.recording = m_file->fidelity;
    status.session = m_session_id;
    status.saves = m_saves;
    status.last_saved = m_last_saved;
    return status;
}

ReplayReader const* RecordingSession::liveReader() const {
    return m_live_reader ? &*m_live_reader : nullptr;
}

ReplayReader* RecordingSession::liveReader() { return m_live_reader ? &*m_live_reader : nullptr; }

NanosecondI64 RecordingSession::liveHead() const {
    return m_live_recorder ? m_live_recorder->now() : NanosecondI64{};
}

void RecordingSession::clearLive() {
    if (!m_settings.live_buffer) return;
    m_live_recorder = freshRecorder(Fidelity::k_low);
    m_live_pending.clear();
    m_live_reader.reset();
    m_live_sightings.clear();
    ++m_live_clears;
}

RoundSightings const& RecordingSession::liveSightings() const { return m_live_sightings; }

std::uint64_t RecordingSession::liveClears() const { return m_live_clears; }

}  // namespace unbound::replay
