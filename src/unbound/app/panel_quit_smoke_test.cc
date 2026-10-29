#include <arpa/inet.h>
#include <gtest/gtest.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>

#include "src/unbound/app/launch.hpp"
#include "src/unbound/serve/config_server.hpp"

// The configure panel's quit flow end to end, wired as main.cpp's --configure branch is: a
// ConfigServer whose start actions go to PanelChildren::launch, children started from the page,
// POST /start quit ending servePanel, then stopAll leaving nothing running.
namespace unbound::app {
namespace {

std::string tmpDir() {
    char const* tmp = std::getenv("TEST_TMPDIR");
    return tmp != nullptr ? tmp : "/tmp";
}

// One request against 127.0.0.1:port; the full response, or nullopt.
std::optional<std::string> post(std::uint16_t port, std::string const& target,
                                std::string const& body) {
    int const fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return std::nullopt;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ::close(fd);
        return std::nullopt;
    }
    std::ostringstream request;
    request << "POST " << target
            << " HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: " << body.size() << "\r\n\r\n"
            << body;
    std::string const text = request.str();
    if (::send(fd, text.data(), text.size(), 0) != static_cast<ssize_t>(text.size())) {
        ::close(fd);
        return std::nullopt;
    }
    std::string response;
    char buf[4096];
    for (;;) {
        ssize_t const n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        response.append(buf, static_cast<std::size_t>(n));
    }
    ::close(fd);
    return response;
}

TEST(PanelQuitSmokeTest, QuitEndsServingAndStopAllStopsEveryLaunchedChild) {
    std::string const script = tmpDir() + "/panel_smoke_child.sh";
    std::ofstream(script) << "#!/bin/sh\nsleep 30\n";
    std::filesystem::permissions(script, std::filesystem::perms::owner_all);
    std::string const config_dir = tmpDir() + "/panel_smoke_configs";

    std::optional<ConfigServer> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::uint16_t const port = server->port();
    PanelChildren children;
    std::thread serve_thread([&] {
        server->servePanel(
            config_dir, [&](StartAction const& action) { return children.launch(script, action); });
    });

    // A start answers while its child keeps running (the browser shows the status line at once).
    auto const before = std::chrono::steady_clock::now();
    std::optional<std::string> const local = post(port, "/start", "local");
    EXPECT_LT(std::chrono::steady_clock::now() - before, std::chrono::seconds{5});
    std::optional<std::string> const serve = post(port, "/start", "serve");
    ASSERT_TRUE(local.has_value());
    ASSERT_TRUE(serve.has_value());
    EXPECT_NE(local->find("launched --play (pid "), std::string::npos) << *local;
    EXPECT_NE(serve->find("launched --serve"), std::string::npos) << *serve;

    std::optional<std::string> const quit = post(port, "/start", "quit");
    ASSERT_TRUE(quit.has_value());
    EXPECT_NE(quit->find("panel closed"), std::string::npos) << *quit;
    serve_thread.join();

    EXPECT_EQ(children.runningCount(), 2u);
    children.stopAll(k_panel_child_stop_grace);
    EXPECT_EQ(children.runningCount(), 0u);
}

}  // namespace
}  // namespace unbound::app
