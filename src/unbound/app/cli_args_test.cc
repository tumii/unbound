#include "src/unbound/app/cli_args.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

// parseNetConfig takes the C main() signature, so a test has to hand it
// writable argv storage; argv[0] is the program name and is never parsed.
unbound::app::NetConfig parse(std::vector<std::string> args, std::uint16_t default_port = 7777) {
    std::vector<std::string> owned{"unbound-client"};
    owned.insert(owned.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& arg : owned) argv.push_back(arg.data());
    return unbound::app::parseNetConfig(static_cast<int>(argv.size()), argv.data(), default_port);
}

TEST(CliArgsTest, NoArgumentsIsLocalPlayAtTheDefaultPort) {
    unbound::app::NetConfig const config = parse({}, 4242);
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_local);
    EXPECT_EQ(config.port, 4242);
    EXPECT_FALSE(config.configure_first);
    EXPECT_TRUE(config.config_dir.empty());
    EXPECT_FALSE(config.config_name.has_value());
}

TEST(CliArgsTest, ModeFlagsSelectTheirRole) {
    EXPECT_EQ(parse({"--host"}).mode, unbound::app::NetMode::k_host);
    EXPECT_EQ(parse({"--serve"}).mode, unbound::app::NetMode::k_serve);
    EXPECT_EQ(parse({"--connect", "10.0.0.4"}).mode, unbound::app::NetMode::k_client);
    EXPECT_TRUE(parse({"--configure"}).configure_first);
}

TEST(CliArgsTest, ConnectTakesTheAddressAndPortSeparately) {
    unbound::app::NetConfig const config = parse({"--connect", "10.0.0.4", "--port", "7000"});
    EXPECT_EQ(config.host_address, "10.0.0.4");
    EXPECT_EQ(config.port, 7000);
}

// Both binaries read these off the same parse, so they must survive it intact.
TEST(CliArgsTest, ConfigSelectionFlagsAreCarriedThrough) {
    unbound::app::NetConfig const config =
        parse({"--config-dir", "/srv/unbound/configs", "--config", "duel"});
    EXPECT_EQ(config.config_dir, "/srv/unbound/configs");
    ASSERT_TRUE(config.config_name.has_value());
    EXPECT_EQ(*config.config_name, "duel");
}

// A flag whose value is missing must not read past argv's end.
TEST(CliArgsTest, TrailingValuelessFlagsLeaveTheDefaults) {
    unbound::app::NetConfig const config = parse({"--connect"}, 7777);
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_client);
    EXPECT_EQ(config.host_address, "127.0.0.1");
    EXPECT_EQ(parse({"--port"}, 7777).port, 7777);
    EXPECT_TRUE(parse({"--config-dir"}).config_dir.empty());
    EXPECT_FALSE(parse({"--config"}).config_name.has_value());
}

TEST(CliArgsTest, UnknownArgumentsAreIgnoredRatherThanFatal) {
    unbound::app::NetConfig const config = parse({"--wat", "--host"});
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_host);
}

// The last mode flag wins -- the launcher never emits two, but a hand-typed
// command line should not land somewhere surprising.
TEST(CliArgsTest, TheLastModeFlagWins) {
    EXPECT_EQ(parse({"--host", "--serve"}).mode, unbound::app::NetMode::k_serve);
}

// -- --tutorial (PLAN-tutorial-map): parsed unconditionally, even alongside an incompatible
// mode flag -- main.cpp, not the parser, is what restricts it to local play. --------------

TEST(CliArgsTest, TutorialFlagAloneIsParsedTrue) {
    unbound::app::NetConfig const config = parse({"--tutorial"});
    EXPECT_TRUE(config.tutorial);
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_local);
}

TEST(CliArgsTest, AbsentTutorialFlagDefaultsFalse) { EXPECT_FALSE(parse({}).tutorial); }

TEST(CliArgsTest, TutorialFlagStillParsesTrueAlongsideHost) {
    unbound::app::NetConfig const config = parse({"--tutorial", "--host"});
    EXPECT_TRUE(config.tutorial);
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_host);
}

// Unrelated flags are untouched by --tutorial's presence.
TEST(CliArgsTest, TutorialFlagDoesNotDisturbUnrelatedFlags) {
    unbound::app::NetConfig const config =
        parse({"--tutorial", "--connect", "10.0.0.4", "--port", "7000"});
    EXPECT_TRUE(config.tutorial);
    EXPECT_EQ(config.host_address, "10.0.0.4");
    EXPECT_EQ(config.port, 7000);
}

}  // namespace
