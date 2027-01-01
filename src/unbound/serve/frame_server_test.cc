/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/frame_server.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "src/unbound/platform/socket.hpp"
#include "src/unbound/platform/socket_os.hpp"
#include "src/unbound/platform/socket_types.hpp"

// serve/frame_server.hpp over real loopback TCP. The server never waits for a client, so most cases
// drive both ends from one thread: poll, read what has come back, repeat.
namespace unbound {
namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr std::uint16_t k_panel_port = 7788;
/// How long a case waits for something that must happen. Far above what it takes.
constexpr milliseconds k_patience{20'000};

std::string const k_own_headers = "Host: 127.0.0.1:1\r\nOrigin: http://127.0.0.1:7788\r\n";

/// \brief A request with `headers` (whole lines) and `body`'s Content-Length.
std::string request(std::string const& method, std::string const& target,
                    std::string const& body = {}, std::string const& headers = k_own_headers) {
    return method + " " + target + " HTTP/1.1\r\n" + headers +
           "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
}

/// \brief One HTTP answer: header names in lower case.
struct Answer {
    std::string status_line;
    std::map<std::string, std::string> headers;
    std::string body;

    [[nodiscard]] bool hasStatus(std::string const& status) const {
        return status_line.starts_with("HTTP/1.") && status_line.ends_with(" " + status);
    }
    [[nodiscard]] std::string header(std::string const& name) const {
        auto const found = headers.find(name);
        return found == headers.end() ? "<missing>" : found->second;
    }
};

/// \brief A browser's connection: blocking connect, then non-blocking in both directions.
class Client {
   public:
    explicit Client(std::uint16_t port) : m_socket(platform::openTcpSocketNoInherit()) {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        EXPECT_EQ(inet_pton(AF_INET, "127.0.0.1", &address.sin_addr), 1);
        EXPECT_EQ(::connect(m_socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)), 0);
        EXPECT_TRUE(platform::setNonBlocking(m_socket));
    }
    ~Client() { platform::closeSocket(m_socket); }
    Client(Client const&) = delete;
    Client& operator=(Client const&) = delete;

    /// \brief Queues `bytes`; exchange() goes on sending what the socket does not take at once.
    void send(std::string const& bytes) {
        m_outgoing += bytes;
        flush();
    }

    /// \brief Sends what is queued and reads what has arrived, without waiting.
    void exchange() {
        flush();
        std::vector<char> buffer(1 << 16);
        while (!m_closed) {
            auto const got = ::recv(m_socket, buffer.data(),
                                    static_cast<platform::SocketBufferLen>(buffer.size()), 0);
            if (got > 0) {
                m_received.append(buffer.data(), static_cast<std::size_t>(got));
                continue;
            }
            // An orderly end, or the reset a server sends that closes with unread bytes waiting.
            if (got == 0 || platform::lastSocketError() != platform::SocketError::k_would_block) {
                m_closed = true;
            }
            return;
        }
    }

    /// \brief The next whole answer, taken off what was received.
    [[nodiscard]] std::optional<Answer> takeAnswer() {
        std::size_t const head_end = m_received.find("\r\n\r\n");
        if (head_end == std::string::npos) return std::nullopt;
        Answer answer;
        std::size_t at = m_received.find("\r\n");
        answer.status_line = m_received.substr(0, at);
        while (at < head_end) {
            std::size_t const begin = at + 2;
            at = m_received.find("\r\n", begin);
            std::string const line = m_received.substr(begin, at - begin);
            std::size_t const colon = line.find(':');
            if (colon == std::string::npos) continue;
            std::string name = line.substr(0, colon);
            std::ranges::transform(name, name.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            std::size_t const value = line.find_first_not_of(' ', colon + 1);
            answer.headers[name] = value == std::string::npos ? "" : line.substr(value);
        }
        std::size_t const length = std::stoull("0" + answer.headers["content-length"]);
        if (m_received.size() < head_end + 4 + length) return std::nullopt;
        answer.body = m_received.substr(head_end + 4, length);
        m_received.erase(0, head_end + 4 + length);
        return answer;
    }

    /// \brief Tells the server that no more requests come, and still reads.
    void endSending() {
#ifdef _WIN32
        ::shutdown(m_socket, SD_SEND);
#else
        ::shutdown(m_socket, SHUT_WR);
#endif
    }

    /// Whether the server closed the connection (seen by exchange()).
    [[nodiscard]] bool closed() const { return m_closed; }
    /// What was received and not taken.
    [[nodiscard]] std::string const& received() const { return m_received; }

   private:
    void flush() {
        while (!m_outgoing.empty()) {
            auto const sent = ::send(m_socket, platform::sendBuffer(m_outgoing.data()),
                                     static_cast<platform::SocketBufferLen>(m_outgoing.size()),
                                     platform::k_send_no_signal);
            if (sent <= 0) return;
            m_outgoing.erase(0, static_cast<std::size_t>(sent));
        }
    }

    platform::SocketHandle m_socket;
    std::string m_outgoing;
    std::string m_received;
    bool m_closed = false;
};

/// \brief A server whose handler keeps every request and answers with `m_reply`.
class FrameServerTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            m_server.emplace(k_panel_port);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback TCP here: " << e.what();
        }
    }

    std::size_t poll() {
        return m_server->poll([this](FrameRequest const& asked) {
            m_asked.push_back(asked);
            return m_reply;
        });
    }

    /// \brief Polls and lets `client` exchange until `done`; whether it came to that in time.
    bool pollUntil(Client& client, std::function<bool()> const& done) {
        auto const deadline = Clock::now() + k_patience;
        while (true) {
            m_handed += poll();
            client.exchange();
            if (done()) return true;
            if (Clock::now() > deadline) return false;
            std::this_thread::sleep_for(milliseconds(1));
        }
    }

    std::optional<Answer> answerOn(Client& client) {
        std::optional<Answer> answer;
        EXPECT_TRUE(pollUntil(client, [&] {
            answer = client.takeAnswer();
            return answer.has_value() || client.closed();
        }));
        return answer;
    }

    /// \brief Whether the server closes `client`'s connection and sent nothing on it before.
    bool closesUnanswered(Client& client) {
        return pollUntil(client, [&] { return client.closed(); }) && client.received().empty();
    }

    std::optional<FrameServer> m_server;
    FrameReply m_reply;
    std::vector<FrameRequest> m_asked;
    /// What the polls of pollUntil returned, added up.
    std::size_t m_handed = 0;
};

