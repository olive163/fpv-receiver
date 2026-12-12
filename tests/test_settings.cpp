// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/core/settings.hpp"

using namespace fpv;

TEST(Ini, ParseAndQuery) {
    const Ini ini = Ini::Parse(
        "; comment\n"
        "# another comment\n"
        "[device]\n"
        "  id = mock:0  \n"
        "backend = dshow\n"
        "\n"
        "[ui]\n"
        "language = en\n"
        "fullscreen = true\n"
        "show_osd = off\n"
        "quoted = \"value with spaces\"\n");
    EXPECT_EQ(ini.Get("device", "id"), std::string("mock:0"));
    EXPECT_EQ(ini.Get("device", "backend"), std::string("dshow"));
    EXPECT_EQ(ini.Get("ui", "language"), std::string("en"));
    EXPECT_TRUE(ini.GetBool("ui", "fullscreen", false));
    EXPECT_FALSE(ini.GetBool("ui", "show_osd", true));
    EXPECT_EQ(ini.Get("ui", "quoted"), std::string("value with spaces"));
    EXPECT_EQ(ini.Get("ui", "missing", "fallback"), std::string("fallback"));
    EXPECT_EQ(ini.GetInt("ui", "language", -1), -1);  // not a number -> fallback
}

TEST(Ini, SerializationRoundTrip) {
    Ini ini;
    ini.Set("video", "standard", "PAL");
    ini.SetInt("video", "buffer_frames", 3);
    ini.SetBool("video", "mirror", true);
    ini.Set("video", "standard", "NTSC");  // overwrite in place

    const Ini parsed = Ini::Parse(ini.Serialize());
    EXPECT_EQ(parsed.Get("video", "standard"), std::string("NTSC"));
    EXPECT_EQ(parsed.GetInt("video", "buffer_frames", 0), 3);
    EXPECT_TRUE(parsed.GetBool("video", "mirror", false));
}

TEST(Settings, FromIniAppliesDefaultsAndClamps) {
    const Settings def = Settings::FromIni("");
    EXPECT_TRUE(def.backend == CaptureBackend::Auto);
    EXPECT_TRUE(def.standard == VideoStandard::Auto);
    EXPECT_EQ(def.bufferFrames, 2u);
    EXPECT_TRUE(def.language == Language::Russian);
    EXPECT_EQ(def.bitrateKbps, 6000u);

    const Settings s = Settings::FromIni(
        "[device]\n"
        "id = mf:cam\n"
        "backend = directshow\n"
        "[video]\n"
        "standard = secam\n"
        "width = 720\n"
        "height = 576\n"
        "buffer_frames = 999\n"
        "rotation = 45\n"
        "mirror = yes\n"
        "[ui]\n"
        "language = en\n"
        "[record]\n"
        "bitrate_kbps = 100\n"
        "[log]\n"
        "level = debug\n");
    EXPECT_EQ(s.deviceId, std::string("mf:cam"));
    EXPECT_TRUE(s.backend == CaptureBackend::DirectShow);
    EXPECT_TRUE(s.standard == VideoStandard::SECAM);
    EXPECT_EQ(s.width, 720u);
    EXPECT_EQ(s.height, 576u);
    EXPECT_EQ(s.bufferFrames, 8u);     // clamped to 1..8
    EXPECT_EQ(s.rotation, 0);          // 45 is not a valid rotation
    EXPECT_TRUE(s.mirror);
    EXPECT_TRUE(s.language == Language::English);
    EXPECT_EQ(s.bitrateKbps, 500u);    // clamped to 500..50000
    EXPECT_EQ(s.logLevel, std::string("debug"));
}

TEST(Settings, ToIniRoundTrip) {
    Settings s;
    s.deviceId = "dshow:cam";
    s.backend = CaptureBackend::DirectShow;
    s.standard = VideoStandard::PAL;
    s.width = 720;
    s.height = 576;
    s.bufferFrames = 1;
    s.mirror = true;
    s.rotation = 270;
    s.sideBySide = true;
    s.language = Language::English;
    s.fullscreen = true;
    s.alwaysOnTop = true;
    s.showOsd = false;
    s.recordDir = "D:/fpv-rec";
    s.recordAudio = false;
    s.bitrateKbps = 12000;
    s.logLevel = "warn";

    const Settings back = Settings::FromIni(s.ToIni());
    EXPECT_EQ(back.deviceId, s.deviceId);
    EXPECT_TRUE(back.backend == s.backend);
    EXPECT_TRUE(back.standard == s.standard);
    EXPECT_EQ(back.width, s.width);
    EXPECT_EQ(back.height, s.height);
    EXPECT_EQ(back.bufferFrames, s.bufferFrames);
    EXPECT_TRUE(back.mirror);
    EXPECT_EQ(back.rotation, 270);
    EXPECT_TRUE(back.sideBySide);
    EXPECT_TRUE(back.language == Language::English);
    EXPECT_TRUE(back.fullscreen);
    EXPECT_TRUE(back.alwaysOnTop);
    EXPECT_FALSE(back.showOsd);
    EXPECT_EQ(back.recordDir, s.recordDir);
    EXPECT_FALSE(back.recordAudio);
    EXPECT_EQ(back.bitrateKbps, s.bitrateKbps);
    EXPECT_EQ(back.logLevel, s.logLevel);
}

TEST(Settings, LanguageParsing) {
    EXPECT_TRUE(LanguageFromCode("en") == Language::English);
    EXPECT_TRUE(LanguageFromCode("EN") == Language::English);
    EXPECT_TRUE(LanguageFromCode("ru") == Language::Russian);
    EXPECT_TRUE(LanguageFromCode(nullptr) == Language::Russian);
    EXPECT_STREQ(LanguageCode(Language::English), "en");
    EXPECT_STREQ(LanguageCode(Language::Russian), "ru");
}
