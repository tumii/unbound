/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "src/unbound/audio/sound_tap.hpp"
#include "src/unbound/render/capture_frame.hpp"

struct SDL_Process;

namespace unbound::app {

/// \brief The frame rate of a live capture's video.
inline constexpr int k_live_capture_fps = 60;
/// \brief The most frames waiting for the writer; beyond it a new frame is dropped.
inline constexpr std::size_t k_live_capture_queue_frames = 30;

/// \brief Why `dir` cannot take a live capture: "--ui-capture: '<dir>' is not an empty
///   directory" when it exists and is not an empty directory (a plain file counts);
///   "--ui-capture: cannot inspect '<dir>': <message>" when the filesystem cannot tell; nullopt
///   when it does not exist (it is created when the capture starts) or is an empty directory.
[[nodiscard]] std::optional<std::string> liveCaptureDirError(std::string const& dir);

/// \brief The 60 fps slot nearest to a frame stamped `stamp_ns` in a capture whose frame 0 is
///   stamped `t0_ns`: floor((stamp_ns - t0_ns + 8'333'333) / 16'666'666), with the period
///   1'000'000'000 / 60 = 16'666'666 ns (integer division) and half of it 8'333'333 ns. Slot 1
///   starts at t0_ns + 8'333'333 (t0_ns + 8'333'332 is still slot 0). Pure.
/// \detail Rounding to the nearest slot keeps frames stamped one display period apart on
///   distinct slots under timing jitter, where frame 0 lies exactly on a slot boundary.
/// \pre stamp_ns >= t0_ns.
[[nodiscard]] std::int64_t liveCaptureSlot(std::int64_t stamp_ns, std::int64_t t0_ns);

/// \brief The pacing state: feeds frames in tag order, says how often to write which.
/// \detail A pending frame of slot p is replaced by a later frame of the same slot; a frame of
///   slot g > p writes the pending one g - p times (it fills every slot up to g), then becomes
///   pending. At the end the pending frame is written once, so frames written = last slot + 1
///   when the first slot was 0.
class LiveCapturePacer {
   public:
    /// \brief A frame of slot `slot` arrives. Returns how many times the previously pending
    ///   frame is to be written now (0 for the first frame, and when `slot` equals the pending
    ///   slot, which replaces the pending frame), then makes this frame the pending one.
    /// \pre slot >= the previous call's slot.
    [[nodiscard]] std::int64_t arrive(std::int64_t slot);
    /// \brief At the end: 1 when a frame is pending (written once, and no longer pending), else
    ///   0.
    [[nodiscard]] std::int64_t finish();
    /// \brief Frames written so far (the sum of every arrive and finish result).
    [[nodiscard]] std::int64_t written() const;
    /// \brief Of the frames written so far, the writes beyond each frame's first (a pending
    ///   frame written n times adds n - 1).
    [[nodiscard]] std::int64_t repeated() const;

   private:
    std::optional<std::int64_t> m_pending_slot;
    std::int64_t m_written = 0;
    std::int64_t m_repeated = 0;
};

/// \brief A tap chunk whose stamp runs more than this many stereo frames (20 ms at 44 100 Hz)
///   ahead of the audio placed before it starts at its stamp instead.
inline constexpr std::int64_t k_live_capture_audio_resync_frames = 882;

/// \brief The audio of a capture whose frame 0 is stamped `t0_ns`, stereo interleaved, exactly
///   video_frames * k_sound_sample_rate / 60 stereo frames (integer division of the product).
///   Pure.
/// \detail A chunk's stamp position is s = llround((render_ns - t0_ns) * 44100 / 1e9) stereo
///   frames. The first chunk starts at its s. Each later chunk starts where the previous one
///   ended (p), unless its s > p + k_live_capture_audio_resync_frames: then it starts at its s
///   and the frames in between are silent. A stamp at or behind p + the resync frames, earlier
///   than p included, places the chunk at p. Frames before 0 are dropped; the result is cut, or
///   padded with silence, to the length above. No chunks gives silence of that length.
/// \pre every chunk's samples.size() is even; video_frames >= 0; chunks in push order.
[[nodiscard]] std::vector<float> alignLiveCaptureAudio(std::span<SoundTapChunk const> chunks,
                                                       std::int64_t t0_ns,
                                                       std::int64_t video_frames);

/// \brief argv for the video ffmpeg, program first: ffmpeg -hide_banner -loglevel error -y -f
///   rawvideo -pix_fmt <bgra|rgba> -video_size <W>x<H> -framerate 60 -i - -c:v libx264 -preset
///   ultrafast -crf 12 -pix_fmt yuv420p <dir>/video.mkv. Pure.
[[nodiscard]] std::vector<std::string> liveCaptureVideoArgs(std::string const& dir, int width,
                                                            int height, bool bgra);
/// \brief argv for the mux ffmpeg, program first: ffmpeg -hide_banner -loglevel error -y -i
///   <dir>/video.mkv -i <dir>/audio.wav -map 0:v -map 1:a -c:v copy -c:a aac -b:a 192k
///   <dir>/capture.mp4. Pure.
[[nodiscard]] std::vector<std::string> liveCaptureMuxArgs(std::string const& dir);

/// \brief One script mark for capture.json.
struct LiveCaptureMark {
    std::string text;
    std::int64_t script_ms = 0;
};

/// \brief What capture.json reports.
struct LiveCaptureSummary {
    int width = 0;
    int height = 0;
    std::int64_t frames = 0;
    std::int64_t repeated = 0;
    std::int64_t dropped = 0;
    std::int64_t unread = 0;
    bool audio = false;
    std::int64_t script_start_epoch_ns = 0;
    std::int64_t t0_ns = 0;
    std::vector<LiveCaptureMark> marks;
};

/// \brief capture.json's text, one JSON object with the keys in this order: {"fps": 60,
///   "width": W, "height": H, "frames": F, "repeated": R, "dropped": D, "unread": U, "video_ms":
///   V, "audio": true|false, "marks": [{"text": T, "script_ms": S, "video_ms": M}, ...]}. Pure.
/// \detail V = F * 1000 / 60 (integer division); M = S + floor((script_start_epoch_ns - t0_ns)
///   / 1e6). T is a JSON string: '"' and '\\' are backslash-escaped, other bytes below 0x20 are
///   written as \\u00XX, every other byte verbatim. Marks keep their order.
[[nodiscard]] std::string liveCaptureJson(LiveCaptureSummary const& summary);

/// \brief A running live capture: the writer thread, the ffmpeg child, the counts.
/// \detail The writer thread takes queued frames in order. The first frame sets t0 (its stamp),
///   the video size and byte order, and starts the video ffmpeg (liveCaptureVideoArgs, found on
///   PATH) with its stdin as a pipe. On Linux the pipe is resized to min(8 MiB,
///   /proc/sys/fs/pipe-max-size); it keeps its default size when that file is unreadable, SDL
///   exposes no descriptor or the resize fails. A later frame of another size is dropped and
///   counted as dropped. Every other frame goes through a LiveCapturePacer at
///   liveCaptureSlot(stamp, t0), and each write the pacer asks for sends the pending frame's bytes
///   to the pipe, retrying partial writes until every byte is taken; between two partial writes
///   it waits until the pipe is writable again: a POSIX poll on its descriptor of at most 100 ms
///   per wait, or a 1 ms sleep when SDL exposes no descriptor (and on Windows). ffmpeg failing to
///   start, a write error or ffmpeg exiting stops the capture with one "[ui-capture] failed:
///   <reason>" line; later frames are discarded and the game keeps running.
class LiveCapture {
   public:
    /// \brief Creates `dir` (with its parents), logs "[ui-capture] start <dir>" and starts the
    ///   writer thread. When the directory cannot be created the capture is failed from the
    ///   start (logged once), and finish returns false.
    explicit LiveCapture(std::string dir);
    /// \brief Stops the writer thread and ends ffmpeg (closing its input) when finish was not
    ///   called; writes no audio, mux or capture.json.
    ~LiveCapture();
    LiveCapture(LiveCapture const&) = delete;
    LiveCapture& operator=(LiveCapture const&) = delete;
    LiveCapture(LiveCapture&&) = delete;
    LiveCapture& operator=(LiveCapture&&) = delete;

