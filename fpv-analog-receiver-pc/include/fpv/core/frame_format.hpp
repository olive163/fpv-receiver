// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/types.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace fpv {

// Uncompressed RGB subtypes in VIDEOINFOHEADER are stored as biCompression =
// BI_RGB (0) plus a bit count. We encode them as small integers so a FrameFormat
// stays a plain four 32-bit words structure that is easy to serialise and test.
inline constexpr std::uint32_t kFourCC_RGB24 = 0x00000018u;  ///< 24 bpp BI_RGB
inline constexpr std::uint32_t kFourCC_RGB32 = 0x00000020u;  ///< 32 bpp BI_RGB
inline constexpr std::uint32_t kFourCC_YUY2 = 0x32595559u;  ///< 'YUY2'
inline constexpr std::uint32_t kFourCC_UYVY = 0x59565955u;  ///< 'UYVY'
inline constexpr std::uint32_t kFourCC_NV12 = 0x3231564Eu;  ///< 'NV12'
inline constexpr std::uint32_t kFourCC_I420 = 0x30323449u;  ///< 'I420'
inline constexpr std::uint32_t kFourCC_YV12 = 0x32315659u;  ///< 'YV12'
inline constexpr std::uint32_t kFourCC_MJPG = 0x47504A4Du;  ///< 'MJPG'
inline constexpr std::uint32_t kFourCC_BGRA = 0x41524742u;  ///< 'BGRA'

/// Build a FOURCC from exactly four characters ("YUY2" -> 0x32595559).
[[nodiscard]] constexpr std::uint32_t MakeFourCC(std::string_view s) noexcept {
    if (s.size() < 4) return 0;
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(s[0])) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(s[1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(s[2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(s[3])) << 24);
}

/// Reverse of MakeFourCC. RGB24/RGB32 are printed with their friendly names.
[[nodiscard]] std::string FourCCToString(std::uint32_t fourcc);

/// Accepts "YUY2", "MJPG", "RGB24", "RGB32", "NV12", ... (case-insensitive).
[[nodiscard]] std::uint32_t FourCCFromString(std::string_view name) noexcept;

[[nodiscard]] PixelFormat PixelFormatFromFourCC(std::uint32_t fourcc) noexcept;
[[nodiscard]] std::uint32_t FourCCFromPixelFormat(PixelFormat f) noexcept;
[[nodiscard]] bool IsCompressed(PixelFormat f) noexcept;
[[nodiscard]] bool IsPlanar(PixelFormat f) noexcept;
[[nodiscard]] std::uint32_t BitsPerPixel(PixelFormat f) noexcept;

/// Default row pitch in bytes (DWORD aligned for RGB24, as DirectShow requires).
[[nodiscard]] std::uint32_t DefaultStride(const FrameFormat& f) noexcept;
/// Total buffer size for one frame, or 0 for variable-size (MJPEG) formats.
[[nodiscard]] std::size_t FrameBytes(const FrameFormat& f) noexcept;
/// Byte offset of plane `plane` (0=Y, 1=U/V interleaved or U, 2=V). 0 if n/a.
/// For NV12 planes 1 and 2 both address the single interleaved UV plane.
[[nodiscard]] std::size_t PlaneOffset(const FrameFormat& f, unsigned plane) noexcept;
[[nodiscard]] bool IsVariableSize(PixelFormat f) noexcept;

/// Best-effort guess from geometry. PAL and SECAM are geometrically identical,
/// so this never returns SECAM; the user must select SECAM explicitly.
[[nodiscard]] VideoStandard GuessStandardFromGeometry(std::uint32_t height, double fps) noexcept;

/// Score formats and return the index of the best match, or -1 for an empty list.
/// Preference: exact resolution > closest resolution > fps > uncompressed.
[[nodiscard]] int SelectBestFormat(const std::vector<FrameFormat>& formats,
                                  std::uint32_t desiredWidth,
                                  std::uint32_t desiredHeight,
                                  double desiredFps) noexcept;

/// Parse "YUY2:720x576@25" / "MJPG:640x480@30" / "720x576@25" into a FrameFormat.
[[nodiscard]] bool ParseFormatString(std::string_view text, FrameFormat& out) noexcept;

}  // namespace fpv
