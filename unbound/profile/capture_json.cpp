/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/profile/capture_json.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <format>
#include <fstream>
#include <limits>
#include <system_error>

#include "unbound/profile/summary.hpp"

namespace unbound::profile {

namespace {

/// \brief `text` as a quoted JSON string.
std::string jsonString(std::string_view text) { return "\"" + jsonEscaped(text) + "\""; }

/// \brief Microseconds with one decimal.
std::string oneDecimal(double microseconds) { return std::format("{:.1f}", microseconds); }

/// \brief `stats` as {"mean":N1,"p50":N1,"p95":N1,"p99":N1,"max":N1}.
std::string statsJson(DurationStats const& stats) {
    return std::format(R"({{"mean":{},"p50":{},"p95":{},"p99":{},"max":{}}})",
                       oneDecimal(stats.mean_us), oneDecimal(stats.p50_us),
                       oneDecimal(stats.p95_us), oneDecimal(stats.p99_us),
                       oneDecimal(stats.max_us));
}

/// \brief One "X" trace event.
std::string completeEvent(std::string_view name, std::size_t tid, std::int64_t start_ns,
                          std::int64_t duration_ns, std::int64_t t0_ns) {
    return std::format(R"({{"name":{},"ph":"X","pid":1,"tid":{},"ts":{:.3f},"dur":{:.3f}}})",
                       jsonString(name), tid, static_cast<double>(start_ns - t0_ns) / 1000.0,
                       static_cast<double>(duration_ns) / 1000.0);
}

/// \brief Writes `content` to `path`; false (after the stderr line) when that fails.
bool writeFile(std::filesystem::path const& path, std::string const& content) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (file) {
        file.write(content.data(), static_cast<std::streamsize>(content.size()));
        file.close();
    }
    if (!file) {
        std::fprintf(stderr, "profile: cannot write '%s'\n", path.string().c_str());
        return false;
    }
    return true;
}

}  // namespace

std::string jsonEscaped(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (char const character : text) {
        auto const byte = static_cast<unsigned char>(character);
        if (character == '"') {
            result += "\\\"";
        } else if (character == '\\') {
            result += "\\\\";
        } else if (byte < 0x20) {
            result += std::format("\\u{:04x}", static_cast<unsigned>(byte));
        } else {
            result += character;
        }
    }
    return result;
}

std::string summaryJson(std::string_view source, std::span<ThreadCapture const> threads) {
    std::string result = "{\"source\":" + jsonString(source) + ",\"threads\":[";
    bool first_thread = true;
    for (ThreadCapture const& capture : threads) {
        ThreadSummary const summary =
            summarize(capture.thread_name, capture.frames, capture.budget_ns);
        if (!first_thread) {
            result += ',';
        }
        first_thread = false;
        std::string const budget =
            summary.budget_ns.has_value()
                ? oneDecimal(static_cast<double>(*summary.budget_ns) / 1000.0)
                : std::string("null");
        result += std::format(
            R"({{"name":{},"frames":{},"budget_us":{},"over_budget":{},"slow_frames":{},"frame_us":{},"scopes":[)",
            jsonString(summary.thread_name), summary.frames, budget, summary.over_budget,
            summary.slow_frames, statsJson(summary.frame));
        bool first_scope = true;
        for (ScopeSummary const& scope : summary.scopes) {
            if (!first_scope) {
                result += ',';
            }
            first_scope = false;
            result += std::format(
                R"({{"name":{},"depth":{},"calls":{},"frames_with":{},"total_us":{},"share":{:.4f},"per_frame_us":{}}})",
                jsonString(scope.name), static_cast<int>(scope.depth), scope.calls,
                scope.frames_with, oneDecimal(static_cast<double>(scope.total_ns) / 1000.0),
                scope.share, statsJson(scope.per_frame));
        }
        result += "]}";
    }
    result += "]}\n";
    return result;
}

std::string traceEventJson(std::span<ThreadCapture const> threads) {
    std::int64_t t0_ns = std::numeric_limits<std::int64_t>::max();
    for (ThreadCapture const& capture : threads) {
        for (FrameRecord const& frame : capture.frames) {
            t0_ns = std::min(t0_ns, frame.start_ns);
        }
    }
    if (t0_ns == std::numeric_limits<std::int64_t>::max()) {
        t0_ns = 0;
    }
    std::string result = R"({"displayTimeUnit":"ms","traceEvents":[)";
    bool first_event = true;
    auto append = [&](std::string const& event) {
        if (!first_event) {
            result += ',';
        }
        first_event = false;
        result += event;
    };
    for (std::size_t index = 0; index < threads.size(); ++index) {
        ThreadCapture const& capture = threads[index];
        std::size_t const tid = index + 1;
        append(std::format(
            R"({{"name":"thread_name","ph":"M","pid":1,"tid":{},"args":{{"name":{}}}}})", tid,
            jsonString(capture.thread_name)));
        for (FrameRecord const& frame : capture.frames) {
            append(completeEvent("frame", tid, frame.start_ns, frame.duration_ns, t0_ns));
            for (ScopeEvent const& scope : frame.scopes) {
                append(completeEvent(scope.name, tid, scope.start_ns, scope.duration_ns, t0_ns));
            }
        }
    }
    result += "]}\n";
    return result;
}

bool writeCapture(std::filesystem::path const& dir, std::string_view source,
                  std::span<ThreadCapture const> threads) {
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    if (error || !std::filesystem::is_directory(dir)) {
        std::fprintf(stderr, "profile: cannot write '%s'\n", dir.string().c_str());
        return false;
    }
    return writeFile(dir / "trace.json", traceEventJson(threads)) &&
           writeFile(dir / "summary.json", summaryJson(source, threads));
}

}  // namespace unbound::profile
