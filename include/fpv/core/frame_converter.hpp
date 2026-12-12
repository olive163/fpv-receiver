// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/types.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace fpv {

/// Decodes a JPEG buffer into tightly packed BGRA. Returns false on failure.
/// Provided by the platform layer (WIC on Windows); the core has no JPEG decoder.
using JpegDecoder = std::function<bool(const std::uint8_t* jpeg, std::size_t size,
                                       std::vector<std::uint8_t>& outBgra,
                                       std::uint32_t& outWidth, std::uint32_t& outHeight)>;

struct ConverterOptions {
    JpegDecoder jpeg;  ///< optional; without it MJPEG frames are rejected
    bool bt709 = false; ///< false = BT.601 limited range (correct for PAL/NTSC SD)
};

/// Convert any supported raw format to tightly packed 32bpp BGRA.
/// `outStride` is always width * 4 on success.
[[nodiscard]] bool ConvertToBgra(const Frame& frame, std::vector<std::uint8_t>& out,
                                std::uint32_t& outStride, const ConverterOptions& opts = {});

// Exposed individually for unit tests and for callers that own raw buffers.
void ConvertYuy2ToBgra(const std::uint8_t* src, std::uint32_t stride,
                       std::uint32_t width, std::uint32_t height,
                       std::uint8_t* dst, bool bt709 = false);
void ConvertUyvyToBgra(const std::uint8_t* src, std::uint32_t stride,
                       std::uint32_t width, std::uint32_t height,
                       std::uint8_t* dst, bool bt709 = false);
void ConvertNv12ToBgra(const std::uint8_t* src, std::uint32_t stride,
                       std::uint32_t width, std::uint32_t height,
                       std::uint8_t* dst, bool bt709 = false);
void ConvertI420ToBgra(const std::uint8_t* src, std::uint32_t stride,
                       std::uint32_t width, std::uint32_t height,
                       std::uint8_t* dst, bool yv12 = false, bool bt709 = false);
void ConvertRgb24ToBgra(const std::uint8_t* src, std::uint32_t stride,
                        std::uint32_t width, std::uint32_t height, std::uint8_t* dst);
void ConvertRgb32ToBgra(const std::uint8_t* src, std::uint32_t stride,
                        std::uint32_t width, std::uint32_t height, std::uint8_t* dst);
void CopyBgra(const std::uint8_t* src, std::uint32_t stride,
              std::uint32_t width, std::uint32_t height, std::uint8_t* dst);

/// BT.601 limited-range YUV -> RGB triple. Pure arithmetic, used by all converters.
void YuvToRgb(std::uint8_t y, std::uint8_t u, std::uint8_t v,
              std::uint8_t& r, std::uint8_t& g, std::uint8_t& b,
              bool bt709 = false) noexcept;

}  // namespace fpv
