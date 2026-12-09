/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <thread>

#include "src/unbound/app/launch.hpp"
#include "src/unbound/serve/config_server.hpp"
#include "src/unbound/serve/http_test_client.hpp"

// The configure panel's quit flow end to end, wired as main.cpp's --configure branch is: a
// ConfigServer whose start actions go to PanelChildren::launch, children started from the page,
// POST /start quit ending servePanel, then stopAll leaving nothing running.
namespace unbound::app {
namespace {

std::string tmpDir() {
    char const* tmp = std::getenv("TEST_TMPDIR");
    return tmp != nullptr ? tmp : "/tmp";
}

// One POST against 127.0.0.1:port; the response body, or nullopt when the request failed.
std::optional<std::string> post(std::uint16_t port, std::string const& target,
                                std::string const& body) {
    std::optional<std::string> const response = httpRequest(port, "POST", target, body);
    if (!response.has_value()) return std::nullopt;
    std::size_t const body_start = response->find("\r\n\r\n");
    if (body_start == std::string::npos) return std::nullopt;
    return response->substr(body_start + 4);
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
    // The children hold no copy of the listening socket: with them still running, the port binds
    // again once the server is gone.
    server.reset();
    EXPECT_NO_THROW(ConfigServer{port});
    children.stopAll(k_panel_child_stop_grace);
    EXPECT_EQ(children.runningCount(), 0u);
}

}  // namespace
}  // namespace unbound::app
