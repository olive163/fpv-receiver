// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/cli.hpp"
#include "fpv/core/frame_converter.hpp"
#include "fpv/core/frame_queue.hpp"
#include "fpv/core/hotkeys.hpp"
#include "fpv/core/settings.hpp"
#include "fpv/core/source_selector.hpp"
#include "fpv/platform/iwindow.hpp"
#include "fpv/platform/services.hpp"
#include "fpv/render/irenderer.hpp"
#include "fpv/ui/iui.hpp"
#include "fpv/video/irecorder.hpp"
#include "fpv/video/ivideo_source.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fpv {

/// Platform-independent orchestration. The exact same file builds on Windows
/// (real MF/DirectShow/D3D11 services) and on Linux (headless mock services),
/// which is how CI verifies the pipeline without a GPU or a capture card.
class Application {
public:
    int Run(const CliOptions& cli);

private:
    bool OpenSource(const std::string& id);
    void RefreshDevices();
    void HandleAction(Action action);
    void ApplyCommands(const UiCommands& cmds);
    void ApplySettings();
    void ToggleRecording();
    void EnsureRecording(std::uint32_t width, std::uint32_t height);
    void TakeScreenshot();
    [[nodiscard]] UiState MakeState() const;
    void PrintDevices();

    CliOptions cli_;
    const PlatformServices* services_ = nullptr;
    Settings settings_;
    SourceSelector selector_;
    HotkeyMap hotkeys_;
    FrameFormat forcedFormat_;

    std::unique_ptr<FrameQueue> queue_;
    VideoSourcePtr source_;
    RecorderPtr recorder_;
    RendererPtr renderer_;
    WindowPtr window_;
    UiPtr ui_;
    JpegDecoder jpegDecoder_;

    std::vector<std::uint8_t> bgra_;
    std::uint32_t bgraStride_ = 0;
    FrameFormat lastFormat_;

    std::string root_;
    std::string settingsPath_;
    std::string status_;
    std::string recordPath_;

    bool running_ = false;
    bool pendingRecord_ = false;
    bool hardwareH264_ = false;
    std::uint64_t framesRendered_ = 0;
    std::uint64_t fpsFrames_ = 0;
    double fps_ = 0.0;
};

}  // namespace fpv
