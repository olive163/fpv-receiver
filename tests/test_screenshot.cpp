// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/video/decoder.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace fpv;

namespace {
std::vector<std::uint8_t> ReadFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)),
                                     std::istreambuf_iterator<char>());
}

std::uint32_t ReadBE32(const std::vector<std::uint8_t>& v, std::size_t at) {
    return (static_cast<std::uint32_t>(v[at]) << 24) |
           (static_cast<std::uint32_t>(v[at + 1]) << 16) |
           (static_cast<std::uint32_t>(v[at + 2]) << 8) | v[at + 3];
}
}  // namespace

TEST(Screenshot, WritesValidPngStructure) {
    const std::string path =
        (std::filesystem::temp_directory_path() / "fpv_test_screenshot.png").string();

    // 3x2 RGBA-ish BGRA image: red, green / blue, white
    std::vector<std::uint8_t> bgra = {
        0, 0, 255, 255,  0, 255, 0, 255,
        255, 0, 0, 255,  255, 255, 255, 255,
    };
    ASSERT_TRUE(SaveScreenshot(path, bgra.data(), 3, 2, 12));
    const auto png = ReadFile(path);
    ASSERT_TRUE(png.size() > 50);

    // Signature
    const std::uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    for (int i = 0; i < 8; ++i) EXPECT_EQ(static_cast<int>(png[i]), static_cast<int>(sig[i]));

    // IHDR: offset 8 = length(4) type(4) data(13)
    EXPECT_EQ(static_cast<int>(png[12]), static_cast<int>('I'));
    EXPECT_EQ(static_cast<int>(png[13]), static_cast<int>('H'));
    EXPECT_EQ(static_cast<int>(png[14]), static_cast<int>('D'));
    EXPECT_EQ(static_cast<int>(png[15]), static_cast<int>('R'));
    EXPECT_EQ(ReadBE32(png, 8), 13u);
    EXPECT_EQ(ReadBE32(png, 16), 3u);   // width
    EXPECT_EQ(ReadBE32(png, 20), 2u);   // height
    EXPECT_EQ(static_cast<int>(png[24]), 8);  // bit depth
    EXPECT_EQ(static_cast<int>(png[25]), 6);  // colour type RGBA

    // The stream must terminate with an IEND chunk.
    const std::string tail(png.end() - 8, png.end());
    EXPECT_EQ(tail, std::string("IEND\xAE\x42\x60\x82"));

    std::remove(path.c_str());
}

TEST(Screenshot, RejectsEmptyInput) {
    const std::string path =
        (std::filesystem::temp_directory_path() / "fpv_test_screenshot_bad.png").string();
    EXPECT_FALSE(SaveScreenshot(path, nullptr, 0, 0, 0));
    std::remove(path.c_str());
}
