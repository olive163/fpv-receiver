// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/platform/factories.hpp"

namespace fpv {
namespace {

/// Window-less platform used by --headless and by the Linux verification build.
class MockWindow final : public IPlatformWindow {
public:
    bool Create(const WindowConfig& config) override {
        config_ = config;
        return true;
    }
    void PollEvents() override {}
    [[nodiscard]] std::vector<InputEvent> TakeEvents() override { return {}; }
    [[nodiscard]] bool ShouldClose() const override { return false; }
    void GetSize(int& width, int& height) const override {
        width = config_.width;
        height = config_.height;
    }
    void SetFullscreen(bool on) override { config_.fullscreen = on; }
    [[nodiscard]] bool IsFullscreen() const override { return config_.fullscreen; }
    void SetAlwaysOnTop(bool on) override { config_.alwaysOnTop = on; }
    void SetTitle(const std::string& title) override { config_.title = title; }
    [[nodiscard]] void* NativeHandle() const override { return nullptr; }
    [[nodiscard]] bool PickFolder(std::string&) override { return false; }

private:
    WindowConfig config_{};
};

}  // namespace

WindowPtr CreateMockWindow() { return std::make_unique<MockWindow>(); }

}  // namespace fpv
