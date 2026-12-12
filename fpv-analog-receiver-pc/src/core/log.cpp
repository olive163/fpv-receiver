// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/core/log.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fpv {

LogLevel LogLevelFromString(std::string_view s) noexcept {
    std::string v(s);
    std::transform(v.begin(), v.end(), v.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (v == "debug" || v == "trace") return LogLevel::Debug;
    if (v == "info") return LogLevel::Info;
    if (v == "warn" || v == "warning") return LogLevel::Warn;
    if (v == "error") return LogLevel::Error;
    if (v == "off" || v == "none") return LogLevel::Off;
    return LogLevel::Info;
}

const char* LogLevelToString(LogLevel l) noexcept {
    switch (l) {
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info: return "INFO ";
        case LogLevel::Warn: return "WARN ";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Off: return "OFF  ";
    }
    return "INFO ";
}

Logger& Logger::Instance() {
    static Logger instance;
    return instance;
}

void Logger::Init(std::string path, LogLevel level, bool console) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_.is_open()) file_.close();
    path_ = std::move(path);
    level_ = level;
    console_ = console;
    history_.clear();
    if (!path_.empty()) {
        file_.open(path_, std::ios::out | std::ios::trunc);
        if (!file_ && console_) {
            std::fprintf(stderr, "[fpv] cannot create log file: %s\n", path_.c_str());
        }
    }
}

void Logger::Write(LogLevel level, const char* component, const char* fmt, ...) {
    if (level < level_ || level_ == LogLevel::Off) return;

    char message[2048];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);

    const auto now = std::chrono::system_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now.time_since_epoch()) % 1000;
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char stamp[32];
    std::snprintf(stamp, sizeof(stamp), "%02d:%02d:%02d.%03d", tm.tm_hour, tm.tm_min,
                  tm.tm_sec, static_cast<int>(ms.count()));

    char line[2304];
    std::snprintf(line, sizeof(line), "[%s] [%s] [%s] %s", stamp, LogLevelToString(level),
                  component ? component : "app", message);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        history_.emplace_back(line);
        if (history_.size() > 500) history_.erase(history_.begin());
        if (file_.is_open()) {
            file_ << line << '\n';
            file_.flush();
        }
    }
    if (console_) std::fprintf(stderr, "%s\n", line);
#ifdef _WIN32
    OutputDebugStringA(line);
    OutputDebugStringA("\n");
#endif
}

void Logger::Shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_.is_open()) file_.close();
}

std::vector<std::string> Logger::Tail(std::size_t n) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (n >= history_.size()) return history_;
    return std::vector<std::string>(history_.end() - static_cast<std::ptrdiff_t>(n),
                                    history_.end());
}

}  // namespace fpv
