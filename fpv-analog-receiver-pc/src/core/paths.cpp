// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/platform/services.hpp"

#include "fpv/video/irecorder.hpp"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#else
#include <unistd.h>
#endif

namespace fpv {

namespace {

#ifdef _WIN32
std::string ToUtf8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 1 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}

bool Writable(const std::filesystem::path& dir) {
    std::error_code ec;
    const auto probe = dir / ".fpv_write_test";
    {
        std::ofstream f(probe, std::ios::binary);
        if (!f) return false;
    }
    std::filesystem::remove(probe, ec);
    return true;
}
#endif  // _WIN32

}  // namespace

std::string PortableRoot() {
#ifdef _WIN32
    wchar_t module[MAX_PATH * 4]{};
    const DWORD n = GetModuleFileNameW(nullptr, module, static_cast<DWORD>(std::size(module)));
    std::filesystem::path dir;
    if (n > 0) dir = std::filesystem::path(std::wstring(module, n)).parent_path();
    else dir = std::filesystem::current_path();
    if (Writable(dir)) return ToUtf8(dir.wstring());

    // Unpacked into a protected location (e.g. Program Files): stay portable but
    // keep user data under %LOCALAPPDATA%. No installer, no admin rights.
    wchar_t* local = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) {
        std::filesystem::path fallback = std::filesystem::path(local) / L"FPVAnalogReceiver";
        CoTaskMemFree(local);
        std::error_code ec;
        std::filesystem::create_directories(fallback, ec);
        return ToUtf8(fallback.wstring());
    }
    return ToUtf8(std::filesystem::temp_directory_path().wstring());
#else
    char buf[4096];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        return std::filesystem::path(buf).parent_path().string();
    }
    return std::filesystem::current_path().string();
#endif
}

std::string MakeRecordingPath(const std::string& folder) {
    std::error_code ec;
    std::filesystem::path base = folder.empty()
                                     ? std::filesystem::path(PortableRoot()) / "recordings"
                                     : std::filesystem::path(folder);
    std::filesystem::create_directories(base, ec);

    const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "fpv_%Y%m%d_%H%M%S", &tm);

    std::filesystem::path out = base / (std::string(stamp) + ".mp4");
    for (int i = 2; std::filesystem::exists(out); ++i) {
        out = base / (std::string(stamp) + "_" + std::to_string(i) + ".mp4");
    }
    return out.string();
}

}  // namespace fpv