TEST_F(FrameServerTest, ARequestReachesTheHandlerAndItsReplyTheClient) {
    m_reply.status = "400 Bad Request";
    m_reply.content_type = "application/octet-stream";
    m_reply.headers = {{"X-Frame-Width", "4"}, {"X-Frame-Micros", "5,6"}};
    m_reply.body = {0, 255, 13, 10, 13, 10, 0};
    Client client(m_server->port());
    client.send(request("POST", "/frame?x=1", "suit = heavy\n"));
    std::optional<Answer> const answer = answerOn(client);

    ASSERT_TRUE(answer.has_value());
    ASSERT_EQ(m_asked.size(), 1U);
    EXPECT_EQ(m_handed, 1U);
    EXPECT_EQ(m_asked[0].method, "POST");
    EXPECT_EQ(m_asked[0].target, "/frame?x=1");
    EXPECT_EQ(m_asked[0].body, "suit = heavy\n");
    EXPECT_TRUE(answer->hasStatus("400 Bad Request")) << answer->status_line;
    EXPECT_EQ(answer->header("content-type"), "application/octet-stream");
    EXPECT_EQ(answer->header("content-length"), "7");
    EXPECT_EQ(answer->header("x-frame-width"), "4");
    EXPECT_EQ(answer->header("x-frame-micros"), "5,6");
    EXPECT_EQ(answer->body, std::string(m_reply.body.begin(), m_reply.body.end()));
}

