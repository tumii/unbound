/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recorder.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/ring.hpp"
#include "src/unbound/replay/round_sightings.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/replay/status.hpp"
#include "src/unbound/replay/stream_memory.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound::replay {

/// \brief Flush the open file at least this often, in recording ticks.
inline constexpr std::int64_t k_flush_period_ticks = 100;

/// \brief `<YYYYMMDD-HHMMSS>-<stem>-<role>-<fidelity>[-ring]` + k_replay_file_suffix
///   (".replay.ubd"), the time being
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
///   the file was opened or last flushed. With `settings.live_buffer` a third, k_low Recorder
///   (the live recorder) is fed the same calls; its records are appended to
///   an owned ReplayReader (the live reader), which is created the first time the live recorder
///   writes a k_world_key, with every record the live recorder wrote before it; the live reader's
///   header has this role, k_low, the current map stem ("" before any beginMap) and the
///   `now_unix_s` of the beginMap call that began that stem (0 before any). The live buffer has
///   no size limit, is never written to disk, and never changes what the file and the ring get.
///   Every opened file gets a fresh Recorder (time 0) and a header with this role, the file's
///   fidelity, the current map stem and the `now_unix_s` of the call that opened it; in the client
///   role that Recorder has already begun its first tick (Recorder::beginClientTick), so feed calls
///   later in the same loop iteration are valid, and the ring Recorder likewise begins its first
///   tick when it is created or cleared. The ring Recorder is created with the session and replaced
///   by a fresh one whenever the ring is cleared. A name that already exists in `directory` gets
///   "-2", "-3", ... before
///   k_replay_file_suffix. Written files are left in `directory`; nothing is ever deleted.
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
    ///   call with a different stem closes the open file (not counted as a save), clears the ring,
    ///   clears the live buffer (as `clearLive`) and, when wanted, opens a new file with the new
    ///   stem; the same stem again changes nothing.
    /// \throws std::runtime_error when a file it opens cannot be created; wanted is then false.
    void beginMap(std::string const& map_stem, std::int64_t now_unix_s);

    /// \brief Begins `map_stem` anew, the same stem included: a world rebuilt on the same map
    ///   (restart, mode change) is a new map recording.
    /// \detail Before any map has begun it is exactly beginMap. After one, it ends the current map
    ///   as beginMap's change of stem does (the open file is closed, not counted as a save; the
    ///   ring is cleared; the live buffer is cleared as clearLive, so liveReader() is nullptr until
    ///   the next world key), sets the stem and its start stamp (`now_unix_s`, the live reader's
    ///   header), and opens a new file when recording is wanted.
    /// \throws std::runtime_error when the file it opens cannot be created; wanted is then false.
    void restartMap(std::string const& map_stem, std::int64_t now_unix_s);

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

    /// \brief Server role: the memory observes every datagram of `messages`, the live sightings
    ///   observe `world` (see liveSightings), then Recorder::recordServerTick on each recorder
    ///   (with `presentation`, the world's folded presentation; empty by default).
    void serverTick(WorldState const& world, WorldInput const* applied_input,
                    std::span<std::vector<std::byte> const> messages,
                    WorldPresentation const& presentation = {});
    /// \brief Server role: the viewer written after each world key (the listen host's ego);
    ///   nullopt clears it.
    /// \pre a set `agent_id` is not `k_unspawned_agent_id` (nullopt means "no viewer").
    void setServerViewer(std::optional<std::uint64_t> agent_id);
    /// \brief Client role: Recorder::beginClientTick on each recorder.
    void clientTick();
    /// \brief Client role: the live sightings observe `world` (see liveSightings), then
    ///   Recorder::recordPresentedWorld on each recorder (with `presentation`, the presented
    ///   world's folded presentation; empty by default).
    void clientWorld(WorldState const& world, WorldPresentation const& presentation = {});
    /// \brief Client role: the memory observes it, then Recorder::recordReceivedMessage. Valid
    ///   before any clientTick (a file or ring opened by then has already begun its first tick;
    ///   the records carry recording time 0 until the first clientTick).
    void clientMessage(std::vector<std::byte> const& datagram);
    /// \brief Client role: sets the memory's viewer, then Recorder::recordViewer.
    /// \pre `agent_id != k_unspawned_agent_id` (use clearClientViewer for "no body").
    void clientViewer(std::uint64_t agent_id);
    /// \brief Client role: clears the memory's viewer and writes no record itself, but makes each
    ///   recorder's next world record a key (Recorder::forceWorldKey), so the cleared viewer takes
    ///   effect at that keyframe group, which carries no k_viewer (free camera from there on; see
    ///   RecordKind's \detail).
    void clearClientViewer();
    /// \brief Client role: Recorder::recordOwnActions on each recorder.
    void clientOwnActions(std::span<AgentAction const> actions);

    /// \brief The current status (see Status); its `session` is this session's id, fixed at
    ///   construction and distinct from every other RecordingSession's in the process.
    [[nodiscard]] Status status() const;

    /// \brief The live buffer's reader: nullptr when `settings.live_buffer` is off or the live
    ///   recorder has written no k_world_key since the session began or was last cleared;
    ///   otherwise a reader over every record the live recorder wrote since then, readable up to
    ///   the latest world (its `end()` follows the feeds).
    [[nodiscard]] ReplayReader const* liveReader() const;
    /// \brief As the const overload (querying a ReplayReader decodes into its cache).
    [[nodiscard]] ReplayReader* liveReader();
    /// \brief The live recorder's current recording time (`Recorder::now()`): the "now" of the
    ///   live buffer, at or after `liveReader()->end()` (the k_low worlds lag it by up to
    ///   k_low_period_ticks - 1 ticks). 0 when `settings.live_buffer` is off.
    [[nodiscard]] NanosecondI64 liveHead() const;
    /// \brief Empties the live buffer: a fresh live recorder (so the next feed starts a new
    ///   buffer at recording time 0; in the client role it has already begun its first tick, like
    ///   a fresh ring recorder), no live reader and cleared live sightings. Nothing when
    ///   `settings.live_buffer` is off.
    void clearLive();
    /// \brief The live buffer's round sightings: every world fed through `serverTick` or
    ///   `clientWorld` while `settings.live_buffer` is on is observed (RoundSightings::observe)
    ///   before the recorders get it; `clearLive` (and so `beginMap`'s change of stem and
    ///   `restartMap`) clears them. Empty when `settings.live_buffer` is off.
    [[nodiscard]] RoundSightings const& liveSightings() const;
    /// \brief How many times the live buffer was emptied since construction: each clearLive call,
    ///   including the ones beginMap (on a change of stem) and restartMap (after the first map)
    ///   make. Always 0 when `settings.live_buffer` is off.
    [[nodiscard]] std::uint64_t liveClears() const;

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
    /// \brief A fresh Recorder at `fidelity` (in the client role, one tick begun).
    [[nodiscard]] Recorder freshRecorder(Fidelity fidelity) const;
    /// \brief Moves the recorders' records to the ring, the live buffer and the file, and flushes
    ///   when due.
    void drainRecorders();
    /// \brief Moves the live recorder's records into the live reader (creating it at the first
    ///   k_world_key, see the class \detail).
    void drainLive();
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
    std::int64_t m_map_started_unix_s = 0;
    std::optional<Recorder> m_live_recorder;
    std::vector<Record> m_live_pending;
    std::optional<ReplayReader> m_live_reader;
    RoundSightings m_live_sightings;
    std::uint64_t m_live_clears = 0;
    std::uint64_t m_session_id = 0;
    std::uint32_t m_saves = 0;
    std::string m_last_saved;
};

}  // namespace unbound::replay
