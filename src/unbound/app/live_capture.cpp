/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/live_capture.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>

#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#endif

#include "src/unbound/app/capture_audio.hpp"
#include "src/unbound/audio/sound_player.hpp"

namespace unbound::app {

namespace {

constexpr std::int64_t k_ns_per_second = 1'000'000'000;
constexpr std::int64_t k_ns_per_ms = 1'000'000;

/// \brief floor(numerator / denominator) for a positive denominator.
std::int64_t floorDiv(std::int64_t numerator, std::int64_t denominator) {
    std::int64_t const quotient = numerator / denominator;
    return (numerator % denominator != 0 && numerator < 0) ? quotient - 1 : quotient;
}

/// \brief `text` as a JSON string literal (liveCaptureJson's escaping).
std::string jsonString(std::string const& text) {
    std::string out = "\"";
    for (char const c : text) {
        auto const byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (byte < 0x20) {
            char escaped[8];
            std::snprintf(escaped, sizeof(escaped), "\\u%04x", static_cast<unsigned>(byte));
            out += escaped;
        } else {
            out += c;
        }
    }
    out += '"';
    return out;
}

/// \brief Runs `args` (program first, found on PATH) with inherited stdio and waits; true when
///   it exited 0, else false with `*reason` set.
bool runProcess(std::vector<std::string> const& args, std::string* reason) {
    std::vector<char const*> argv;
    argv.reserve(args.size() + 1);
    for (std::string const& arg : args) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    SDL_Process* const process = SDL_CreateProcess(argv.data(), false);
    if (process == nullptr) {
        *reason = "cannot start " + args.front() + ": " + SDL_GetError();
        return false;
    }
    int exit_code = -1;
    SDL_WaitProcess(process, true, &exit_code);
    SDL_DestroyProcess(process);
    if (exit_code != 0) {
        *reason = args.front() + " exited with " + std::to_string(exit_code);
        return false;
    }
    return true;
}

}  // namespace

std::optional<std::string> liveCaptureDirError(std::string const& dir) {
    std::error_code error;
    std::filesystem::file_status const status = std::filesystem::status(dir, error);
    if (status.type() == std::filesystem::file_type::not_found) return std::nullopt;
    if (error) return "--ui-capture: cannot inspect '" + dir + "': " + error.message();
    if (std::filesystem::is_directory(status)) {
        bool const empty = std::filesystem::is_empty(dir, error);
        if (error) return "--ui-capture: cannot inspect '" + dir + "': " + error.message();
        if (empty) return std::nullopt;
    }
    return "--ui-capture: '" + dir + "' is not an empty directory";
}

std::int64_t liveCaptureSlot(std::int64_t stamp_ns, std::int64_t t0_ns) {
    std::int64_t const period_ns = k_ns_per_second / k_live_capture_fps;
    return (stamp_ns - t0_ns + (period_ns / 2)) / period_ns;
}

std::int64_t LiveCapturePacer::arrive(std::int64_t slot) {
    std::int64_t writes = 0;
    if (m_pending_slot.has_value()) {
        writes = slot - *m_pending_slot;
        m_written += writes;
        m_repeated += std::max<std::int64_t>(writes - 1, 0);
    }
    m_pending_slot = slot;
    return writes;
}

std::int64_t LiveCapturePacer::finish() {
    if (!m_pending_slot.has_value()) return 0;
    m_pending_slot.reset();
    ++m_written;
    return 1;
}

std::int64_t LiveCapturePacer::written() const { return m_written; }

std::int64_t LiveCapturePacer::repeated() const { return m_repeated; }

std::vector<float> alignLiveCaptureAudio(std::span<SoundTapChunk const> chunks, std::int64_t t0_ns,
                                         std::int64_t video_frames) {
    std::int64_t const stereo_frames = video_frames * k_sound_sample_rate / k_live_capture_fps;
    std::vector<float> out(static_cast<std::size_t>(stereo_frames) * 2, 0.0F);
    if (chunks.empty()) return out;
    std::int64_t target = 0;
    bool first = true;
    for (SoundTapChunk const& chunk : chunks) {
        auto const offset_ns = static_cast<double>(chunk.render_ns - t0_ns);
        std::int64_t const stamp = std::llround(offset_ns * k_sound_sample_rate / k_ns_per_second);
        if (first || stamp > target + k_live_capture_audio_resync_frames) target = stamp;
        first = false;
        for (std::size_t i = 0; i + 1 < chunk.samples.size(); i += 2) {
            if (target >= stereo_frames) return out;
            if (target >= 0) {
                out[static_cast<std::size_t>(target) * 2] = chunk.samples[i];
                out[(static_cast<std::size_t>(target) * 2) + 1] = chunk.samples[i + 1];
            }
            ++target;
        }
    }
    return out;
}

std::vector<std::string> liveCaptureVideoArgs(std::string const& dir, int width, int height,
                                              bool bgra) {
    return {"ffmpeg",
            "-hide_banner",
            "-loglevel",
            "error",
            "-y",
            "-f",
            "rawvideo",
            "-pix_fmt",
            bgra ? "bgra" : "rgba",
            "-video_size",
            std::to_string(width) + "x" + std::to_string(height),
            "-framerate",
            std::to_string(k_live_capture_fps),
            "-i",
            "-",
            "-c:v",
            "libx264",
            "-preset",
            "ultrafast",
            "-crf",
            "12",
            "-pix_fmt",
            "yuv420p",
            dir + "/video.mkv"};
}

std::vector<std::string> liveCaptureMuxArgs(std::string const& dir) {
    return {"ffmpeg",
            "-hide_banner",
            "-loglevel",
            "error",
            "-y",
            "-i",
            dir + "/video.mkv",
            "-i",
            dir + "/audio.wav",
            "-map",
            "0:v",
            "-map",
            "1:a",
            "-c:v",
            "copy",
            "-c:a",
            "aac",
            "-b:a",
            "192k",
            dir + "/capture.mp4"};
}

std::string liveCaptureJson(LiveCaptureSummary const& summary) {
    std::int64_t const video_ms = summary.frames * 1000 / k_live_capture_fps;
    std::int64_t const start_offset_ms =
        floorDiv(summary.script_start_epoch_ns - summary.t0_ns, k_ns_per_ms);
    std::string out = "{\"fps\": " + std::to_string(k_live_capture_fps);
    out += ", \"width\": " + std::to_string(summary.width);
    out += ", \"height\": " + std::to_string(summary.height);
    out += ", \"frames\": " + std::to_string(summary.frames);
    out += ", \"repeated\": " + std::to_string(summary.repeated);
    out += ", \"dropped\": " + std::to_string(summary.dropped);
    out += ", \"unread\": " + std::to_string(summary.unread);
    out += ", \"video_ms\": " + std::to_string(video_ms);
    out += std::string(", \"audio\": ") + (summary.audio ? "true" : "false");
    out += ", \"marks\": [";
    for (std::size_t i = 0; i < summary.marks.size(); ++i) {
        LiveCaptureMark const& mark = summary.marks[i];
        if (i > 0) out += ", ";
        out += "{\"text\": " + jsonString(mark.text);
        out += ", \"script_ms\": " + std::to_string(mark.script_ms);
        out += ", \"video_ms\": " + std::to_string(mark.script_ms + start_offset_ms) + "}";
    }
    out += "]}\n";
    return out;
}

LiveCapture::LiveCapture(std::string dir) : m_dir(std::move(dir)) {
    std::printf("[ui-capture] start %s\n", m_dir.c_str());
    std::error_code error;
    std::filesystem::create_directories(m_dir, error);
    if (error) fail("cannot create '" + m_dir + "': " + error.message());
    m_writer = std::thread([this] { writerLoop(); });
}

LiveCapture::~LiveCapture() {
    stopWriter();
    if (m_process != nullptr) static_cast<void>(stopEncoder());
}

void LiveCapture::addFrames(std::vector<CaptureFramePtr> frames, std::vector<std::int64_t> stamps) {
    {
        std::scoped_lock const lock(m_mutex);
        if (m_failed) return;
        for (std::size_t i = 0; i < frames.size(); ++i) {
            if (m_queue.size() >= k_live_capture_queue_frames) {
                ++m_dropped;
                continue;
            }
            m_queue.push_back(Queued{std::move(frames[i]), stamps[i]});
        }
    }
    m_wake.notify_one();
}

void LiveCapture::addMark(LiveCaptureMark mark) {
    std::scoped_lock const lock(m_mutex);
    m_marks.push_back(std::move(mark));
}

bool LiveCapture::finish(std::int64_t unread_frames, std::vector<SoundTapChunk> audio,
                         std::int64_t script_start_epoch_ns) {
    stopWriter();
    bool failed = false;
    {
        std::scoped_lock const lock(m_mutex);
        failed = m_failed;
    }
    if (!failed && m_pending != nullptr) {
        if (!writePending(m_pacer.finish())) failed = true;
    }
    if (m_process != nullptr && !stopEncoder() && !failed) {
        fail("the video encoder failed");
        failed = true;
    }
    if (failed) return false;
    if (!m_t0_ns.has_value()) {
        fail("no frame was captured");
        return false;
    }
    std::int64_t const frames = m_pacer.written();
    std::vector<float> const samples = alignLiveCaptureAudio(audio, *m_t0_ns, frames);
    if (!writeWavFile(m_dir + "/audio.wav", samples, k_sound_sample_rate)) {
        fail("cannot write " + m_dir + "/audio.wav");
        return false;
    }
    std::string reason;
    if (!runProcess(liveCaptureMuxArgs(m_dir), &reason)) {
        fail("mux: " + reason);
        return false;
    }
    LiveCaptureSummary summary;
    summary.width = m_width;
    summary.height = m_height;
    summary.frames = frames;
    summary.repeated = m_pacer.repeated();
    summary.unread = unread_frames;
    summary.audio = !audio.empty();
    summary.script_start_epoch_ns = script_start_epoch_ns;
    summary.t0_ns = *m_t0_ns;
    {
        std::scoped_lock const lock(m_mutex);
        summary.dropped = m_dropped;
        summary.marks = m_marks;
    }
    std::ofstream json(m_dir + "/capture.json", std::ios::binary | std::ios::trunc);
    json << liveCaptureJson(summary);
    json.close();
    if (!json) {
        fail("cannot write " + m_dir + "/capture.json");
        return false;
    }
    std::printf(
        "[ui-capture] %lld frames (%lld repeated, %lld dropped, %lld unread), %lld ms, "
        "audio %s: %s/capture.mp4\n",
        static_cast<long long>(summary.frames), static_cast<long long>(summary.repeated),
        static_cast<long long>(summary.dropped), static_cast<long long>(summary.unread),
        static_cast<long long>(summary.frames * 1000 / k_live_capture_fps),
        summary.audio ? "yes" : "no", m_dir.c_str());
    return true;
}

void LiveCapture::writerLoop() {
    while (true) {
        Queued queued;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [this] { return m_stopping || !m_queue.empty(); });
            if (m_queue.empty()) return;
            queued = std::move(m_queue.front());
            m_queue.pop_front();
            if (m_failed) continue;
        }
        writeFrame(std::move(queued));
    }
}