TEST_F(FrameServerTest, EveryAnswerCarriesTheCrossOriginHeaders) {
    for (std::string const origin : {"http://127.0.0.1:7788", "http://localhost:7788"}) {
        Client client(m_server->port());
        client.send(request("GET", "/", "", "Host: localhost:1\r\nOrigin: " + origin + "\r\n"));
        std::optional<Answer> const answer = answerOn(client);
        ASSERT_TRUE(answer.has_value());
        EXPECT_TRUE(answer->hasStatus("200 OK")) << answer->status_line;
        EXPECT_EQ(answer->header("access-control-allow-origin"), origin);
        EXPECT_EQ(answer->header("access-control-expose-headers"),
                  "X-Frame-Width, X-Frame-Height, X-Frame-Micros");
        EXPECT_EQ(answer->header("cache-control"), "no-store");
        EXPECT_EQ(answer->header("x-content-type-options"), "nosniff");
        EXPECT_EQ(answer->header("vary"), "Origin");
    }
}

TEST_F(FrameServerTest, AConnectionServesOneRequestAfterAnother) {
    Client client(m_server->port());
    for (std::string const target : {"/first", "/second", "/third"}) {
        client.send(request("POST", target, target));
        std::optional<Answer> const answer = answerOn(client);
        ASSERT_TRUE(answer.has_value()) << target;
        ASSERT_FALSE(m_asked.empty());
        EXPECT_EQ(m_asked.back().target, target);
        EXPECT_EQ(m_asked.back().body, target);
    }
    EXPECT_EQ(m_handed, 3U);
    EXPECT_FALSE(client.closed());
}

TEST_F(FrameServerTest, ConnectionCloseEndsTheConnectionAfterItsAnswer) {
    for (std::string const value : {"close", "Close", "CLOSE"}) {
        Client client(m_server->port());
        client.send(request("GET", "/", "", k_own_headers + "Connection: " + value + "\r\n"));
        EXPECT_TRUE(answerOn(client).has_value()) << value;
        EXPECT_TRUE(pollUntil(client, [&] { return client.closed(); })) << value;
    }
}

TEST_F(FrameServerTest, ARequestThatArrivesInPiecesIsServedOnceWhole) {
    Client client(m_server->port());
    std::string const whole = request("POST", "/frame", "team = deep");
    // Cuts in the request line, in a header, in the blank line and in the body.
    std::size_t sent = 0;
    for (std::size_t const cut :
         {std::size_t{3}, std::size_t{30}, whole.find("\r\n\r\n") + 2, whole.size() - 4}) {
        client.send(whole.substr(sent, cut - sent));
        sent = cut;
        for (int i = 0; i < 5; ++i) {
            EXPECT_EQ(poll(), 0U);
            std::this_thread::sleep_for(milliseconds(1));
        }
    }
    client.send(whole.substr(sent));
    ASSERT_TRUE(answerOn(client).has_value());
    ASSERT_EQ(m_asked.size(), 1U);
    EXPECT_EQ(m_asked[0].body, "team = deep");
}

TEST_F(FrameServerTest, OneCallServesOneRequestPerConnection) {
    Client client(m_server->port());
    client.send(request("GET", "/a") + request("GET", "/b"));
    int answers = 0;
    auto const deadline = Clock::now() + k_patience;
    while (answers < 2 && Clock::now() < deadline) {
        EXPECT_LE(poll(), 1U);
        client.exchange();
        while (client.takeAnswer()) ++answers;
    }
    EXPECT_EQ(answers, 2);
    ASSERT_EQ(m_asked.size(), 2U);
    EXPECT_EQ(m_asked[0].target, "/a");
    EXPECT_EQ(m_asked[1].target, "/b");
}

