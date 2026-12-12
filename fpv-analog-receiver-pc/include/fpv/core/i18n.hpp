// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

namespace fpv {

enum class Language : std::uint8_t { Russian = 0, English };

/// All UI strings. Keep both tables in sync (a unit test enforces this).
enum class Str : std::size_t {
    AppTitle,
    TabDevices,
    TabVideo,
    TabRecord,
    TabAbout,
    Sources,
    Refresh,
    NoDevices,
    NoDevicesHint,
    Backend,
    Auto,
    MediaFoundation,
    DirectShow,
    Resolution,
    DeviceDefault,
    VideoStandard,
    Start,
    Stop,
    Recording,
    RecordStart,
    RecordStop,
    RecordFolder,
    Browse,
    BufferFrames,
    Mirror,
    Rotation,
    SideBySide,
    Fullscreen,
    AlwaysOnTop,
    ShowOsd,
    LanguageLabel,
    Hotkeys,
    HotkeyFullscreen,
    HotkeyRecord,
    HotkeyScreenshot,
    HotkeyNextSource,
    Screenshot,
    Signal,
    Fps,
    StatusConnected,
    StatusDisconnected,
    StatusOpening,
    StatusError,
    NotAvailable,
    StandardSwitchHint,
    SdrNotBuilt,
    SdrWinUsb,
    IqDump,
    CpuWarning,
    AboutText,
    Quit,
    Size
};

const char* Tr(Str id, Language lang) noexcept;
const char* LanguageCode(Language lang) noexcept;
Language LanguageFromCode(const char* code) noexcept;
constexpr std::size_t StrCount() noexcept { return static_cast<std::size_t>(Str::Size); }

}  // namespace fpv