void LiveCapture::writeFrame(Queued queued) {
    CaptureFrame const& frame = *queued.frame;
    if (!m_t0_ns.has_value()) {
        m_t0_ns = queued.stamp_ns;
        m_width = frame.width;
        m_height = frame.height;
        m_bgra = frame.bgra;
        if (!startEncoder(frame)) return;
    } else if (frame.width != m_width || frame.height != m_height || frame.bgra != m_bgra) {
        std::scoped_lock const lock(m_mutex);
        ++m_dropped;
        return;
    }
    std::int64_t const writes = m_pacer.arrive(liveCaptureSlot(queued.stamp_ns, *m_t0_ns));
    if (!writePending(writes)) return;
    m_pending = std::move(queued.frame);
}

namespace {

/// \brief The pipe size asked for the encoder's stdin: one 1536x1080 BGRA frame and then some.
constexpr int k_encoder_pipe_bytes = 8 * 1024 * 1024;

/// \brief The file descriptor behind `input`, or -1 when SDL exposes none.
int encoderInputFd(SDL_IOStream* input) {
    return static_cast<int>(SDL_GetNumberProperty(SDL_GetIOProperties(input),
                                                  SDL_PROP_IOSTREAM_FILE_DESCRIPTOR_NUMBER, -1));
}

/// \brief Waits until the encoder's stdin `input` can take more bytes: up to 100 ms for the
///   pipe to become writable where its descriptor is known (POSIX), else 1 ms.
void waitForEncoderInput(SDL_IOStream* input) {
#ifndef _WIN32
    int const fd = encoderInputFd(input);
    if (fd >= 0) {
        pollfd ready{fd, POLLOUT, 0};
        poll(&ready, 1, 100);
        return;
    }
#endif
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

/// \brief Asks for a pipe of min(k_encoder_pipe_bytes, /proc/sys/fs/pipe-max-size) behind
///   `input` (Linux); keeps the default size when that file cannot be read, the descriptor is
///   unknown, the call fails or the platform has no such call.
void enlargeEncoderPipe([[maybe_unused]] SDL_IOStream* input) {
#ifdef F_SETPIPE_SZ
    int const fd = encoderInputFd(input);
    if (fd < 0) return;
    std::ifstream max_file("/proc/sys/fs/pipe-max-size");
    long max_bytes = 0;
    if (!(max_file >> max_bytes) || max_bytes <= 0) return;
    fcntl(fd, F_SETPIPE_SZ, static_cast<int>(std::min<long>(k_encoder_pipe_bytes, max_bytes)));
#endif
}

}  // namespace

bool LiveCapture::writePending(std::int64_t count) {
    if (count == 0 || m_pending == nullptr) return true;
    SDL_IOStream* const input = SDL_GetProcessInput(m_process);
    if (input == nullptr) {
        fail(std::string("no encoder input: ") + SDL_GetError());
        return false;
    }
    std::uint8_t const* const bytes = m_pending->data.data();
    std::size_t const size = m_pending->data.size();
    for (std::int64_t copy = 0; copy < count; ++copy) {
        std::size_t offset = 0;
        while (offset < size) {
            offset += SDL_WriteIO(input, bytes + offset, size - offset);
            if (offset >= size) break;
            if (SDL_GetIOStatus(input) != SDL_IO_STATUS_NOT_READY) {
                fail(std::string("write to the encoder failed: ") + SDL_GetError());
                return false;
            }
            int exit_code = 0;
            if (SDL_WaitProcess(m_process, false, &exit_code)) {
                fail("the encoder exited with " + std::to_string(exit_code));
                return false;
            }
            waitForEncoderInput(input);
        }
    }
    return true;
}

bool LiveCapture::startEncoder(CaptureFrame const& frame) {
    std::vector<std::string> const args =
        liveCaptureVideoArgs(m_dir, frame.width, frame.height, frame.bgra);
    std::vector<char const*> argv;
    argv.reserve(args.size() + 1);
    for (std::string const& arg : args) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    SDL_PropertiesID const props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER,
                           static_cast<void*>(argv.data()));
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
    m_process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (m_process == nullptr) {
        fail(std::string("cannot start ffmpeg: ") + SDL_GetError());
        return false;
    }
    SDL_IOStream* const input = SDL_GetProcessInput(m_process);
    if (input != nullptr) enlargeEncoderPipe(input);
    return true;
}

bool LiveCapture::stopEncoder() {
    SDL_IOStream* const input = SDL_GetProcessInput(m_process);
    if (input != nullptr) SDL_CloseIO(input);
    int exit_code = -1;
    SDL_WaitProcess(m_process, true, &exit_code);
    SDL_DestroyProcess(m_process);
    m_process = nullptr;
    return exit_code == 0;
}

void LiveCapture::fail(std::string const& reason) {
    std::scoped_lock const lock(m_mutex);
    if (m_failed) return;
    m_failed = true;
    std::printf("[ui-capture] failed: %s\n", reason.c_str());
}

void LiveCapture::stopWriter() {
    {
        std::scoped_lock const lock(m_mutex);
        m_stopping = true;
    }
    m_wake.notify_one();
    if (m_writer.joinable()) m_writer.join();
}

}  // namespace unbound::app
