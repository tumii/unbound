/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/screenshot_writer.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "src/unbound/render/screenshot.hpp"

namespace unbound::app {
namespace {

constexpr std::array<unsigned char, 8> k_png_signature = {0x89, 0x50, 0x4E, 0x47,
                                                          0x0D, 0x0A, 0x1A, 0x0A};

std::string tempPath(char const* name) {
    char const* dir = std::getenv("TEST_TMPDIR");
    return std::string(dir != nullptr ? dir : ".") + "/" + name;
}

ScreenshotPixels makePixels(int width, int height, std::uint8_t fill) {
    ScreenshotPixels pixels;
    pixels.width = width;
    pixels.height = height;
    pixels.data.assign(static_cast<std::size_t>(width) * height * 4, fill);
    return pixels;
}

std::vector<char> readFile(std::string const& path) {
    std::ifstream stream(path, std::ios::binary);
    return std::vector<char>((std::istreambuf_iterator<char>(stream)),
                             std::istreambuf_iterator<char>());
}

bool startsWithPngSignature(std::string const& path) {
    std::vector<char> const bytes = readFile(path);
    if (bytes.size() < k_png_signature.size()) return false;
    for (std::size_t i = 0; i < k_png_signature.size(); ++i) {
        if (static_cast<unsigned char>(bytes[i]) != k_png_signature[i]) return false;
    }
    return true;
}

// The exact path is used verbatim, and its (possibly multi-level) parent
// directory is created on demand.
TEST(SaveScreenshotToTest, WritesAtTheExactPathCreatingParentDirectories) {
    std::string const path = tempPath("shot-dir/nested/out.png");
    std::filesystem::remove_all(tempPath("shot-dir"));

    EXPECT_TRUE(saveScreenshotTo(makePixels(4, 4, 0x7f), path));

    ASSERT_TRUE(std::filesystem::exists(path));
    EXPECT_GT(std::filesystem::file_size(path), 8u);
    EXPECT_TRUE(startsWithPngSignature(path));
}

// No wall-clock name means the same pixels saved to two different paths are
// byte-for-byte identical -- the property the scene_viewer determinism
// contract (two runs, identical screenshots) rests on at this layer.
TEST(SaveScreenshotToTest, TheSamePixelsProduceByteIdenticalFiles) {
    ScreenshotPixels const pixels = makePixels(8, 6, 0x33);
    std::string const path_a = tempPath("shot-a.png");
    std::string const path_b = tempPath("shot-b.png");

    ASSERT_TRUE(saveScreenshotTo(pixels, path_a));
    ASSERT_TRUE(saveScreenshotTo(pixels, path_b));

    EXPECT_EQ(readFile(path_a), readFile(path_b));
}

// A second call at the same path overwrites rather than accumulating a new
// file. PNG output size does not track pixel count (compression), so the
// overwrite is checked by content, not by size.
TEST(SaveScreenshotToTest, OverwritesAnExistingFileAtTheSamePath) {
    std::string const path = tempPath("shot-overwrite.png");

    ASSERT_TRUE(saveScreenshotTo(makePixels(4, 4, 0x11), path));
    std::vector<char> const first = readFile(path);

    ASSERT_TRUE(saveScreenshotTo(makePixels(4, 4, 0x22), path));
    std::vector<char> const second = readFile(path);

    EXPECT_NE(first, second);
}

TEST(SaveScreenshotToTest, ATinyOnePixelImageSucceeds) {
    std::string const path = tempPath("shot-1x1.png");
    EXPECT_TRUE(saveScreenshotTo(makePixels(1, 1, 0x55), path));
    ASSERT_TRUE(std::filesystem::exists(path));
    EXPECT_TRUE(startsWithPngSignature(path));
}

TEST(SaveScreenshotToTest, ZeroWidthFails) {
    std::string const path = tempPath("shot-zero-width.png");
    EXPECT_FALSE(saveScreenshotTo(makePixels(0, 4, 0x11), path));
    EXPECT_FALSE(std::filesystem::exists(path));
}

TEST(SaveScreenshotToTest, ZeroHeightFails) {
    std::string const path = tempPath("shot-zero-height.png");
    EXPECT_FALSE(saveScreenshotTo(makePixels(4, 0, 0x11), path));
    EXPECT_FALSE(std::filesystem::exists(path));
}

TEST(SaveScreenshotToTest, NegativeWidthFails) {
    std::string const path = tempPath("shot-negative-width.png");
    ScreenshotPixels pixels;
    pixels.width = -1;
    pixels.height = 4;
    pixels.data.assign(16, 0x11);
    EXPECT_FALSE(saveScreenshotTo(pixels, path));
    EXPECT_FALSE(std::filesystem::exists(path));
}

// A `data` buffer one byte short of `width * height * 4` is rejected rather
// than read past its end.
TEST(SaveScreenshotToTest, AShortBufferFails) {
    std::string const path = tempPath("shot-short-buffer.png");
    ScreenshotPixels pixels;
    pixels.width = 4;
    pixels.height = 4;
    pixels.data.assign(4 * 4 * 4 - 1, 0x11);
    EXPECT_FALSE(saveScreenshotTo(pixels, path));
    EXPECT_FALSE(std::filesystem::exists(path));
}

// Extra trailing bytes beyond `width * height * 4` are ignored, not rejected.
TEST(SaveScreenshotToTest, ExtraTrailingBytesAreIgnored) {
    std::string const path = tempPath("shot-extra-bytes.png");
    ScreenshotPixels pixels;
    pixels.width = 4;
    pixels.height = 4;
    pixels.data.assign(4 * 4 * 4 + 16, 0x11);
    EXPECT_TRUE(saveScreenshotTo(pixels, path));
}

// A path whose parent component names an existing plain file (not a
// directory) cannot have its parent directory created -- documented as a
// "bad path" failure.
TEST(SaveScreenshotToTest, AParentPathThatIsAPlainFileFails) {
    std::string const blocker = tempPath("shot-blocker");
    {
        std::ofstream(blocker) << "not a directory";
    }

    EXPECT_FALSE(saveScreenshotTo(makePixels(2, 2, 0x44), blocker + "/out.png"));
}

// `saveScreenshot` names its own file under `dir`, timestamped to the second.
TEST(SaveScreenshotTest, WritesATimestampedPngUnderDir) {
    std::string const dir = tempPath("shot-save-dir");
    std::filesystem::remove_all(dir);

    std::string const path = saveScreenshot(makePixels(4, 4, 0x66), dir);

    ASSERT_FALSE(path.empty());
    EXPECT_EQ(path.rfind(dir + "/screenshot_", 0), 0u);
    EXPECT_EQ(path.substr(path.size() - 4), ".png");

    std::string const name = path.substr(dir.size() + 1);
    ASSERT_EQ(name.size(), std::string("screenshot_########_######.png").size());
    for (std::size_t i = 0; i < 8; ++i) EXPECT_TRUE(std::isdigit(name[11 + i]));
    EXPECT_EQ(name[19], '_');
    for (std::size_t i = 0; i < 6; ++i) EXPECT_TRUE(std::isdigit(name[20 + i]));

    ASSERT_TRUE(std::filesystem::exists(path));
    EXPECT_TRUE(startsWithPngSignature(path));
}

// A `dir` far longer than an 80-byte path buffer is honoured in
// full, never truncated.
TEST(SaveScreenshotTest, ALongDirIsNotTruncated) {
    std::string dir = tempPath("shot-long-dir");
    while (dir.size() < 120) dir += "0123456789";
    std::filesystem::remove_all(dir);

    std::string const path = saveScreenshot(makePixels(2, 2, 0x77), dir);

    ASSERT_FALSE(path.empty());
    EXPECT_EQ(path.rfind(dir + "/screenshot_", 0), 0u);
    EXPECT_TRUE(std::filesystem::exists(path));
}

TEST(SaveScreenshotTest, RejectedPixelsReturnEmpty) {
    EXPECT_TRUE(saveScreenshot(ScreenshotPixels{}, tempPath("shot-save-empty")).empty());
}

}  // namespace
}  // namespace unbound::app
