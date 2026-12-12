// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/core/frame_format.hpp"
#include "fpv/core/log.hpp"
#include "fpv/core/types.hpp"

using namespace fpv;

TEST(Types, EnumRoundTrips) {
    EXPECT_STREQ(ToString(VideoStandard::PAL), "PAL");
    EXPECT_STREQ(ToString(SourceKind::MediaFoundation), "Media Foundation");
    EXPECT_STREQ(ToString(CaptureBackend::DirectShow), "DirectShow");
    EXPECT_STREQ(ToString(PixelFormat::YUY2), "YUY2");

    EXPECT_TRUE(VideoStandardFromString("pal") == VideoStandard::PAL);
    EXPECT_TRUE(VideoStandardFromString("NTSC") == VideoStandard::NTSC);
    EXPECT_TRUE(VideoStandardFromString("secam") == VideoStandard::SECAM);
    EXPECT_TRUE(VideoStandardFromString("whatever") == VideoStandard::Auto);

    EXPECT_TRUE(CaptureBackendFromString("mf") == CaptureBackend::MediaFoundation);
    EXPECT_TRUE(CaptureBackendFromString("DirectShow") == CaptureBackend::DirectShow);
    EXPECT_TRUE(CaptureBackendFromString("demo") == CaptureBackend::Mock);
    EXPECT_TRUE(CaptureBackendFromString("auto") == CaptureBackend::Auto);

    EXPECT_EQ(VideoStandardShort(VideoStandard::PAL), std::string_view("PAL"));
    EXPECT_EQ(VideoStandardShort(VideoStandard::Auto), std::string_view("AUTO"));
}

TEST(Types, FrameFormatToString) {
    const FrameFormat f{kFourCC_YUY2, 720, 576, {25, 1}};
    EXPECT_EQ(f.ToString(), std::string("YUY2 720x576 @ 25.00"));
    EXPECT_TRUE(f.Valid());
    EXPECT_FALSE(FrameFormat{}.Valid());
}

TEST(Types, SourceDescriptorEquality) {
    SourceDescriptor a;
    a.id = "mf:cam";
    SourceDescriptor b;
    b.id = "mf:cam";
    SourceDescriptor c;
    c.id = "dshow:cam";
    EXPECT_TRUE(a == b);
    EXPECT_FALSE(a == c);
}

TEST(Log, LevelParsing) {
    EXPECT_TRUE(LogLevelFromString("debug") == LogLevel::Debug);
    EXPECT_TRUE(LogLevelFromString("WARNING") == LogLevel::Warn);
    EXPECT_TRUE(LogLevelFromString("off") == LogLevel::Off);
    EXPECT_TRUE(LogLevelFromString("bogus") == LogLevel::Info);
    EXPECT_STREQ(LogLevelToString(LogLevel::Error), "ERROR");
}
