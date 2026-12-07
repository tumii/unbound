/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/capture_run.hpp"

#include <utility>

#include "src/unbound/app/screenshot_writer.hpp"

namespace unbound::app {

namespace {

constexpr std::int64_t k_ns_per_s = 1'000'000'000;

}  // namespace

CaptureRun::CaptureRun(CaptureOptions options, replay::ReplayReader reader, std::string file_name,
                       VoiceSampleBank const& samples, SoundKindVolumes volumes, float master_gain,
                       std::vector<replay::SpeedKey> speed_keys)
    : m_options(std::move(options)),
      m_remap(std::move(speed_keys), m_options.from_ns, m_options.speed_percent),
      m_feed(std::move(reader), std::move(file_name), m_remap, k_capture_epoch_base_ns),
      m_audio(k_capture_sample_rate, samples, volumes, master_gain),
      m_frame_count(0) {
    std::int64_t last = m_remap.videoNsAt(m_options.to_ns) * m_options.fps / k_ns_per_s;
    while (last > 0 && recordingNs(last) > m_options.to_ns) --last;
    while (recordingNs(last + 1) <= m_options.to_ns) ++last;
    m_frame_count = last + 1;
}

std::int64_t CaptureRun::recordingNs(std::int64_t frame) const {
    return m_remap.recordingNsAt(captureVideoNs(frame, m_options.fps));
}

std::int64_t CaptureRun::frameCount() const { return m_frame_count; }

bool CaptureRun::done() const { return m_done; }

void CaptureRun::renderFrameAudio(std::int64_t frame, SoundQueue* sounds, SoundSceneQueue* scenes,
                                  ListenerPose const& listener) {
    int const fps = m_options.fps;
    auto const samples =
        static_cast<int>(captureSampleIndex(frame + 1, fps) - captureSampleIndex(frame, fps));
    m_audio.render(sounds, listener, scenes->read(),
                   k_capture_epoch_base_ns + captureVideoNs(frame, fps), samples);
}

// ISSUE 26-12-07-18 a slowed capture hands out a pose clock that is not monotone
CaptureFrame CaptureRun::beginFrame(SnapshotBuffer<SessionView>* views, SoundQueue* sounds,
                                    SoundSceneQueue* scenes, ListenerPose const& listener) {
    if (m_warmups_begun < k_capture_warmup_frames) {
        ++m_warmups_begun;
        m_in_warmup = true;
        double const warmup_sub_tick = m_feed.showAt(recordingNs(0), views, sounds, scenes);
        std::int64_t const warmup_now_ns = captureVideoNs(0, m_options.fps);
        return {0, warmup_now_ns, k_capture_epoch_base_ns + warmup_now_ns, warmup_sub_tick, true};
    }
    double const sub_tick = m_feed.showAt(recordingNs(m_frame), views, sounds, scenes);
    if (m_frame > 0) renderFrameAudio(m_frame - 1, sounds, scenes, listener);
    std::int64_t const now_ns = captureVideoNs(m_frame, m_options.fps);
    return {m_frame, now_ns, k_capture_epoch_base_ns + now_ns, sub_tick, false};
}

bool CaptureRun::fail(std::string message) {
    m_error = std::move(message);
    m_done = true;
    return false;
}

bool CaptureRun::endFrame(ScreenshotPixels const* shot, SnapshotBuffer<SessionView>* views,
                          SoundQueue* sounds, SoundSceneQueue* scenes,
                          ListenerPose const& listener) {
    if (m_in_warmup) {
        m_in_warmup = false;
        return true;
    }
    std::int64_t const frame = m_frame;
    std::string const index = std::to_string(frame);
    if (shot == nullptr) return fail("capture: frame " + index + " has no screenshot");
    if (shot->width != m_options.width || shot->height != m_options.height) {
        return fail("capture: frame " + index + " is " + std::to_string(shot->width) + "x" +
                    std::to_string(shot->height) + ", not " + std::to_string(m_options.width) +
                    "x" + std::to_string(m_options.height));
    }
    std::string const path = captureFramePath(m_options.dir, frame);
    if (!saveScreenshotTo(*shot, path)) return fail("capture: cannot write " + path);
    ++m_frame;
    if (m_frame < m_frame_count) return true;
    static_cast<void>(m_feed.showAt(recordingNs(m_frame), views, sounds, scenes));
    renderFrameAudio(frame, sounds, scenes, listener);
    std::string const wav = m_options.dir + "/audio.wav";
    if (!writeWavFile(wav, m_audio.interleaved(), k_capture_sample_rate)) {
        return fail("capture: cannot write " + wav);
    }
    m_done = true;
    return true;
}

std::string const& CaptureRun::error() const { return m_error; }

std::string CaptureRun::summary() const {
    return "capture: " + std::to_string(m_frame_count) + " frames at " +
           std::to_string(m_options.fps) + " fps (" +
           std::to_string(captureVideoNs(m_frame_count, m_options.fps) / 1'000'000) +
           " ms of video) and audio.wav in " + m_options.dir;
}

}  // namespace unbound::app
