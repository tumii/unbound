#include "src/unbound/app/screenshot_writer.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "src/unbound/render/screenshot.hpp"

namespace unbound::app {
namespace {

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

// The exact path is used verbatim, and its (possibly multi-level) parent
// directory is created on demand.
TEST(SaveScreenshotToTest, WritesAtTheExactPathCreatingParentDirectories) {
    std::string const path = tempPath("shot-dir/nested/out.bmp");
    std::filesystem::remove_all(tempPath("shot-dir"));

    EXPECT_TRUE(saveScreenshotTo(makePixels(4, 4, 0x7f), path));

    ASSERT_TRUE(std::filesystem::exists(path));
    EXPECT_GT(std::filesystem::file_size(path), 0u);
}

// A second call at the same path overwrites rather than accumulating a new
// file -- exercised here by writing a larger image second and checking the
// file grew to match (an uncompressed BMP's size tracks its pixel count).
TEST(SaveScreenshotToTest, OverwritesAnExistingFileAtTheSamePath) {
    std::string const path = tempPath("shot-overwrite.bmp");

    ASSERT_TRUE(saveScreenshotTo(makePixels(2, 2, 0x11), path));
    auto const small_size = std::filesystem::file_size(path);

    ASSERT_TRUE(saveScreenshotTo(makePixels(32, 32, 0x22), path));
    auto const large_size = std::filesystem::file_size(path);

    EXPECT_GT(large_size, small_size);
}

// No wall-clock name means the same pixels saved to two different paths are
// byte-for-byte identical -- the property the scene_viewer determinism
// contract (two runs, identical screenshots) rests on at this layer.
TEST(SaveScreenshotToTest, TheSamePixelsProduceByteIdenticalFiles) {
    ScreenshotPixels const pixels = makePixels(8, 6, 0x33);
    std::string const path_a = tempPath("shot-a.bmp");
    std::string const path_b = tempPath("shot-b.bmp");

    ASSERT_TRUE(saveScreenshotTo(pixels, path_a));
    ASSERT_TRUE(saveScreenshotTo(pixels, path_b));

    std::ifstream a(path_a, std::ios::binary);
    std::ifstream b(path_b, std::ios::binary);
    std::vector<char> const bytes_a((std::istreambuf_iterator<char>(a)),
                                    std::istreambuf_iterator<char>());
    std::vector<char> const bytes_b((std::istreambuf_iterator<char>(b)),
                                    std::istreambuf_iterator<char>());
    EXPECT_EQ(bytes_a, bytes_b);
}

TEST(SaveScreenshotToTest, ZeroSizedPixelsFail) {
    EXPECT_FALSE(saveScreenshotTo(ScreenshotPixels{}, tempPath("shot-empty.bmp")));
}

// A path whose parent component names an existing plain file (not a
// directory) cannot have its parent directory created -- documented as a
// "bad path" failure.
TEST(SaveScreenshotToTest, AParentPathThatIsAPlainFileFails) {
    std::string const blocker = tempPath("shot-blocker");
    {
        std::ofstream(blocker) << "not a directory";
    }

    EXPECT_FALSE(saveScreenshotTo(makePixels(2, 2, 0x44), blocker + "/out.bmp"));
}

}  // namespace
}  // namespace unbound::app
