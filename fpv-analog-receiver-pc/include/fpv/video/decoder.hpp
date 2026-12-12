// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/frame_converter.hpp"

namespace fpv {

/// Returns a JPEG decoder backed by Windows Imaging Component (part of the OS,
/// zero extra DLLs). Returns an empty function on non-Windows builds.
JpegDecoder MakePlatformJpegDecoder();

/// Saves a tightly packed BGRA image as PNG. WIC on Windows, PPM fallback elsewhere.
bool SaveScreenshot(const std::string& path, const std::uint8_t* bgra, std::uint32_t width,
                    std::uint32_t height, std::uint32_t stride);

/// True when an H.264 hardware encoder MFT is registered (for the OSD/log only;
/// Media Foundation SinkWriter picks it automatically).
bool HardwareH264Available();

}  // namespace fpv
