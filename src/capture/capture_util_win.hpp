// SPDX-License-Identifier: GPL-3.0-or-later
// Windows-only capture helpers shared by the MF and DirectShow paths.
#pragma once
#ifdef _WIN32

#include "fpv/core/frame_format.hpp"

#include <dshow.h>
#include <mfobjects.h>
#include <windows.h>
#include <wrl/client.h>

#include <string>

namespace fpv {

using Microsoft::WRL::ComPtr;

/// Media Foundation / DirectShow subtype GUID <-> our fourcc codes.
std::uint32_t FourCCFromSubtype(const GUID& subtype) noexcept;
GUID SubtypeFromFourCC(std::uint32_t fourcc) noexcept;

/// Find the video capture filter whose DevicePath matches `devicePath`
/// (exact match first, friendly-name fallback). Returns nullptr when missing.
ComPtr<IBaseFilter> FindCaptureFilter(const std::wstring& devicePath,
                                      const std::wstring& friendlyName);

/// Wide <-> UTF-8 helpers (never use the ANSI code page for device names).
std::wstring Utf8ToWide(const std::string& s);
std::string WideToUtf8(const std::wstring& s);

}  // namespace fpv

#endif  // _WIN32
