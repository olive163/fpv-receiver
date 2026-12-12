// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/hotkeys.hpp"
#include "fpv/core/settings.hpp"
#include "fpv/core/types.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fpv {

/// Everything the UI needs. It never touches capture code directly: changes are
/// returned as commands and applied by Application on the next tick.
struct UiState {
    std::vector<SourceDescriptor> sources;
    std::string selectedId;
    FrameFormat activeFormat;
    VideoStandard standard = VideoStandard::Auto;
    double fps = 0.0;
    float signal = -1.0f;          ///< negative = not available
    std::uint64_t framesRendered = 0;
    std::uint64_t framesDropped = 0;
    bool recording = false;
    std::string recordPath;
    std::string status;
    std::vector<std::string> logTail;
    Settings settings;
    bool sdrStreamingAvailable = false;
    bool hardwareH264 = false;
    bool sdrBuild = false;
};

struct UiCommands {
    Action action = Action::None;  ///< hotkey pressed inside the UI
    std::string selectSourceId;    ///< user clicked another device
    bool refreshDevices = false;
    bool browseFolder = false;     ///< open the shell folder picker
    bool settingsChanged = false;
    Settings settings;             ///< applied when settingsChanged == true
};

class IUi {
public:
    virtual ~IUi() = default;
    virtual void Init() = 0;
    virtual void Draw(const UiState& state, UiCommands& out) = 0;
    virtual void Shutdown() = 0;
};

using UiPtr = std::unique_ptr<IUi>;

}  // namespace fpv
