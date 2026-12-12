// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/core/frame_format.hpp"

using namespace fpv;

TEST(FrameFormat, FourCCRoundTrip) {
    EXPECT_EQ(MakeFourCC("YUY2"), kFourCC_YUY2);
    EXPECT_EQ(MakeFourCC("MJPG"), kFourCC_MJPG);
    EXPECT_EQ(MakeFourCC("ab"), 0u);
    EXPECT_EQ(FourCCToString(kFourCC_YUY2), std::string("YUY2"));
    EXPECT_EQ(FourCCToString(kFourCC_RGB24), std::string("RGB24"));
    EXPECT_EQ(FourCCToString(kFourCC_RGB32), std::string("RGB32"));
    EXPECT_EQ(FourCCToString(0), std::string("NONE"));

    EXPECT_EQ(FourCCFromString("mjpg"), kFourCC_MJPG);
    EXPECT_EQ(FourCCFromString("yuyv"), kFourCC_YUY2);
    EXPECT_EQ(FourCCFromString("RGB24"), kFourCC_RGB24);
    EXPECT_EQ(FourCCFromString("nonsense"), 0u);
    // NV21 must NOT be silently accepted as NV12 (swapped chroma => wrong colours).
    EXPECT_TRUE(PixelFormatFromFourCC(FourCCFromString("NV21")) == PixelFormat::Unknown);
}

TEST(FrameFormat, PixelFormatMapping) {
    EXPECT_TRUE(PixelFormatFromFourCC(kFourCC_NV12) == PixelFormat::NV12);
    EXPECT_TRUE(PixelFormatFromFourCC(kFourCC_I420) == PixelFormat::I420);
    EXPECT_TRUE(PixelFormatFromFourCC(kFourCC_YV12) == PixelFormat::YV12);
    EXPECT_TRUE(PixelFormatFromFourCC(kFourCC_MJPG) == PixelFormat::MJPEG);
    EXPECT_TRUE(IsCompressed(PixelFormat::MJPEG));
    EXPECT_FALSE(IsCompressed(PixelFormat::YUY2));
    EXPECT_TRUE(IsPlanar(PixelFormat::NV12));
    EXPECT_TRUE(IsPlanar(PixelFormat::I420));
    EXPECT_FALSE(IsPlanar(PixelFormat::YUY2));
    EXPECT_TRUE(IsVariableSize(PixelFormat::MJPEG));
}

TEST(FrameFormat, StrideAndBytes) {
    const FrameFormat yuy2{kFourCC_YUY2, 640, 480, {25, 1}};
    EXPECT_EQ(DefaultStride(yuy2), 1280u);
    EXPECT_EQ(FrameBytes(yuy2), static_cast<std::size_t>(1280u * 480u));

    const FrameFormat rgb24{kFourCC_RGB24, 3, 2, {25, 1}};
    EXPECT_EQ(DefaultStride(rgb24), 12u);  // DWORD aligned rows

    const FrameFormat rgb32{kFourCC_RGB32, 7, 5, {25, 1}};
    EXPECT_EQ(DefaultStride(rgb32), 28u);
    EXPECT_EQ(FrameBytes(rgb32), static_cast<std::size_t>(28u * 5u));

    const FrameFormat nv12{kFourCC_NV12, 4, 4, {25, 1}};
    EXPECT_EQ(DefaultStride(nv12), 4u);
    EXPECT_EQ(FrameBytes(nv12), static_cast<std::size_t>(24u));  // 16 luma + 8 chroma
    EXPECT_EQ(PlaneOffset(nv12, 1), static_cast<std::size_t>(16u));
    EXPECT_EQ(PlaneOffset(nv12, 2), static_cast<std::size_t>(16u));  // NV12: interleaved

    const FrameFormat i420{kFourCC_I420, 4, 4, {25, 1}};
    EXPECT_EQ(FrameBytes(i420), static_cast<std::size_t>(24u));
    EXPECT_EQ(PlaneOffset(i420, 1), static_cast<std::size_t>(16u));
    EXPECT_EQ(PlaneOffset(i420, 2), static_cast<std::size_t>(20u));

    const FrameFormat mjpg{kFourCC_MJPG, 640, 480, {30, 1}};
    EXPECT_EQ(FrameBytes(mjpg), static_cast<std::size_t>(0u));
    EXPECT_EQ(DefaultStride(mjpg), 0u);
}

TEST(FrameFormat, ParseFormatString) {
    FrameFormat f;
    ASSERT_TRUE(ParseFormatString("YUY2:720x576@25", f));
    EXPECT_EQ(f.fourcc, kFourCC_YUY2);
    EXPECT_EQ(f.width, 720u);
    EXPECT_EQ(f.height, 576u);
    EXPECT_EQ(f.fps.num, 25);
    EXPECT_EQ(f.fps.den, 1);

    ASSERT_TRUE(ParseFormatString("640x480@29.97", f));  // fourcc optional
    EXPECT_EQ(f.fourcc, kFourCC_YUY2);
    EXPECT_EQ(f.fps.num, 30000);
    EXPECT_EQ(f.fps.den, 1001);

    ASSERT_TRUE(ParseFormatString("mjpg:1280x720", f));
    EXPECT_EQ(f.fourcc, kFourCC_MJPG);
    EXPECT_FALSE(f.fps.Valid());

    EXPECT_FALSE(ParseFormatString("garbage", f));
    EXPECT_FALSE(ParseFormatString("YUY2:0x480", f));
    EXPECT_FALSE(ParseFormatString("", f));
}

TEST(FrameFormat, SelectBestFormat) {
    const std::vector<FrameFormat> formats = {
        {kFourCC_MJPG, 640, 480, {30, 1}},
        {kFourCC_YUY2, 720, 576, {25, 1}},
        {kFourCC_NV12, 1280, 720, {30, 1}},
    };
    // Exact resolution match wins even when compressed (MJPG is a small penalty).
    EXPECT_EQ(SelectBestFormat(formats, 640, 480, 30.0), 0);
    EXPECT_EQ(SelectBestFormat(formats, 720, 576, 25.0), 1);
    // No preference -> largest raw frame, compressed last.
    EXPECT_EQ(SelectBestFormat(formats, 0, 0, 0.0), 2);
    // Nearby resolution beats a far one.
    EXPECT_EQ(SelectBestFormat(formats, 700, 560, 25.0), 1);
    EXPECT_EQ(SelectBestFormat({}, 640, 480, 25.0), -1);
}

TEST(FrameFormat, GuessStandardFromGeometry) {
    EXPECT_TRUE(GuessStandardFromGeometry(576, 25.0) == VideoStandard::PAL);
    EXPECT_TRUE(GuessStandardFromGeometry(625, 25.0) == VideoStandard::PAL);
    EXPECT_TRUE(GuessStandardFromGeometry(480, 29.97) == VideoStandard::NTSC);
    EXPECT_TRUE(GuessStandardFromGeometry(480, 30.0) == VideoStandard::NTSC);
    EXPECT_TRUE(GuessStandardFromGeometry(576, 0.0) == VideoStandard::PAL);
    EXPECT_TRUE(GuessStandardFromGeometry(480, 0.0) == VideoStandard::NTSC);
    EXPECT_TRUE(GuessStandardFromGeometry(720, 60.0) == VideoStandard::NTSC);
    // PAL and SECAM are geometrically identical: never guess SECAM.
    EXPECT_TRUE(GuessStandardFromGeometry(576, 25.0) != VideoStandard::SECAM);
    EXPECT_TRUE(GuessStandardFromGeometry(1234, 12.0) == VideoStandard::Unknown);
}