    /// \brief Hands over read-back frames with their stamps (steady-clock epoch ns, stamps[i]
    ///   for frames[i]), in increasing stamp order across calls. Never blocks on the writer:
    ///   a frame arriving while k_live_capture_queue_frames frames wait is dropped and counted
    ///   as dropped (pacing then repeats the previous frame). Frames after a failure are
    ///   discarded uncounted.
    /// \pre frames.size() == stamps.size(); no frame is null; called before finish.
    void addFrames(std::vector<CaptureFramePtr> frames, std::vector<std::int64_t> stamps);
    /// \brief Records a script mark for capture.json, in call order.
    void addMark(LiveCaptureMark mark);
    /// \brief Ends the capture and blocks until done: the writer writes every queued frame and
    ///   the pending one once, closes ffmpeg's stdin and waits for it; then audio.wav
    ///   (alignLiveCaptureAudio over `audio` at the written frame count, k_sound_sample_rate),
    ///   the mux into capture.mp4 (liveCaptureMuxArgs), capture.json (liveCaptureJson with
    ///   `unread_frames`, `script_start_epoch_ns`, audio true when `audio` is non-empty) and
    ///   the log line "[ui-capture] <F> frames (<R> repeated, <D> dropped, <U> unread), <V> ms,
    ///   audio <yes|no>: <dir>/capture.mp4". Returns false, after logging "[ui-capture] failed:
    ///   <reason>", when any step failed or no frame was written; later steps are then skipped.
    /// \pre called at most once.
    bool finish(std::int64_t unread_frames, std::vector<SoundTapChunk> audio,
                std::int64_t script_start_epoch_ns);

   private:
    /// \brief One frame waiting for the writer.
    struct Queued {
        CaptureFramePtr frame;
        std::int64_t stamp_ns = 0;
    };

    /// \brief The writer thread's loop: takes frames until stopped and the queue is empty.
    void writerLoop();
    /// \brief Feeds one frame through the pacer, writing what it asks for (writer thread).
    void writeFrame(Queued queued);
    /// \brief Writes the pending frame `count` times to ffmpeg; false on failure (writer thread).
    bool writePending(std::int64_t count);
    /// \brief Starts the video ffmpeg for `frame`'s size and byte order (writer thread).
    bool startEncoder(CaptureFrame const& frame);
    /// \brief Closes ffmpeg's stdin and waits for it; false unless it exited 0.
    bool stopEncoder();
    /// \brief Marks the capture failed and logs `reason` the first time.
    void fail(std::string const& reason);
    /// \brief Signals the writer to stop and joins it.
    void stopWriter();

    std::string m_dir;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<Queued> m_queue;
    bool m_stopping = false;
    bool m_failed = false;
    std::int64_t m_dropped = 0;
    std::vector<LiveCaptureMark> m_marks;
    std::thread m_writer;

    SDL_Process* m_process = nullptr;
    LiveCapturePacer m_pacer;
    CaptureFramePtr m_pending;
    std::optional<std::int64_t> m_t0_ns;
    int m_width = 0;
    int m_height = 0;
    bool m_bgra = false;
};

}  // namespace unbound::app
