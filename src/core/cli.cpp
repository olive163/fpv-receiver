// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/core/cli.hpp"

#include "fpv/version.hpp"

#include <cstdlib>
#include <string_view>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fpv {

namespace {

bool StartsWith(std::string_view s, std::string_view prefix) noexcept {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

void Apply(CliOptions& o, std::string_view arg, std::string_view next, bool& consumeNext) {
    consumeNext = false;
    auto valueOf = [&](std::string_view key) -> std::string {
        if (StartsWith(arg, key) && arg.size() > key.size() && arg[key.size()] == '=') {
            return std::string(arg.substr(key.size() + 1));
        }
        return {};
    };

    if (arg == "--help" || arg == "-h") { o.help = true; return; }
    if (arg == "--version" || arg == "-V") { o.version = true; return; }
    if (arg == "--demo") { o.demo = true; return; }
    if (arg == "--headless") { o.headless = true; return; }
    if (arg == "--list-devices") { o.listDevices = true; return; }
    if (arg == "--no-config") { o.noConfig = true; return; }

    struct StrOpt { std::string_view flag; std::string* dest; };
    const StrOpt strOpts[] = {
        {"--log-level", &o.logLevel}, {"--settings", &o.settingsPath},
        {"--dump-iq", &o.iqDumpPath}, {"--format", &o.format},
        {"--device", &o.deviceId},
    };
    for (const auto& s : strOpts) {
        if (arg == s.flag) {
            if (next.empty()) { o.errors.emplace_back(std::string(arg) + " requires a value"); return; }
            *s.dest = std::string(next);
            consumeNext = true;
            return;
        }
        const std::string v = valueOf(s.flag);
        if (StartsWith(arg, s.flag) && (arg.size() > s.flag.size())) {
            *s.dest = v;
            return;
        }
    }

    if (arg == "--frames") {
        if (next.empty()) { o.errors.emplace_back("--frames requires a value"); return; }
        o.maxFrames = static_cast<std::uint32_t>(std::strtoul(std::string(next).c_str(), nullptr, 10));
        consumeNext = true;
        return;
    }
    if (StartsWith(arg, "--frames=")) {
        o.maxFrames = static_cast<std::uint32_t>(
            std::strtoul(std::string(arg.substr(9)).c_str(), nullptr, 10));
        return;
    }
    o.errors.push_back("unknown option: " + std::string(arg));
}

}  // namespace

CliOptions ParseCommandLine(int argc, const char* const* argv) {
    CliOptions o;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i] ? argv[i] : "";
        const std::string_view next = (i + 1 < argc && argv[i + 1]) ? argv[i + 1] : "";
        bool consume = false;
        Apply(o, arg, next, consume);
        if (consume) ++i;
    }
    return o;
}

#ifdef _WIN32
CliOptions ParseCommandLineWide(int argc, const wchar_t* const* argv) {
    std::vector<std::string> utf8;
    utf8.reserve(static_cast<std::size_t>(argc));
    for (int i = 0; i < argc; ++i) {
        const wchar_t* w = argv[i] ? argv[i] : L"";
        const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        std::string s(n > 1 ? n - 1 : 0, '\0');
        if (n > 1) {
            WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
        }
        utf8.push_back(std::move(s));
    }
    std::vector<const char*> ptrs;
    for (const auto& s : utf8) ptrs.push_back(s.c_str());
    return ParseCommandLine(static_cast<int>(ptrs.size()), ptrs.data());
}
#endif

std::string UsageText() {
    return
        "fpv-analog-receiver " FPV_VERSION_STRING "\n"
        "Usage: fpv-analog-receiver.exe [options]\n\n"
        "  --help                 Show this help\n"
        "  --version              Print version\n"
        "  --list-devices         Enumerate sources and exit\n"
        "  --demo                 Use the built-in colour-bar source\n"
        "  --headless             No window; render/decode pipeline only (CI)\n"
        "  --frames=N             Stop after N frames (with --demo/--headless)\n"
        "  --device=<id>          Start with this source id\n"
        "  --format=<spec>        Force format, e.g. YUY2:720x576@25\n"
        "  --log-level=<level>    debug | info | warn | error | off\n"
        "  --settings=<path>      Alternate settings.ini location\n"
        "  --no-config            Do not read/write settings.ini\n"
        "  --dump-iq=<path>       Write raw RTL-SDR I/Q samples for debugging\n\n"
        "Hotkeys: F11 fullscreen | Ctrl+R record | F12 screenshot | Tab next source\n"
        "         Shift+Tab prev | Ctrl+O OSD | Ctrl+T always-on-top | F5 refresh | Esc quit\n";
}

}  // namespace fpv
