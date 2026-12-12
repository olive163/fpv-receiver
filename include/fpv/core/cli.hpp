// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace fpv {

struct CliOptions {
    bool help = false;
    bool version = false;
    bool demo = false;             ///< use the built-in colour-bar source
    bool headless = false;         ///< no window (CI / diagnostics)
    bool listDevices = false;      ///< print the device list and exit
    bool noConfig = false;         ///< do not read or write settings.ini
    std::uint32_t maxFrames = 0;   ///< 0 = unlimited; --frames=N stops after N frames
    std::string logLevel;  ///< empty = use the value from settings.ini
    std::string settingsPath;
    std::string iqDumpPath;        ///< --dump-iq=<path> writes raw RTL-SDR I/Q
    std::string format;            ///< --format=YUY2:720x576@25
    std::string deviceId;          ///< --device=<id>
    std::vector<std::string> errors;
};

CliOptions ParseCommandLine(int argc, const char* const* argv);
#ifdef _WIN32
CliOptions ParseCommandLineWide(int argc, const wchar_t* const* argv);
#endif
std::string UsageText();

}  // namespace fpv