TEST_F(FrameServerTest, ARequestFromAnotherPageIsRefusedUncounted) {
    std::string const host = "Host: 127.0.0.1:1\r\n";
    for (std::string const& headers :
         {host, host + "Origin: null\r\n", host + "Origin: http://example.com\r\n",
          host + "Origin: http://127.0.0.1:7789\r\n",
          std::string("Host: example.com\r\nOrigin: http://127.0.0.1:7788\r\n")}) {
        Client client(m_server->port());
        client.send(request("POST", "/frame", "suit = heavy", headers));
        std::optional<Answer> const answer = answerOn(client);
        ASSERT_TRUE(answer.has_value()) << headers;
        EXPECT_NE(answer->status_line.find(" 403"), std::string::npos) << answer->status_line;
        EXPECT_EQ(answer->header("content-type"), "text/plain");
        EXPECT_EQ(answer->body, "request from another page refused\n");
        for (auto const& [name, value] : answer->headers) {
            EXPECT_FALSE(name.starts_with("access-control")) << name << ": " << value;
        }
        EXPECT_TRUE(pollUntil(client, [&] { return client.closed(); })) << headers;
    }
    EXPECT_TRUE(m_asked.empty());
    EXPECT_EQ(m_handed, 0U);
}

/// \brief A request of exactly `bytes` bytes, headers included.
std::string requestOfSize(std::size_t bytes) {
    std::size_t body = bytes;
    while (request("POST", "/frame", std::string(body, 'x')).size() > bytes) --body;
    return request("POST", "/frame", std::string(body, 'x'));
}

TEST_F(FrameServerTest, TheLongestRequestIsServedAndALongerOneClosedUnanswered) {
    std::string const longest = requestOfSize(k_frame_server_max_request_bytes);
    ASSERT_EQ(longest.size(), k_frame_server_max_request_bytes);
    Client fits(m_server->port());
    fits.send(longest);
    EXPECT_TRUE(answerOn(fits).has_value());
    EXPECT_EQ(m_asked.size(), 1U);

    Client above(m_server->port());
    above.send(requestOfSize(k_frame_server_max_request_bytes + 1));
    EXPECT_TRUE(closesUnanswered(above));
    Client endless_header(m_server->port());
    endless_header.send("POST /frame HTTP/1.1\r\n" + k_own_headers +
                        "X-Long: " + std::string(k_frame_server_max_request_bytes, 'x'));
    EXPECT_TRUE(closesUnanswered(endless_header));
    EXPECT_EQ(m_asked.size(), 1U);
}

TEST_F(FrameServerTest, AnUnreadableRequestIsClosedUnanswered) {
    std::string const head = "POST /frame HTTP/1.1\r\n" + k_own_headers;
    for (std::string const& bytes :
         {std::string("nonsense\r\n\r\n"), "POST /frame\r\n" + k_own_headers + "\r\n",
          head + "Content-Length: two\r\n\r\nab", head + "Content-Length: -2\r\n\r\nab",
          head + "Content-Length: 2\r\nContent-Length: 2\r\n\r\nab",
          head + "Transfer-Encoding: chunked\r\n\r\n0\r\n\r\n"}) {
        Client client(m_server->port());
        client.send(bytes);
        EXPECT_TRUE(closesUnanswered(client)) << bytes;
    }
    EXPECT_TRUE(m_asked.empty());
    EXPECT_EQ(m_handed, 0U);
}

TEST_F(FrameServerTest, AClientThatEndsItsSendingSideStillGetsItsAnswer) {
    Client client(m_server->port());
    client.send(request("GET", "/last"));
    client.endSending();
    std::optional<Answer> const answer = answerOn(client);
    ASSERT_TRUE(answer.has_value());
    EXPECT_TRUE(answer->hasStatus("200 OK"));
}

TEST_F(FrameServerTest, AnIdleConnectionDelaysNoOtherAndStaysUsable) {
    Client idle(m_server->port());
    EXPECT_EQ(poll(), 0U);
    Client busy(m_server->port());
    busy.send(request("GET", "/busy"));
    EXPECT_TRUE(answerOn(busy).has_value());
    idle.send(request("GET", "/idle"));
    EXPECT_TRUE(answerOn(idle).has_value());
}

