// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/i18n.hpp"
#include "fpv/core/types.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace fpv {

/// Minimal INI reader/writer. Deliberately dependency-free: shipping a JSON
/// parser just to store 20 keys is not worth the binary size.
class Ini {
public:
    static Ini Parse(std::string_view text);
    [[nodiscard]] std::string Serialize() const;

    [[nodiscard]] std::string Get(std::string_view section, std::string_view key,
                                  std::string_view fallback = {}) const;
    [[nodiscard]] int GetInt(std::string_view section, std::string_view key, int fallback) const;
    [[nodiscard]] bool GetBool(std::string_view section, std::string_view key,
                               bool fallback) const;
    void Set(std::string_view section, std::string_view key, std::string value);
    void SetInt(std::string_view section, std::string_view key, int value);
    void SetBool(std::string_view section, std::string_view key, bool value);

private:
    std::vector<std::pair<std::string, std::string>> entries_;  // "section.key" -> value
    static std::string MakeKey(std::string_view section, std::string_view key);
};

struct Settings {
    // [device]
    std::string deviceId;
    CaptureBackend backend = CaptureBackend::Auto;

    // [video]
    VideoStandard standard = VideoStandard::Auto;
    std::uint32_t width = 0;   ///< 0 = use the device default
    std::uint32_t height = 0;
    std::uint32_t bufferFrames = 2;  ///< 1 = lowest latency
    bool mirror = false;
    int rotation = 0;  ///< 0/90/180/270
    bool sideBySide = false;

    // [ui]
    Language language = Language::Russian;
    bool fullscreen = false;
    bool alwaysOnTop = false;
    bool showOsd = true;

    // [record]
    std::string recordDir;  ///< empty = <exe dir>/recordings
    bool recordAudio = true;
    std::uint32_t bitrateKbps = 6000;

    // [log]
    std::string logLevel = "info";

    static Settings FromIni(std::string_view text);
    [[nodiscard]] std::string ToIni() const;

    static Settings Load(const std::string& path);
    [[nodiscard]] bool Save(const std::string& path) const;
};

}  // namespace fpv
