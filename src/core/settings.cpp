// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/core/settings.hpp"

#include "fpv/core/types.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fpv {

static std::string Trim(std::string_view s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

static std::string LowerKey(std::string_view s) {
    std::string r(s);
    std::transform(r.begin(), r.end(), r.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return r;
}

std::string Ini::MakeKey(std::string_view section, std::string_view key) {
    return LowerKey(section) + "." + LowerKey(key);
}

Ini Ini::Parse(std::string_view text) {
    Ini ini;
    std::string section = "general";
    std::istringstream stream{std::string(text)};
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#') continue;
        if (trimmed.front() == '[' && trimmed.back() == ']') {
            section = Trim(trimmed.substr(1, trimmed.size() - 2));
            continue;
        }
        const auto eq = trimmed.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = Trim(trimmed.substr(0, eq));
        std::string value = Trim(trimmed.substr(eq + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
            value = value.substr(1, value.size() - 2);
        }
        if (!key.empty()) ini.Set(section, key, std::move(value));
    }
    return ini;
}

std::string Ini::Serialize() const {
    std::ostringstream out;
    std::vector<std::string> seen;
    for (const auto& [k, v] : entries_) {
        const auto dot = k.find('.');
        const std::string section = k.substr(0, dot);
        if (std::find(seen.begin(), seen.end(), section) != seen.end()) continue;
        seen.push_back(section);
        out << '[' << section << "]\n";
        for (const auto& [k2, v2] : entries_) {
            if (k2.substr(0, k2.find('.')) != section) continue;
            out << k2.substr(k2.find('.') + 1) << " = " << v2 << '\n';
        }
        out << '\n';
    }
    return out.str();
}

std::string Ini::Get(std::string_view section, std::string_view key,
                     std::string_view fallback) const {
    const std::string k = MakeKey(section, key);
    for (const auto& e : entries_) {
        if (e.first == k) return e.second;
    }
    return std::string(fallback);
}

int Ini::GetInt(std::string_view section, std::string_view key, int fallback) const {
    const std::string v = Get(section, key, "");
    if (v.empty()) return fallback;
    char* end = nullptr;
    const long n = std::strtol(v.c_str(), &end, 10);
    return end == v.c_str() ? fallback : static_cast<int>(n);
}

bool Ini::GetBool(std::string_view section, std::string_view key, bool fallback) const {
    const std::string v = LowerKey(Get(section, key, ""));
    if (v == "1" || v == "true" || v == "yes" || v == "on") return true;
    if (v == "0" || v == "false" || v == "no" || v == "off") return false;
    return fallback;
}

void Ini::Set(std::string_view section, std::string_view key, std::string value) {
    const std::string k = MakeKey(section, key);
    for (auto& e : entries_) {
        if (e.first == k) {
            e.second = std::move(value);
            return;
        }
    }
    entries_.emplace_back(k, std::move(value));
}

void Ini::SetInt(std::string_view section, std::string_view key, int value) {
    Set(section, key, std::to_string(value));
}

void Ini::SetBool(std::string_view section, std::string_view key, bool value) {
    Set(section, key, value ? "true" : "false");
}

Settings Settings::FromIni(std::string_view text) {
    const Ini ini = Ini::Parse(text);
    Settings s;
    s.deviceId = ini.Get("device", "id", "");
    s.backend = CaptureBackendFromString(ini.Get("device", "backend", "auto"));
    s.standard = VideoStandardFromString(ini.Get("video", "standard", "auto"));
    s.width = static_cast<std::uint32_t>(ini.GetInt("video", "width", 0));
    s.height = static_cast<std::uint32_t>(ini.GetInt("video", "height", 0));
    s.bufferFrames = static_cast<std::uint32_t>(
        std::clamp(ini.GetInt("video", "buffer_frames", 2), 1, 8));
    s.mirror = ini.GetBool("video", "mirror", false);
    s.rotation = std::clamp(ini.GetInt("video", "rotation", 0), 0, 270);
    if (s.rotation % 90 != 0) s.rotation = 0;
    s.sideBySide = ini.GetBool("video", "side_by_side", false);
    s.language = LanguageFromCode(ini.Get("ui", "language", "ru").c_str());
    s.fullscreen = ini.GetBool("ui", "fullscreen", false);
    s.alwaysOnTop = ini.GetBool("ui", "always_on_top", false);
    s.showOsd = ini.GetBool("ui", "show_osd", true);
    s.recordDir = ini.Get("record", "folder", "");
    s.recordAudio = ini.GetBool("record", "audio", true);
    s.bitrateKbps = static_cast<std::uint32_t>(
        std::clamp(ini.GetInt("record", "bitrate_kbps", 6000), 500, 50000));
    s.logLevel = ini.Get("log", "level", "info");
    return s;
}

std::string Settings::ToIni() const {
    Ini ini;
    ini.Set("device", "id", deviceId);
    ini.Set("device", "backend", std::string(ToString(backend)));
    ini.Set("video", "standard", std::string(ToString(standard)));
    ini.SetInt("video", "width", static_cast<int>(width));
    ini.SetInt("video", "height", static_cast<int>(height));
    ini.SetInt("video", "buffer_frames", static_cast<int>(bufferFrames));
    ini.SetBool("video", "mirror", mirror);
    ini.SetInt("video", "rotation", rotation);
    ini.SetBool("video", "side_by_side", sideBySide);
    ini.Set("ui", "language", std::string(LanguageCode(language)));
    ini.SetBool("ui", "fullscreen", fullscreen);
    ini.SetBool("ui", "always_on_top", alwaysOnTop);
    ini.SetBool("ui", "show_osd", showOsd);
    ini.Set("record", "folder", recordDir);
    ini.SetBool("record", "audio", recordAudio);
    ini.SetInt("record", "bitrate_kbps", static_cast<int>(bitrateKbps));
    ini.Set("log", "level", logLevel);
    return "; fpv-analog-receiver settings. UTF-8. Delete this file to reset.\n\n" +
           ini.Serialize();
}

Settings Settings::Load(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    return FromIni(ss.str());
}

bool Settings::Save(const std::string& path) const {
    std::error_code ec;
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    const std::string text = ToIni();
    f.write(text.data(), static_cast<std::streamsize>(text.size()));
    return f.good();
}

}  // namespace fpv