// A begun request runs into the limit; a connection that began none outlives it.
TEST_F(FrameServerTest, OnlyABegunRequestRunsIntoTheTimeLimit) {
    Client idle(m_server->port());
    EXPECT_EQ(poll(), 0U);
    Client slow(m_server->port());
    auto const began = Clock::now();
    slow.send("POST /frame HTT");
    EXPECT_TRUE(closesUnanswered(slow));
    EXPECT_GE(Clock::now() - began, k_frame_server_io_limit);
    idle.exchange();
    EXPECT_FALSE(idle.closed());
    idle.send(request("GET", "/"));
    EXPECT_TRUE(answerOn(idle).has_value());
}

TEST_F(FrameServerTest, ANewConnectionTakesThePlaceOfTheOneSilentForLongest) {
    std::vector<std::unique_ptr<Client>> open;
    for (std::size_t i = 0; i < k_frame_server_max_connections; ++i) {
        open.push_back(std::make_unique<Client>(m_server->port()));
        poll();
        std::this_thread::sleep_for(milliseconds(2));
    }
    // The first one speaks, so the second is now silent for longest.
    open[0]->send(request("GET", "/"));
    ASSERT_TRUE(answerOn(*open[0]).has_value());

    Client late(m_server->port());
    late.send(request("GET", "/late"));
    EXPECT_TRUE(answerOn(late).has_value());
    EXPECT_TRUE(pollUntil(*open[1], [&] { return open[1]->closed(); }));
    for (std::size_t i = 0; i < open.size(); ++i) {
        if (i == 1) continue;
        open[i]->exchange();
        EXPECT_FALSE(open[i]->closed()) << i;
    }
}

TEST_F(FrameServerTest, ABodyOfSeveralMegabytesArrivesWhole) {
    m_reply.body.resize(std::size_t{6} << 20);
    for (std::size_t i = 0; i < m_reply.body.size(); ++i) {
        m_reply.body[i] = static_cast<std::uint8_t>((i * 31) ^ (i >> 11));
    }
    // poll waits for the client to take the answer, so the client reads on a thread of its own.
    Client client(m_server->port());
    client.send(request("POST", "/frame"));
    std::optional<Answer> answer;
    std::thread reader([&] {
        auto const deadline = Clock::now() + k_patience;
        while (!answer && !client.closed() && Clock::now() < deadline) {
            client.exchange();
            answer = client.takeAnswer();
            if (!answer) std::this_thread::sleep_for(milliseconds(1));
        }
    });
    auto const deadline = Clock::now() + k_patience;
    while (m_asked.empty() && Clock::now() < deadline) poll();
    reader.join();
    ASSERT_TRUE(answer.has_value());
    EXPECT_TRUE(answer->body == std::string(m_reply.body.begin(), m_reply.body.end()));
}

TEST_F(FrameServerTest, AClientThatTakesNoAnswerIsGivenUp) {
    // Far more than the two sockets' buffers hold.
    m_reply.body.assign(std::size_t{64} << 20, 7);
    Client stuck(m_server->port());
    stuck.send(request("POST", "/frame"));
    auto const began = Clock::now();
    while (m_asked.empty() && Clock::now() - began < k_patience) poll();
    EXPECT_LT(Clock::now() - began, k_patience);
    ASSERT_EQ(m_asked.size(), 1U);

    m_reply.body.clear();
    Client next(m_server->port());
    next.send(request("GET", "/next"));
    EXPECT_TRUE(answerOn(next).has_value());
    EXPECT_TRUE(pollUntil(stuck, [&] { return stuck.closed(); }));
    EXPECT_LT(stuck.received().size(), std::size_t{64} << 20);
}

}  // namespace
}  // namespace unbound
