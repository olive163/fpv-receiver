// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdarg>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace fpv {

enum class LogLevel : std::uint8_t { Debug = 0, Info, Warn, Error, Off };

LogLevel LogLevelFromString(std::string_view s) noexcept;
const char* LogLevelToString(LogLevel l) noexcept;

class Logger {
public:
    static Logger& Instance();

    /// Creates/overwrites `path`. Empty path => no file, console only.
    void Init(std::string path, LogLevel level, bool console);
    void Write(LogLevel level, const char* component, const char* fmt, ...);
    void Shutdown();

    [[nodiscard]] LogLevel Level() const noexcept { return level_; }
    [[nodiscard]] const std::string& Path() const noexcept { return path_; }
    /// Last N lines, newest last (used by the in-app log panel).
    [[nodiscard]] std::vector<std::string> Tail(std::size_t n) const;

private:
    Logger() = default;
    mutable std::mutex mutex_;
    std::ofstream file_;
    std::vector<std::string> history_;
    std::string path_;
    LogLevel level_ = LogLevel::Info;
    bool console_ = true;
};

}  // namespace fpv

#define FPV_LOGD(...) ::fpv::Logger::Instance().Write(::fpv::LogLevel::Debug, "app", __VA_ARGS__)
#define FPV_LOGI(...) ::fpv::Logger::Instance().Write(::fpv::LogLevel::Info, "app", __VA_ARGS__)
#define FPV_LOGW(...) ::fpv::Logger::Instance().Write(::fpv::LogLevel::Warn, "app", __VA_ARGS__)
#define FPV_LOGE(...) ::fpv::Logger::Instance().Write(::fpv::LogLevel::Error, "app", __VA_ARGS__)
#define FPV_LOGD_C(component, ...) \
    ::fpv::Logger::Instance().Write(::fpv::LogLevel::Debug, component, __VA_ARGS__)
#define FPV_LOGI_C(component, ...) \
    ::fpv::Logger::Instance().Write(::fpv::LogLevel::Info, component, __VA_ARGS__)
#define FPV_LOGW_C(component, ...) \
    ::fpv::Logger::Instance().Write(::fpv::LogLevel::Warn, component, __VA_ARGS__)
#define FPV_LOGE_C(component, ...) \
    ::fpv::Logger::Instance().Write(::fpv::LogLevel::Error, component, __VA_ARGS__)
