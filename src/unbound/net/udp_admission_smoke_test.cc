/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: one (address, port) retrying a tokened Hello every 100 ms against a latch-filtered
// UdpChannel over a whole k_admission_window and into the next one, its peer released after each
// admission as a host does after a refusal. Waits out one admission window, hence `smoke`.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "gtest/gtest.h"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/platform/socket.hpp"
#include "src/unbound/platform/socket_os.hpp"
#include "src/unbound/platform/socket_types.hpp"

namespace unbound {
namespace {

constexpr std::uint8_t k_hello_byte = 1;
constexpr std::size_t k_token_bytes = 8;

// A raw loopback UDP socket for hand-made datagrams; closes on destruction.
struct RawSocket {
    platform::SocketHandle fd{};

    RawSocket() = default;
    RawSocket(RawSocket const&) = delete;
    RawSocket& operator=(RawSocket const&) = delete;
    ~RawSocket() {
        if (platform::isValidSocket(fd)) platform::closeSocket(fd);
    }

    bool open() {
        platform::initSockets();
        fd = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (!platform::isValidSocket(fd)) return false;
        sockaddr_in local{};
        local.sin_family = AF_INET;
        if (::inet_pton(AF_INET, "127.0.0.1", &local.sin_addr) != 1) return false;
        if (::bind(fd, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) return false;
        return platform::setReceiveTimeout(fd, std::chrono::milliseconds{100});
    }

    std::uint16_t port() const {
        sockaddr_in local{};
        platform::SocketLen len = sizeof(local);
        ::getsockname(fd, reinterpret_cast<sockaddr*>(&local), &len);
        return ntohs(local.sin_port);
    }

    void sendTo(std::uint16_t to_port, std::vector<std::byte> const& d) const {
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(to_port);
        ::inet_pton(AF_INET, "127.0.0.1", &to.sin_addr);
        ::sendto(fd, platform::sendBuffer(d.data()), platform::bufferLen(d.size()), 0,
                 reinterpret_cast<sockaddr*>(&to), sizeof(to));
    }

    std::optional<std::vector<std::byte>> recv() const {
        std::vector<std::byte> buf(2048);
        sockaddr_in from{};
        platform::SocketLen from_len = sizeof(from);
        platform::SocketSSize const n =
            ::recvfrom(fd, platform::recvBuffer(buf.data()), platform::bufferLen(buf.size()), 0,
                       reinterpret_cast<sockaddr*>(&from), &from_len);
        if (n < 0) return std::nullopt;
        buf.resize(static_cast<std::size_t>(n));
        return buf;
    }
};

// Drains `server` for `ms` milliseconds, releasing every peer that delivers a datagram.
void pumpReleasing(UdpChannel& server, int ms) {
    for (int i = 0; i < ms; ++i) {
        for (Datagram const& d : server.receive()) server.disconnect(d.from);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

std::size_t occurrences(std::string const& text, std::string const& needle) {
    std::size_t n = 0;
    for (std::size_t at = text.find(needle); at != std::string::npos;
         at = text.find(needle, at + needle.size())) {
        ++n;
    }
    return n;
}

#ifndef _WIN32
// Whether this platform can capture stdout for the log checks.
constexpr bool k_can_capture = true;

// Captures this process's stdout into a file under TEST_TMPDIR (gtest's own capture wants /tmp).
class StdoutCapture {
   public:
    StdoutCapture() {
        char const* dir = std::getenv("TEST_TMPDIR");
        m_path = std::string(dir != nullptr ? dir : ".") + "/captured_stdout.txt";
        std::fflush(stdout);
        m_saved = ::dup(STDOUT_FILENO);
        std::FILE* const file = std::fopen(m_path.c_str(), "w");
        ::dup2(::fileno(file), STDOUT_FILENO);
        std::fclose(file);
    }
    StdoutCapture(StdoutCapture const&) = delete;
    StdoutCapture& operator=(StdoutCapture const&) = delete;
    ~StdoutCapture() { restore(); }

    // Restores stdout and returns everything printed since construction.
    std::string take() {
        restore();
        std::ifstream in(m_path);
        std::stringstream text;
        text << in.rdbuf();
        return text.str();
    }

   private:
    void restore() {
        if (m_saved < 0) return;
        std::fflush(stdout);
        ::dup2(m_saved, STDOUT_FILENO);
        ::close(m_saved);
        m_saved = -1;
    }
    std::string m_path;
    int m_saved = -1;
};
#else
constexpr bool k_can_capture = false;

// No capture on Windows: the log checks are skipped.
class StdoutCapture {
   public:
    std::string take() { return {}; }
};
#endif

// Sends `hello` every 100 ms for `duration`, releasing admitted peers in between.
void helloEvery100ms(UdpChannel& server, RawSocket const& raw, std::vector<std::byte> const& hello,
                     std::chrono::milliseconds duration) {
    for (auto t = std::chrono::milliseconds{0}; t < duration; t += std::chrono::milliseconds{100}) {
        raw.sendTo(server.localPort(), hello);
        pumpReleasing(server, 100);
    }
}

TEST(UdpAdmissionSmokeTest,
     ARetryingPairIsAdmittedThePerWindowLimitEachWindowAndLogsOncePerWindow) {
    std::unique_ptr<UdpChannel> server;
    try {
        server = std::make_unique<UdpChannel>(0);
        server->setLatchFilter(k_hello_byte);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    RawSocket raw;
    ASSERT_TRUE(raw.open());

    // Learn the pair's token from the challenge to a bare Hello.
    raw.sendTo(server->localPort(), {std::byte{k_hello_byte}});
    pumpReleasing(*server, 50);
    std::optional<std::vector<std::byte>> const challenge = raw.recv();
    ASSERT_TRUE(challenge.has_value());
    ASSERT_EQ(challenge->size(), 1 + k_token_bytes);
    std::vector<std::byte> hello{std::byte{k_hello_byte}};
    hello.insert(hello.end(), challenge->begin() + 1, challenge->end());

    server->setLogNewPeers(true);
    std::optional<StdoutCapture> capture;
    capture.emplace();

    // The first window: Hellos for most of it (all inside the window that the first admission
    // opened).
    auto const window = UdpChannel::k_admission_window;
    helloEvery100ms(*server, raw, hello, window - std::chrono::milliseconds{1000});
    std::uint64_t const first_admissions = server->admissions();
    std::uint64_t const first_drops = server->admissionDrops();
    std::string const first_log = capture->take();

    EXPECT_EQ(first_admissions, UdpChannel::k_admissions_per_window);
    EXPECT_GT(first_drops, 0U);
    EXPECT_EQ(server->peerCount(), 0U);
    if (k_can_capture) {
        EXPECT_EQ(occurrences(first_log, "first datagram"), 1U) << first_log;
        EXPECT_EQ(occurrences(first_log, "joins dropped by the rate limit"), 0U) << first_log;
    }

    // Past the window's end the pair is admitted again, k_admissions_per_window more times.
    pumpReleasing(*server, 1500);
    capture.emplace();
    helloEvery100ms(*server, raw, hello, std::chrono::milliseconds{1000});
    std::string const second_log = capture->take();

    EXPECT_EQ(server->admissions(), 2 * UdpChannel::k_admissions_per_window);
    EXPECT_GT(server->admissionDrops(), first_drops);
    if (!k_can_capture) GTEST_SKIP() << "no stdout capture on this platform: log lines unchecked";
    EXPECT_EQ(occurrences(second_log, "first datagram"), 1U) << second_log;
    // <n> is exactly the drop count of the pair's previous window.
    std::string const port = std::to_string(raw.port());
    std::string const dropped_line = "127.0.0.1:" + port + ": " + std::to_string(first_drops) +
                                     " joins dropped by the rate limit";
    EXPECT_EQ(occurrences(second_log, "joins dropped by the rate limit"), 1U) << second_log;
    std::size_t const dropped_at = second_log.find(dropped_line);
    ASSERT_NE(dropped_at, std::string::npos) << second_log;
    EXPECT_LT(dropped_at, second_log.find("first datagram"))
        << "the dropped-count line prints before the window's first-datagram line";
}

}  // namespace
}  // namespace unbound
