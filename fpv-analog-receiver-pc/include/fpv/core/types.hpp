// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fpv {

/// Analogue colour standard. Auto means "use whatever the device reports".
enum class VideoStandard : std::uint8_t { Auto = 0, PAL, NTSC, SECAM, Unknown };

/// Physical/logical origin of a video source.
enum class SourceKind : std::uint8_t {
    Unknown = 0,
    MediaFoundation,  ///< UVC / MF video capture
    DirectShow,       ///< same device, legacy filter graph (EasyCap fallback)
    RtlSdr,           ///< RTL2832U I/Q stream
    Mock              ///< built-in colour-bar generator (demo / CI / tests)
};

/// Preferred enumeration backend. Auto = Media Foundation first, then DirectShow.
enum class CaptureBackend : std::uint8_t { Auto = 0, MediaFoundation, DirectShow, Mock };

/// Pixel layout of a raw frame as delivered by a capture backend.
enum class PixelFormat : std::uint8_t {
    Unknown = 0,
    RGB24,
    RGB32,
    BGRA,
    YUY2,
    UYVY,
    NV12,
    I420,
    YV12,
    MJPEG
};

struct Rational {
    std::int32_t num = 0;
    std::int32_t den = 1;

    [[nodiscard]] double ToDouble() const noexcept {
        return den != 0 ? static_cast<double>(num) / static_cast<double>(den) : 0.0;
    }
    [[nodiscard]] bool Valid() const noexcept { return num > 0 && den > 0; }
    bool operator==(const Rational&) const = default;
};

struct FrameFormat {
    std::uint32_t fourcc = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Rational fps;

    [[nodiscard]] bool Valid() const noexcept { return fourcc != 0 && width != 0 && height != 0; }
    [[nodiscard]] std::string ToString() const;
    bool operator==(const FrameFormat&) const = default;
};

/// One entry in the device list shown in the UI.
struct SourceDescriptor {
    std::string id;             ///< stable id: "mf:<link>", "dshow:<path>", "sdr:<index>", "mock:0"
    std::string displayName;    ///< human readable, e.g. "USB Video Device (Media Foundation)"
    std::string symbolicLink;   ///< Windows device path; used for physical-device grouping
    std::string driverNote;     ///< e.g. "WinUSB driver required" / "AC97 audio chip"
    SourceKind kind = SourceKind::Unknown;
    std::vector<FrameFormat> formats;
    bool hasAudio = false;
    bool supportsStandardSwitch = false;  ///< supports IAMAnalogVideoDecoder::put_TVFormat
    int sdrIndex = -1;

    [[nodiscard]] bool Valid() const noexcept { return !id.empty(); }
    bool operator==(const SourceDescriptor& o) const noexcept { return id == o.id; }
};

/// A single captured frame. data is tightly packed unless stride overrides it.
struct Frame {
    FrameFormat format;
    std::vector<std::uint8_t> data;
    std::uint32_t stride = 0;  ///< bytes per row; 0 => derive from format
    std::int64_t timestampUs = 0;
    std::uint64_t sequence = 0;
    bool keyFrame = true;

    [[nodiscard]] bool Empty() const noexcept { return data.empty(); }
};

const char* ToString(VideoStandard v) noexcept;
const char* ToString(SourceKind v) noexcept;
const char* ToString(CaptureBackend v) noexcept;
const char* ToString(PixelFormat v) noexcept;
std::string_view VideoStandardShort(VideoStandard v) noexcept;
VideoStandard VideoStandardFromString(std::string_view s) noexcept;
CaptureBackend CaptureBackendFromString(std::string_view s) noexcept;

}  // namespace fpv
