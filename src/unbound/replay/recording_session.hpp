#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/replay/recorder.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/ring.hpp"
#include "src/unbound/replay/stream_memory.hpp"

namespace unbound::replay {

/// \brief Flush the open file at least this often, in recording ticks.
inline constexpr std::int64_t k_flush_period_ticks = 100;

/// \brief How a RecordingSession records.
struct Settings {
    Fidelity fidelity = Fidelity::k_low;  ///< used by start() without an explicit fidelity
    bool record_on_start = false;         ///< auto-record: the first beginMap opens a file
    bool ring = false;                    ///< keep a k_high Ring of k_ring_span_ticks
    std::filesystem::path directory;      ///< created on the first file open
};

/// \brief What the render thread shows: the fidelity being recorded (none when idle), a counter
///   that rises by one on every saved file (stop or ring save), and that file's name.
struct Status {
    std::optional<Fidelity> recording;
    std::uint32_t saves = 0;
    std::string last_saved;
};

/// \brief `<YYYYMMDD-HHMMSS>-<stem>-<role>-<fidelity>[-ring].ubreplay`, the time being
///   `header.started_unix_s` in UTC (proleptic Gregorian, so 0 is `19700101-000000`); every stem
///   byte outside [A-Za-z0-9_-] becomes '_', and an empty stem becomes "map". `-ring` exactly when
///   `ring_save`. Role and fidelity are roleName and fidelityName.
[[nodiscard]] std::string replayFileName(Header const& header, bool ring_save);

/// \brief One session thread's recording: a StreamMemory fed for the whole session, an optional
///   file recording and an optional ring, both fed from the same calls.
/// \detail "Wanted" starts as `settings.record_on_start`; start() sets it (with the fidelity it
///   used) and stop() clears it. A file is open exactly while wanted and a map has begun ("the
///   session is recording"). Each feed call updates the memory first, then forwards to the file
///   Recorder (if open) and the ring Recorder (if `settings.ring`, always k_high), appends the
///   ring recorder's records to the ring and the file recorder's records to the file, and flushes
///   the file once k_flush_period_ticks tick calls (`serverTick` / `clientTick`) have passed since
///   the file was opened or last flushed. Every opened file gets a fresh Recorder (time 0) and a
///   header with this role, the file's fidelity, the current map stem and the `now_unix_s` of the
///   call that opened it; in the client role that Recorder has already begun its first tick
///   (Recorder::beginClientTick), so feed calls later in the same loop iteration are valid, and
///   the ring Recorder likewise begins its first tick when it is created or cleared. The ring
///   Recorder is created with the session and replaced by a fresh one whenever the ring is
///   cleared. A name that already exists in `directory` gets "-2", "-3", ... before
///   ".ubreplay". Written files are left in `directory`; nothing is ever deleted.
class RecordingSession {
   public:
    /// \brief A session for `role` with no map begun, no file open, "wanted" =
    ///   `settings.record_on_start`, an empty ring when `settings.ring`, and no viewer. Touches no
    ///   file (the directory is created on the first file open).
    RecordingSession(Role role, Settings settings);
    /// \brief Closes the open file (whatever was written so far stays on disk; not a save).
    ~RecordingSession() = default;
    RecordingSession(RecordingSession const&) = delete;
    RecordingSession& operator=(RecordingSession const&) = delete;

    /// \brief The first call begins the session's first map (opening a file when wanted). A later
    ///   call with a different stem closes the open file (not counted as a save), clears the ring
    ///   and, when wanted, opens a new file with the new stem; the same stem again changes
    ///   nothing.
    /// \throws std::runtime_error when a file it opens cannot be created; wanted is then false.
    void beginMap(std::string const& map_stem, std::int64_t now_unix_s);

    /// \brief Starts recording at `fidelity` (settings.fidelity when unset) and returns the new
    ///   file's name; while already recording, returns the open file's name and changes nothing.
    /// \pre beginMap was called.
    /// \throws std::runtime_error when the directory or file cannot be created; wanted stays false.
    std::string start(std::optional<Fidelity> fidelity, std::int64_t now_unix_s);

    /// \brief Clears wanted; closes the open file and returns its name (Status::saves rises,
    ///   last_saved is it); nullopt when not recording.
    std::optional<std::string> stop();

    /// \brief Writes the ring's records under a k_high header with this role, the current map stem
    ///   and `now_unix_s`, named with `-ring`, and returns the name (Status::saves rises,
    ///   last_saved is it). The ring keeps its records.
    /// \throws std::runtime_error when `settings.ring` is false ("replay ring is off"), when the
    ///   ring holds no world key yet ("replay ring is empty"), or on an I/O failure.
    std::string saveRing(std::int64_t now_unix_s);

    /// \brief Server role: the memory observes every datagram of `messages`, then
    ///   Recorder::recordServerTick on each recorder.
    void serverTick(WorldState const& world, WorldInput const* applied_input,
                    std::span<std::vector<std::byte> const> messages);
    /// \brief Server role: the viewer written after each world key (the listen host's ego);
    ///   nullopt clears it.
    void setServerViewer(std::optional<std::uint64_t> agent_id);
    /// \brief Client role: Recorder::beginClientTick on each recorder.
    void clientTick();
    /// \brief Client role: Recorder::recordPresentedWorld on each recorder.
    void clientWorld(WorldState const& world);
    /// \brief Client role: the memory observes it, then Recorder::recordReceivedMessage. Valid
    ///   before any clientTick (a file or ring opened by then has already begun its first tick;
    ///   the records carry recording time 0 until the first clientTick).
    void clientMessage(std::vector<std::byte> const& datagram);
    /// \brief Client role: sets the memory's viewer, then Recorder::recordViewer.
    /// \pre `agent_id != k_unspawned_agent_id` (use clearClientViewer for "no body").
    void clientViewer(std::uint64_t agent_id);
    /// \brief Client role: clears the memory's viewer and writes no record, so the next keyframe
    ///   group carries no k_viewer (free camera from there on; see RecordKind's \detail).
    void clearClientViewer();
    /// \brief Client role: Recorder::recordOwnTick on each recorder.
    void clientOwnTick(std::span<PlayerControls const> controls,
                       std::span<AgentAction const> actions);

    /// \brief The current status (see Status).
    [[nodiscard]] Status status() const;

   private:
    struct OpenFile {
        std::ofstream stream;
        std::string name;
        Fidelity fidelity = Fidelity::k_low;
        Recorder recorder;
        std::int64_t ticks_since_flush = 0;
    };

    /// \brief Opens a new file at `fidelity` for the current map (see the class \detail).
    void openFile(Fidelity fidelity, std::int64_t now_unix_s);
    /// \brief Creates `directory`, picks a free name for `header` and writes the header; the
    ///   stream and the name.
    [[nodiscard]] std::pair<std::ofstream, std::string> createFile(Header const& header,
                                                                   bool ring_save) const;
    /// \brief A fresh ring Recorder (in the client role, one tick begun).
    [[nodiscard]] Recorder freshRingRecorder() const;
    /// \brief Moves both recorders' records to the ring and the file, and flushes when due.
    void drainRecorders();
    /// \brief Counts one tick call towards the file's flush.
    void countTick();

    Role m_role;
    Settings m_settings;
    StreamMemory m_memory;
    bool m_wanted = false;
    Fidelity m_wanted_fidelity = Fidelity::k_low;
    std::optional<std::string> m_map_stem;
    std::optional<OpenFile> m_file;
    std::optional<Recorder> m_ring_recorder;
    Ring m_ring;
    std::uint32_t m_saves = 0;
    std::string m_last_saved;
};

}  // namespace unbound::replay
