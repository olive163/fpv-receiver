// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fpv {

/// Platform-neutral virtual key codes (Win32 VK_* values, but usable anywhere).
namespace vk {
inline constexpr int F5 = 0x74;
inline constexpr int F9 = 0x78;
inline constexpr int F11 = 0x7A;
inline constexpr int F12 = 0x7B;
inline constexpr int R = 0x52;
inline constexpr int S = 0x53;
inline constexpr int Tab = 0x09;
inline constexpr int O = 0x4F;
inline constexpr int T = 0x54;
inline constexpr int Escape = 0x1B;
inline constexpr int Space = 0x20;
}  // namespace vk

enum class Action : std::uint8_t {
    None = 0,
    ToggleFullscreen,
    ToggleRecord,
    Screenshot,
    NextSource,
    PrevSource,
    ToggleOsd,
    ToggleAlwaysOnTop,
    RefreshDevices,
    Quit
};

struct KeyEvent {
    int key = 0;
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
};

struct HotkeyBinding {
    std::string combo;  ///< e.g. "CTRL+R", "F11", "ALT+SHIFT+S"
    Action action = Action::None;
};

/// Parses and matches bindings. Unknown modifiers are ignored, not fatal.
class HotkeyMap {
public:
    HotkeyMap();
    [[nodiscard]] Action Match(const KeyEvent& e) const noexcept;
    [[nodiscard]] const std::vector<HotkeyBinding>& Bindings() const noexcept {
        return bindings_;
    }
    static bool ParseCombo(std::string_view combo, KeyEvent& out) noexcept;

private:
    std::vector<KeyEvent> keys_;
    std::vector<Action> actions_;
    std::vector<HotkeyBinding> bindings_;
};

}  // namespace fpv
