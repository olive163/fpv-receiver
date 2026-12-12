// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/hotkeys.hpp"

#include <memory>
#include <string>
#include <vector>

namespace fpv {

enum class InputType : std::uint8_t { Key, Resize, Close, DeviceChange };

struct InputEvent {
    InputType type = InputType::Key;
    KeyEvent key;
    int width = 0;
    int height = 0;
};

struct WindowConfig {
    int width = 1280;
    int height = 720;
    std::string title = "FPV Analog Receiver";
    bool fullscreen = false;
    bool alwaysOnTop = false;
};

class IPlatformWindow {
public:
    virtual ~IPlatformWindow() = default;
    virtual bool Create(const WindowConfig& config) = 0;
    virtual void PollEvents() = 0;
    [[nodiscard]] virtual std::vector<InputEvent> TakeEvents() = 0;
    [[nodiscard]] virtual bool ShouldClose() const = 0;
    virtual void GetSize(int& width, int& height) const = 0;
    virtual void SetFullscreen(bool on) = 0;
    [[nodiscard]] virtual bool IsFullscreen() const = 0;
    virtual void SetAlwaysOnTop(bool on) = 0;
    virtual void SetTitle(const std::string& title) = 0;
    [[nodiscard]] virtual void* NativeHandle() const = 0;
    /// Shell folder picker; returns false on cancel. No admin rights needed.
    [[nodiscard]] virtual bool PickFolder(std::string& outPath) = 0;
};

using WindowPtr = std::unique_ptr<IPlatformWindow>;

}  // namespace fpv
