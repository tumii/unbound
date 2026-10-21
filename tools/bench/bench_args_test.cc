#include "tools/bench/bench_args.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace unbound::bench {
namespace {

std::string errorOf(std::vector<std::string_view> const& args) {
    auto const parsed = parseBenchArgs(args);
    if (auto const* error = std::get_if<std::string>(&parsed)) {
        return *error;
    }
    return "<parsed>";
}

BenchArgs parsedOf(std::vector<std::string_view> const& args) {
    auto const parsed = parseBenchArgs(args);
    EXPECT_TRUE(std::holds_alternative<BenchArgs>(parsed))
        << std::get_if<std::string>(&parsed)->c_str();
    return std::holds_alternative<BenchArgs>(parsed) ? std::get<BenchArgs>(parsed) : BenchArgs{};
}

TEST(BenchArgsTest, ReplayRunParses) {
    BenchArgs const a = parsedOf({"--out", "o/run", "--replay", "f.ubreplay", "--viewer", "3",
                                  "--from-s", "1.5", "--to-s", "4"});
    EXPECT_EQ(a.out_dir, "o/run");
    EXPECT_EQ(a.replay_path, "f.ubreplay");
    EXPECT_EQ(a.viewer, 3u);
    EXPECT_EQ(a.from_s, 1.5);
    EXPECT_EQ(a.to_s, 4.0);
    EXPECT_FALSE(a.scene);
}

TEST(BenchArgsTest, OutIsRequired) { EXPECT_EQ(errorOf({"--replay", "f"}), "--out is required"); }

TEST(BenchArgsTest, ExactlyOneOfReplayOrScene) {
    EXPECT_EQ(errorOf({"--out", "o"}), "give exactly one of --replay or --scene");
    EXPECT_EQ(errorOf({"--out", "o", "--replay", "f", "--scene"}),
              "give exactly one of --replay or --scene");
}

TEST(BenchArgsTest, ReplayOnlyFlagsNeedReplay) {
    EXPECT_EQ(errorOf({"--out", "o", "--viewer", "1", "--scene"}), "--viewer needs --replay");
    EXPECT_EQ(errorOf({"--out", "o", "--from-s", "1", "--scene"}), "--from-s needs --replay");
    EXPECT_EQ(errorOf({"--out", "o", "--to-s", "1", "--scene"}), "--to-s needs --replay");
}

TEST(BenchArgsTest, InvalidValues) {
    EXPECT_EQ(errorOf({"--out", "o", "--replay", "f", "--viewer", "x1"}), "invalid --viewer 'x1'");
    EXPECT_EQ(errorOf({"--out", "o", "--replay", "f", "--viewer", "-1"}), "invalid --viewer '-1'");
    EXPECT_EQ(errorOf({"--out", "o", "--replay", "f", "--viewer", "18446744073709551616"}),
              "invalid --viewer '18446744073709551616'");
    EXPECT_EQ(errorOf({"--out", "o", "--replay", "f", "--from-s", "-1"}), "invalid --from-s '-1'");
    EXPECT_EQ(errorOf({"--out", "o", "--replay", "f", "--from-s", "inf"}),
              "invalid --from-s 'inf'");
    EXPECT_EQ(errorOf({"--out", "o", "--replay", "f", "--to-s", "2s"}), "invalid --to-s '2s'");
}

TEST(BenchArgsTest, ToMustExceedFrom) {
    EXPECT_EQ(errorOf({"--out", "o", "--replay", "f", "--from-s", "2", "--to-s", "2"}),
              "--to-s must be greater than --from-s");
    EXPECT_EQ(errorOf({"--out", "o", "--replay", "f", "--from-s", "3", "--to-s", "2"}),
              "--to-s must be greater than --from-s");
}

TEST(BenchArgsTest, OutAmongSceneArgs) {
    EXPECT_EQ(errorOf({"--scene", "--map", "flat", "--out", "o"}), "--out belongs before --scene");
}

TEST(BenchArgsTest, ValueFlagLastNeedsAValue) {
    EXPECT_EQ(errorOf({"--out", "o", "--replay"}), "--replay needs a value");
    EXPECT_EQ(errorOf({"--out"}), "--out needs a value");
}

TEST(BenchArgsTest, UnknownFlag) {
    EXPECT_EQ(errorOf({"--out", "o", "--bogus"}), "unknown flag '--bogus'");
}

TEST(BenchArgsTest, LabelDefaultsToLastPathComponent) {
    EXPECT_EQ(parsedOf({"--out", "a/b/c", "--scene"}).label, "c");
    EXPECT_EQ(parsedOf({"--out", "a/b/c/", "--scene"}).label, "c");
    EXPECT_EQ(parsedOf({"--out", "a/b/c", "--label", "", "--scene"}).label, "c");
    EXPECT_EQ(parsedOf({"--out", "a/b/c", "--label", "mine", "--scene"}).label, "mine");
}

TEST(BenchArgsTest, SceneKeepsLaterEntriesVerbatim) {
    BenchArgs const a =
        parsedOf({"--out", "o", "--scene", "--map", "flat", "--viewer", "--label", "x"});
    EXPECT_TRUE(a.scene);
    EXPECT_EQ(a.scene_args,
              (std::vector<std::string>{"--map", "flat", "--viewer", "--label", "x"}));
    EXPECT_FALSE(a.viewer.has_value());
    EXPECT_EQ(a.label, "o");
}

TEST(BenchArgsTest, LaterValueWins) {
    BenchArgs const a =
        parsedOf({"--out", "x", "--out", "y", "--label", "l1", "--label", "l2", "--replay", "f1",
                  "--replay", "f2", "--viewer", "1", "--viewer", "2"});
    EXPECT_EQ(a.out_dir, "y");
    EXPECT_EQ(a.label, "l2");
    EXPECT_EQ(a.replay_path, "f2");
    EXPECT_EQ(a.viewer, 2u);
}

}  // namespace
}  // namespace unbound::bench
