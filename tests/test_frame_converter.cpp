// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/core/frame_converter.hpp"
#include "fpv/core/frame_format.hpp"

using namespace fpv;

TEST(Converter, YuvToRgbExactValues) {
    std::uint8_t r = 0, g = 0, b = 0;

    YuvToRgb(16, 128, 128, r, g, b);   // limited-range black
    EXPECT_EQ(static_cast<int>(r), 0);
    EXPECT_EQ(static_cast<int>(g), 0);
    EXPECT_EQ(static_cast<int>(b), 0);

    YuvToRgb(235, 128, 128, r, g, b);  // limited-range white
    EXPECT_EQ(static_cast<int>(r), 255);
    EXPECT_EQ(static_cast<int>(g), 255);
    EXPECT_EQ(static_cast<int>(b), 255);

    YuvToRgb(126, 128, 128, r, g, b);  // mid grey
    EXPECT_EQ(static_cast<int>(r), 128);
    EXPECT_EQ(static_cast<int>(g), 128);
    EXPECT_EQ(static_cast<int>(b), 128);

    YuvToRgb(81, 90, 240, r, g, b);    // BT.601 red
    EXPECT_EQ(static_cast<int>(r), 255);
    EXPECT_EQ(static_cast<int>(g), 0);
    EXPECT_EQ(static_cast<int>(b), 0);

    YuvToRgb(145, 54, 34, r, g, b);    // BT.601 green
    EXPECT_EQ(static_cast<int>(g), 255);
    EXPECT_LE(static_cast<int>(r), 1);
    EXPECT_LE(static_cast<int>(b), 2);

    YuvToRgb(41, 240, 110, r, g, b);   // BT.601 blue
    EXPECT_EQ(static_cast<int>(b), 255);
    EXPECT_EQ(static_cast<int>(r), 0);
    EXPECT_EQ(static_cast<int>(g), 0);
}

namespace {
Frame MakeFrame(std::uint32_t fourcc, std::uint32_t w, std::uint32_t h,
                std::vector<std::uint8_t> data, std::uint32_t stride = 0) {
    Frame f;
    f.format = {fourcc, w, h, {25, 1}};
    f.data = std::move(data);
    f.stride = stride;
    return f;
}
}  // namespace

TEST(Converter, Yuy2ToBgra) {
    // Y0=16 (black), Y1=235 (white), shared chroma = neutral.
    const Frame f = MakeFrame(kFourCC_YUY2, 2, 1, {16, 128, 235, 128});
    std::vector<std::uint8_t> out;
    std::uint32_t stride = 0;
    ASSERT_TRUE(ConvertToBgra(f, out, stride));
    EXPECT_EQ(stride, 8u);
    EXPECT_EQ(out.size(), static_cast<std::size_t>(8));
    EXPECT_EQ(static_cast<int>(out[0]), 0);
    EXPECT_EQ(static_cast<int>(out[4]), 255);
    EXPECT_EQ(static_cast<int>(out[7]), 255);  // alpha
}

TEST(Converter, UyvyToBgra) {
    const Frame f = MakeFrame(kFourCC_UYVY, 2, 1, {128, 16, 128, 235});
    std::vector<std::uint8_t> out;
    std::uint32_t stride = 0;
    ASSERT_TRUE(ConvertToBgra(f, out, stride));
    EXPECT_EQ(static_cast<int>(out[0]), 0);
    EXPECT_EQ(static_cast<int>(out[4]), 255);
}

TEST(Converter, Nv12ToBgra) {
    const Frame f = MakeFrame(kFourCC_NV12, 2, 2, {16, 235, 16, 235, 128, 128});
    std::vector<std::uint8_t> out;
    std::uint32_t stride = 0;
    ASSERT_TRUE(ConvertToBgra(f, out, stride));
    EXPECT_EQ(out.size(), static_cast<std::size_t>(16));
    EXPECT_EQ(static_cast<int>(out[0]), 0);    // (0,0) black
    EXPECT_EQ(static_cast<int>(out[4]), 255);  // (1,0) white
    EXPECT_EQ(static_cast<int>(out[8]), 0);    // (0,1) black
    EXPECT_EQ(static_cast<int>(out[12]), 255); // (1,1) white
}

