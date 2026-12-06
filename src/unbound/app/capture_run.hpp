/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/app/capture_audio.hpp"
#include "src/unbound/app/replay_capture.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/render/screenshot.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/time_remap.hpp"
#include "src/unbound/session/replay_capture_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"

namespace unbound::app {

/// \brief Leading frames a capture renders but does not write, so every HUD window ImGui hides on
///   its first frame is on frame 0.
inline constexpr int k_capture_warmup_frames = 2;

/// \brief What the frame loop uses for one capture frame.
struct CaptureFrame {
    std::int64_t index = 0;         ///< the frame number f
    std::int64_t now_ns = 0;        ///< for FrameInputs::now_ns: captureVideoNs(f, fps)
    std::int64_t epoch_now_ns = 0;  ///< for FrameInputs::epoch_now_ns: base + now_ns
    double sub_tick = 0.0;          ///< for FrameInputs::sub_tick_override: showAt's fraction
    bool warmup = false;  ///< one of the k_capture_warmup_frames leading frames: not written
};

/// \brief One offline capture: frame f's views published at its recording time, its screenshot
///   written as captureFramePath(dir, f), its audio mixed, and audio.wav written after the last
///   frame.
/// \detail Uses a TimeRemap(speed_keys, options.from_ns, options.speed_percent), a
///   ReplayCaptureFeed (that remap, k_capture_epoch_base_ns) and a CaptureAudio
///   (k_capture_sample_rate, samples, volumes, master_gain). Not thread-safe; starts no thread;
///   reads no clock. "base" below is k_capture_epoch_base_ns.
class CaptureRun {
   public:
    /// \brief A capture that has begun no frame yet, its recording times following `speed_keys`
    ///   from options.from_ns with options.speed_percent before the first key (so the capture
    ///   speed is the speed before the first key).
    /// \pre reader.hasWorld(); options came from parseCaptureOptions(args, reader.start(),
    ///   reader.end()); the directory options.dir exists (the caller creates it); speed_keys
    ///   satisfy replay::TimeRemap's constructor precondition (as parseCameraTrack's do).
    CaptureRun(CaptureOptions options, replay::ReplayReader reader, std::string file_name,
               VoiceSampleBank const& samples, SoundKindVolumes volumes, float master_gain,
               std::vector<replay::SpeedKey> speed_keys = {});

    /// \brief The recording time frame `frame` shows:
    ///   TimeRemap(speed_keys, options.from_ns, options.speed_percent)
    ///   .recordingNsAt(captureVideoNs(frame, options.fps)); equal to
    ///   captureRecordingNs(options, frame) without speed keys.
    /// \pre frame >= 0.
    [[nodiscard]] std::int64_t recordingNs(std::int64_t frame) const;

    /// \brief The number of frames f >= 0 with recordingNs(f) <= options.to_ns (at least 1);
    ///   captureFrameCount(options) without speed keys.
    [[nodiscard]] std::int64_t frameCount() const;

    /// \brief Whether the capture is over: every frame and audio.wav written, or a write failed.
    [[nodiscard]] bool done() const;

    /// \brief The first k_capture_warmup_frames calls are warm-ups: each runs
    ///   feed.showAt(recordingNs(0), views, sounds, scenes), renders no audio and returns
    ///   {0, captureVideoNs(0, fps), base + that, showAt's fraction, warmup = true}. Later calls
    ///   start frame f (the number of non-warm-up endFrame calls so far): feed.showAt(
    ///   recordingNs(f), views, sounds, scenes); then, for f > 0, audio.render(
    ///   sounds, listener, scenes->read(), base + captureVideoNs(f - 1, fps),
    ///   captureSampleIndex(f, fps) - captureSampleIndex(f - 1, fps)).
    /// \return {f, captureVideoNs(f, fps), base + that, showAt's fraction, warmup = false}.
    /// \pre !done(); no beginFrame is open (each is followed by one endFrame).
    CaptureFrame beginFrame(SnapshotBuffer<SessionView>* views, SoundQueue* sounds,
                            SoundSceneQueue* scenes, ListenerPose const& listener);

    /// \brief Ends the open frame f: writes `shot` with saveScreenshotTo to
    ///   captureFramePath(dir, f). After the last frame (f + 1 == frameCount()) it then publishes
    ///   up to recordingNs(f + 1), renders the audio of
    ///   [captureVideoNs(f), captureVideoNs(f + 1)) as beginFrame does, and writes
    ///   <dir>/audio.wav with writeWavFile at k_capture_sample_rate, so audio.wav holds exactly
    ///   captureSampleIndex(frameCount(), fps) stereo frames.
    /// \detail Returns false and sets error() (done() becomes true, nothing more is written) when
    ///   `shot` is null: "capture: frame <f> has no screenshot"; when its size differs from the
    ///   options: "capture: frame <f> is <w>x<h>, not <W>x<H>"; when a file cannot be written:
    ///   "capture: cannot write <path>". True otherwise; done() becomes true after the last
    ///   frame's audio.wav is written. For a warm-up frame it writes nothing, renders no audio,
    ///   reads nothing from `shot` and returns true; done() stays false.
    /// \pre a beginFrame is open.
    bool endFrame(ScreenshotPixels const* shot, SnapshotBuffer<SessionView>* views,
                  SoundQueue* sounds, SoundSceneQueue* scenes, ListenerPose const& listener);

    /// \brief The failure endFrame reported; empty while none happened.
    [[nodiscard]] std::string const& error() const;

    /// \brief "capture: <N> frames at <fps> fps (<ms> ms of video) and audio.wav in <dir>", with
    ///   ms = captureVideoNs(N, fps) / 1'000'000.
    [[nodiscard]] std::string summary() const;

   private:
    /// \brief Renders frame `frame`'s audio, [captureVideoNs(frame), captureVideoNs(frame + 1)).
    void renderFrameAudio(std::int64_t frame, SoundQueue* sounds, SoundSceneQueue* scenes,
                          ListenerPose const& listener);
    /// \brief Records `message` as the error and ends the capture; returns false.
    bool fail(std::string message);

    CaptureOptions m_options;
    replay::TimeRemap m_remap;
    ReplayCaptureFeed m_feed;
    CaptureAudio m_audio;
    std::int64_t m_frame_count;
    std::int64_t m_frame = 0;
    int m_warmups_begun = 0;
    bool m_in_warmup = false;
    bool m_done = false;
    std::string m_error;
};

}  // namespace unbound::app