TEST(Converter, I420ToBgra) {
    const Frame f = MakeFrame(kFourCC_I420, 2, 2, {16, 235, 16, 235, 128, 128});
    std::vector<std::uint8_t> out;
    std::uint32_t stride = 0;
    ASSERT_TRUE(ConvertToBgra(f, out, stride));
    EXPECT_EQ(static_cast<int>(out[0]), 0);
    EXPECT_EQ(static_cast<int>(out[4]), 255);
    EXPECT_EQ(static_cast<int>(out[12]), 255);
}

TEST(Converter, Rgb24ToBgra) {
    // 2x1 RGB24, rows are DWORD aligned => stride 8.
    const Frame f = MakeFrame(kFourCC_RGB24, 2, 1, {0, 0, 255, 255, 255, 255, 0, 0});
    std::vector<std::uint8_t> out;
    std::uint32_t stride = 0;
    ASSERT_TRUE(ConvertToBgra(f, out, stride));
    EXPECT_EQ(static_cast<int>(out[0]), 0);    // B of red pixel
    EXPECT_EQ(static_cast<int>(out[2]), 255);  // R of red pixel
    EXPECT_EQ(static_cast<int>(out[4]), 255);  // white pixel
}

TEST(Converter, Rgb32ToBgra) {
    const Frame f = MakeFrame(kFourCC_RGB32, 2, 1, {10, 20, 30, 0, 255, 255, 255, 0});
    std::vector<std::uint8_t> out;
    std::uint32_t stride = 0;
    ASSERT_TRUE(ConvertToBgra(f, out, stride));
    EXPECT_EQ(static_cast<int>(out[0]), 10);
    EXPECT_EQ(static_cast<int>(out[3]), 255);  // X channel forced to opaque
}

TEST(Converter, BgraCopyAndRejects) {
    const Frame ok = MakeFrame(kFourCC_BGRA, 2, 1, {1, 2, 3, 4, 5, 6, 7, 8});
    std::vector<std::uint8_t> out;
    std::uint32_t stride = 0;
    ASSERT_TRUE(ConvertToBgra(ok, out, stride));
    EXPECT_EQ(static_cast<int>(out[5]), 6);

    // Truncated buffer must be rejected, never read out of bounds.
    const Frame truncated = MakeFrame(kFourCC_YUY2, 640, 480, {1, 2, 3});
    EXPECT_FALSE(ConvertToBgra(truncated, out, stride));

    const Frame bogus = MakeFrame(0xDEADBEEF, 2, 2, {0, 0, 0, 0});
    EXPECT_FALSE(ConvertToBgra(bogus, out, stride));
}

TEST(Converter, MjpegNeedsDecoder) {
    const Frame f = MakeFrame(kFourCC_MJPG, 64, 48, {0xFF, 0xD8, 0xFF, 0xE0});
    std::vector<std::uint8_t> out;
    std::uint32_t stride = 0;
    EXPECT_FALSE(ConvertToBgra(f, out, stride));  // no decoder registered

    ConverterOptions opts;
    opts.jpeg = [](const std::uint8_t*, std::size_t, std::vector<std::uint8_t>& buf,
                   std::uint32_t& w, std::uint32_t& h) {
        w = 4;
        h = 2;
        buf.assign(4 * 2 * 4, 255);
        return true;
    };
    ASSERT_TRUE(ConvertToBgra(f, out, stride, opts));
    EXPECT_EQ(stride, 16u);
    EXPECT_EQ(out.size(), static_cast<std::size_t>(32));
}
